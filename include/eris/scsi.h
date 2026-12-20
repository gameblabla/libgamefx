/*
        liberis -- A set of libraries for controlling the NEC PC-FX

Copyright (C) 2011              Alex Marshall "trap15" <trap15@raidenii.net>
      and (C) 2024              Dave Shadoff  <GitHub ID: dshadoff>

# This code is licensed to you under the terms of the MIT license;
# see file LICENSE or http://www.opensource.org/licenses/mit-license.php
*/

/*! \file
 * \brief Low-level control of the KING processor's SCSI controller.
 */

#ifndef _LIBPCFX_SCSI_H_
#define _LIBPCFX_SCSI_H_

#include <pcfx/types.h>


#define	SCSI_CDROM			2		/* SCSI LUN of CDROM unit */

#define	SCSI_ERR_TIMEOUT		0xFFFE
#define	SCSI_ERR_BUS_BUSY		0xFFFF

// #define	SCSI_CMD_TEST_UNIT_READY	0x00
#define	SCSI_CMD_AUDIO_TRK_SEARCH	0xD8
 

typedef struct scsiphasecounts {
        u32 dataout_sz;
        u32 datain_sz;
        u32 command_sz;
        u32 status_sz;
        u32 unused1_sz;
        u32 unused2_sz;
        u32 msgout_sz;
        u32 msgin_sz;
} scsiphscnt;

typedef struct scsibuffers {
        u8 * data_out;
        u8 * data_in;
        u8 * cmd;
        u8 * stat;
        u8 * unused1;
        u8 * unused2;
        u8 * msg_out;
        u8 * msg_in;
} scsibuf;

/* Reset the SCSI drive.
 */
void scsi_reset(void);

/* Perform a full SCSI command from start to end (CPU-managed, not DMA)
 *
 * devicenum: LUN of SCSI device (0-6, CDROM = 2)
 * buf:       Pointer to set of counters which track data in/out by phase
 * buf2:      Pointer to set of buffer pointers with data in/out by phase
 *
 * return code = first byte of status phase, or SCSI_ERR_xxx from above
 */
int scsi_command(u8 devicenum, scsiphscnt *buf, scsibuf * buf2);

// --------------------------------------------------------------------------------------
typedef enum
{
	SCSI_PHASE_BUS_FREE    = 0,
	SCSI_PHASE_SELECT      = 1,
	SCSI_PHASE_DATA_OUT    = 2,
	SCSI_PHASE_DATA_IN     = 3,
	SCSI_PHASE_COMMAND     = 4,
	SCSI_PHASE_STATUS      = 5,
	SCSI_PHASE_MESSAGE_OUT = 6,
	SCSI_PHASE_MESSAGE_IN  = 7,
	SCSI_PHASE_ILLEGAL     = 8
} scsi_phase;
typedef enum
{
	// Our special statuses, indicating that the command is still in-progress.
	SCSI_STATUS_MISC            = -5,
	SCSI_STATUS_NEED_MESSAGE    = -4,
	SCSI_STATUS_NEED_DATA       = -3,
	SCSI_STATUS_HAVE_DATA       = -2,
	SCSI_STATUS_IN_PROGRESS     = -1,

	SCSI_STATUS_GOOD            = 0x0,
	SCSI_STATUS_CHECK_CONDITION = 0x2,
	SCSI_STATUS_CONDITION_MET   = 0x4,
	SCSI_STATUS_BUSY            = 0x8,
	SCSI_STATUS_INTERMEDIATE    = 0x10
} scsi_status;
typedef enum {
	SCSI_CMD_TEST_UNIT_READY  = 0x00,
	SCSI_CMD_REQ_SENSE        = 0x03,
	SCSI_CMD_READ10           = 0x28,
	SCSI_CMD_SEEK10           = 0x2B,
	SCSI_CMD_PREFETCH10       = 0x34,
	SCSI_CMD_READ_SUBQ        = 0x42,
	SCSI_CMD_READ_TOC         = 0x43,
	SCSI_CMD_READ_HEADER      = 0x44,
	SCSI_CMD_PLAY_AUDIO_INDEX = 0x48,
	SCSI_CMD_PAUSE            = 0x4B,
} scsi_cmd;

/*! \brief Get SCSI phase.
 * \return Returns the current phase of the SCSI drive.
 */
scsi_phase eris_scsi_get_phase(void);
/*! \brief Get SCSI status.
 *
 * \return Returns the current state of the SCSI drive.
 */
scsi_status eris_scsi_status(void);
/* Reset the SCSI drive.
 */
void eris_scsi_reset(void);
/*! \brief Read data from the SCSI drive.
 *
 * When maxlen bytes are in, it waits (bounded) for the drive's next REQ or BUS FREE before it returns, so the phase the caller reads next is
 * the one the drive went to (a console's drive keeps the DATA IN lines a few microseconds after the last byte; libpcfx's loop waited too).
 *
 * \param buf Buffer to read into.
 * \param maxlen Maximum length to read from.
 * \return Bytes read.
 */
u32 eris_scsi_data_in(u8 *buf, u32 maxlen);
/*! \brief Read data from the SCSI drive the way the retail Hudson driver does (pseudo-DMA: the KING does the REQ/ACK handshake, the CPU takes each byte
 * from port 0x606 when REG.05 shows DRQ). Faster than eris_scsi_data_in on a console (268 against 237 KB/s for one 256 KB read). Call it in DATA IN;
 * it leaves the KING in initiator mode (MODE 0, TCR 0) for the status phase, and after a complete read it waits for the drive's next phase
 * as eris_scsi_data_in does.
 *
 * \param buf Buffer to read into.
 * \param maxlen Maximum length to read.
 * \return Bytes read.
 */
u32 eris_scsi_data_in_pseudo(u8 *buf, u32 maxlen);
/*! \brief Write data to the SCSI drive.
 *
 * \param buf Buffer to write from.
 * \param len Length of the buffer.
 */
u32 eris_scsi_data_out(u8 *buf, u32 len);
/*! \brief Begin a DMA from the SCSI drive.
 *
 * Performs C6272_2 3.3.4 steps 2..7, including step 8's mandated read of
 * REG.0B to clear a stale DMA END / -IRQ latch before arming.
 *
 * \param kram_addr Address in KRAM to DMA to.  REG.09 carries only the D17
 *             bank bit, D16 = A16 and KA15..KA0; the engine's page comes from
 *             REG.0F SCP, so a flat word address above 0x1FFFF does not name
 *             the location the CPU KRAM cursor names.
 * \param size How many bytes to transfer.  Must be even, and the manual
 *             gives the byte counter's valid range as 2..128K -- 0 is not a
 *             documented arming value and one arm cannot exceed 128 KiB.
 *             On silicon, however, count-0 is the only shape yet seen
 *             delivering data at all (docs/CD_DMA_MATRIX_RESULTS.md).
 */
void eris_scsi_begin_dma(u32 kram_addr, u32 size);
/*! \brief As eris_scsi_begin_dma(), but also sets REG.0B INT so that KING
 * raises the DMA-completion interrupt.
 *
 * Required if completion is to be detected with eris_scsi_dma_end(): per
 * C6272_2 3.3.4 step 8 the DMA END bit is only raised when INT was armed.
 * A caller that polls instead of taking the interrupt should keep the SCSI
 * level masked at the interrupt controller.
 */
void eris_scsi_begin_dma_int(u32 kram_addr, u32 size);
/*! \brief Sample and consume the REG.0B DMA END bit.
 *
 * Only meaningful after eris_scsi_begin_dma_int(); the read also clears END
 * and the -IRQ, satisfying step 8's "read this register before starting the
 * next DMA transfer".  No retail driver polls this bit, so keep such loops
 * bounded and back them with a phase check.
 *
 * \warning UNCONFIRMED ON SILICON, and the only evidence so far is negative:
 * every CD-DMA matrix cell that retired chunks on this bit wedged in DATA IN
 * (docs/CD_DMA_MATRIX_RESULTS.md rows 6/7/10).
 *
 * \return 1 if the byte counter has retired the transfer, 0 otherwise.
 */
int eris_scsi_dma_end(void);
/*! \brief Perform the Sequential-DMA handshake (C6272_2 3.3.4 step 9B)
 * between two count-bounded chunks of one still-open DATA IN phase.
 *
 * Writes REG.02 = 3, 1, 0 (S.DMA set, DMA cleared, S.DMA cleared), which is
 * what allows a single READ(10) to be drained by several DMA arms without
 * status/message reception in between.  REFUTED on silicon in this role:
 * every CD-DMA matrix cell built on it wedged in DATA IN.  (Retail runs the
 * same three-write walk only at teardown; the inter-chunk use is 9B's.)
 * Follow it with another
 * eris_scsi_begin_dma*() for the next chunk.  Unlike eris_scsi_pause_dma()
 * this leaves REG.03 alone, keeping the DATA IN target command asserted.
 */
void eris_scsi_seq_dma_next(void);
/*! \brief Check if a DMA is in progress.
 *
 * \warning Reads REG.0B D0 and reports "in progress" when it is set, but the
 * register figure defines the read side of D0 as DMA END, i.e. the opposite.
 * Retail drivers never poll it. Prefer eris_scsi_dma_end() (with an INT arm)
 * or a SCSI phase poll.
 *
 * \return 1 if a DMA is in progress, 0 if not.
 */
int eris_scsi_check_dma(void);
/*! \brief Finish a DMA from the SCSI drive.
 */
void eris_scsi_finish_dma(void);
/*! \brief Disarm the SCSI-DMA engine between count-bounded chunks of one
 * still-ongoing transfer, without draining in-flight DATA IN bytes.
 *
 * Required before re-arming eris_scsi_begin_dma() for the NEXT chunk of the
 * same transfer: the reg-2 DMA-mode 1->0 toggle this performs is what clears
 * the KING's pseudo-DMA byte-hold (DRQ) state; a bare re-arm can otherwise
 * wedge permanently if the drive raised REQ during the inter-chunk gap.
 * Unlike eris_scsi_finish_dma(), no data is consumed. */
void eris_scsi_pause_dma(void);
/*! \brief Abort the current SCSI operation.
 */
void eris_scsi_abort(void);
/*! \brief Send a command to the SCSI drive.
 *
 * \param cdb Command bytes.
 * \param len Length of the command data.
 * \return Bytes of command actually transferred, SCSI_ERR_BUS_BUSY before selection, or SCSI_ERR_TIMEOUT if a
 *         handshake wedged / the target never responded (bus is released
 *         before returning, so the caller may retry or reset).
 */
int eris_scsi_command(u8 *cdb, u32 len);
/*! \brief Consume and discard any remaining DATA IN bytes.
 *
 * Handshakes bytes off the bus (without storing them) while the drive
 * remains in the DATA IN phase, so a subsequent status read is possible.
 * Bounded: returns when the phase changes, the bus goes free, or an
 * internal timeout expires. libgamefx: a byte is ACKed only while the drive
 * offers one (REQ up, the phase read while REQ is up); libpcfx ACKed as soon
 * as the lines said DATA IN, which right after a transfer's last byte could
 * swallow the drive's status byte on a console (scsi.S has the story).
 */
void eris_scsi_eat_data_in(void);
// Get Error?

#if !defined(GAMEFX_NO_INLINE) && !defined(__ASSEMBLER__)
/* libgamefx: the phase from one status read and a table (scsi.S); libpcfx called a chain of compares */
extern const s8 eris_scsi_phase_lut[64];
static inline scsi_phase gfx_eris_scsi_get_phase(void) {
	u32 v;
	__asm__ volatile ("in.h 0x602[r0], %0" : "=r"(v) : : "memory");
	return (scsi_phase)eris_scsi_phase_lut[(v >> 1) & 63u];
}
#define eris_scsi_get_phase gfx_eris_scsi_get_phase
#endif

#endif

