/*
        libpcfx -- A set of libraries for controlling the NEC PC-FX

Copyright (C) 2026              CD-DA playback support

# This code is licensed to you under the terms of the MIT license;
# see file LICENSE or http://www.opensource.org/licenses/mit-license.php
*/

/*! \file
 * \brief High-level CD-DA (Red Book audio) playback.
 *
 * The music manager (eris_cdda_music_*) plays one track and never waits for the drive: a request is noted, and each pump goes as far as the drive
 * is ready with one command: its bytes go over in steps, its answer comes a piece at a time. A start is D8 (seek, stay paused), its answer, D9 (play; the drive loops by itself), DD (is it the right track?).
 *
 *     eris_cdda_music_init();                                  once: reads the disc's TOC
 *     eris_cdda_music_play(eris_cdda_first_track(), 1);
 *     for (;;) { wait for the field; eris_cdda_music_pump_fields(++fields); ... }
 *
 *     eris_cdda_before_read();                                 round EVERY data read: one drive, so a read stops the music
 *     eris_cd_read(...);
 *     eris_cdda_notify_cd_read();                              it goes on from where it was
 *
 * eris_cdda_play and eris_cdda_stop are for programs without a frame loop: they wait for the drive, which can take seconds.
 */

#ifndef _LIBPCFX_CDDA_H_
#define _LIBPCFX_CDDA_H_

#include <pcfx/types.h>

/*! \brief Playback mode: no audio output (drive seeks but stays muted). */
#define CDDA_MODE_SILENT 0x00
/*! \brief Playback mode: play the range once in stereo, then stop. (1, its value until 2026-12-28, is the left channel only.) */
#define CDDA_MODE_NORMAL 0x03
/*! \brief Playback mode: repeat the range indefinitely. */
#define CDDA_MODE_LOOP   0x04

/*! \brief Maximum value accepted by eris_cdda_set_volume() (full scale). */
#define CDDA_VOLUME_MAX  63

/*! \brief Track number meaning "nothing playing".
 *
 * Track 1 is often the data track on homebrew discs, but retail PC-FX discs
 * may put CD-DA before their first data track.  It is therefore a valid
 * playback track; only zero means "no track". */
#define CDDA_TRACK_NONE  0

/* --------------------------------------------------------------- commands - */

/*! \brief Start CD-DA playback over a range of tracks.
 *
 * Waits until the head has arrived and the drive has accepted the play. The music manager forgets its track.
 *
 * \param start_track First track to play (1..99).  The caller is responsible
 *                    for selecting an audio track from its own disc layout.
 * \param end_track   Exclusive end POSITION, not the last track played. To play
 *                    a single track n, pass start_track = n, end_track = n + 1.
 *                    For the final track, n + 1 addresses the leadout.
 * \param mode        One of CDDA_MODE_SILENT / CDDA_MODE_NORMAL / CDDA_MODE_LOOP.
 *
 * A track of 0 or above 99 stops playback instead; an empty range plays start_track.
 *
 * \return 1 when the drive has accepted the play, 0 when it refused it for good or did not answer.
 */
int eris_cdda_play(u8 start_track, u8 end_track, u8 mode);

/*! \brief Stop CD-DA playback (NEC pause/still). Waits for the drive; in a frame loop use eris_cdda_music_stop(). */
void eris_cdda_stop(void);

/*! \brief Set the KING CD-DA output volume.
 *
 * \param left  Left channel volume (0 ~ CDDA_VOLUME_MAX).
 * \param right Right channel volume (0 ~ CDDA_VOLUME_MAX).
 */
void eris_cdda_set_volume(u8 left, u8 right);

/* --------------------------------------------------------- read accounting - */

/*! \brief Call before a CD data read, eris_cdda_notify_cd_read() after it.
 *
 * Needed when the program reads with its own eris_scsi_command. The eris_cd_read* functions take the answer of a command in flight by themselves; with
 * them it still mutes a little earlier and keeps the pump off the bus.
 *
 * Mutes, keeps the place in the track, and takes the answer of a command in flight, so that the read finds the bus free. Until the notify the pump
 * sends nothing.
 */
void eris_cdda_before_read(void);

/*! \brief Report that a CD data read has just completed.
 *
 * A CD data read (eris_cd_read_kram, eris_cd_read_dma, or any direct
 * SCSI->KRAM DMA) stops CD-DA on real hardware and in emulation. Call this
 * after every such read so the music manager knows playback was interrupted
 * and must be restarted. The music goes on 8 fields later, from where it was.
 */
void eris_cdda_notify_cd_read(void);

/*! \brief Monotonic counter of reported CD data reads.
 * \return The current read sequence number.
 */
u32 eris_cdda_read_seq(void);

/* ---------------------------------------------------------- music manager - */

/*! \brief Reset the music manager, silence the drive and read the disc's TOC.
 *
 * Call once at startup. It waits for the drive. No bus reset is needed before it.
 *
 * \return 1, or 0 when the drive gave no TOC (tracks can still be played by number).
 */
int eris_cdda_music_init(void);

/*! \brief First audio track behind the first data track, 0 = none. */
int eris_cdda_first_track(void);
/*! \brief Last audio track of that run, 0 = none. */
int eris_cdda_last_track(void);
/*! \brief First data track, 0 = none. */
int eris_cdda_data_track(void);
/*! \brief Where a track begins (INDEX 01); last track + 1 = the lead-out; 0 = not known. */
u32 eris_cdda_track_lba(int track);

/*! \brief Request a track as the current music.
 *
 * Records intent only — the SCSI play is issued from eris_cdda_music_pump()
 * once any in-flight data load has settled. Re-requesting the track that is
 * already current is a no-op, so this is safe to call every frame.
 *
 * \param track CD track number, or CDDA_TRACK_NONE to stop.
 * \param loop  Nonzero to repeat the track, zero to play it once.
 */
void eris_cdda_music_play(u8 track, int loop);

/*! \brief Stop the current music. */
void eris_cdda_music_stop(void);

/*! \brief Pause the current music, remembering the track. */
void eris_cdda_music_pause(void);

/*! \brief Resume music paused by eris_cdda_music_pause(). */
void eris_cdda_music_resume(void);

/*! \brief Set the music mixing volume.
 *
 * \param volume 0 ~ CDDA_VOLUME_MAX, applied to both channels.
 */
void eris_cdda_music_set_volume(u8 volume);

/*! \brief Get the track the manager is currently trying to play.
 * \return The requested track, or CDDA_TRACK_NONE.
 */
u8 eris_cdda_music_current(void);

/*! \brief A track played with loop = 0 has come to its end (needs the TOC). */
int eris_cdda_music_over(void);

/*! \brief Service the music manager. Call once per frame, in every state of the program.
 *
 * Goes on with one command or its answer; it does not wait for the drive (a few display lines at most, a bus reset aside).
 *
 * \param fields A running count of video fields (59.94 a second): the place in the track and the time limits come from it.
 */
void eris_cdda_music_pump_fields(u32 fields);

/*! \brief The same for a program that calls it in every field. Below 60 frames a second use eris_cdda_music_pump_fields(). */
void eris_cdda_music_pump(void);

enum { CDDA_STATE_IDLE, CDDA_STATE_SEEKING, CDDA_STATE_ARMED, CDDA_STATE_STARTING, CDDA_STATE_PLAYING, CDDA_STATE_OVER };
/*! \brief What the manager did, for tests and a first run on a console. */
struct eris_cdda_debug {
	u32 state;                            /* CDDA_STATE_* */
	u32 seeks, plays, checks;             /* D8, D9, DD sent */
	u32 confirmed;                        /* DDs that saw the wanted track play */
	u32 refused, restarts, resets;        /* commands answered with an error, starts begun again, bus resets */
};
/* (a function: a program that addresses small data by gp may not reach a variable of the library) */
const volatile struct eris_cdda_debug *eris_cdda_music_debug(void);

#endif
