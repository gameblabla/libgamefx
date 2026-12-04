/*
        libpcfx -- A set of libraries for controlling the NEC PC-FX

Copyright (C) 2026              CD-DA playback support

# This code is licensed to you under the terms of the MIT license;
# see file LICENSE or http://www.opensource.org/licenses/mit-license.php
*/

/*! \file
 * \brief High-level CD-DA (Red Book audio) playback.
 *
 * Two layers live here:
 *
 *  - A thin command layer (eris_cdda_play/stop/set_volume) that issues the
 *    NEC drive's D8/D9/DA audio commands over the SCSI machinery in scsi.S
 *    and drives KING's CD-DA volume port via cdda_set_volume() (sound.S).
 *
 *  - A music manager (eris_cdda_music_*) that owns a single "currently
 *    playing track" and survives the one hardware behaviour that makes naive
 *    CD-DA on this machine fall silent: <b>any CD data read stops the drive's
 *    audio engine</b>. Callers report data reads with
 *    eris_cdda_notify_cd_read(); the manager then re-issues playback from
 *    eris_cdda_music_pump() once reads have settled. Without this, music dies
 *    at the first streamed asset load and never comes back.
 *
 *    A play issued just after a load can itself be swallowed. The command layer
 *    reports the drive's status, so the manager re-issues only plays that were
 *    actually refused, holding the output muted until one is accepted; a play
 *    the drive takes is audible on the frame it was issued.
 */

#ifndef _LIBPCFX_CDDA_H_
#define _LIBPCFX_CDDA_H_

#include <pcfx/types.h>

/*! \brief Playback mode: no audio output (drive seeks but stays muted). */
#define CDDA_MODE_SILENT 0x00
/*! \brief Playback mode: play the range once, then stop. */
#define CDDA_MODE_NORMAL 0x01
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
 * Track numbers are converted to BCD before they go on the bus, with no
 * fallback encoding -- the drive validates cdb[2] as BCD in track-address mode
 * and answers CHECK CONDITION / INVALID PARAMETER otherwise, so a binary track
 * above 9 can never play. See cdda_set_position() in src/cdda.c for the full
 * argument and for why the retail traces this driver was built from (tracks 1
 * and 9) could not distinguish the two encodings.
 *
 * \param start_track First track to play (1..99).  The caller is responsible
 *                    for selecting an audio track from its own disc layout.
 * \param end_track   Exclusive end POSITION, not the last track played. To play
 *                    a single track n, pass start_track = n, end_track = n + 1.
 *                    Passing start_track == end_track is an empty range; for the
 *                    final track, n + 1 addresses the leadout.
 * \param mode        One of CDDA_MODE_SILENT / CDDA_MODE_NORMAL / CDDA_MODE_LOOP.
 *
 * A track of 0, or above 99, stops playback instead.
 *
 * \return Zero ONLY if the drive explicitly refused the command (CHECK
 *         CONDITION or BUSY); nonzero otherwise, including when the status
 *         handshake timed out. A timeout says nothing about whether the audio
 *         started, and reporting it as failure costs a real re-seek away from
 *         the track the drive was just told to play.
 */
int eris_cdda_play(u8 start_track, u8 end_track, u8 mode);

/*! \brief Stop CD-DA playback (NEC pause/still). */
void eris_cdda_stop(void);

/*! \brief Set the KING CD-DA output volume.
 *
 * \param left  Left channel volume (0 ~ CDDA_VOLUME_MAX).
 * \param right Right channel volume (0 ~ CDDA_VOLUME_MAX).
 */
void eris_cdda_set_volume(u8 left, u8 right);

/* --------------------------------------------------------- read accounting - */

/*! \brief Report that a CD data read has just completed.
 *
 * A CD data read (eris_cd_read_kram, eris_cd_read_dma, or any direct
 * SCSI->KRAM DMA) stops CD-DA on real hardware and in emulation. Call this
 * after every such read so the music manager knows playback was interrupted
 * and must be restarted. Cheap: it only bumps a counter.
 */
void eris_cdda_notify_cd_read(void);

/*! \brief Monotonic counter of reported CD data reads.
 * \return The current read sequence number.
 */
u32 eris_cdda_read_seq(void);

/* ---------------------------------------------------------- music manager - */

/*! \brief Reset the music manager and silence the drive.
 *
 * Call once at startup, after the CD/SCSI layer is usable.
 */
void eris_cdda_music_init(void);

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
 * \param volume 0 ~ CDDA_VOLUME_MAX, applied to both channels. Takes effect on
 *               the next pump.
 */
void eris_cdda_music_set_volume(u8 volume);

/*! \brief Get the track the manager is currently trying to play.
 * \return The requested track, or CDDA_TRACK_NONE.
 */
u8 eris_cdda_music_current(void);

/*! \brief Service the music manager. Call once per frame.
 *
 * Issues playback when the requested track changes, and re-issues it after a
 * data read has stopped the drive's audio engine. Does nothing on frames where
 * a read is still in flight, so it never fights a multi-sector load.
 */
void eris_cdda_music_pump(void);

#endif
