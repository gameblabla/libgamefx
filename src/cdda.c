/*
        libpcfx -- A set of libraries for controlling the NEC PC-FX

Copyright (C) 2026              CD-DA playback support

# This code is licensed to you under the terms of the MIT license;
# see file LICENSE or http://www.opensource.org/licenses/mit-license.php
*/

/*
 * CD-DA playback. See include/eris/cdda.h for the API contract.
 *
 * The drive is an NEC CD-ROM unit speaking a SCSI dialect with vendor audio
 * commands; playback is armed with a D8/D9 pair and stopped with DA. The
 * command bytes go out through the same eris_scsi_command()/eris_scsi_status()
 * path that the retail DMA readers use, and the output level goes through
 * cdda_set_volume() (KING ports 0x12A/0x12C).
 */

#include <eris/cdda.h>
#include <eris/scsi.h>
#include <pcfx/sound.h>
#include <pcfx/timer.h>  /* interval-timer guard around SCSI sequences */

/* NEC vendor audio commands. */
#define CDDA_CMD_SET_START 0xD8  /* SAPSP: set start position                */
#define CDDA_CMD_SET_END   0xD9  /* SAPEP: set end position + mode           */
#define CDDA_CMD_PAUSE     0xDA  /* pause/still                              */

/* D8/SAPSP mode byte (cdb[1]).
 *
 * This is NOT the D9 mode encoding. The PC-FX BIOS's own CD player -- the one
 * that plays this very disc on this very console when the game cannot -- sends
 * exactly two commands and no D9 at all:
 *
 *     d8 00 01 00 00 00 00 00 00 80    (seek to track 1, stay paused)
 *     d8 01 01 00 00 00 00 00 00 80    (seek to track 1 and PLAY)
 *
 * captured from the drive's command buffer in two save states taken either side
 * of the button press that starts playback: the first state has CDDAStatus = ff
 * / PlayMode = 0 (idle), the second CDDAStatus = 1 / PlayMode = 1 (playing),
 * and the only thing that changed on the bus is cdb[1] going 0 -> 1. */
#define CDDA_SAPSP_PAUSE   0x00
#define CDDA_SAPSP_PLAY    0x01

/* Track-number addressing: cdb[9] bit 7 selects "track" over MSF/LBA. */
#define CDDA_ADDR_TRACK    0x80

#define CDDA_CDB_LEN       10

/* Park the 5380 in its idle mode after a command.
 *
 * KING register 2 is the 5380 MODE register, not an interrupt register — the
 * name and comment this helper used to carry ("clear phase IRQ") were wrong,
 * and they were the excuse for calling it on the play path where it does not
 * belong. Retail's teardown, transcribed from four discs in
 * docs/RETAIL_SCSI_TRACE.md, ends every transfer by walking MODE 3 -> 1 -> 0,
 * so landing on MODE 0 when the bus should go quiet is what the silicon
 * expects. That is a stop-path job.
 *
 * It is also a KING 0x600/0x604 register-select/data sequence, so it carries
 * the same interval-timer guard as everything else here: unguarded, a timer IRQ
 * landing between the select and the data write lands the 0 in whatever
 * register the handler selected. It used to run unguarded. */
static void cdda_scsi_mode_idle(void)
{
	u16 tcr = timer_read_control();

	if (tcr & 1)
		timer_write_control(tcr & ~1);

	__asm__ volatile (
		"out.h %[two],0x600[r0]\n"
		"out.h r0,0x604[r0]\n"
		:: [two] "r" (2) : "memory");

	timer_write_control(tcr);
}

/* The drive ignores the second half of the D8/D9 pair if it arrives too soon
 * after the first. Spin instead of using a timer so this stays callable before
 * the timer subsystem is up and from any context. */
#define CDDA_WAIT_CYCLES 0x800

static void cdda_wait(void)
{
	int n = CDDA_WAIT_CYCLES;
	while (n-- > 0) {
		__asm__ volatile ("nop\nnop\nnop\nnop" ::: "memory");
	}
}

static void cdda_zero_cdb(u8 *cdb)
{
	int i;
	for (i = 0; i < CDDA_CDB_LEN; i++)
		cdb[i] = 0;
}

/* Local (negative) result from cdda_issue(); real SCSI status bytes are >= 0.
 * Same convention as cd.c. */
#define CDDA_ST_TIMEOUT    (-8)

/* Issue one audio CDB and consume the drive's answer.
 *
 * This is deliberately the shape of the known-good CD-DA code on this hardware:
 * send the CDB, spin the fixed settle, then call eris_scsi_status() ONCE,
 * unconditionally. Nothing else.
 *
 * It used to poll eris_scsi_get_phase() first and only call eris_scsi_status()
 * on a STATUS reading, treating anything else as a rejection after 0x4000
 * spins. That wrapper is what broke playback: eris_scsi_status() ALREADY
 * dispatches on the phase itself (scsi_phase_status_tbl) and every one of its
 * four handshake waits is bounded by TIMEOUT_LOOP, so the poll adds no safety —
 * it only adds a way to return without consuming the status. A command whose
 * status is never consumed leaves the target holding the bus, so the NEXT
 * command fails too, and the manager above reads that as "the drive keeps
 * refusing": retry, retry, give up, silence. Exactly the reported symptom.
 *
 * The interval-timer guard stays. eris_scsi_command/status are KING 0x600/0x604
 * register sequences and a timer IRQ landing inside one corrupts it on real
 * hardware (silicon-verified; see the guard comment in cd.c). Retail's own
 * driver disables interrupts around its KING sequences for the same reason
 * (docs/RETAIL_SCSI_TRACE.md section 7). Only the enable bit is touched, and
 * prior state is restored verbatim.
 *
 * Returns the drive's status byte, or CDDA_ST_TIMEOUT if the handshake timed
 * out. */
static int cdda_issue(u8 *cdb)
{
	u16 tcr = timer_read_control();
	int st;

	if (tcr & 1)
		timer_write_control(tcr & ~1);

	eris_scsi_command(cdb, CDDA_CDB_LEN);

	/* The drive ignores the second half of a D8/D9 pair that arrives too
	 * soon after the first, so the fixed settle stays exactly as it is. */
	cdda_wait();

	st = (int)eris_scsi_status();

	timer_write_control(tcr);
	return (st >= 0) ? st : CDDA_ST_TIMEOUT;
}

/* Track numbers go out as BCD, because that is what the drive validates.
 *
 * This was the silent-during-gameplay bug, and it is worth writing down why the
 * evidence that said "plain binary" said nothing at all.
 *
 * Team Innocent, a retail disc caught mid-playback (save state,
 * CDRM.command_buffer), holds
 *
 *     D9 03 09 00 00 00 00 00 80 00
 *
 * and the BIOS's own CD player sends d8 01 01 ... 80. Track 9 and track 1.
 * BOTH encodings produce those exact bytes: 1..9 is 0x01..0x09 either way. Not
 * one of the traces this driver was built from addresses a track above 9, so
 * none of them can tell the two apart -- and the comment that used to sit here
 * read them as proof of binary anyway.
 *
 * What does discriminate:
 *
 *   * the drive REJECTS non-BCD. cdb[2] in track mode is parsed by the same
 *     BCD_to_U8_check() as cdb[2..4] in MSF mode, and MSF-as-BCD is not in
 *     doubt anywhere in the NEC command set. A nibble above 9 is
 *     ILLEGAL REQUEST / INVALID PARAMETER -- a CHECK CONDITION, which
 *     cdda_accepted() correctly reads as a refusal.
 *   * the PC Engine CD-ROM^2 BIOS CD_PLAY takes BCD track numbers for these
 *     same D8/D9 vendor commands on this same drive family.
 *
 * And it predicts the symptom exactly. This disc's music sits on tracks 3..16
 * (cdda_tracks.h). Binary tracks 3..9 are legal BCD and play; binary 10..16 go
 * out as 0x0A..0x10, of which 0x0A..0x0F are invalid BCD and 0x10 addresses
 * track TEN. The title theme is Song11 -> track 5, which plays. E1M1 is
 * Song5 -> track 12 -> 0x0C, rejected, every retry, for the whole level. So is
 * the intermission (track 12) and every one of E1M1..E1M5. E1M6..E1M9 land on
 * tracks 4..7 and would have played -- the report is "only at the title
 * screen" because the player never got past a level whose track is above 9.
 *
 * Note this also bit the D9 END position one track earlier than the D8: a track
 * 9 play bounds at "10", which under binary was 0x0A and refused, so Song15
 * played but never looped.
 *
 * Tracks are 1..99 (checked in eris_cdda_play), so the BCD form always fits. */
static u8 cdda_track_bcd(u8 track)
{
	return (u8)(((track / 10u) << 4) | (track % 10u));
}

/* Issue one D8 or D9 with the given track. One command per position: no second
 * attempt in another encoding. A "fallback" that re-sends a rejected command
 * in the other encoding addresses a DIFFERENT track whenever the two differ,
 * which is exactly the range where a fallback would ever fire. */
static int cdda_set_position(u8 op, u8 mode, u8 track)
{
	u8 cdb[CDDA_CDB_LEN];

	cdda_zero_cdb(cdb);
	cdb[0] = op;
	cdb[1] = mode;
	cdb[2] = cdda_track_bcd(track);
	cdb[9] = CDDA_ADDR_TRACK;
	return cdda_issue(cdb);
}

/* True unless the drive explicitly refused the command. A handshake timeout is
 * NOT a refusal: it says nothing about whether the command was executed, and
 * treating it as failure costs a real re-seek away from the track the drive was
 * just told to play. */
static int cdda_accepted(int st)
{
	return !(st == SCSI_STATUS_CHECK_CONDITION || st == SCSI_STATUS_BUSY);
}

/* Start playback at a track. ONE command, and audio is running when it returns.
 *
 * This used to be a D8/SAPSP with cdb[1] = 0 (seek and stay paused) followed
 * ~0x800 spins later by a D9/SAPEP whose mode byte was what actually started
 * the audio. That pair is the documented idiom and it is what a retail disc
 * caught mid-playback holds in its command buffer -- but it has a failure mode
 * this port hits and a title that streams less does not:
 *
 *   D8 returns GOOD as soon as the command is ACCEPTED, then the head seeks.
 *   Doom issues its music change right after a level load, so the head is
 *   somewhere in a ten-megabyte data track and the seek to the audio area is
 *   long. The D9 lands in the middle of it and the drive answers BUSY -- which
 *   in SCSI means the command was NOT executed, so the end position and mode
 *   were never installed and the drive sits paused at the start position
 *   forever. The manager reads that as a refusal and re-issues the PAIR, whose
 *   D8 restarts the seek, so the next D9 lands mid-seek too. Seek, refuse,
 *   seek, refuse, give up: exactly "it spins, it tries, it fails, and then
 *   gives up trying to play the sound track".
 *
 * The BIOS's own CD player has no such pair to get out of step. It plays with a
 * single D8 carrying cdb[1] = 1 (see CDDA_SAPSP_PLAY), and the user confirmed
 * that player works on this console with this disc while the game does not.
 * One command cannot be refused halfway through its own seek. */
static int cdda_start_at(u8 track)
{
	return cdda_accepted(cdda_set_position(CDDA_CMD_SET_START,
	                                       CDDA_SAPSP_PLAY, track));
}

/* Install the exclusive end position and the repeat mode.
 *
 * D8 above already has the audio running, to the end of the disc if nothing
 * else is said. This is the command that bounds it -- cdb[1] & 7: 0 is silent,
 * 4 loops, anything else plays once. Retail sends mode 3 (Team Innocent,
 * D9 03 09 ... 80).
 *
 * It is deliberately a SEPARATE call so the manager can retry it on its own,
 * frames later, without re-issuing the D8 underneath it. A D9 the drive refuses
 * now costs nothing: the track is already audible, and the worst case if every
 * retry is refused is that playback runs on past the track boundary instead of
 * looping. Silence is not one of the outcomes. */
static int cdda_end_at(u8 track, u8 mode)
{
	return cdda_accepted(cdda_set_position(CDDA_CMD_SET_END, mode, track));
}

int eris_cdda_play(u8 start_track, u8 end_track, u8 mode)
{
	int ok;

	/* Tracks run 1..99, and the end position may be last_track + 1 (the
	 * leadout), so 99 is the highest addressable value. */
	if (start_track == 0 || end_track == 0 ||
	    start_track > 99 || end_track > 99) {
		eris_cdda_stop();
		return 0;
	}

	ok = cdda_start_at(start_track);

	/* Back-to-back for callers outside the music manager, which has no frames
	 * to spread the two commands over. The settle is the one the known-good
	 * code on this console uses; a D9 refused here is not reported, because by
	 * then the audio is already playing. */
	cdda_wait();
	(void)cdda_end_at(end_track, mode);

	/* Nothing is written to the SCSI block after this. The play path used to
	 * finish with an unguarded MODE-register write; the drive is playing by
	 * then and does not want the bus touched again. */
	return ok;
}

void eris_cdda_stop(void)
{
	u8 cdb[CDDA_CDB_LEN];

	/* Pause/still. A D8/D9 pair addressing track 0 is invalid in track mode
	 * and can leave the previous track audible, so use the real stop. */
	cdda_zero_cdb(cdb);
	cdb[0] = CDDA_CMD_PAUSE;
	(void)cdda_issue(cdb);

	cdda_scsi_mode_idle();
}

void eris_cdda_set_volume(u8 left, u8 right)
{
	cdda_set_volume(left, right);
}

/* ---------------------------------------------------------- read accounting */

static volatile u32 cdda_read_seq_counter = 0;

void eris_cdda_notify_cd_read(void)
{
	cdda_read_seq_counter++;
}

u32 eris_cdda_read_seq(void)
{
	return cdda_read_seq_counter;
}

/* ----------------------------------------------------------- music manager */

/* Frames to keep retrying the stop command after silence is requested. One DA
 * can be swallowed if it lands while the bus is still settling from a read. */
#define CDDA_SILENCE_STOP_FRAMES 10

/* The PLAY side needs the same protection, and it is now driven by the drive.
 *
 * A play is issued in exactly the circumstance the comment above describes --
 * the first quiet frame after a load -- and can be dropped the same way. This
 * used to be covered by re-issuing a fixed number of times regardless, with the
 * output held muted across the whole window so the healthy case didn't stutter.
 * That cost every track a mandatory late start AND up to three extra seeks to
 * the audio track even when the first play had been accepted -- which is the
 * pause at the top of a level.
 *
 * eris_cdda_play() now reports whether the drive REFUSED the command, so the
 * healthy path issues once and unmutes on the same frame: no extra seeks, no
 * delay. The budget below is spent only on plays the drive explicitly rejected
 * (CHECK CONDITION / BUSY). An unanswered command no longer counts as a
 * failure -- treating it as one is what spent this budget on every single
 * level start, which the drive experiences as three extra seeks away from the
 * audio track it was told to play. */
#define CDDA_PLAY_RETRIES        4
#define CDDA_PLAY_RETRY_SPACING  4   /* frames between re-issues */

/* The D9 that bounds the track gets its own, much longer budget, because the
 * thing it is waiting out is a physical seek: the D8 that started playback has
 * the head travelling from wherever the last level load left it to the audio
 * area, and the drive answers BUSY until it arrives. 8 tries 8 frames apart is
 * a little over a second of cover at 60 Hz, comfortably longer than a
 * full-stroke seek. Nothing is muted while this runs -- the audio is already
 * playing, this only decides where it stops. */
#define CDDA_BOUND_RETRIES       8
#define CDDA_BOUND_SPACING       8   /* frames between D9 attempts */

/* Require the bus to have been quiet for more than a single frame before
 * issuing, so the play does not land while the drive is still settling out of
 * the last read of a load -- the documented way a DA gets dropped. */
#define CDDA_SETTLE_FRAMES       2

static struct {
	u8  desired_track;   /* what we want playing (0 = silence)   */
	u8  desired_loop;    /* CDDA_MODE_LOOP or CDDA_MODE_NORMAL   */
	u8  active_track;    /* what we last issued a play for       */
	u8  active_loop;     /* mode we last issued                  */
	u8  volume;          /* requested output level               */
	u8  applied_volume;  /* level currently programmed into KING */
	u8  paused;          /* pause latched, track remembered      */
	u8  stop_frames;     /* remaining stop retries               */
	u8  play_pending;    /* last play was refused; output muted  */
	u8  play_retries;    /* remaining play re-issues             */
	u8  play_wait;       /* frames until the next play re-issue  */
	u8  bound_pending;   /* D9 still owed; audio already running */
	u8  bound_retries;   /* remaining D9 attempts                */
	u8  bound_wait;      /* frames until the next D9 attempt     */
	u8  quiet_frames;    /* consecutive pumps with no CD read    */
	u32 active_seq;      /* read seq when the current play was issued */
	u32 last_read_seq;   /* read seq seen on the previous pump   */
} cdda_music;

static void cdda_apply_volume(u8 volume)
{
	if (cdda_music.applied_volume == volume)
		return;
	eris_cdda_set_volume(volume, volume);
	cdda_music.applied_volume = volume;
}

void eris_cdda_music_init(void)
{
	cdda_music.desired_track  = CDDA_TRACK_NONE;
	cdda_music.desired_loop   = CDDA_MODE_LOOP;
	cdda_music.active_track   = CDDA_TRACK_NONE;
	cdda_music.active_loop    = CDDA_MODE_LOOP;
	cdda_music.volume         = CDDA_VOLUME_MAX;
	cdda_music.applied_volume = 0;
	cdda_music.paused         = 0;
	cdda_music.stop_frames    = CDDA_SILENCE_STOP_FRAMES;
	cdda_music.play_pending   = 0;
	cdda_music.play_retries   = 0;
	cdda_music.play_wait      = 0;
	cdda_music.bound_pending  = 0;
	cdda_music.bound_retries  = 0;
	cdda_music.bound_wait     = 0;
	cdda_music.quiet_frames   = 0;
	cdda_music.active_seq     = 0;

	eris_cdda_set_volume(0, 0);
	eris_cdda_stop();

	cdda_music.last_read_seq = eris_cdda_read_seq();
}

void eris_cdda_music_play(u8 track, int loop)
{
	u8 mode = loop ? CDDA_MODE_LOOP : CDDA_MODE_NORMAL;

	if (cdda_music.desired_track == track &&
	    cdda_music.desired_loop == mode && !cdda_music.paused)
		return;

	cdda_music.paused       = 0;
	cdda_music.desired_track = track;
	cdda_music.desired_loop  = mode;
	if (track == CDDA_TRACK_NONE)
		cdda_music.stop_frames = CDDA_SILENCE_STOP_FRAMES;
}

void eris_cdda_music_stop(void)
{
	cdda_music.desired_track = CDDA_TRACK_NONE;
	cdda_music.active_track  = CDDA_TRACK_NONE;
	cdda_music.paused        = 0;
	cdda_music.stop_frames   = CDDA_SILENCE_STOP_FRAMES;
	cdda_apply_volume(0);
	eris_cdda_stop();
}

void eris_cdda_music_pause(void)
{
	if (cdda_music.paused || cdda_music.desired_track == CDDA_TRACK_NONE)
		return;
	cdda_music.paused      = 1;
	cdda_music.active_track = CDDA_TRACK_NONE;
	cdda_apply_volume(0);
	eris_cdda_stop();
}

void eris_cdda_music_resume(void)
{
	if (!cdda_music.paused)
		return;
	cdda_music.paused = 0;
	/* active_track was cleared on pause, so the next pump re-issues the play. */
}

void eris_cdda_music_set_volume(u8 volume)
{
	if (volume > CDDA_VOLUME_MAX)
		volume = CDDA_VOLUME_MAX;
	cdda_music.volume = volume;
}

u8 eris_cdda_music_current(void)
{
	return cdda_music.desired_track;
}

void eris_cdda_music_pump(void)
{
	u32 seq = eris_cdda_read_seq();

	/* Silence (requested, or latched by pause): keep retrying the stop for a
	 * few frames, since a DA issued while the bus is still settling from a
	 * read can be dropped. */
	if (cdda_music.desired_track == CDDA_TRACK_NONE || cdda_music.paused) {
		cdda_apply_volume(0);
		if (cdda_music.active_track != CDDA_TRACK_NONE || cdda_music.stop_frames) {
			eris_cdda_stop();
			cdda_music.active_track = CDDA_TRACK_NONE;
			cdda_music.active_seq   = seq;
			if (cdda_music.stop_frames)
				cdda_music.stop_frames--;
		}
		cdda_music.play_pending  = 0;
		cdda_music.play_retries  = 0;
		cdda_music.bound_pending = 0;
		cdda_music.last_read_seq = seq;
		return;
	}

	/* Muted only while a REFUSED play is still being re-issued, so the track
	 * is never heard restarting -- see CDDA_PLAY_RETRIES. */
	cdda_apply_volume(cdda_music.play_pending ? 0 : cdda_music.volume);

	/* A data load landed this frame and has stopped the audio engine. Wait for
	 * the bus to go quiet before restarting so we don't fight a multi-sector
	 * read, and so the play does not land while the drive is still settling. */
	if (seq != cdda_music.last_read_seq) {
		cdda_music.last_read_seq = seq;
		cdda_music.quiet_frames  = 0;
		return;
	}
	if (cdda_music.quiet_frames < CDDA_SETTLE_FRAMES) {
		cdda_music.quiet_frames++;
		return;
	}

	/* (Re)issue when the track or mode changed, or when a read has interrupted
	 * playback since we last issued it (active_seq lags the read seq).
	 *
	 * Only the D8 goes out here. The D9 that bounds the track is owed, not
	 * sent: issuing it in the same breath is what put it in the middle of the
	 * D8's seek and got it refused (see cdda_start_at()). It is spread over
	 * the following frames by the bound_pending arm below, where being refused
	 * is free. */
	if (cdda_music.desired_track != cdda_music.active_track ||
	    cdda_music.desired_loop  != cdda_music.active_loop  ||
	    seq != cdda_music.active_seq) {
		int ok = cdda_start_at(cdda_music.desired_track);

		cdda_music.active_track = cdda_music.desired_track;
		cdda_music.active_loop  = cdda_music.desired_loop;
		cdda_music.active_seq   = seq;
		cdda_music.stop_frames  = 0;

		if (ok) {
			/* The drive took it, so the track is playing. Come up to
			 * volume on this very frame and start owing the D9. */
			cdda_music.play_pending  = 0;
			cdda_music.play_retries  = 0;
			cdda_music.bound_pending = 1;
			cdda_music.bound_retries = CDDA_BOUND_RETRIES;
			cdda_music.bound_wait    = CDDA_BOUND_SPACING;
			cdda_apply_volume(cdda_music.volume);
		} else {
			/* Refused. Stay muted until one is accepted so the track
			 * is never heard restarting. */
			cdda_music.play_pending  = 1;
			cdda_music.play_retries  = CDDA_PLAY_RETRIES;
			cdda_music.play_wait     = CDDA_PLAY_RETRY_SPACING;
			cdda_music.bound_pending = 0;
			cdda_apply_volume(0);
		}
		return;
	}

	/* Nothing changed and the bus is quiet -- re-issue a play the drive
	 * refused, so it still starts the track instead of leaving the level
	 * silent until the next music change. */
	if (cdda_music.play_pending) {
		if (!cdda_music.play_retries) {
			/* Budget spent. Unmute anyway: the drive may well be
			 * playing and simply not have answered, and a silent level
			 * is the worse of the two ways to be wrong. */
			cdda_music.play_pending = 0;
			return;
		}
		if (cdda_music.play_wait) {
			cdda_music.play_wait--;
			return;
		}
		if (cdda_start_at(cdda_music.desired_track)) {
			cdda_music.play_pending  = 0;
			cdda_music.play_retries  = 0;
			cdda_music.bound_pending = 1;
			cdda_music.bound_retries = CDDA_BOUND_RETRIES;
			cdda_music.bound_wait    = CDDA_BOUND_SPACING;
		} else {
			cdda_music.play_wait = CDDA_PLAY_RETRY_SPACING;
			cdda_music.play_retries--;
		}
		cdda_music.active_seq = seq;
		return;
	}

	/* Audio is running unbounded (D8 alone plays to the end of the disc).
	 * Land the D9 that turns it into [n, n+1) with the requested repeat mode.
	 *
	 * D9 takes an exclusive end position, so one track plays as [n, n+1).
	 * active_seq is NOT touched: this is not a fresh play, and stamping it
	 * here would mask a data read that landed on the same frame. */
	if (cdda_music.bound_pending) {
		if (cdda_music.bound_wait) {
			cdda_music.bound_wait--;
			return;
		}
		if (cdda_end_at((u8)(cdda_music.desired_track + 1u),
		                cdda_music.desired_loop) ||
		    !--cdda_music.bound_retries) {
			cdda_music.bound_pending = 0;
		} else {
			cdda_music.bound_wait = CDDA_BOUND_SPACING;
		}
	}
}
