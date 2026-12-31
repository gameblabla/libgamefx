/*
        liberis -- A set of libraries for controlling the NEC PC-FX

Copyright (C) 2011              Alex Marshall "trap15" <trap15@raidenii.net>

# This code is licensed to you under the terms of the MIT license;
# see file LICENSE or http://www.opensource.org/licenses/mit-license.php
*/

/*! \file
 * \brief High-level control of the CD drive.
 */

#ifndef _LIBERIS_CD_H_
#define _LIBERIS_CD_H_

#include <pcfx/types.h>

/*! \brief Reset the CD drive.
 */
void eris_cd_reset(void);

/*! \brief Bus resets so far, by eris_cd_reset() or by a read whose drive kept the bus.
 *
 * The eris_cd_read* functions reset a drive that holds the bus for more than 8 s after a failed attempt (nothing else frees it), then wait until it is
 * ready, and they reset it after every third failed try (a sector that will not be read: only that helps). A reset undoes SET STOP-TIME and stops CD-DA; the music manager (eris/cdda.h) watches this count. */
extern u32 eris_cd_resets;

/*! \brief Drive the SCSI bus back to BUS FREE, consuming a pending STATUS and
 * draining any DATA IN bytes still owed.
 *
 * Bounded (~0.5s worst case) and safe to call when the bus is already free.
 * Use it between independent transfers in a diagnostic harness: a read that
 * fails leaves the target mid-phase, and without this the NEXT transfer
 * inherits that state and its result means nothing. The eris_cd_read* calls
 * already do this internally around their own retries.
 */
void eris_cd_bus_settle(void);
/*! \brief Read data from the CD drive into KRAM using the KING's hardware
 * SCSI-to-KRAM DMA engine, one whole-transfer COUNT-0 (phase-driven) arm.
 *
 * This is the fastest CD -> KRAM path (real hardware DMA, not a CPU byte
 * pump) and, being phase-driven rather than count-bounded, is immune to both
 * modeled real-hardware CD errata (see docs/king-pio-read-erratum.md and
 * docs/king-dma-erratum.md in the pcfxemu tree) by construction: the CPU
 * never touches the SCSI data register, and there is no programmed transfer
 * count to overrun. Matches how the official PC-FXGA/GMAKER SDK's own bulk CD
 * loads are shaped (see docs/cd-loading-survey.md).
 *
 * The caller must route the SCSI-DMA engine to the target KRAM page first
 * (king_set_page_setting) and size the KRAM destination to hold the whole
 * (sector-rounded) transfer -- there is no bounding here. For a transfer that
 * doesn't fit a single KRAM destination (e.g. CD -> system RAM via a small
 * bounce buffer), see eris_cd_read_dma() instead.
 *
 * HARDWARE-CONFIRMED (2026-07-24 matrix burn, docs/CD_DMA_MATRIX_RESULTS.md):
 * this is the ONLY CD -> KRAM DMA shape observed delivering bit-exact data on
 * the real console. It was verified at 16 KiB into KRAM word 0x08000; larger
 * single arms and other destination regions are still unmeasured. Both
 * count-bounded alternatives failed at the same address and size.
 *
 * VERIFIED, NOT ASSUMED. SCSI status is not evidence that the engine moved
 * anything: every failing cell of the 2026-07-24 matrix returned GOOD from a
 * transfer that left its destination bit-for-bit unchanged, and a caller which
 * trusts status alone hands that silence on as data. So each attempt stamps a
 * per-LBA sentinel into the first and last word of the destination and re-reads
 * both afterwards; a transfer that touched neither is failed (diag status -9)
 * and retried, and ultimately reported as a read failure so the caller can fall
 * back rather than render or parse garbage.
 *
 * \param lba LBA of the sector to start reading from.
 * \param kram_addr Address in KRAM to start writing into. Only A16..A0 plus
 *                  the D17 bank bit reach REG.09 -- the engine's page comes
 *                  from REG.0F SCP, so a flat word address above 0x1FFFF does
 *                  NOT name the location the CPU KRAM cursor would name.
 *                  D31 is NOT passed to the engine: it is the CPU-cursor page
 *                  bit (the KRAMRA/KRAMWA convention, as in
 *                  eris_cd_read_kram_pio) and selects the page the destination
 *                  verification reads back through. Set it whenever REG.0F SCP
 *                  routes the engine to page 1, or the verification will check
 *                  the wrong page and fail a good transfer.
 * \param size How many bytes to read.
 * \return 1 on success, 0 if every retry attempt was exhausted or every attempt
 *         left the destination untouched.
 */
int eris_cd_read_kram(u32 lba, u32 kram_addr, u32 size);
/*! \brief Read data from the CD drive into RAM using the KING's hardware
 * SCSI-to-KRAM DMA engine, bounced through a small caller-supplied KRAM
 * scratch window (there is no DMA engine straight to system RAM).
 *
 * REBUILT 2026-07-24 after a second real-hardware matrix burn. It now issues
 * a SEPARATE READ(10) per scratch-window piece, each drained by exactly ONE
 * count-0 (phase-driven) arm -- the same shape as eris_cd_read_kram(), which
 * is the only KING DMA shape with a good hardware record. The previous
 * version drained one READ(10) with many count-BOUNDED re-arms; across two
 * burns of identical machine code it passed once and wedged once, and it was
 * production's last dependence on a counted arm. See
 * docs/CD_DMA_MATRIX_RESULTS.md.
 *
 * Throughput scales with the scratch window: one SCSI command is issued per
 * window-sized piece, so a caller that can spare more KRAM should pass more.
 * The pieces are consecutive LBAs, so the drive streams them without a real
 * seek. A window smaller than one 2048-byte CD sector cannot work and is
 * rejected (returns 0).
 *
 * The caller must route the SCSI-DMA engine to the scratch window's page
 * first (king_set_page_setting); nothing else may use that KRAM window for
 * the duration of the call. This is the supported CD-to-RAM path; it never
 * performs CPU-PIO reads from the SCSI DATA register.
 *
 * \param lba LBA of the sector to start reading from.
 * \param buf Buffer to store the data into. Must have ((size+2047) & ~0x2047)
 *            bytes available!
 * \param size How many bytes to read.
 * \param scratch_kram_word KRAM word address of a scratch window on the
 *                           SCSI-DMA engine's currently-routed page.
 * \param scratch_words Size of that scratch window, in words. Must be at
 *                       least one CD sector (1024 words); larger windows mean
 *                       proportionally fewer SCSI commands.
 * \return 1 on success, 0 if every retry attempt was exhausted.
 */
int eris_cd_read_dma(u32 lba, u8 *buf, u32 size, u32 scratch_kram_word, u32 scratch_words);

/*! \brief Read data from the CD drive into RAM by pumping the SCSI data
 * register with the CPU (no KING DMA engine involved).
 *
 * Real-hardware FALLBACK path: shipped retail titles never do this (see
 * docs/cd-loading-survey.md), but on the real console this port is tested on
 * the KING SCSI-DMA paths currently fail their very first read while the
 * CPU-PIO shape progressed far into boot. The interval timer is paused for
 * the width of the command (the PIO-read erratum: a fast timer IRQ live
 * during a CPU-driven DATA IN phase poisons the SCSI bus on real hardware)
 * and its exact prior state restored after.
 *
 * \param lba LBA of the sector to start reading from.
 * \param buf Buffer to store the data into. Must have ((size+2047) & ~2047)
 *            bytes available!
 * \param size How many bytes to read.
 * \return Bytes read (the sector-rounded size) on success, 0 on failure.
 */
u32 eris_cd_read(u32 lba, u8 *buf, u32 size);

/*! \brief Read data from the CD drive into KRAM without the KING's hardware
 * SCSI-to-KRAM DMA engine: the DATA IN phase is pumped through the CPU
 * (eris_scsi_data_in into a small internal buffer, then king_kram_write).
 *
 * Same fallback rationale and timer guard as eris_cd_read(). Slower per byte
 * than the DMA engine, but still only ONE SCSI command for the whole
 * transfer. NOTE: the RAINBOW decoder only accepts KRAM data delivered by
 * the SCSI-DMA engine, so this is NOT a substitute for eris_cd_read_kram()
 * when the destination feeds the RAINBOW.
 *
 * \param lba LBA of the sector to start reading from.
 * \param kram_addr Raw KRAMWA word address, bit 31 optionally set by the
 *                  caller to target KRAM page 1 (see king_set_kram_write).
 * \param incr Write-cursor auto-increment, passed through to king_set_kram_write.
 * \param size How many bytes to read.
 * \return 1 on success, 0 if every retry attempt was exhausted.
 */
int eris_cd_read_kram_pio(u32 lba, u32 kram_addr, int incr, u32 size);

/*! \brief Read data from the CD drive straight into KRAM with the KING
 * SCSI-to-KRAM DMA engine, using the retail count-bounded re-arm shape
 * (Team Innocent / Makeruna: small fixed-size counted bursts, continuously
 * re-armed) instead of eris_cd_read_kram()'s single count-0 arm.
 *
 * Every full chunk is armed with its exact byte count and retired on DMA
 * completion (eris_scsi_check_dma), then disarmed with eris_scsi_pause_dma()
 * before the next arm, exactly like the non-final chunks of
 * eris_cd_read_dma()'s bounce loop.  The FINAL (or only) chunk is armed
 * count-0 (phase-driven) for the reasons documented in eris_cd_read_dma():
 * a count that exactly matches the bytes the target delivers never retires
 * on real silicon.  Unlike the bounce path the destination advances through
 * KRAM chunk by chunk, so no scratch window or CPU copy-out is involved.
 *
 * REFUTED ON REAL HARDWARE -- DO NOT USE AS A PRODUCTION PATH. Kept only so
 * the CD-DMA matrix self-test can keep telling the arm shapes apart.
 *
 * HARDWARE (two burns, 2026-07-24): wedges in DATA IN at both 2 KiB and
 * 526 B chunks, 4 observations out of 4. The first burn's reading -- that
 * eris_cd_read_dma()'s byte-identical interior chunks PASSED, so the fault
 * had to be the advancing destination -- did not survive the second burn:
 * that path wedged too. Both are counted-arm shapes, and counted arms went
 * 1-for-20 across the two burns while count-0 went 3-for-4. See
 * docs/CD_DMA_MATRIX_RESULTS.md.
 *
 * \param lba LBA of the sector to start reading from.
 * \param kram_addr KRAM word address the SCSI-DMA engine writes to (the
 *                  engine must already be routed to the target page).
 * \param size How many bytes to read (sector-rounded internally).
 * \param chunk_bytes Count-bounded burst size in bytes (clamped to
 *                    2..CD_SECTOR_SIZE*16, forced even; Makeruna uses 526).
 * \return 1 on success, 0 if every retry attempt was exhausted.
 */
int eris_cd_read_kram_bounded(u32 lba, u32 kram_addr, u32 size, u32 chunk_bytes);

/*! \brief REFUTED ON REAL HARDWARE -- DO NOT USE AS A PRODUCTION PATH.
 * Kept only so the CD-DMA matrix self-test can keep telling the arm shapes
 * apart.  See docs/CD_DMA_MATRIX_RESULTS.md.
 *
 * One READ(10) for the whole transfer, then the open DATA IN phase drained by
 * count-bounded DMA arms.  Interior chunks are armed with INT, retired on the
 * REG.0B D0 bit, and separated by a REG.02 3->1->0 walk; the final (or only)
 * chunk is armed EN-only and retired on the bus leaving DATA IN.
 *
 * The 2026-07-24 matrix burn ran this in three valid configurations and it
 * failed all three: as a single counted arm (16 KiB, one chunk) it reported
 * success and left the destination byte-for-byte untouched, and chunked at
 * 2 KiB or 526 B it wedged with the target still holding DATA IN.  Meanwhile
 * eris_cd_read_kram()'s count-0 arm was bit-exact at the same address and
 * size.
 *
 * The procedure itself is genuine: C6272_2 3.3.4 specifies exactly this in
 * nine steps (full translation under examples/034_king_rotate_bisect/docs/;
 * DEVICE_EN's C6272_2.md is a condensed summary that omits steps 8 and 9).
 * The silicon simply does not behave as documented.  Note also that this is
 * NOT the retail shape: the trace in docs/RETAIL_SCSI_TRACE.md has no END
 * poll anywhere and runs the REG.02 walk at teardown, so retail's own shape
 * remains untested and is still a live candidate.
 *
 * The caller must keep the SCSI interrupt level masked at the interrupt
 * controller: interior chunks arm the completion IRQ so REG.0B D0 becomes
 * observable, and it is polled rather than serviced.
 *
 * \param lba LBA of the sector to start reading from.
 * \param kram_addr KRAM word address the SCSI-DMA engine writes to (the
 *                  engine must already be routed to the target page).
 * \param size How many bytes to read (sector-rounded internally).
 * \param chunk_bytes Per-arm burst size in bytes; 0 selects the default 32
 *                    KiB.  Clamped to the register ceiling (0x1FFFE) and
 *                    forced even.
 * \return 1 on success, 0 if every retry attempt was exhausted.
 */
int eris_cd_read_kram_retail(u32 lba, u32 kram_addr, u32 size, u32 chunk_bytes);

/*! \brief libgamefx: CD -> RAM as the retail games' Hudson driver does it: ONE
 * READ(10) for the whole request, drained by counted KING DMA chunks re-armed
 * mid-phase (REG.0A = bytes + 1, REG.0B = EN | INT; the end seen on KING status
 * D13; MODE walked 3, 1, 0 after each), ping-ponged between the two halves of the
 * KRAM window so each chunk is copied to RAM while the next one fills. The
 * caller routes the SCSI DMA to the window's page; D31 of scratch_kram_word is
 * the CPU cursor's page. Only `size` bytes are written to buf.
 *
 * \return 1 on success, 0 if every retry attempt was exhausted.
 */
int eris_cd_read_hudson(u32 lba, u8 *buf, u32 size, u32 scratch_kram_word, u32 scratch_words);
/*! \brief eris_cd_read_hudson for blocks of `block` bytes (even): the drive set to that length by MODE SELECT first, e.g. 2324 for Mode 2 Form 2. */
int eris_cd_read_hudson_blk(u32 lba, u8 *buf, u32 size, u32 block, u32 scratch_kram_word, u32 scratch_words);

/*! \brief Cap the retry-attempt budget of every eris_cd_read* call (1..40,
 * default 40). A caller probing whether a transfer MODE works at all on the
 * running hardware (KING DMA vs CPU-PIO fallback) wants a handful of fast
 * failures before switching modes, not the full marginal-media budget; set a
 * small cap for the probe, then restore the default for normal reads.
 * The waits between tries are 1, 8, 15, 15, then 30 fields. */
void eris_cd_set_attempts(int attempts);

/*! \brief Which read path recorded the last failure diagnostics. */
#define ERIS_CD_PATH_KRAM_DMA  1  /*!< eris_cd_read_kram (count-0 DMA)       */
#define ERIS_CD_PATH_RAM_DMA   2  /*!< eris_cd_read_dma (chunked DMA bounce) */
#define ERIS_CD_PATH_RAM_PIO   3  /*!< eris_cd_read (CPU PIO to RAM)         */
#define ERIS_CD_PATH_KRAM_PIO  4  /*!< eris_cd_read_kram_pio                 */
#define ERIS_CD_PATH_HUDSON    5  /*!< eris_cd_read_hudson (libgamefx)        */

/*! \brief Fetch diagnostics recorded by the most recent eris_cd_read* call
 * that exhausted its attempts: which path failed (ERIS_CD_PATH_*), the last
 * decisive SCSI phase seen (scsi_phase numbering), the last status result
 * (SCSI status byte, or the negative local codes: -7 bus-free, -8 timeout,
 * -6 handshake wedge), and how many attempts were spent. Any pointer may be
 * NULL. Lets a fatal-error screen say WHERE a read died. */
void eris_cd_get_diag(int *path, int *phase, int *status, int *attempts);

/*! \brief Optional hook invoked once per retried attempt inside a retail-style
 * DMA read (i.e. whenever the first attempt did not succeed).
 * Lets a caller drive a visible "still working" indicator during a long retry
 * sequence on marginal media, instead of a silent stall. NULL (the default) is
 * a no-op. Not touched by eris_cd_reset(); the caller owns its lifetime.
 */
extern void (*eris_cd_retry_hook)(void);

#endif
