/*
        liberis -- A set of libraries for controlling the NEC PC-FX

Copyright (C) 2011              Alex Marshall "trap15" <trap15@raidenii.net>

# This code is licensed to you under the terms of the MIT license;
# see file LICENSE or http://www.opensource.org/licenses/mit-license.php
*/

/*****************************************************************************
 *  High-level CD handling                                               []  *
 *                                                                           *
 *  Rewritten in C (the original cd.S is kept as src/cd.S.orig).  The old    *
 *  code sent READ(10), streamed the data and *discarded* the SCSI status    *
 *  byte, so a drive that hit a marginal/bad sector (CHECK CONDITION, or a   *
 *  silent disconnect mid-transfer) either fed garbage to the caller or      *
 *  hung the machine forever in an unbounded REQ wait.                       *
 *                                                                           *
 *  This version:                                                            *
 *    - checks the status byte after every transfer,                         *
 *    - issues REQUEST SENSE on CHECK CONDITION and classifies the key,      *
 *    - retries failed reads several times (UNIT ATTENTION retries are       *
 *      free, NOT READY waits for spin-up),                                  *
 *    - does a full SCSI bus reset between retries on a marginal sector -     *
 *      doom-pcfx probe 027 showed on real PC-FX hardware that this is what   *
 *      recovers, where a SEEK-reposition does not,                          *
 *    - recovers the bus (drain -> abort -> reset escalation) instead of     *
 *      wedging, relying on the bounded handshake loops in scsi.S,           *
 *    - exposes only retail-style KING SCSI-DMA data paths.                  *
 *****************************************************************************/

#include <eris/cd.h>
#include <eris/scsi.h>
#include <pcfx/king.h>
#include <pcfx/timer.h>  /* interval-timer control -- see cd_timer_guard_begin */
#include <pcfx/v810.h>   /* libgamefx: irq_disable around the Hudson arm and retire sequences */

#define CD_SECTOR_SIZE     2048
#define CD_SECTOR_SHIFT    11

/* Real-hardware finding (doom-pcfx probe 027): a marginal CD-R read fails
 * intermittently and only a *full SCSI bus reset* between whole-read attempts
 * recovers it (a SEEK re-approach does not).  So a failed attempt escalates to
 * a bus reset (cd_bus_reset_recover), with enough attempts to converge:
 * 0.63^24 ~= 4e-6. */
#define CD_READ_ATTEMPTS   40   /* attempts at the actual read             */

/* Bounded poll counts.  Each iteration includes at least one slow KING
 * port access, so these are on the order of ~0.5s / ~5s of real time. */
#define CD_SPIN_QUICK      0x20000
#define CD_SPIN_LONG       0x200000


/* Local (negative) results from cd_wait_status(); real SCSI status bytes
 * are always >= 0. */
#define CD_ST_BUS_FREE     (-7)
#define CD_ST_TIMEOUT      (-8)
/* The transfer reported GOOD status but the destination never changed -- the
 * silent-failure signature every failing cell of the CD-DMA matrix showed (the
 * poison fill read back bit-for-bit).  Reported through eris_cd_get_diag() so a
 * hardware photo distinguishes "the drive refused" from "the engine lied". */
#define CD_ST_NO_DATA      (-9)

static void cd_before_retry(int attempt);

/* See eris/cd.h. Fires once per retried attempt so a caller can animate a
 * loading indicator instead of leaving the screen looking dead during a long
 * marginal-media retry sequence. */
void (*eris_cd_retry_hook)(void) = 0;

/* Runtime attempt budget (see eris_cd_set_attempts): a caller probing whether
 * a transfer MODE works at all (e.g. real KING DMA vs a CPU-PIO fallback on
 * real hardware) wants a handful of fast failures, not the full marginal-media
 * budget, before switching modes. */
static int cd_max_attempts = CD_READ_ATTEMPTS;

void eris_cd_set_attempts(int attempts)
{
	if (attempts < 1)
		attempts = 1;
	if (attempts > CD_READ_ATTEMPTS)
		attempts = CD_READ_ATTEMPTS;
	cd_max_attempts = attempts;
}

/* Last-failure diagnostics (see eris_cd_get_diag). Written only when a read
 * function exhausts its attempts; a fatal-error screen can then show WHERE the
 * transfer died (which path, last SCSI phase seen, last status byte) instead
 * of just "read failed". */
static int cd_diag_path;
static int cd_diag_phase;
static int cd_diag_status;
static int cd_diag_attempts;

static void cd_diag_fail(int path, int phase, int status, int attempts)
{
	cd_diag_path     = path;
	cd_diag_phase    = phase;
	cd_diag_status   = status;
	cd_diag_attempts = attempts;
}

void eris_cd_get_diag(int *path, int *phase, int *status, int *attempts)
{
	if (path)     *path     = cd_diag_path;
	if (phase)    *phase    = cd_diag_phase;
	if (status)   *status   = cd_diag_status;
	if (attempts) *attempts = cd_diag_attempts;
}

/* EVERY CD operation in this file runs with the interval timer paused.
 *
 * Root cause, verified on real silicon twice over (doom-pcfx probe history;
 * independently re-derived by the maka/tank3d hardware bring-up,
 * hardware_bringup/fix2_irq_atomic_king + examples 027-029 there): a firing
 * ~1 ms interval-timer IRQ that lands INSIDE a KING 0x600/0x604
 * register-select/data sequence corrupts the access -- and every path here
 * is such a sequence: eris_scsi_command / get_phase / status are all KING
 * SCSI-port sequences, and eris_cd_read_dma's scratch copy-out streams
 * king_kram_read for milliseconds at a time. pcfxemu performs KING accesses
 * atomically, so NONE of this is reproducible there. The observed hardware
 * failures match exactly: CPU-PIO DATA IN dropped the bus mid-transfer
 * (the old "PIO-read erratum"), and a KING-DMA read completed with GOOD
 * status but delivered garbage to RAM (the copy-out was the corrupted half).
 *
 * Only the timer enable bit is touched; period/IRQ-select bits are preserved
 * verbatim, so a caller's millisecond clock just pauses for the width of one
 * CD operation. */
void (*eris_cd_pending)(void) = 0;   /* set by cdda.c while one of its commands waits for the drive's answer */

static u16 cd_timer_guard_begin(void)
{
	u16 cr;

	if (eris_cd_pending)
		eris_cd_pending();  /* one command at a time: takes that answer first */
	cr = timer_read_control();
	if (cr & 1)
		timer_write_control(cr & ~1);
	return cr;
}

static void cd_timer_guard_end(u16 saved)
{
	timer_write_control(saved);
}

/* The SCSI bus lines (port 0x602, no KING select): BSY 40, REQ 20, MSG 10, C/D 08, I/O 04, SEL 02. */
static inline u16 cd_bus(void)
{
	u16 v;
	__asm__ volatile ("in.h 0x602[r0], %0" : "=r"(v) : : "memory");
	return v;
}

/* After a transfer's last byte: wait (bounded) until the drive has taken it back (REQ low), then until it offers its next byte (REQ up:
 * more data, or STATUS) or lets go of the bus. A console's drive keeps the DATA IN lines a few microseconds after the last byte; a caller
 * that read the phase inside that window acted on a phase that was already over (see eris_scsi_eat_data_in in scsi.S). */
static void cd_settle_after_data(void)
{
	u32 spins = CD_SPIN_QUICK;
	while ((cd_bus() & 0x60u) == 0x60u && --spins) { }		/* the last byte's REQ still up (BSY too) */
	spins = CD_SPIN_LONG;
	while ((cd_bus() & 0x60u) == 0x40u && --spins) { }		/* BSY without REQ: the drive is between bytes or phases */
}

/* MESSAGE IN: take the drive's message byte (REQ, ACK, REQ low, ACK off; bounded) so that it can let go of the bus. Nothing here reads a
 * message on purpose (eris_scsi_status takes the one after STATUS), but a bus left in MESSAGE IN (a status byte taken by a stray ACK, or a
 * drain that stopped half way) wedged every later command: the waits below took only STATUS, DATA IN and BUS FREE. */
static void cd_take_message(void)
{
	u32 spins = CD_SPIN_QUICK;
	int psw;
	while ((cd_bus() & 0x60u) == 0x40u && --spins) { }
	if ((cd_bus() & 0x7Cu) != 0x7Cu)				/* BSY REQ MSG C/D I/O: a message byte offered */
		return;
	psw = irq_disable();
	__asm__ volatile ("out.h %0, 0x600[r0]\n\tout.h %1, 0x604[r0]" : : "r"((u16)1), "r"((u16)0x10) : "memory");	/* ACK */
	irq_restore(psw);
	spins = CD_SPIN_QUICK;
	while ((cd_bus() & 0x20u) && --spins) { }
	psw = irq_disable();
	__asm__ volatile ("out.h %0, 0x600[r0]\n\tout.h r0, 0x604[r0]" : : "r"((u16)1) : "memory");			/* ACK off */
	irq_restore(psw);
}

/* Wait (bounded) until the drive presents the STATUS phase, then consume
 * the status + message bytes.  Leftover DATA IN bytes are drained so the
 * drive can progress to STATUS at all.
 *
 * Returns the status byte (>= 0), CD_ST_BUS_FREE if the drive dropped the
 * connection, or CD_ST_TIMEOUT. */
static int cd_wait_status(u32 spins)
{
	while (spins--) {
		scsi_phase ph = eris_scsi_get_phase();

		if (ph == SCSI_PHASE_STATUS) {
			int st = (int)eris_scsi_status();
			if (st >= 0)
				return st;
			return CD_ST_TIMEOUT;	/* handshake wedged (-6) */
		}
		if (ph == SCSI_PHASE_BUS_FREE)
			return CD_ST_BUS_FREE;
		if (ph == SCSI_PHASE_DATA_IN)
			eris_scsi_eat_data_in();	/* bounded (scsi.S) */
		else if (ph == SCSI_PHASE_MESSAGE_IN)
			cd_take_message();		/* the status went by: the read's outcome is unknown */
	}
	return CD_ST_TIMEOUT;
}

/* Lightweight per-attempt recovery: if the drive is presenting STATUS (a
 * CHECK CONDITION, e.g. the power-on UNIT ATTENTION), consume it so the bus
 * returns to BUS FREE and the pending condition clears; then the next READ
 * retry starts clean.  Bounded.
 *
 * This REPLACES the old escalating REQUEST SENSE / abort / bus-reset mill.
 * On real PC-FX hardware that mill wedges the CPU (cold drive) or fails every
 * attempt (warm drive) -- verified with the libpcfx/examples/cdtest harness:
 * a raw READ + this simple drain reads sectors perfectly (both count-0 and
 * count-bounded DMA), while eris_cd_read_kram's old recovery hung then failed.
 * A marginal-media read now simply fails (returns 0) after CD_READ_ATTEMPTS
 * instead of hanging -- a recoverable outcome for the caller, unlike a wedge. */
static void cd_drain(u32 spins)
{
	while (spins--) {
		scsi_phase ph = eris_scsi_get_phase();
		if (ph == SCSI_PHASE_STATUS)
			(void)eris_scsi_status();	/* consume -> clears UA */
		else if (ph == SCSI_PHASE_BUS_FREE)
			return;
		else if (ph == SCSI_PHASE_DATA_IN)
			eris_scsi_eat_data_in();	/* bounded (scsi.S) */
		else if (ph == SCSI_PHASE_MESSAGE_IN)
			cd_take_message();
	}
}

/* Fields gone by, counted by the raster counter (port 0x300, read until two reads agree): a clock that runs while the timer is stopped. */
static u32 cd_fields(u32 *line)
{
	u16 a, b;
	u32 now, passed;
	do {
		__asm__ volatile ("in.h 0x300[r0], %0\n\tin.h 0x300[r0], %1" : "=&r"(a), "=&r"(b));
	} while ((a ^ b) & 0x3FE0);
	now = (a >> 5) & 0x1FF;
	passed = now < *line;
	*line = now;
	return passed;
}

#define CD_HOLD_FIELDS  480	/* a drive that still has the bus after this is hung (its slowest answer, a bad sector's: ~4.5 s) */
#define CD_READY_FIELDS 600	/* after a reset, until the drive has the disc again */

u32 eris_cd_resets = 0;

static void cd_rest(u32 count)
{
	u32 line = 0, fields = 0;

	(void)cd_fields(&line);
	while (fields < count)
		fields += cd_fields(&line);
}

/* After a bus reset the drive takes TEST UNIT READY until it is good (the first answer is UNIT ATTENTION). */
static void cd_reset_and_wait(void)
{
	static u8 ready[6] = { 0 };
	u32 fields;

	eris_cd_reset();
	for (fields = 0; fields < CD_READY_FIELDS; fields += 6) {
		cd_rest(6);
		if (eris_scsi_command(ready, 6) == 6 && cd_wait_status(CD_SPIN_LONG) == SCSI_STATUS_GOOD)
			return;
		cd_drain(CD_SPIN_QUICK);
	}
}

/* Between two tries of a read, after Rusty's cd_read (confirmed on a console): a refused read is asked again almost at once, and longer only
 * when it keeps failing. After every third failure the bus is reset: for a sector that will not be read only that helps. */
static void cd_before_retry(int attempt)
{
	static const u8 REST[] = { 1, 8, 15, 15, 30 };	/* fields */
	static u32 resets_seen;
	int failed = attempt - 1;

	cd_rest(REST[failed < 4 ? failed : 4]);
	if (failed % 3 == 2 && resets_seen == eris_cd_resets)	/* (not when this try has had its reset already) */
		cd_reset_and_wait();
	resets_seen = eris_cd_resets;
}

/* Leaves the bus free. A drive that stops answering keeps BSY for good and every later command fails, on a console too: only a bus reset frees it.
 * After one the drive takes TEST UNIT READY until it is good (the first answer is UNIT ATTENTION). */
static void cd_drain_to_bus_free(void)
{
	u32 line = 0, fields = 0;

	cd_drain(CD_SPIN_QUICK);
	if (!(cd_bus() & 0x40u))
		return;
	(void)cd_fields(&line);
	while ((cd_bus() & 0x40u) && fields < CD_HOLD_FIELDS) {
		cd_drain(64);
		fields += cd_fields(&line);
	}
	if (!(cd_bus() & 0x40u))
		return;
	cd_reset_and_wait();
}

static void cd_build_read10(u8 *cdb, u32 lba, u32 blocks)
{
	cdb[0] = SCSI_CMD_READ10;
	cdb[1] = 0;
	cdb[2] = (u8)(lba >> 24);
	cdb[3] = (u8)(lba >> 16);
	cdb[4] = (u8)(lba >> 8);
	cdb[5] = (u8)lba;
	cdb[6] = 0;
	cdb[7] = (u8)(blocks >> 8);
	cdb[8] = (u8)blocks;
	cdb[9] = 0;
}

void eris_cd_reset(void)
{
	eris_cd_resets++;
	eris_scsi_reset();
}

/* See eris/cd.h.  Exists because the CD-DMA matrix self-test's cells were NOT
 * independent: a cell that fails silently or wedges leaves the target mid-phase
 * and the next cell inherits it, which is a live alternative explanation for
 * several of the 2026-07-24 grid's results (finding 4 in
 * docs/CD_DMA_MATRIX_RESULTS.md). */
void eris_cd_bus_settle(void)
{
	u16 tcr = cd_timer_guard_begin();
	cd_drain_to_bus_free();
	cd_timer_guard_end(tcr);
}

/* eris_cd_read_kram: whole-transfer CD -> KRAM via the KING's own hardware
 * SCSI-to-KRAM DMA engine, using COUNT-0 (phase-driven) arming rather than a
 * count matching the transfer's exact byte length.
 *
 * Real-hardware survey (docs/cd-loading-survey.md): every one of 4 real
 * commercial PC-FX titles surveyed (Team Innocent, Makeruna! Makendou Z,
 * Same Game FX, N-nyuu) drives its bulk CD loads entirely through the KING
 * DMA engine -- ZERO CPU-PIO data-register reads across all four traces.
 * Two of the
 * four (Same Game FX, N-nyuu -- both built with the official PC-FXGA/GMAKER
 * SDK) arm their bulk transfers with a phase-driven (programmed count == 0)
 * DMA exactly like this function, matching the fix already validated for
 * waifu_card_game (see memory: count0-dma-cd-read). The other two
 * (Team Innocent, Makeruna) instead continuously re-arm small COUNT-BOUNDED
 * chunks (Makeruna: fixed 263-word bursts) for the same bulk loads -- see
 * eris_cd_read_dma() below, which uses that pattern for CD -> RAM (where the
 * destination doesn't fit a single DMA target the way a KRAM buffer does).
 *
 * Phase-driven DMA drains DATA IN on the KING's own hardware handshake until
 * the drive itself leaves the phase, so it is structurally immune to BOTH
 * modeled real-hardware CD errata: the CPU never touches the SCSI data
 * register (no CPU-PIO timer-erratum exposure), and there is no programmed
 * count to overrun (no count-bounded "retire one item past the count"
 * exposure). The caller must already have routed the SCSI-DMA engine to the
 * target KRAM page (king_set_page_setting) and sized the KRAM destination to
 * hold the whole transfer -- there is no bounding here, unlike
 * eris_cd_read_dma()'s chunked RAM path. */
/* ONE READ(10) drained by EXACTLY ONE count-0 (phase-driven) SCSI-DMA arm.
 *
 * This is the whole of this port's proven CD -> KRAM capability, and every
 * production DMA read is built on it.  Two real-hardware burns of identical
 * machine code (2026-07-24; docs/CD_DMA_MATRIX_RESULTS.md) put this shape at
 * 3 passes in 4 observations -- including a bit-exact 128 KiB transfer -- while
 * every shape that arms REG.0A with a non-zero count went 1 for 20.  The single
 * sharpest pair: a 16 KiB read at the same address differing ONLY in REG.0A
 * (0 vs 16384) passed twice as count-0 and twice transferred nothing as counted.
 *
 * `blocks` must be non-zero, and the destination must have room for the whole
 * blocks*2048 bytes: a count-0 arm runs until the TARGET leaves DATA IN, so
 * there is no bounding here.  That is why the RAM bounce below issues a
 * separate READ(10) per scratch-window piece rather than re-arming inside one
 * DATA IN phase -- re-arming mid-phase is exactly the refuted shape. */
/* Probe grid for the transfer verify: one probe per SECTOR, plus the very last
 * word, thinned to at most CD_PROBE_MAX probes for large reads.
 *
 * This used to be two probes -- the first and last word -- and the verify
 * accepted the transfer when EITHER had changed.  That is not a completeness
 * test, it is an "anything landed" test, and it let a SHORT transfer ship as
 * success: the 2026-07-24 title read delivered 21 of its 30 sectors, so the
 * first word was overwritten, the check said "not untouched", and DOOM got a
 * picture missing its first 9 sectors (a clean 72-row shift on screen) with a
 * GOOD return.  Per-sector probes catch exactly that, at the granularity the
 * drive actually fails on.
 *
 * The cap has to be high enough that real transfers actually GET per-sector
 * granularity, and at 64 they did not.  The biggest read this port issues is
 * the ~200 KiB ADPCM sample bank: 100 sectors, which cd_probe_stride() thinned
 * to one probe every TWO sectors.  A drive that drops an interior sector -- the
 * documented failure above, 21 of 30 delivered -- has an even chance of
 * dropping one the grid never looks at, and then a bank with a 2 KiB hole of
 * stale KRAM in the middle of it ships as a verified-good load.  That is a
 * ~1024-word burst of whatever was there decoded as ADPCM, in the middle of
 * whichever samples the hole landed on.
 *
 * 256 keeps one probe per sector for every transfer up to 512 KiB, which is
 * every read in this program with margin.  The cost is 256 single-word writes
 * and reads against a half-megabyte DMA: nothing. */
#define CD_PROBE_MAX	256u

static u32 cd_probe_stride(u32 words)
{
	u32 stride = CD_SECTOR_SIZE / 2;	/* one probe per sector */

	while (words / stride > CD_PROBE_MAX)
		stride <<= 1;
	return stride;
}

/* Stamp `sentinel` across the probe grid of a KRAM window.
 *
 * `cursor` carries the CPU page in D31 (the KRAMWA/KRAMRA convention); the
 * engine's own page comes from REG.0F SCP and is the caller's business. */
static void cd_kram_stamp(u32 cursor, u32 words, u16 sentinel)
{
	u32 stride = cd_probe_stride(words);
	u32 off;

	for (off = 0; off < words; off += stride) {
		king_set_kram_write(cursor + off, 0);
		king_kram_write(sentinel);
	}
	king_set_kram_write(cursor + words - 1, 0);
	king_kram_write(sentinel);
}

/* How much of the window did the transfer MISS?  Returns the number of probes
 * that still read back as the sentinel: 0 means every sector was written.
 *
 * The caller requires 0.  A single probe that happens to hold sentinel-valued
 * real data would therefore condemn a good transfer -- but the sentinel varies
 * per LBA and per ATTEMPT, so the retry re-stamps with a different value and
 * the read still succeeds.  The asymmetry is deliberate: a false "incomplete"
 * costs one re-read of an idempotent command, a false "complete" ships silent
 * corruption to the caller. */
static u32 cd_kram_probes_missed(u32 cursor, u32 words, u16 sentinel)
{
	u32 stride = cd_probe_stride(words);
	u32 off, missed = 0;

	for (off = 0; off < words; off += stride) {
		king_set_kram_read(cursor + off, 0);
		if (king_kram_read() == sentinel)
			missed++;
	}
	king_set_kram_read(cursor + words - 1, 0);
	if (king_kram_read() == sentinel)
		missed++;
	return missed;
}

static int cd_read_kram_c0(u32 lba, u32 kram_addr, u32 blocks, int path)
{
	u8 cdb[10];
	int attempt;
	int last_ph = SCSI_PHASE_ILLEGAL, last_st = CD_ST_TIMEOUT;
	int ret = 0;
	u16 tcr;
	/* D31 is the CPU-cursor page bit, for the verify below only; REG.09 has
	 * no such field (D17 = A/B bank, D16 = A16, D15..D0 = KA15..KA0) and the
	 * engine takes its page from REG.0F SCP. */
	u32 dma_addr = kram_addr & ~0x80000000u;
	u32 words    = (blocks << CD_SECTOR_SHIFT) >> 1;

	cd_build_read10(cdb, lba, blocks);

	tcr = cd_timer_guard_begin();

	/* (re)issue READ; if the drive answers with STATUS instead of DATA IN
	 * (power-on UNIT ATTENTION / CHECK CONDITION), consume it to clear the
	 * condition and retry: cd_before_retry says when, and when the bus is
	 * reset.  The KING SCSI-DMA engine must already be routed to the target
	 * KRAM page by the caller. */
	for (attempt = 0; attempt < cd_max_attempts; attempt++) {
		u32 spins;
		scsi_phase ph = SCSI_PHASE_ILLEGAL;
		u16 sentinel;
		int st;

		if (attempt > 0) {
			if (eris_cd_retry_hook)
				eris_cd_retry_hook();
			cd_before_retry(attempt);
		}

		if (eris_scsi_command(cdb, 10) != 10) {
			cd_drain_to_bus_free();
			continue;
		}

		/* Wait (bounded) for a decisive phase. */
		spins = CD_SPIN_LONG;
		while (spins--) {
			ph = eris_scsi_get_phase();
			if (ph == SCSI_PHASE_DATA_IN ||
			    ph == SCSI_PHASE_STATUS ||
			    ph == SCSI_PHASE_BUS_FREE)
				break;
		}
		last_ph = (int)ph;
		if (ph != SCSI_PHASE_DATA_IN) {
			cd_drain_to_bus_free();		/* clears UA, frees bus */
			continue;
		}

		/* Vary the sentinel per LBA and per attempt so a retry can never
		 * "verify" against the pattern its own previous attempt left. */
		sentinel = (u16)(0xA55Au ^ (u16)lba ^ (u16)(attempt << 12));
		cd_kram_stamp(kram_addr, words, sentinel);

		eris_scsi_begin_dma(dma_addr, 0);	/* count-0: phase-driven */
		spins = CD_SPIN_LONG;
		while (spins-- && eris_scsi_get_phase() == SCSI_PHASE_DATA_IN) { }
		eris_scsi_finish_dma();
		eris_scsi_eat_data_in();

		st = cd_wait_status(CD_SPIN_LONG);
		last_st = st;
		if (st == SCSI_STATUS_GOOD) {
			/* SCSI status is NOT sufficient.  Every failing cell of
			 * the 2026-07-24 matrix returned GOOD from a transfer
			 * that moved nothing, and a caller that trusts status
			 * alone ships that silence onward as data -- which is
			 * how a corrupt WAD directory reached DOOM as
			 * "TEXTURE1 not found" instead of as a read failure.
			 * Require EVERY sector probe to have been overwritten;
			 * a partial transfer retries rather than shipping. */
			if (cd_kram_probes_missed(kram_addr, words,
						  sentinel) == 0) {
				ret = 1;
				break;
			}
			last_st = CD_ST_NO_DATA;
		}

		cd_drain_to_bus_free();
	}
	cd_timer_guard_end(tcr);
	if (!ret)
		cd_diag_fail(path, last_ph, last_st, attempt);
	return ret;
}

int eris_cd_read_kram(u32 lba, u32 kram_addr, u32 size)
{
	u32 rounded = (size + (CD_SECTOR_SIZE - 1)) & ~(u32)(CD_SECTOR_SIZE - 1);
	u32 blocks = rounded >> CD_SECTOR_SHIFT;

	if (blocks == 0)
		return 1;	/* nothing requested is trivially satisfied */

	return cd_read_kram_c0(lba, kram_addr, blocks, ERIS_CD_PATH_KRAM_DMA);
}

/* eris_cd_read_dma: CD -> RAM, real KING DMA instead of CPU-PIO, bouncing
 * through a small caller-supplied KRAM scratch window (there is no DMA engine
 * straight to system RAM -- KRAM is the only DMA target).
 *
 * REBUILT 2026-07-24 after the second matrix burn.  The previous version drained
 * ONE READ(10) with many count-bounded re-arms, copying the scratch out between
 * them -- the shape two retail titles appear to use.  On this console it went
 * 1 for 2 across two burns of identical machine code, and it was the last
 * production path standing on a counted arm; every other counted-arm cell in
 * the matrix failed.  It now issues a SEPARATE READ(10) per scratch-window
 * piece, each drained by a single count-0 arm, so the only DMA shape production
 * can execute is the one with the good hardware record.
 *
 * Cost of the rebuild: one SCSI command per piece instead of one per transfer.
 * The pieces are consecutive LBAs, so the drive streams them without a real
 * seek, and THROUGHPUT SCALES WITH THE SCRATCH WINDOW -- a caller that can
 * spare more KRAM should pass a bigger one.  A window smaller than a single
 * 2048-byte sector cannot work and is rejected.
 *
 * The caller must have routed the SCSI-DMA engine to the scratch window's page
 * (king_set_page_setting); nothing else may use that window during the call. */
int eris_cd_read_dma(u32 lba, u8 *buf, u32 size, u32 scratch_kram_word, u32 scratch_words)
{
	u32 rounded = (size + (CD_SECTOR_SIZE - 1)) & ~(u32)(CD_SECTOR_SIZE - 1);
	u32 remaining = rounded;
	u32 piece_blocks = (scratch_words << 1) >> CD_SECTOR_SHIFT;
	u8 *dst = buf;

	if (remaining == 0)
		return 1;
	if (piece_blocks == 0) {
		/* Scratch window is smaller than one CD sector: a count-0 arm
		 * would run past its end and corrupt whatever follows. */
		cd_diag_fail(ERIS_CD_PATH_RAM_DMA, SCSI_PHASE_ILLEGAL,
			     CD_ST_TIMEOUT, 0);
		return 0;
	}

	while (remaining) {
		u32 blocks = piece_blocks;
		u32 want   = blocks << CD_SECTOR_SHIFT;

		if (want > remaining) {
			want   = remaining;	/* always a whole sector count */
			blocks = want >> CD_SECTOR_SHIFT;
		}

		if (!cd_read_kram_c0(lba, scratch_kram_word, blocks,
				     ERIS_CD_PATH_RAM_DMA))
			return 0;	/* diag already recorded */

		/* Copy-out.  Not sliced or raster-gated: C6272_2 3.1.2 has the
		 * KING assert -BUSY and stall the CPU until a KRAM access
		 * completes, so the K-BUS priority order in 3.2.2 costs this loop
		 * TIME, not words.  What it does need is interrupt atomicity --
		 * the read cursor is KING state -- and every eris_cd_* entry
		 * point already pauses the timer for its whole duration. */
		/* libgamefx: streamed by king_kram_read_bytes (libpcfx: a register
		 * select and two byte stores a word). */
		king_set_kram_read(scratch_kram_word, 1);
		king_kram_read_bytes(dst, want);

		dst       += want;
		remaining -= want;
		lba       += blocks;
	}
	return 1;
}

/* Count-bounded straight-to-KRAM read: the retail re-arm shape (Team
 * Innocent / Makeruna style counted bursts) with an advancing KRAM
 * destination and no bounce/copy-out.  Arm-shape and completion-detection
 * rationale is documented in eris_cd_read_dma() above and applies verbatim:
 * interior chunks retire on eris_scsi_check_dma() and are disarmed with
 * eris_scsi_pause_dma() (NOT finish -- more DATA IN is coming); the final
 * (or only) chunk is armed count-0 and retires on the phase change, because
 * an exact-length count never retires on real silicon. */
int eris_cd_read_kram_bounded(u32 lba, u32 kram_addr, u32 size, u32 chunk_bytes)
{
	u8 cdb[10];
	u32 rounded = (size + (CD_SECTOR_SIZE - 1)) & ~(u32)(CD_SECTOR_SIZE - 1);
	u32 blocks = rounded >> CD_SECTOR_SHIFT;
	int attempt;
	int last_ph = SCSI_PHASE_ILLEGAL, last_st = CD_ST_TIMEOUT;
	int ret = 0;
	u16 tcr;

	if (blocks == 0)
		return 1;
	if (chunk_bytes < 2u)
		chunk_bytes = 2u;
	if (chunk_bytes > CD_SECTOR_SIZE * 16u)
		chunk_bytes = CD_SECTOR_SIZE * 16u;
	chunk_bytes &= ~1u;

	cd_build_read10(cdb, lba, blocks);

	tcr = cd_timer_guard_begin();
	for (attempt = 0; attempt < cd_max_attempts; attempt++) {
		u32 spins, remaining, dst_word;
		scsi_phase ph = SCSI_PHASE_ILLEGAL;
		int st, ok;

		if (attempt > 0) {
			if (eris_cd_retry_hook)
				eris_cd_retry_hook();
			cd_before_retry(attempt);
		}

		if (eris_scsi_command(cdb, 10) != 10) {
			cd_drain_to_bus_free();
			continue;
		}

		spins = CD_SPIN_LONG;
		while (spins--) {
			ph = eris_scsi_get_phase();
			if (ph == SCSI_PHASE_DATA_IN ||
			    ph == SCSI_PHASE_STATUS ||
			    ph == SCSI_PHASE_BUS_FREE)
				break;
		}
		last_ph = (int)ph;
		if (ph != SCSI_PHASE_DATA_IN) {
			cd_drain_to_bus_free();
			continue;
		}

		ok = 1;
		remaining = rounded;
		dst_word = kram_addr;
		while (remaining) {
			u32 want = (remaining > chunk_bytes) ? chunk_bytes : remaining;
			int final_chunk = (want == remaining);

			if (final_chunk) {
				eris_scsi_begin_dma(dst_word, 0);
				spins = CD_SPIN_LONG;
				while (spins-- && eris_scsi_get_phase() == SCSI_PHASE_DATA_IN) { }
				if (eris_scsi_get_phase() == SCSI_PHASE_DATA_IN)
					ok = 0;
				eris_scsi_finish_dma();
			} else {
				eris_scsi_begin_dma(dst_word, want);
				spins = CD_SPIN_LONG;
				while (eris_scsi_check_dma()) {
					if (!--spins) {
						ok = 0;
						break;
					}
				}
				eris_scsi_pause_dma();
			}

			if (!ok)
				break;

			dst_word += (want + 1u) >> 1;
			remaining -= want;
		}

		eris_scsi_eat_data_in();
		st = cd_wait_status(CD_SPIN_LONG);
		last_st = st;

		if (ok && remaining == 0 &&
		    st == SCSI_STATUS_GOOD) {
			ret = 1;
			break;
		}

		cd_drain_to_bus_free();
	}
	cd_timer_guard_end(tcr);
	if (!ret)
		cd_diag_fail(ERIS_CD_PATH_KRAM_DMA, last_ph, last_st, attempt);
	return ret;
}

/* eris_cd_read_kram_retail: the shape that the HuC6272 manual describes and
 * that four shipped PC-FX games implement byte-identically.  Reconstructed
 * from C6272_2 3.3.4 and docs/RETAIL_SCSI_TRACE.md; see those for evidence.
 *
 * The two functions above are each wrong in a different, identifiable way:
 *
 *  - eris_cd_read_kram() arms REG.0A = 0.  The manual gives the byte
 *    counter's valid range as 2..128K bytes and the figure draws a 17-bit
 *    even counter, so 0 is not a documented arming value at all -- and no
 *    single arm, whatever its count, can cover the multi-hundred-KB extents
 *    this port reads.  No retail game ever arms with 0.
 *  - eris_cd_read_kram_bounded() arms the real count but retires interior
 *    chunks on eris_scsi_check_dma(), which reads REG.0B D0 -- documented as
 *    DMA END, i.e. the opposite sense -- and falls back to a REG.0A readback.
 *    No retail game polls that bit at all.  It also disarms with
 *    eris_scsi_pause_dma(), which drops MODE to 0 and clears REG.03,
 *    abandoning the DATA IN target command mid-phase.
 *
 * REFUTED ON REAL HARDWARE (2026-07-24; docs/CD_DMA_MATRIX_RESULTS.md).  Kept
 * only as a matrix-self-test arm shape.  The procedure it implements is
 * genuine -- C6272_2 3.3.4 really does specify nine steps with a step-8 DMA
 * END bit and a step-9B Sequential-DMA handshake (see the FULL translation at
 * examples/034_king_rotate_bisect/docs/C6272_English_Markdown/
 * C6272_2_English.md; DEVICE_EN's C6272_2.md is a condensed summary that
 * drops both).  It is the SILICON that disagrees.  What this does:
 *
 *   ONE READ(10) for the whole transfer (the CDB carries the total sector
 *   count), then the open DATA IN phase is drained by count-bounded DMA arms.
 *   Interior chunks are separated by the retail REG.02 3->1->0 walk
 *   (eris_scsi_seq_dma_next) rather than by a fresh command, and are armed
 *   with INT so REG.0B D0 becomes observable and can be polled
 *   (eris_scsi_dma_end).  The SCSI interrupt level stays masked at the
 *   interrupt controller, so -IRQ is asserted and ignored.
 *
 *   The FINAL (or only) chunk is armed EN-only and retired by spinning until
 *   the bus leaves DATA IN, deliberately not on an END poll: it is the one
 *   boundary where the programmed count and the target's remaining byte count
 *   coincide exactly, so a phase check is decisive there whether or not the
 *   counter retires first.
 *
 * HOW IT FAILED.  As a single counted arm (row 3: 16 KiB into KRAM word
 * 0x08000) it returned success with the destination byte-for-byte unchanged
 * -- the bus handshake completed, no byte reached KRAM.  Chunked at 2 KiB
 * (row 6) and 526 B (row 7) it wedged with the target still holding DATA IN.
 * eris_cd_read_kram()'s count-0 arm was bit-exact at the same address and
 * size.
 *
 * NOT THE SAME THING AS THE RETAIL SHAPE.  docs/RETAIL_SCSI_TRACE.md shows no
 * END poll anywhere, and runs the REG.02 walk at teardown rather than between
 * chunks.  This function follows the MANUAL; the retail shape as actually
 * traced is still untested on silicon and remains a live candidate.
 *
 * chunk_bytes selects the per-arm burst; 0 takes CD_DMA_CHUNK_DEFAULT.  It is
 * clamped to the register's documented ceiling and forced even and
 * sector-aligned, so a transfer that fits in one chunk collapses to exactly
 * the retail synchronous arm.
 */

/* REG.0A is a 17-bit even byte counter; the register figure gives the valid
 * range as 2..128K bytes.  0x1FFFE is the largest even value it can hold.
 * (Silicon nevertheless prefers count-0 -- see CD_DMA_MATRIX_RESULTS.md.) */
#define CD_DMA_COUNT_MAX      0x1FFFEu
/* Sector-aligned and comfortably inside the ceiling, so an arm never has to
 * be split at a boundary the drive does not share. */
#define CD_DMA_CHUNK_DEFAULT  (CD_SECTOR_SIZE * 16u)   /* 32 KiB */

int eris_cd_read_kram_retail(u32 lba, u32 kram_addr, u32 size, u32 chunk_bytes)
{
	u8 cdb[10];
	u32 rounded = (size + (CD_SECTOR_SIZE - 1)) & ~(u32)(CD_SECTOR_SIZE - 1);
	u32 blocks = rounded >> CD_SECTOR_SHIFT;
	int attempt;
	int last_ph = SCSI_PHASE_ILLEGAL, last_st = CD_ST_TIMEOUT;
	int ret = 0;
	u16 tcr;

	if (blocks == 0)
		return 1;

	if (chunk_bytes == 0)
		chunk_bytes = CD_DMA_CHUNK_DEFAULT;
	if (chunk_bytes > CD_DMA_COUNT_MAX)
		chunk_bytes = CD_DMA_COUNT_MAX;
	if (chunk_bytes < 2u)
		chunk_bytes = 2u;
	chunk_bytes &= ~1u;

	cd_build_read10(cdb, lba, blocks);

	tcr = cd_timer_guard_begin();
	for (attempt = 0; attempt < cd_max_attempts; attempt++) {
		u32 spins, remaining, dst_word;
		scsi_phase ph = SCSI_PHASE_ILLEGAL;
		int st, ok;

		if (attempt > 0) {
			if (eris_cd_retry_hook)
				eris_cd_retry_hook();
			cd_before_retry(attempt);
		}

		if (eris_scsi_command(cdb, 10) != 10) {
			cd_drain_to_bus_free();
			continue;
		}

		spins = CD_SPIN_LONG;
		while (spins--) {
			ph = eris_scsi_get_phase();
			if (ph == SCSI_PHASE_DATA_IN ||
			    ph == SCSI_PHASE_STATUS ||
			    ph == SCSI_PHASE_BUS_FREE)
				break;
		}
		last_ph = (int)ph;
		if (ph != SCSI_PHASE_DATA_IN) {
			cd_drain_to_bus_free();		/* clears UA, frees bus */
			continue;
		}

		ok = 1;
		remaining = rounded;
		dst_word = kram_addr;
		while (remaining) {
			u32 want = (remaining > chunk_bytes) ? chunk_bytes : remaining;

			if (want == remaining) {
				/* Step 9A, normal DMA: count == what the target still
				 * owes, so retire on the phase change like retail's
				 * synchronous arm does. */
				eris_scsi_begin_dma(dst_word, want);
				spins = CD_SPIN_LONG;
				while (spins-- &&
				       eris_scsi_get_phase() == SCSI_PHASE_DATA_IN) { }
				if (eris_scsi_get_phase() == SCSI_PHASE_DATA_IN)
					ok = 0;
				eris_scsi_finish_dma();
			} else {
				/* The target still owes more than this arm's count,
				 * so the counter -- not the phase -- is what ends
				 * this chunk.  INT is set to make REG.0B D0
				 * observable; the phase is watched only to abandon
				 * a chunk whose target quit early.  On silicon this
				 * branch is where rows 6/7/10 wedged. */
				eris_scsi_begin_dma_int(dst_word, want);
				spins = CD_SPIN_LONG;
				while (!eris_scsi_dma_end()) {
					if (!--spins ||
					    eris_scsi_get_phase() != SCSI_PHASE_DATA_IN) {
						ok = 0;
						break;
					}
				}
				eris_scsi_seq_dma_next();
			}

			if (!ok)
				break;

			dst_word += want >> 1;		/* two SCSI bytes per KRAM word */
			remaining -= want;
		}

		eris_scsi_eat_data_in();
		st = cd_wait_status(CD_SPIN_LONG);
		last_st = st;

		if (ok && remaining == 0 &&
		    st == SCSI_STATUS_GOOD) {
			ret = 1;
			break;
		}

		cd_drain_to_bus_free();
	}
	cd_timer_guard_end(tcr);
	if (!ret)
		cd_diag_fail(ERIS_CD_PATH_KRAM_DMA, last_ph, last_st, attempt);
	return ret;
}

/* eris_cd_read_hudson: CD -> RAM the way the retail games' own driver does it.
 *
 * Every retail title surveyed (Makeruna! Makendou Z, Team Innocent, Queen of
 * Queens, Miraculum) links the same Hudson SDK driver, byte for byte
 * (libpcfx docs/RETAIL_SCSI_TRACE.md).  For a CD -> RAM load it issues ONE
 * READ(10) for the whole request and drains the DATA IN phase in counted
 * KING DMA chunks, re-armed mid-phase.  The sequences below are that
 * driver's, with only the IRQ replaced by a poll:
 *   arm (0x1211B6 + 0x121132): TCR=1, ICR=0, MODE=2, read REG.0B (discarded),
 *        REG.09 = address, REG.0A = bytes + 1, REG.0B = 3 (EN | INT), REG.07;
 *   end (0x1214AC): KING's SCDMA interrupt.  Here: status word bit D13
 *        (SCDMA.I) polled with interrupts on or off, the same line the IRQ
 *        is raised from;
 *   retire: read REG.0B (discarded), MODE written 3, 1, 0 under one select.
 * The last chunk is counted like the others; then STATUS and MESSAGE IN, and
 * the synchronous path's teardown (0x121548): REG.0B = 0, MODE 3, 1, 0.
 *
 * Not the same as eris_cd_read_kram_retail (that one follows the HuC6272
 * manual: it polls REG.0B's END bit, which no retail game reads, writes the
 * plain count and arms the last chunk phase-driven), nor as the doom matrix's
 * counted cells, which shared that function's shape.
 *
 * The window [scratch, scratch + words) is cut into two halves of whole
 * sectors: chunk k + 1 fills one while chunk k is copied out of the other, so
 * the copy costs nothing while the drive streams.  A window of fewer than two
 * sectors per half is used as one buffer (copy, then re-arm).  Each half is
 * stamped with a sentinel per sector before its arm and must come back
 * overwritten, so a chunk that moved nothing fails the attempt instead of
 * shipping stale KRAM.  The caller routes the SCSI DMA engine to the window's
 * page (REG.0F); D31 of `scratch` is the CPU cursor's page, as for the other
 * paths.  Only the requested bytes are copied to buf. */
static inline void hk_sel(u16 r)  { __asm__ volatile ("out.h %0, 0x600[r0]" : : "r"(r) : "memory"); }
static inline void hk_put(u16 v)  { __asm__ volatile ("out.h %0, 0x604[r0]" : : "r"(v) : "memory"); }
static inline void hk_putw(u32 v) { __asm__ volatile ("out.w %0, 0x604[r0]" : : "r"(v) : "memory"); }
static inline u16 hk_get(void)    { u16 v; __asm__ volatile ("in.h 0x604[r0], %0" : "=r"(v) : : "memory"); return v; }
static inline u16 hk_stat(void)   { u16 v; __asm__ volatile ("in.h 0x600[r0], %0" : "=r"(v) : : "memory"); return v; }

#define HK_SCDMA_I 0x2000u		/* KING status D13: SCSI DMA end (C6272_1) */

static void hudson_arm(u32 word, u32 bytes)
{
	int psw = irq_disable();
	hk_sel(3); hk_put(1);			/* TCR = I/O: DATA IN */
	hk_sel(1); hk_put(0);			/* ICR = 0 */
	hk_sel(2); hk_put(2);			/* MODE = DMA */
	hk_sel(0x0B); (void)hk_get();		/* ack a stale END, value unused */
	hk_sel(9); hk_putw(word & 0x3FFFFu);	/* KRAM word (no page: REG.0F) */
	hk_sel(0x0A); hk_putw(bytes + 1u);	/* the retail driver's count + 1 */
	hk_sel(0x0B); hk_put(3);		/* EN | INT, C/S = 0 */
	hk_sel(7); hk_put(0);			/* start DMA initiator receive */
	irq_restore(psw);
}

static void hudson_retire(void)
{
	int psw = irq_disable();
	hk_sel(0x0B); (void)hk_get();		/* the interrupt's ack */
	hk_sel(2); hk_put(3); hk_put(1); hk_put(0);
	irq_restore(psw);
}

/* after the request (the driver's synchronous teardown, 0x121548): REG.0B = 0, so the INT bit set by the arms cannot raise KING's interrupt later (the
 * caller's handlers do not read REG.0B, as the retail driver's does), REG.0B read once more to drop an end that came after the last retire, and REG.07
 * read: without it the viewer's raster interrupt stormed after its first read (emulator) */
static void hudson_disarm(void)
{
	int psw = irq_disable();
	hk_sel(0x0B); hk_put(0); (void)hk_get();
	hk_sel(2); hk_put(3); hk_put(1); hk_put(0);
	hk_sel(7); (void)hk_get();		/* the 5380's interrupt (a phase change met in DMA mode, kept until read: DIAG9 K14), cleared as the
						 * driver's dispatcher (0x12159E) does */
	irq_restore(psw);
}

/* 1 when the chunk ended (D13), 0 when the drive left DATA IN without it or the wait ran out */
static int hudson_wait(void)
{
	u32 spins = CD_SPIN_LONG, late = 0;

	while (!(hk_stat() & HK_SCDMA_I)) {
		if (!--spins)
			return 0;
		if (eris_scsi_get_phase() != SCSI_PHASE_DATA_IN && ++late > 64u)
			return 0;
	}
	return 1;
}

int eris_cd_read_hudson(u32 lba, u8 *buf, u32 size, u32 scratch, u32 scratch_words)
{
	return eris_cd_read_hudson_blk(lba, buf, size, CD_SECTOR_SIZE, scratch, scratch_words);
}

/* The same for any block length the drive is set to (MODE SELECT): 2324 for Mode 2 Form 2. The chunks count bytes, so they need not hold whole blocks; they
 * stay multiples of 2048 bytes and the last one takes what is left of blocks x block bytes (always even). */
int eris_cd_read_hudson_blk(u32 lba, u8 *buf, u32 size, u32 block, u32 scratch, u32 scratch_words)
{
	u8 cdb[10];
	u32 nblk = block ? (size + block - 1) / block : 0;
	u32 rounded = nblk * block;
	u32 half = ((scratch_words >> 1) << 1) >> CD_SECTOR_SHIFT;	/* sectors a half */
	u32 chunk_words, nbuf;
	int attempt;
	int last_ph = SCSI_PHASE_ILLEGAL, last_st = CD_ST_TIMEOUT;
	int ret = 0;
	u16 tcr;

	if (rounded == 0)
		return 1;
	nbuf = half >= 1u ? 2u : 1u;
	if (nbuf == 1u)
		half = (scratch_words << 1) >> CD_SECTOR_SHIFT;
	if (half == 0) {
		cd_diag_fail(ERIS_CD_PATH_HUDSON, SCSI_PHASE_ILLEGAL, CD_ST_TIMEOUT, 0);
		return 0;
	}
	chunk_words = (half << CD_SECTOR_SHIFT) >> 1;

	if (block & 1u) {
		cd_diag_fail(ERIS_CD_PATH_HUDSON, SCSI_PHASE_ILLEGAL, CD_ST_TIMEOUT, 0);
		return 0;
	}
	cd_build_read10(cdb, lba, nblk);
	tcr = cd_timer_guard_begin();
	for (attempt = 0; attempt < cd_max_attempts; attempt++) {
		u32 spins, remaining = rounded, copied = 0, k = 0, want;
		scsi_phase ph = SCSI_PHASE_ILLEGAL;
		u16 sentinel;
		int st, ok = 1;

		if (attempt > 0) {
			if (eris_cd_retry_hook)
				eris_cd_retry_hook();
			cd_before_retry(attempt);
		}
		if (eris_scsi_command(cdb, 10) != 10) {
			cd_drain_to_bus_free();
			continue;
		}
		spins = CD_SPIN_LONG;
		while (spins--) {
			ph = eris_scsi_get_phase();
			if (ph == SCSI_PHASE_DATA_IN || ph == SCSI_PHASE_STATUS ||
			    ph == SCSI_PHASE_BUS_FREE)
				break;
		}
		last_ph = (int)ph;
		if (ph != SCSI_PHASE_DATA_IN) {
			cd_drain_to_bus_free();
			continue;
		}
		sentinel = (u16)(0x5AA5u ^ (u16)lba ^ (u16)(attempt << 12));

		want = remaining < (chunk_words << 1) ? remaining : (chunk_words << 1);
		cd_kram_stamp(scratch, want >> 1, sentinel);
		hudson_arm(scratch, want);
		while (remaining) {
			const u32 at = scratch + (k % nbuf) * chunk_words;
			u32 next, n;

			if (!hudson_wait()) { ok = 0; break; }
			hudson_retire();
			remaining -= want;
			next = remaining < (chunk_words << 1) ? remaining : (chunk_words << 1);
			if (next && nbuf == 2u) {	/* the next chunk fills the other half while this one is copied */
				const u32 nat = scratch + ((k + 1u) % nbuf) * chunk_words;
				cd_kram_stamp(nat, next >> 1, (u16)(sentinel + k + 1u));
				hudson_arm(nat, next);
			}
			if (cd_kram_probes_missed(at, want >> 1, (u16)(sentinel + k))) { ok = 0; break; }
			n = size - copied < want ? size - copied : want;
			king_set_kram_read(at, 1);
			king_kram_read_bytes(buf + copied, n);
			copied += n;
			if (next && nbuf == 1u) {
				cd_kram_stamp(scratch, next >> 1, (u16)(sentinel + k + 1u));
				hudson_arm(scratch, next);
			}
			want = next;
			k++;
		}
		if (!ok)
			hudson_retire();
		eris_scsi_eat_data_in();
		st = cd_wait_status(CD_SPIN_LONG);
		last_st = st;
		hudson_disarm();
		if (ok && st == SCSI_STATUS_GOOD) {
			ret = 1;
			break;
		}
		cd_drain_to_bus_free();
	}
	cd_timer_guard_end(tcr);
	if (!ret)
		cd_diag_fail(ERIS_CD_PATH_HUDSON, last_ph, last_st, attempt);
	return ret;
}

/* ------------------------------------------------------------------------- *
 * CPU-PIO read paths (real-hardware fallback).                              *
 *                                                                           *
 * These were removed when the retail survey showed shipped titles never use *
 * CPU-PIO for CD data -- but on the one real console this port is tested    *
 * on, the KING SCSI-DMA paths above fail the very first WAD read while the  *
 * PIO paths were the only shape that ever progressed deep into boot. Until  *
 * the DMA-vs-silicon divergence is root-caused, callers can fall back to    *
 * these automatically (eris_cd_set_attempts keeps the DMA probe cheap) and  *
 * report which path won. Both paths pause the interval timer for the width  *
 * of the command: a fast timer IRQ live during a CPU-driven DATA IN phase   *
 * poisons the SCSI bus on real hardware (the PIO-read erratum).             *
 * ------------------------------------------------------------------------- */

/* The retail driver's pseudo-DMA DATA IN (scsi.S eris_scsi_pseudo_loop): the KING set up as the driver's DATA IN handler does (TCR = I/O, ICR = 0,
 * MODE = DMA with the KRAM DMA engine off: REG.0B = 0, then a REG.07 write), the loop, then MODE and TCR back to 0 and REG.07 read (the 5380's interrupt,
 * raised by the phase change met in DMA mode). The fastest CPU read on a console (SCSI test disc, 2026-12-03). See eris/scsi.h. */
u32 eris_scsi_pseudo_loop(u8 *buf, u32 n);
u32 eris_scsi_data_in_pseudo(u8 *buf, u32 maxlen)
{
	u32 got;
	int psw = irq_disable();
	__asm__ volatile (
		"out.h %0, 0x600[r0]\n\tout.h %1, 0x604[r0]\n\t"	/* TCR = I/O */
		"out.h %1, 0x600[r0]\n\tout.h r0, 0x604[r0]\n\t"	/* ICR = 0 */
		"out.h %2, 0x600[r0]\n\tout.h %2, 0x604[r0]\n\t"	/* MODE = DMA */
		"out.h %3, 0x600[r0]\n\tout.h r0, 0x604[r0]\n\t"	/* REG.0B = 0: no KRAM DMA */
		"out.h %4, 0x600[r0]\n\tout.h r0, 0x604[r0]"		/* REG.07: start DMA initiator receive */
		: : "r"((u16)3), "r"((u16)1), "r"((u16)2), "r"((u16)0x0B), "r"((u16)7) : "memory");
	irq_restore(psw);
	got = eris_scsi_pseudo_loop(buf, maxlen);
	psw = irq_disable();
	{
		u16 v;
		__asm__ volatile (
			"out.h %1, 0x600[r0]\n\tout.h r0, 0x604[r0]\n\t"	/* MODE = 0 */
			"out.h %2, 0x600[r0]\n\tout.h r0, 0x604[r0]\n\t"	/* TCR = 0 */
			"out.h %3, 0x600[r0]\n\tin.h 0x604[r0], %0"		/* REG.07 read */
			: "=r"(v) : "r"((u16)2), "r"((u16)3), "r"((u16)7) : "memory");
		(void)v;
	}
	irq_restore(psw);
	if (got == maxlen)
		cd_settle_after_data();		/* (as eris_scsi_data_in: the caller sees the phase the drive went to) */
	return got;
}

u32 eris_cd_read(u32 lba, u8 *buf, u32 size)
{
	u8 cdb[10];
	u32 rounded = (size + (CD_SECTOR_SIZE - 1)) & ~(u32)(CD_SECTOR_SIZE - 1);
	u32 blocks = rounded >> CD_SECTOR_SHIFT;
	int attempt;
	int last_ph = SCSI_PHASE_ILLEGAL, last_st = CD_ST_TIMEOUT;
	u32 ret = 0;
	u16 tcr;

	if (blocks == 0)
		return 0;

	cd_build_read10(cdb, lba, blocks);

	tcr = cd_timer_guard_begin();
	for (attempt = 0; attempt < cd_max_attempts; attempt++) {
		u32 spins, got;
		scsi_phase ph = SCSI_PHASE_ILLEGAL;
		int st;

		if (attempt > 0) {
			if (eris_cd_retry_hook)
				eris_cd_retry_hook();
			cd_before_retry(attempt);
		}

		if (eris_scsi_command(cdb, 10) != 10) {
			cd_drain_to_bus_free();
			continue;
		}

		spins = CD_SPIN_LONG;
		while (spins--) {
			ph = eris_scsi_get_phase();
			if (ph == SCSI_PHASE_DATA_IN ||
			    ph == SCSI_PHASE_STATUS ||
			    ph == SCSI_PHASE_BUS_FREE)
				break;
		}
		last_ph = (int)ph;
		if (ph != SCSI_PHASE_DATA_IN) {
			cd_drain_to_bus_free();
			continue;
		}

		/* (was eris_scsi_data_in: 237 / 250 KB/s on a console against 268 / 291). Only `size` bytes go to buf; the rest of the last sector
		 * is drained by eris_scsi_eat_data_in (libpcfx stored whole sectors, up to 2047 bytes past the caller's buffer) */
		got = eris_scsi_data_in_pseudo(buf, size);
		eris_scsi_eat_data_in();
		st = cd_wait_status(CD_SPIN_LONG);
		last_st = st;

		if (got == size &&
		    st == SCSI_STATUS_GOOD) {
			ret = rounded;
			break;
		}

		cd_drain_to_bus_free();
	}
	cd_timer_guard_end(tcr);
	if (ret == 0)
		cd_diag_fail(ERIS_CD_PATH_RAM_PIO, last_ph, last_st, attempt);
	return ret;
}

/* Bytes pumped per eris_scsi_data_in() call inside eris_cd_read_kram_pio's
 * DATA IN phase. NOT a separate SCSI command per chunk -- the drive keeps
 * asserting REQ for the rest of the same transfer across calls -- so it can
 * be small (bounding the on-stack buffer) without per-command overhead. */
#define PIO_KRAM_CHUNK 2048	/* libgamefx: a sector a call (libpcfx: 256), streamed by king_kram_write_n */

int eris_cd_read_kram_pio(u32 lba, u32 kram_addr, int incr, u32 size)
{
	u8 cdb[10];
	u16 chunk[PIO_KRAM_CHUNK / 2];	/* (u16: halfword aligned for king_kram_write_n; the V810 is little-endian like the old byte pairs) */
	u32 rounded = (size + (CD_SECTOR_SIZE - 1)) & ~(u32)(CD_SECTOR_SIZE - 1);
	u32 blocks = rounded >> CD_SECTOR_SHIFT;
	int attempt;
	int last_ph = SCSI_PHASE_ILLEGAL, last_st = CD_ST_TIMEOUT;
	int ret = 0;
	u16 tcr;

	if (blocks == 0)
		return 1;

	cd_build_read10(cdb, lba, blocks);

	tcr = cd_timer_guard_begin();
	for (attempt = 0; attempt < cd_max_attempts; attempt++) {
		u32 spins, remaining;
		scsi_phase ph = SCSI_PHASE_ILLEGAL;
		int st;

		if (attempt > 0) {
			if (eris_cd_retry_hook)
				eris_cd_retry_hook();
			cd_before_retry(attempt);
		}

		if (eris_scsi_command(cdb, 10) != 10) {
			cd_drain_to_bus_free();
			continue;
		}

		spins = CD_SPIN_LONG;
		while (spins--) {
			ph = eris_scsi_get_phase();
			if (ph == SCSI_PHASE_DATA_IN ||
			    ph == SCSI_PHASE_STATUS ||
			    ph == SCSI_PHASE_BUS_FREE)
				break;
		}
		last_ph = (int)ph;
		if (ph != SCSI_PHASE_DATA_IN) {
			cd_drain_to_bus_free();
			continue;
		}

		king_set_kram_write(kram_addr, incr);

		remaining = rounded;
		while (remaining) {
			u32 want = (remaining < PIO_KRAM_CHUNK) ? remaining : PIO_KRAM_CHUNK;
			u32 got = eris_scsi_data_in((u8 *)chunk, want);
			king_kram_write_n(chunk, got >> 1);
			if (got & 1)
				king_kram_write((u16)((const u8 *)chunk)[got - 1]);
			remaining -= got;
			if (got < want)
				break;	/* short: phase ended early; status below decides */
		}

		/* Also drains any leftover DATA IN bytes (bounded). */
		eris_scsi_eat_data_in();
		st = cd_wait_status(CD_SPIN_LONG);
		last_st = st;

		if (remaining == 0 &&
		    st == SCSI_STATUS_GOOD) {
			ret = 1;
			break;
		}

		cd_drain_to_bus_free();
	}
	cd_timer_guard_end(tcr);
	if (!ret)
		cd_diag_fail(ERIS_CD_PATH_KRAM_PIO, last_ph, last_st, attempt);
	return ret;
}
