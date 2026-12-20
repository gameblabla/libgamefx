/*
        libpcfx -- A set of libraries for controlling the NEC PC-FX

                   Based on liberis by Alex Marshall

Copyright (C) 2011              Alex Marshall "trap15" <trap15@raidenii.net>
      and (C) 2025              Dave Shadoff  <GitHub ID: dshadoff>


# This code is licensed to you under the terms of the MIT license;
# see file LICENSE or http://www.opensource.org/licenses/mit-license.php
*/

/*****************************************************************************
 *  Named values (no 'magic numbers' please)                                 *
 *****************************************************************************/
.equiv KING_reg,		0x600	/* KING address register (write) */
.equiv KING_stat,		0x600	/* KING status register (read) */
.equiv KING_stat_l,		0x600	/* status (low halfword) */
.equiv KING_stat_h,		0x602	/* status (high halfword) */
.equiv KING_data,		0x604	/* KING data register (read/write) */
.equiv KING_data_l,		0x604	/* data (low halfword) */
.equiv KING_data_h,		0x606	/* data (high halfword) */

.equiv SCSIREG_DATA,		0x0	/* SCSI Data Register number */
.equiv SCSIREG_INITCMD,		0x1	/* SCSI Initiator Command Register number */
.equiv SCSIREG_MODE,		0x2	/* SCSI Mode Register number (D0=S.DMA, D1=DMA) */
.equiv SCSIREG_TARGCMD,		0x3	/* SCSI Target Commmand Register number */
.equiv SCSIREG_STARTDMA,	0x7	/* SCSI start-DMA-initiator-receive (dummy write) */
.equiv KINGREG_DMAADDR,		0x9	/* SCSI DMA start address (KRAM word) */
.equiv KINGREG_DMACOUNT,	0xA	/* SCSI DMA byte counter (17-bit, even; 2..128K) */
.equiv KINGREG_DMACTRL,		0xB	/* W: D7=C/S D1=INT D0=EN ; R: D0=END */

/* SCSI mode register (REG.02) bit values, per C6272_2 3.3.4 steps 5 and 9B. */
.equiv MODE_SDMA,		 0x1	/* D0 = S.DMA (sequential-DMA continue) */
.equiv MODE_DMA,		 0x2	/* D1 = DMA   (direct SCSI->KRAM mode) */

/* SCSI DMA enable register (REG.0B) write values. */
.equiv DMACTRL_EN,		 0x1	/* D0 = EN: start the transfer */
.equiv DMACTRL_INT,		 0x2	/* D1 = INT: arm the DMA-completion IRQ.
					 * Per C6272_2 3.3.4 step 8 the DMA END bit
					 * is only raised when this is set, so any
					 * END-polled completion MUST arm with it. */

/* Bitfields associated with SCSI Status (HIGH WORD) */
.equiv SCSISTAT_SEL,		0x2	/* Bit associated with SEL (select) line */
.equiv SCSISTAT_IO,		0x4	/* Bit associated with I/O line */
.equiv SCSISTAT_CD,		0x8	/* Bit associated with CMD (command) line */
.equiv SCSISTAT_MSG,		0x10	/* Bit associated with MSG (message) line */
.equiv SCSISTAT_REQ,		0x20	/* Bit associated with REQ (request) line */
.equiv SCSISTAT_BSY,		0x40	/* Bit associated with BSY (busy) line */
.equiv SCSISTAT_RESET,		0x80	/* Bit associated with RST (reset) line */

/* Bitfields associated with SCSI Register 1 (Initiator Command) */
.equiv INITCMD_DEASSERT,	 0x0	/* No bits asserted */
.equiv INITCMD_ASSERT_DATA,	 0x1	/* Bit to assert value in DATA register onto SCSI bus */
.equiv INITCMD_ASSERT_ATN,	 0x2	/* Bit to assert ATN (attention) signal onto SCSI bus */
.equiv INITCMD_ASSERT_SEL,	 0x4	/* Bit to assert SEL (select) signal onto SCSI bus */
.equiv INITCMD_ASSERT_ACK,	 0x10	/* Bit to assert ACK (acknowledge) signal onto SCSI bus */
.equiv INITCMD_ASSERT_RESET,	 0x80	/* Bit to assert RST (reset) signal onto SCSI bus */

/* Bitfields associated with SCSI Register 3 (Target Command) */
.equiv TARGCMD_DEASSERT,	 0x0	/* No bits asserted */
.equiv TARGCMD_IO,		 0x1	/* Bit associated with I/O line */
.equiv TARGCMD_CD,		 0x2	/* Bit associated with CMD (command) line */
.equiv TARGCMD_MSG,		 0x4	/* Bit associated with MSG (message) line */

/* Special constants  */
.equiv TIMEOUT_LOOP,		 0x40000 /* Timeout (loop iterations) during attempt to initiate SCSI command */
					 /* 0x40000 = 222ms */
.equiv CD_DATA_TIMEOUT,		 0x600000 /* Timeout (loop iterations) while waiting for the drive to */
					  /* produce data. ~5-6 seconds: a drive struggling with a  */
					  /* marginal CD-R sector performs internal retries and can  */
					  /* legitimately stall for seconds before either delivering */
					  /* the sector or giving up with CHECK CONDITION.           */

/* Special return codes  */
.equiv ERR_TIMEOUT,		 0xFFFE	/* Error - Timeout during attempt to initiate SCSI command */
.equiv ERR_BUS_BUSY,		 0xFFFF	/* Error - Attempt to initiate SCSI command when the bus is already busy */


/*****************************************************************************
 *  Macros                                                                   *
 *****************************************************************************/
/* movw moves a data value into a register
 */
.macro  movw data, reg1
        movhi   hi(\data),r0,\reg1
        movea   lo(\data),\reg1,\reg1
.endm

/* movscsireg_v moves an immediate value into a SCSI register
 */
.macro	movscsireg_v data, scsireg, scratch
	mov	\scsireg, \scratch
	out.h	\scratch, KING_reg[r0]
	movw	\data, \scratch
	out.h	\scratch, KING_data[r0]
.endm

/* movscsireg_r moves a register value into a SCSI register
 */
.macro	movscsireg_r reg, scsireg, scratch
	mov	\scsireg, \scratch
	out.h	\scratch, KING_reg[r0]
	out.h	\reg, KING_data[r0]
.endm

/* getscsireg gets a SCSI register value into a register
 */
.macro	getscsireg scsireg, reg, scratch
	mov	\scsireg, \scratch
	out.h	\scratch, KING_reg[r0]
	in.h	KING_data_l[r0], \reg
.endm

/* getscsistat gets the current status of SCSI into a register
 */
.macro	getscsistat reg
	in.h	KING_stat_h[r0], \reg
.endm

/* delay_2800ns creates a delay of roughly 2.8 microseconds
 */
.macro	delay_2800ns
	mov	8, r10
9:
	add	-1,r10
	bne	9b
.endm

/* scsi_delay is OBSOLETE and creates a massive multi-millisecond delay
 */
.macro scsi_delay
	movhi	4, r0, r10
9:
.rept 8
	mov	r0, r0
.endr
	add	-1, r10
	bne	9b
.endm


/*****************************************************************************
 * HuC6272 (KING) SCSI functions                                             *
 *****************************************************************************/
	.global _scsi_command
	.global _scsi_reset

/* ------ Original Functions - some will need replacement; others, removal ------- */
	.global _eris_scsi_get_phase
	.global _eris_scsi_status
	.global _eris_scsi_reset
	.global _eris_scsi_data_in
	.global _eris_scsi_data_out
	.global _eris_scsi_begin_dma
	.global _eris_scsi_begin_dma_int
	.global _eris_scsi_dma_end
	.global _eris_scsi_seq_dma_next
	.global _eris_scsi_check_dma
	.global _eris_scsi_finish_dma
	.global _eris_scsi_pause_dma
	.global _eris_scsi_abort
	.global _eris_scsi_command
	.global _eris_scsi_test_unit_ready

	.global	eris_scsi_eat_data_in
	.global	_eris_scsi_eat_data_in	/* C-callable alias of the above */

/* ------ END Original Function Globals ------- */

.align 4
scsiptrs:		/* a set of pointers to the current location within ieach phase-specific data buffer */
	.word	0	/* dataout */
	.word	0	/* datain */
	.word	0	/* command */
	.word	0	/* status */
	.word	0	/* unused */
	.word	0	/* unused */
	.word	0	/* msgout */
	.word	0	/* msgin */


/*------------------------------------------*
 * void scsi_reset(void)                    *
 *                                          *
 * Runs with V810 interrupts off (PSW.ID),  *
 * then restores the caller's PSW.          *
 *------------------------------------------*/

/* A console's KING raises the SCSI interrupt for a bus reset and keeps it
 * raised while RST is held: reading REG.07 does not clear it until RST is
 * let go. With the KING interrupt unmasked, a handler would run again and
 * again and never return here to release RST (the drive stays in reset:
 * black screen, drive light off). So the reset runs with interrupts off,
 * and REG.07 is read once after RST is released, to clear the interrupt
 * the reset raised before the caller's PSW (and its interrupts) is back. */
_scsi_reset:
_eris_scsi_reset:
	stsr	PSW, r13			/* the caller's PSW */
	movea	0x1000, r0, r14
	or	r13, r14
	ldsr	r14, PSW			/* PSW.ID: interrupts off */
/*	movea	0x1000, r0, r10  */
	movea	0x0400, r0, r10
	mov	1, r11
/*	mov	SCSIREG_INITCMD, r11 */
	movea	0x80, r0, r12
/*	movea	INITCMD_ASSERT_RESET, r0, r12 */

1:
	out.h	r11, 0x600[r0]			/* select KING reg 1 */
	out.h	r12, 0x604[r0]			/* assert RESET */
/*	out.h	r11, KING_reg_l[r0]	*/		/* select KING reg 1 */
/*	out.h	r12, KING_data_l[r0]	*/		/* assert RESET */
	add	-1, r10				/* 4096 times -> 1024 times */
	bne	1b

	out.h	r11, 0x600[r0]			/* select KING reg 1 */
	out.h	r0, 0x604[r0]			/* deassert lines */
/*	movscsireg_v    INITCMD_DEASSERT, SCSIREG_INITCMD, r16 */
	movea	7, r0, r11
	out.h	r11, 0x600[r0]			/* select KING reg 7 */
	in.h	0x604[r0], r12			/* read: clears the bus-reset IRQ */
	ldsr	r13, PSW			/* the caller's PSW, interrupts as they were */
	jmp	[lp]


/*------------------------------------------------------------------------*
 * int scsi_command(int LUN, * phase_counters, * phase_buffers)           *
 *                                                                        *
 *  Sends a command to the SCSI drive                                     *
 *                                                                        *
 * inputs:                                                                *
 *  r6 = LUN (SCSI device number)                                         *
 *  r7 = pointer to array of integers tracking size of the phase buffers  *
 *  r8 = pointer to array of buffer pointers to hold phase data           *
 *                                                                        *
 *  Sequence of phases (as n 'scsiptrs' above):                           *
 *    0:  DATA OUT                                                        *
 *    1:  DATA IN                                                         *
 *    2:  COMMAND                                                         *
 *    3:  STATUS                                                          *
 *    4:  (unused)                                                        *
 *    5:  (unused)                                                        *
 *    6:  MESSAGE OUT                                                     *
 *    7:  MESSAGE IN                                                      *
 *                                                                        *
 * outputs:                                                               *
 *  r10 = status                                                          *
 *------------------------------------------------------------------------*/


_scsi_command:
	mov	r0, r10

/* Initialize size array and array of buffer pointers */
	
	st.w	r0, 0x00[r7]
	st.w	r0, 0x04[r7]
	st.w	r0, 0x08[r7]
	st.w	r0, 0x0C[r7]
	st.w	r0, 0x10[r7]
	st.w	r0, 0x14[r7]
	st.w	r0, 0x18[r7]
	st.w	r0, 0x1C[r7]

	movw	scsiptrs, r18
	ld.w	0x00[r8], r16
	st.w	r16, 0x00[r18]
	ld.w	0x04[r8], r16
	st.w	r16, 0x04[r18]
	ld.w	0x08[r8], r16
	st.w	r16, 0x08[r18]
	ld.w	0x0C[r8], r16
	st.w	r16, 0x0c[r18]
	ld.w	0x10[r8], r16
	st.w	r16, 0x10[r18]
	ld.w	0x14[r8], r16
	st.w	r16, 0x14[r18]
	ld.w	0x18[r8], r16
	st.w	r16, 0x18[r18]
	ld.w	0x1C[r8], r16
	st.w	r16, 0x1C[r18]

/* ----- Negotiate connection to CDROM (bus arbitration) ----- */

	movw	ERR_BUS_BUSY, r10
	getscsistat	r11
	andi	SCSISTAT_BSY, r11, r11
	bne	scsicmd_exit						/* return with error if already engaged */

	/* de-assert MSG + CD + IO in TARGET COMMAND register (put '0' in reg 3) */
	movscsireg_v	TARGCMD_DEASSERT, SCSIREG_TARGCMD, r16

	/* Select target device by asserting on databus as part of SELECT signal */
	movw	1, r12
	shl	r6, r12							/* shift bit by LUN # in r6      */
	ori	0x80, r12, r12						/* Ex: r12 will contain  0x84 for LUN 2 */
	movscsireg_r	r12, SCSIREG_DATA, r16				/* Place this value on the data bus */
	movscsireg_v	INITCMD_ASSERT_DATA, SCSIREG_INITCMD, r16	/* assert databus */

	delay_2800ns

	movscsireg_v	(INITCMD_ASSERT_DATA | INITCMD_ASSERT_SEL), SCSIREG_INITCMD, r16	/* now select */


	movw	TIMEOUT_LOOP, r10
1:	getscsistat	r11
	andi	SCSISTAT_BSY, r11, r11					/* wait for BSY  as repsonse to SEL */
	bne	2f
	add	-1,r10							/* countdown; if countdown finishes, */
	bne	1b							/* still need to deassert bus */

2:	movscsireg_v	INITCMD_DEASSERT, SCSIREG_INITCMD, r16		/* de-assert databus and SEL */

	ori	0x00, r10, r10
	bne	waitreq_1						/* no timeout; continue */

	movw	ERR_TIMEOUT, r10
	br	scsicmd_exit						/* return with error if timed out */

/* ----- SCSI Connection is made ----- */

/* Wait for REQ from target device; decide which phase it is accordingly */
/* COMMAND phase will always be the first phase */

waitreq_1:
	getscsistat	r17
	andi	SCSISTAT_BSY, r17, r15		/* r15 is just temp */
	be	bus_closed

/* TODO: check for reset and/or abort */

	andi	SCSISTAT_REQ, r17, r15		/* r15 is just temp */
	be	waitreq_1			/* loop until request */

	andi	(SCSISTAT_MSG | SCSISTAT_CD | SCSISTAT_IO), r17, r17	/* get SCSI phase */
	mov	r17, r15
	shr	2, r15
	movscsireg_r	r15, SCSIREG_TARGCMD, r16			/* put phase into SCSITARG_REG */

/* calculate phase-based pointers */
	mov	r7, r14
	add	r17, r14			/* phase-based pointer to size of data */

	mov	r18, r13
	add	r17, r13			/* phase-based pointer to data */

	andi	SCSISTAT_IO, r17, r15		/* check the direction of data */
	be	bytetodevice

bytefromdevice:

/* get byte of data */

	delay_2800ns
 	getscsireg     SCSIREG_DATA, r11, r16

	ld.w	0[r14], r12			/* get current size and increment */
	add	1, r12
	st.w	r12, 0[r14]

	ld.w	0[r13], r12			/* get data pointer */
	st.b	r11, 0[r12]			/* save data at current data pointer */
	add	1, r12				/* increment data pointer */
	st.w	r12, 0[r13]

	movscsireg_v	INITCMD_ASSERT_ACK, SCSIREG_INITCMD, r16	/* now assert ACK */

3:	getscsistat	r11	
	andi	SCSISTAT_REQ, r11, r11					/* wait for REQ to de-assert */
	bne	3b

	movscsireg_v	INITCMD_DEASSERT, SCSIREG_INITCMD, r16		/* de-assert ACK */

	br	waitreq_1
/* END  bytefromdevice */

bytetodevice:
	ld.w	0[r14], r12			/* get current size and increment */
	add	1, r12
	st.w	r12, 0[r14]

	ld.w	0[r13], r12			/* get data pointer */
	ld.b	0[r12], r11			/* get data byte at data pointer */
	add	1, r12				/* increment data pointer */
	st.w	r12, 0[r13]

	/* data to be sent is in r11 */

	movscsireg_r	r11, SCSIREG_DATA, r16				/* apply byte of (command) data to data bus */
	movscsireg_v	INITCMD_ASSERT_DATA, SCSIREG_INITCMD, r16	/* assert databus */

	delay_2800ns
	movscsireg_v	(INITCMD_ASSERT_DATA | INITCMD_ASSERT_ACK), SCSIREG_INITCMD, r16	/* now assert ACK */

3:	getscsistat	r11	
	andi	SCSISTAT_REQ, r11, r11					/* wait for REQ to de-assert */
	bne	3b


	movscsireg_v	INITCMD_ASSERT_DATA, SCSIREG_INITCMD, r16 	/* assert databus (de-assert ACK) */
	delay_2800ns
	movscsireg_v	INITCMD_DEASSERT, SCSIREG_INITCMD, r16		/* then, e-assert databus (and ACK) */

	br	waitreq_1
/* END  bytetodevice */

bus_closed:
	movscsireg_v	INITCMD_DEASSERT, SCSIREG_INITCMD, r16	/* De-assert initiator control signals */
	movscsireg_v	TARGCMD_DEASSERT, SCSIREG_TARGCMD, r16	/* De-assert target control signals */

	ld.w	0x0C[r8], r16		/* Obtain first byte of STATUS and put in R10 as return code */
	ld.b	0x00[r16], r10

scsicmd_exit:
	jmp	[lp]



/*------------------ OLD CODE BELOW ------------------------*/



/*
 * scsi_phase eris_scsi_get_phase(void);
 * 
 * Returns the current phase of the SCSI drive.
 */
/* scsi_phase eris_scsi_get_phase(void): one status read and a table (libgamefx; libpcfx ran a chain of up to seven compares). The table is
 * also what the inline eris_scsi_get_phase of <eris/scsi.h> reads. Index: (status >> 1) & 63 = SEL, I/O, C/D, MSG, REQ, BSY from bit 0 up. */
_eris_scsi_get_phase:
	in.h	0x602[r0], r10
	shr	1, r10
	andi	0x3F, r10, r10
	movhi	hi(_eris_scsi_phase_lut), r10, r10
	ld.b	lo(_eris_scsi_phase_lut)[r10], r10
	jmp	[lp]

	.global	_eris_scsi_phase_lut
_eris_scsi_phase_lut:
	.byte	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
	.byte	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
	.byte	2, 1, 3, 1, 4, 1, 5, 1, 8, 1, 8, 1, 6, 1, 7, 1
	.byte	2, 1, 3, 1, 4, 1, 5, 1, 8, 1, 8, 1, 6, 1, 7, 1
	.align	2

scsi_phase_status_tbl:
	.word	0 # Bus free
	.word	-1 # Select
	.word	-3 # Data Out
	.word	-2 # Data In
	.word	-1 # Command
	.word	1 # Status
	.word	-4 # Message Out
	.word	0 # Message In
	.word	0 # Illegal

/*
 * scsi_status eris_scsi_status(void);
 * 
 * Returns the current state of the SCSI drive.
 */
_eris_scsi_status:
	mov	lp, r15
	jal	_eris_scsi_get_phase
	shl	2, r10
	movea	lo(scsi_phase_status_tbl), r0, r12
	movhi	hi(scsi_phase_status_tbl), r12, r12
	add	r10, r12
	ld.w	0[r12], r10
	cmp	0, r10
	be	1f
	blt	2f

	mov	1, r13
	out.h	r13, 0x600[r0]			/* select KING reg 1 */
	out.h	r0, 0x604[r0]			/* deassert all lines */
/*	movscsireg_v	INITCMD_DEASSERT, SCSIREG_INITCMD, r16 */

	/* All four handshake waits below are bounded now: a drive that drops
	 * off the bus (or wedges) mid-STATUS must not hang the machine. */
	movw	TIMEOUT_LOOP, r16
3:	in.h	0x602[r0], r11
/* 3:	getscsistat     r11     */
	andi	0x40, r11, r12			/* BSY dropped -> bus free */
	be	.Lst_fail_early
	andi	0x20, r11, r11			/* wait for assertion of REQ */
	bne	3f
	add	-1, r16
	bne	3b
	br	.Lst_fail_early			/* timeout before status byte */
3:
	in.h	0x602[r0], r11
	andi	0x7E, r11, r11
	movea	0x6C, r0, r12			/* BSY REQ C/D I/O: STATUS */
	cmp	r12, r11
	bne	.Lst_fail_early
	out.h	r0, 0x600[r0]
	in.h	0x604[r0], r10			/* read DATA lines */
/* 	getscsireg     SCSIREG_DATA, r10, r16     */
	andi	0xFF, r10, r10			/* complete target status byte */

	movea	0x10, r0, r14
	out.h	r13, 0x600[r0]			/* select KING reg 1 */
	out.h	r14, 0x604[r0]			/* assert ACK */
/*	movscsireg_v	INITCMD_ASSERT_ACK, SCSIREG_INITCMD, r16 */

	movw	TIMEOUT_LOOP, r16
3:	in.h	0x602[r0], r11
/* 3:	getscsistat     r11     */
	andi	0x20, r11, r11			/* wait for de-assertion of REQ */
	be	3f
	add	-1, r16
	bne	3b
	br	.Lst_fail_late			/* incomplete handshake */
3:
	out.h	r13, 0x600[r0]			/* select KING reg 1 */
	out.h	r0, 0x604[r0]			/* de-assert ACK */
/*	movscsireg_v	INITCMD_DEASSERT, SCSIREG_INITCMD, r16 */

	movw	TIMEOUT_LOOP, r16
3:	in.h	0x602[r0], r11
/* 3:	getscsistat     r11     */
	andi	0x40, r11, r12			/* BSY dropped -> bus free */
	be	.Lst_fail_late
	andi	0x20, r11, r11			/* wait for assertion of REQ */
	bne	3f
	add	-1, r16
	bne	3b
	br	.Lst_fail_late			/* timeout before message byte */
3:
	out.h	r13, 0x600[r0]			/* select KING reg 1 */
	/* SCDEV 2.3: only MESSAGE IN / COMMAND COMPLETE (00h) is supported. */
	in.h	0x602[r0], r11
	andi	0x7E, r11, r11
	movea	0x7C, r0, r12
	cmp	r12, r11
	bne	.Lst_fail_late
	out.h	r0, 0x600[r0]
	in.h	0x604[r0], r12
	andi	0xFF, r12, r12
	out.h	r13, 0x600[r0]
	out.h	r14, 0x604[r0]			/* ACK message */
/*	movscsireg_v	INITCMD_ASSERT_ACK, SCSIREG_INITCMD, r16 */

	movw	TIMEOUT_LOOP, r16
3:	in.h	0x602[r0], r11
/* 3:	getscsistat     r11     */
	andi	0x20, r11, r11			/* wait for de-assertion of REQ */
	be	3f
	add	-1, r16
	bne	3b
	br	.Lst_fail_late			/* timeout after message byte ACK */
3:
	out.h	r13, 0x600[r0]			/* select KING reg 1 */
	out.h	r0, 0x604[r0]			/* deassert all lines */
/*	movscsireg_v	INITCMD_DEASSERT, SCSIREG_INITCMD, r16 */
	cmp	0, r12
	bne	.Lst_fail_late
	movw	TIMEOUT_LOOP, r16
3:	in.h	0x602[r0], r11
	andi	0x42, r11, r11			/* BSY | SEL */
	be	2f
	add	-1, r16
	bne	3b
	br	.Lst_fail_late
2:
	mov	r15, lp
	jmp	[lp]

	/* An incomplete status/message handshake invalidates even a GOOD byte. */
.Lst_fail_early:
.Lst_fail_late:
	out.h	r13, 0x600[r0]
	out.h	r0, 0x604[r0]
	mov	-6, r10
	mov	r15, lp
	jmp	[lp]

1:
	mov	-5, r10
	mov	r15, lp
	jmp	[lp]


/*
 * u32 eris_scsi_data_in(u8 *buf, u32 maxlen);
 *
 * Read Data from the SCSI drive: up to maxlen bytes, while the drive stays in DATA IN.
 * Returns the bytes read; fewer than maxlen when the drive left DATA IN, dropped off the bus or gave no REQ in time.
 *
 * libgamefx: the loop every CPU-PIO load runs, rewritten for speed (pcfx/libgamefx/README.md has the numbers). libpcfx called
 * eris_scsi_get_phase (a call and a chain of compares) for every byte and selected KING register 1 twice a byte. Here one status read
 * answers both "REQ?" and "still DATA IN?" (BSY, REQ and I/O set, SEL, C/D and MSG clear: (status & 0x7E) == 0x64; the target sets the
 * phase lines before it raises REQ), register 1 is selected once a byte (ACK on, then off with the selection kept), the byte is stored
 * while the drive takes ACK, and no conditional branch follows a flag-writing instruction (the V810 holds such a branch 2 clocks).
 * The drive itself raises REQ ~2.5 us after ACK falls (a console's PIO, pcfxemu's fit); the loop keeps the rest of a byte's time short.
 * The timeouts are libpcfx's: CD_DATA_TIMEOUT waiting for a byte (a drive retrying a marginal sector stalls for seconds), TIMEOUT_LOOP
 * waiting for REQ to fall after ACK.
 */
_eris_scsi_data_in:
	mov	r6, r14				/* the start: the count is the pointer's distance from it */
	movea	0x7E, r0, r13			/* BSY, REQ, MSG, C/D, I/O, SEL */
	movea	0x64, r0, r12			/* BSY | REQ | I/O: DATA IN, a byte offered */
	mov	1, r15				/* KING register 1: initiator command */
	movea	0x10, r0, r18			/* ACK */
	cmp	0, r7
	be	.Ldin_exit
.Ldin_wait:
	movhi	hi(CD_DATA_TIMEOUT), r0, r16
.Ldin_poll:
	in.h	0x602[r0], r11
	and	r13, r11
	cmp	r12, r11
	mov	r0, r0				/* (no flag-use stall on the branch) */
	be	.Ldin_byte
	andi	0x20, r11, r17			/* REQ up in another phase: the data is over */
	mov	r0, r0
	bne	.Ldin_exit
	andi	0x40, r11, r17			/* BSY gone: bus free, no data coming */
	mov	r0, r0
	be	.Ldin_exit
	add	-1, r16
	mov	r0, r0
	bne	.Ldin_poll
	br	.Ldin_exit			/* no byte in time: fail visibly, don't spin */
.Ldin_byte:
	out.h	r0, 0x600[r0]			/* KING register 0: the SCSI data bus */
	in.h	0x604[r0], r10
	out.h	r15, 0x600[r0]			/* KING register 1 */
	out.h	r18, 0x604[r0]			/* ACK */
	movhi	hi(TIMEOUT_LOOP), r0, r16
.Ldin_ack:
	in.h	0x602[r0], r11
	andi	0x20, r11, r11			/* REQ low: the drive saw ACK */
	st.b	r10, 0[r6]			/* (the byte goes to RAM meanwhile; again if this loop goes round) */
	be	.Ldin_acked
	add	-1, r16
	mov	r0, r0
	bne	.Ldin_ack
	out.h	r0, 0x604[r0]			/* timeout: drop ACK, fail visibly */
	br	.Ldin_exit
.Ldin_acked:
	out.h	r0, 0x604[r0]			/* ACK off (register 1 is still selected) */
	add	1, r6
	add	-1, r7
	movhi	hi(CD_DATA_TIMEOUT), r0, r16
	bne	.Ldin_poll
	/* every byte asked for is in: wait (bounded) for the drive's next REQ (a byte more, or STATUS) or BUS FREE, as libpcfx's loop did.
	 * A caller that looks at the phase next (eris_scsi_eat_data_in, a status wait) then sees where the drive went, not the DATA IN
	 * lines a console's drive keeps for some microseconds after the last ACK (see eris_scsi_eat_data_in) */
.Ldin_settle:
	in.h	0x602[r0], r11
	andi	0x20, r11, r17			/* REQ up */
	bne	.Ldin_exit
	andi	0x40, r11, r17			/* BSY gone */
	be	.Ldin_exit
	add	-1, r16
	bne	.Ldin_settle
.Ldin_exit:
	mov	r6, r10
	sub	r14, r10
	jmp	[lp]

/*
 * u32 eris_scsi_data_out(u8 *buf, u32 len);
 *
 * Write data to the SCSI drive: buf[0] .. buf[len - 1], one byte per REQ, while the drive stays in DATA OUT.
 * Returns the bytes sent.
 *
 * libgamefx fix: libpcfx's loop entered at its phase check and stepped the pointer before the first byte went out, so it sent buf[1] ..
 * buf[len - 1] and left the drive waiting for its last byte (a MODE SELECT parameter list never completed). Its REQ waits had no bound either.
 * Per byte: REQ in DATA OUT, the byte on the data register, ACK with the data asserted (register 1 = 0x11), REQ low, ACK off.
 */
_eris_scsi_data_out:
	mov	r6, r14				/* the start: the count is the pointer's distance from it */
	mov	3, r11
	out.h	r11, 0x600[r0]			/* register 3 (target command): DATA OUT expected, all lines low */
	out.h	r0, 0x604[r0]
	movea	0x7E, r0, r16			/* the phase lines and REQ / BSY */
	movea	0x60, r0, r13			/* BSY | REQ, no MSG, C/D, I/O: DATA OUT and a byte asked for */
	mov	1, r12
	movea	0x11, r0, r15			/* ACK | assert data bus */
.Ldout_next:
	cmp	0, r7
	be	.Ldout_exit
	movhi	hi(TIMEOUT_LOOP), r0, r17
1:	in.h	0x602[r0], r11
	and	r16, r11
	cmp	r13, r11
	mov	r0, r0				/* (no flag-use stall on the branch) */
	be	2f
	add	-1, r17
	bne	1b
	br	.Ldout_exit			/* no REQ: the drive left DATA OUT or stopped */
2:	ld.b	0[r6], r11
	out.h	r0, 0x600[r0]			/* register 0: the data bus */
	out.h	r11, 0x604[r0]
	out.h	r12, 0x600[r0]			/* register 1: initiator command */
	out.h	r15, 0x604[r0]			/* ACK, data asserted */
	movhi	hi(TIMEOUT_LOOP), r0, r17
3:	in.h	0x602[r0], r11
	andi	0x20, r11, r11			/* REQ low: the drive took the byte */
	mov	r0, r0				/* (no flag-use stall on the branch) */
	be	4f
	add	-1, r17
	bne	3b
	out.h	r0, 0x604[r0]			/* timeout: release the bus */
	br	.Ldout_exit
4:	out.h	r0, 0x604[r0]			/* ACK off (register 1 still selected) */
	add	1, r6
	add	-1, r7
	br	.Ldout_next
.Ldout_exit:
	mov	1, r11
	out.h	r11, 0x600[r0]
	out.h	r0, 0x604[r0]			/* every initiator line off */
	mov	r6, r10
	sub	r14, r10
	jmp	[lp]

/*
 * void eris_scsi_begin_dma(u32 kram_addr, u32 size);
 * void eris_scsi_begin_dma_int(u32 kram_addr, u32 size);
 *
 * Arm the KING SCSI->KRAM DMA engine.  This follows C6272_2 3.3.4 steps
 * 2..7 literally, and matches the retail Hudson driver, whose two arm
 * routines are byte-identical across the four commercial discs traced in
 * docs/RETAIL_SCSI_TRACE.md:
 *
 *   read REG.0B   step 8's mandated clear of a stale DMA END / -IRQ latch
 *                 ("Read this register before starting the next DMA
 *                 transfer").  Retail does this FIRST in both arm routines
 *                 and discards the value; libpcfx used to skip it entirely.
 *   REG.03 = 1    step 2: target command = I/O, i.e. DATA IN
 *   REG.01 = 0    deassert every initiator line before the engine takes the
 *                 bus (retail 0x1211CE; not called out by the manual)
 *   REG.09 = addr step 3: destination KRAM word address.  Per the register
 *                 figure this carries D17 = A/B bank, D16 = A16 and
 *                 D15..D0 = KA15..KA0 -- there is NO A17, and the engine's
 *                 page comes from REG.0F SCP.  A flat word address above
 *                 0x1FFFF therefore does not name what the CPU KRAM cursor
 *                 would name; see finding 1 in docs/CD_DMA_MATRIX_RESULTS.md.
 *   REG.0A = size step 4: transfer byte count.  The manual gives its valid
 *                 range as 2..128K bytes -- the register is a 17-bit even
 *                 counter -- so 0 is NOT a documented arming value and a
 *                 single arm can never cover more than 128K.
 *                 BUT: on silicon count-0 is the only shape yet observed
 *                 delivering data at all, and an exact count delivered
 *                 nothing (CD_DMA_MATRIX_RESULTS.md finding 2).  Whether
 *                 REG.0A wants the byte count as written is now an open
 *                 question -- its figure labels D15..D1 as A14..A0.
 *   REG.02 = 2    step 5: DMA mode
 *   REG.0B = 1|3  step 6: EN, plus INT for the _int variant
 *   REG.07 dummy  step 7: this write is what actually starts the transfer
 *
 * _int also arms the DMA-completion interrupt.  Per step 8 the DMA END bit
 * only rises when INT is set, so any END-polled completion (see
 * eris_scsi_dma_end) MUST use this variant.  A caller that means to poll
 * rather than take the interrupt should keep the SCSI level masked at the
 * interrupt controller (irq_set_mask); KING still raises -IRQ.
 *
 * NOTE ON SOURCES: the step numbers above are from the FULL translation of
 * C6272_2 (examples/034_king_rotate_bisect/docs/C6272_English_Markdown/
 * C6272_2_English.md), which quotes 3.3.4 as nine steps.  DEVICE_EN's
 * C6272_2/C6272_2.md is a CONDENSED summary that compresses the same
 * procedure to six steps and drops the DMA END and Sequential-DMA text
 * entirely.  Do not read a gap in the condensed file as an absence.
 *
 * kram_addr = Address in KRAM to DMA to.
 * size      = How many bytes to transfer (must be a multiple of 2).
 */
_eris_scsi_begin_dma:
	mov	DMACTRL_EN, r13
	br	1f
_eris_scsi_begin_dma_int:
	mov	DMACTRL_EN | DMACTRL_INT, r13
1:
	mov	KINGREG_DMACTRL, r10
	out.h	r10, KING_reg[r0]
	in.h	KING_data[r0], r11	/* discarded: clears stale END / -IRQ */

	mov	SCSIREG_TARGCMD, r10
	mov	TARGCMD_IO, r11
	out.h	r10, KING_reg[r0]
	out.h	r11, KING_data[r0]

	mov	SCSIREG_INITCMD, r10
	out.h	r10, KING_reg[r0]
	out.h	r0, KING_data[r0]

	mov	KINGREG_DMAADDR, r10
	out.h	r10, KING_reg[r0]
	out.w	r6, KING_data[r0]

	mov	KINGREG_DMACOUNT, r10
	out.h	r10, KING_reg[r0]
	out.w	r7, KING_data[r0]

	mov	SCSIREG_MODE, r10
	mov	MODE_DMA, r11
	out.h	r10, KING_reg[r0]
	out.h	r11, KING_data[r0]

	mov	KINGREG_DMACTRL, r10
	out.h	r10, KING_reg[r0]
	out.h	r13, KING_data[r0]

	mov	SCSIREG_STARTDMA, r10
	out.h	r10, KING_reg[r0]
	out.h	r0, KING_data[r0]

	jmp	[lp]

/*
 * int eris_scsi_dma_end(void);
 *
 * Sample REG.0B (SCSI DMA monitor) and return its DMA END bit (D0).
 *
 * Per C6272_2 3.3.4 step 8 this bit is raised on byte-count exhaustion only
 * when the transfer was armed with INT (eris_scsi_begin_dma_int), and the
 * act of reading the register clears END and the -IRQ it asserted -- which
 * is the same read step 8 demands before the next arm.  So one call both
 * samples the completion and consumes it.
 *
 * UNCONFIRMED ON SILICON, and the only evidence so far is negative: every
 * CD-DMA matrix cell that retired chunks on this bit wedged in DATA IN
 * (docs/CD_DMA_MATRIX_RESULTS.md rows 6/7/10).  Keep such loops bounded.
 *
 * This is deliberately not eris_scsi_check_dma()'s inverse: that function
 * reports "still running" from the very same bit, which is only coherent if
 * D0 reads back as EN rather than END.  The register figure says END, and
 * no retail driver polls the bit at all (RETAIL_SCSI_TRACE.md Q3) -- they
 * read it purely as the pre-arm clear.  Keep END-polled loops bounded and
 * keep a phase-based fallback behind them.
 */
_eris_scsi_dma_end:
	mov	KINGREG_DMACTRL, r11
	out.h	r11, KING_reg[r0]
	in.h	KING_data[r0], r10
	andi	1, r10, r10
	jmp	[lp]

/*
 * void eris_scsi_seq_dma_next(void);
 *
 * The Sequential-DMA handshake of C6272_2 3.3.4 step 9B, run between two
 * count-bounded chunks of ONE still-open DATA IN phase (that is, whenever
 * the byte count given to the target exceeds the count programmed into
 * REG.0A for this chunk):
 *
 *      REG.02: S.DMA = 1   (DMA still 1  -> writes 3)
 *      REG.02: DMA   = 0   (S.DMA still 1 -> writes 1)
 *      REG.02: S.DMA = 0   (              -> writes 0)
 *
 * Per the manual this is what "allows some status/message reception, target
 * reselection, and command issuance operations to be omitted" -- i.e. it is
 * the mechanism that lets a single READ(10) be drained by many DMA arms.
 * The retail driver performs exactly this three-write walk in its DMA-end
 * teardown (RETAIL_SCSI_TRACE.md 6), which is what identifies its otherwise
 * unexplained "MODE 3, 1, 0" sequence.
 *
 * REFUTED AS AN INTER-CHUNK HANDSHAKE on real silicon: every CD-DMA matrix
 * cell built on this wedged in DATA IN (docs/CD_DMA_MATRIX_RESULTS.md rows
 * 6/7/10).  Note that retail only ever runs the walk at TEARDOWN; step 9B's
 * inter-chunk use is the manual's, not retail's.
 *
 * Each value gets its own register select.  The retail copy selects REG.02
 * once and writes three times, which only works if the select latches
 * across consecutive data writes -- plausible, but nowhere documented, and
 * re-selecting costs two extra I/O writes per chunk.
 *
 * The caller then re-arms with eris_scsi_begin_dma*(), redoing steps 2..7
 * as step 9B's "execute step 3 and subsequent steps" requires.  Do NOT use
 * eris_scsi_pause_dma() for this: it drops MODE straight to 0 and also
 * clears REG.03, abandoning the DATA IN target command mid-phase.
 */
_eris_scsi_seq_dma_next:
	mov	SCSIREG_MODE, r10
	mov	MODE_SDMA | MODE_DMA, r11
	out.h	r10, KING_reg[r0]
	out.h	r11, KING_data[r0]

	mov	MODE_SDMA, r11
	out.h	r10, KING_reg[r0]
	out.h	r11, KING_data[r0]

	out.h	r10, KING_reg[r0]
	out.h	r0, KING_data[r0]

	jmp	[lp]

/*
 * int eris_scsi_check_dma(void);
 *
 * Check if a DMA is in progress.
 *
 * Return = 1 if a DMA is in progress, 0 if not.
 */
_eris_scsi_check_dma:
	mov	11, r11
	out.h	r11, 0x600[r0]
	add	-1, r11
	in.h	0x604[r0], r10
	andi	1, r10, r10
	bne	1f

	out.h	r11, 0x600[r0]
	in.w	0x604[r0], r10
	cmp	0, r10
	setf	nz, r10
1:
	jmp	[lp]

/*
 * void eris_scsi_pause_dma(void);
 *
 * Disarm the KING SCSI-DMA engine between the count-bounded chunks of one
 * still-ongoing DATA IN transfer, WITHOUT draining the bytes still in
 * flight (unlike eris_scsi_finish_dma, whose trailing eat_data_in would
 * consume data that belongs to the next chunk).
 *
 * This is the reg-2 DMA-mode-bit 1->0 toggle between re-arms.  Two reasons
 * it must exist:
 *  - It matches the retail-title chunked-DMA shape (Team Innocent/Makeruna
 *    continuously re-arm count-bounded chunks mid-transfer; under pcfxemu
 *    they do NOT wedge, while a bare begin_dma re-arm does -- see below).
 *  - pcfxemu's KING pseudo-DMA pump latches a byte into its DRQ/data_cache
 *    hold register if the drive raises REQ while the DMA-status bit is
 *    clear (the window between one chunk retiring and the next arm), and
 *    ONLY a reg-2 DMA-mode 1->0 transition clears that latch.  A re-arm
 *    that skips the toggle leaves DRQ set and the re-armed pump can then
 *    never take another byte: the transfer wedges permanently (this was
 *    the root cause of eris_cd_read_dma()'s "mysteriously slow" chunked
 *    reads -- they were losing a per-chunk-boundary race and dying into
 *    the multi-second retry/reset mill).
 */
_eris_scsi_pause_dma:
	/* Disarm REG.0B here too.  Retail's INTER-CHUNK teardown is the same
	 * "REG.0B = 0, then REG.02 3/1/0" as its final one (RETAIL_SCSI_TRACE.md
	 * 6 and the summary table's teardown row), and eris_cd_read_dma() -- the
	 * CD -> RAM bounce every WAD read goes through -- ends its chunk loop on
	 * THIS function, not on finish_dma.  Without the clear, that path left
	 * the engine armed for the rest of the session exactly the way
	 * finish_dma did.  The MODE/REG.03 writes below are deliberately left
	 * as they are: this shape is what currently moves data on this console,
	 * and begin_dma re-arms REG.0B on the next chunk anyway. */
	mov	11, r13
	out.h	r13, 0x600[r0]
	out.h	r0, 0x604[r0]		/* REG.0B: EN = 0 */

	mov	2, r13
	out.h	r13, 0x600[r0]
	add	1, r13
	out.h	r0, 0x604[r0]
	out.h	r13, 0x600[r0]
	add	-2, r13
	out.h	r0, 0x604[r0]

	jmp	[lp]

/*
 * void eris_scsi_finish_dma(void);
 *
 * Finish a DMA from the SCSI drive.
 */
_eris_scsi_finish_dma:
	/* DISARM THE DMA ENGINE FIRST.  This used to write only REG.02 and
	 * REG.03, leaving REG.0B holding the EN bit begin_dma set -- so after
	 * every CD read the KING SCSI-DMA engine stayed armed for the rest of
	 * the session, and every later non-DMA command (CD-DA D8/D9/DA above
	 * all) had to share the bus with an engine still willing to drive the
	 * REQ/ACK handshake.  That is why CD-DA played from the BIOS's own
	 * audio player on the very same disc but not from this program: the
	 * BIOS player never runs a DMA, so it never arms REG.0B.
	 *
	 * Retail clears it: docs/RETAIL_SCSI_TRACE.md 6, sync teardown at
	 * 0x121548 -- "REG.0B = 0, then REG.02 written 3, 1, 0".  The MODE walk
	 * is the same 3 -> 1 -> 0 the IRQ-path handler at 0x1214CC performs,
	 * and it is C6272_2 3.3.4's S.DMA release: set S.DMA with DMA still
	 * high, drop DMA, then drop S.DMA.  Writing MODE straight to 0 (what
	 * this did) skips the release entirely. */
	mov	11, r13			/* REG.0B: SCSI DMA control */
	out.h	r13, 0x600[r0]
	out.h	r0, 0x604[r0]		/* EN = 0: disarm */

	mov	2, r13			/* REG.02: 5380 MODE */
	mov	3, r12			/* S.DMA | DMA */
	out.h	r13, 0x600[r0]
	out.h	r12, 0x604[r0]
	add	-2, r12			/* 1 = S.DMA only */
	out.h	r13, 0x600[r0]
	out.h	r12, 0x604[r0]
	out.h	r13, 0x600[r0]
	out.h	r0, 0x604[r0]		/* 0 */

	add	1, r13			/* REG.03: target command */
	out.h	r13, 0x600[r0]
	out.h	r0, 0x604[r0]		/* de-assert MSG + CD + IO */

	jr	eris_scsi_eat_data_in

/*
 * void eris_scsi_abort(void);
 *
 * Abort the current SCSI operation.
 */
_eris_scsi_abort:
	mov	1, r10
	out.h	r0, 0x600[r0]			/* KING register 0 (data) */
	out.h	r0, 0x604[r0]			/* send '0' data (does nothing without assert DATA BUS) */

	out.h	r0, 0x600[r0]			/* KING register 0 (data) */
	out.h	r10, 0x604[r0]			/* send '1' data (does nothing without assert DATA BUS) */
	add	1, r10

	out.h	r0, 0x600[r0]			/* KING register 0 (data) */
	out.h	r10, 0x604[r0]			/* send '2' data (does nothing without assert DATA BUS) */
	add	1, r10

	out.h	r0, 0x600[r0]			/* KING register 0 (data) */
	out.h	r10, 0x604[r0]			/* send '3' data (does nothing without assert DATA BUS) */
	add	3, r10

	out.h	r0, 0x600[r0]			/* KING register 0 (data) */
	out.h	r10, 0x604[r0]			/* send '6' data */
	add	-5, r10

	out.h	r10, 0x600[r0]			/* KING register 1 */
	out.h	r10, 0x604[r0]			/* assert DATA BUS */

	out.h	r10, 0x600[r0]			/* KING register 1 */
	add	2, r10
	out.h	r10, 0x604[r0]			/* assert data bus and ATN */
	jmp	[lp]





/*
 * int eris_scsi_command(u8 *cdb, u32 len);
 *
 * Send a command to the SCSI drive.
 *
 * cdb = Command bytes.
 * len = Length of the command data.
 */
_eris_scsi_command:
	mov	lp, r15				/* save return address for later */

	/* Wait (bounded) for BUS FREE (no BSY, no SEL) before selecting. After the message byte of the previous command
	 * the drive takes a while to let go of BSY on a console (pcfxemu: at once). A selection started inside that tail
	 * saw the old BSY as the answer, dropped SEL, then met BUS FREE and failed: the SCSI test disc's B08 (eris_cd_read
	 * 2 KB x32, back to back) failed on a console, while every test whose commands wait for BUS FREE passed.
	 * (liberis had this wait commented out; libpcfx's scsi_command returns ERR_BUS_BUSY instead.) Never select on top of a pending reply. */
	movw	TIMEOUT_LOOP, r16
1:	in.h	0x602[r0], r11
	andi	0x42, r11, r11			/* BSY | SEL */
	be	2f
	add	-1, r16
	bne	1b
	movw	ERR_BUS_BUSY, r10
	mov	r15, lp
	jmp	[lp]
2:	delay_2800ns				/* bus free + bus settle delay before arbitration */
3:
	mov	0, r14				/* r14 = 0    */
	mov	1, r13				/* r13 = 1    */
	movea	0x84, r0, r12			/* r12 = 0x84 */
	mov	3, r11				/* r11 = 3    */
	mov	r0, r10				/* r10 = 0    */

/* First, negotiate connection to CDROM (bus arbitration) */

	out.h	r11, 0x600[r0]			/* select KING reg 3 (target command) */
	out.h	r0, 0x604[r0]			/* reg <- 0 (de-assert MSG + CD + IO) */

	out.h	r0, 0x600[r0]			/* select KING reg 0 (input/output data) */
	add	2, r11				/* r11 now = 5 */
	out.h	r12, 0x604[r0]			/* reg <- 0x84 (initiator = 7, target = 2) */


	out.h	r13, 0x600[r0]			/* select KING reg 1 */
	out.h	r13, 0x604[r0]			/* reg <- 1 (ASSERT DATA BUS) */

	delay_2800ns

	out.h	r13, 0x600[r0]			/* select KING reg 1 */
	out.h	r11, 0x604[r0]			/* reg <- 5 (set SEL and ASSERT DATA BUS) */


/*1:	jal	_eris_scsi_get_phase*/		/* wait as long as BUS FREE status */
/*	be	1b */

	movw	TIMEOUT_LOOP, r16
1:	in.h	0x602[r0], r11			/* read status */
	andi	0x40, r11, r11			/* wait for BSY */
	bne	1f
	add	-1, r16
	bne	1b
	br	.Lcmd_fail			/* selection timeout - no target */
1:

/*	scsi_delay */

	out.h	r13, 0x600[r0]			/* select KING reg 1 */
	out.h	r0, 0x604[r0]			/* reg <- 0 (de-assert data bus and SEL) */

/*	scsi_delay */

	movw	TIMEOUT_LOOP, r16
1:	jal	_eris_scsi_get_phase
	cmp	4, r10 # command		/* wait until COMMAND phase */
	be	1f
	cmp	0, r10				/* target dropped BSY -> bus free */
	be	.Lcmd_fail
	add	-1, r16
	bne	1b
	br	.Lcmd_fail			/* never reached COMMAND phase */
1:

	mov	3, r11
	mov	2, r10
	out.h	r11, 0x600[r0]			/* select KING reg 3 */
	out.h	r10, 0x604[r0]			/* reg <- 2 (ASSERT CD) */

	movw	TIMEOUT_LOOP, r16
1:	in.h	0x602[r0], r11			/* read status */
	andi	0x20, r11, r11			/* wait for REQ */
	bne	1f
	add	-1, r16
	bne	1b
	br	.Lcmd_fail			/* target never asserted REQ */
1:

	br	2f				/* jump ahead so you can jump back at command phase*/
1:
	mov	1, r10
	cmp	r14, r7
	bnh	.Lcmd_fail			/* never pad an unexpected extra command request */
	ld.b	0[r6], r11
	add	1, r6
	add	1, r14
	movea	0x11, r0, r12
	out.h	r0, 0x600[r0]			/* select KING reg 0 */
	out.h	r11, 0x604[r0]			/* apply this byte of command to data bus */

	out.h	r10, 0x600[r0]			/* select KING reg 1 */
	out.h	r10, 0x604[r0]			/* reg <- 1 (ASSERT DATA BUS) */

	out.h	r10, 0x600[r0]			/* select KING reg 1 */
	out.h	r12, 0x604[r0]			/* reg <- 0x11 (ASSERT ACK + DATA BUS) */

	movw	TIMEOUT_LOOP, r16
3:	in.h	0x602[r0], r11
	andi	0x20, r11, r11			/* wait for REQ to finish */
	be	3f
	add	-1, r16
	bne	3b
	br	.Lcmd_fail			/* REQ stuck asserted */
3:

	out.h	r10, 0x600[r0]			/* select KING reg 1 */
	out.h	r0, 0x604[r0]			/* release ACK and data before target drives the reply */

	/* The wait for the next REQ is the long one: after the final CDB
	 * byte the drive may seek / retry a marginal sector for seconds
	 * before asserting REQ for the next phase.  Use the long timeout,
	 * and reject a disconnect (SCDEV 2.3). */
	movw	CD_DATA_TIMEOUT, r16
3:	in.h	0x602[r0], r11
	andi	0x40, r11, r12			/* BSY dropped -> bus free */
	be	.Lcmd_fail
	andi	0x20, r11, r11			/* wait for REQ */
	bne	2f
	add	-1, r16
	bne	3b
	br	.Lcmd_fail			/* drive wedged after CDB byte */

2:	jal	_eris_scsi_get_phase
	cmp	4, r10				/* command */
	be	1b

	/* NOOO ! There is still data (like STATUS) to fetch !!! */
	/* Don't collapse the connection yet !!! */

.Lcmd_done:
	mov	1, r11
	mov	3, r10
	out.h	r11, 0x600[r0]			/* select KING reg 1 */
	out.h	r0, 0x604[r0]			/* reg <- 0 (de-assert control signals) */

	out.h	r10, 0x600[r0]			/* select KING reg 3 */
	out.h	r0, 0x604[r0]			/* reg <- 0 (de-assert MSG + CD + IO) */

	mov	r14, r10
	mov	r15, lp
	jmp	[lp]

	/* A handshake wedged or the target vanished: release every initiator
	 * line so the bus isn't left half-driven, and return ERR_TIMEOUT so
	 * the caller can abort/reset and retry instead of hanging forever. */
.Lcmd_fail:
	mov	1, r11
	out.h	r11, 0x600[r0]			/* select KING reg 1 */
	out.h	r0, 0x604[r0]			/* de-assert control signals */

	mov	3, r11
	out.h	r11, 0x600[r0]			/* select KING reg 3 */
	out.h	r0, 0x604[r0]			/* de-assert MSG + CD + IO */

	movw	ERR_TIMEOUT, r10
	mov	r15, lp
	jmp	[lp]

_eris_scsi_eat_data_in:		/* C-callable alias (v810-gcc prepends '_') */
eris_scsi_eat_data_in:

	/* Discard what the drive still sends in DATA IN, a byte at a time, then return with the bus in the phase after it (or free).
	 *
	 * libgamefx fix (2026-12-03): a byte is ACKed only while the drive offers one: REQ up, and the phase read while REQ is up. libpcfx's
	 * loop entered at its phase check and ACKed at once when the lines said DATA IN, REQ or not. Callers reach it right after a transfer's
	 * last byte (eris_cd_read, the Hudson read, the game's drains), and a drive on a console changes its phase lines some microseconds after
	 * that byte's ACK goes (pcfxemu: at once). The old loop then put ACK on the bus with no REQ, inside the drive's change to STATUS, which
	 * can take the status byte as acknowledged: the bus sits in MESSAGE IN, every later wait for STATUS or BUS FREE times out and every later
	 * selection fails. libpcfx's eris_scsi_data_in hid this by returning only once REQ was up again (the 2026-12-01 build that booted on a
	 * console); libgamefx's faster loops return at the last byte.
	 *
	 * The return address goes on the STACK, not in r20 (callee-saved in the v810 GCC ABI: stashing lp there corrupted the caller's locals,
	 * the reason the DOOM PC-FX port needed its pcfx_cd_safe.S wrappers). */
	add	-4, sp
	st.w	lp, 0[sp]
	mov	1, r13
	movea	0x10, r0, r14
.Leat_next:
	movw	CD_DATA_TIMEOUT, r16		/* bounded: a drive retrying a marginal sector stalls for seconds */
3:	in.h	0x602[r0], r11
	andi	0x40, r11, r12			/* BSY dropped: bus free */
	be	.Leat_exit
	andi	0x20, r11, r11			/* REQ: the drive offers a byte (data, status or message) */
	bne	2f
	add	-1, r16
	bne	3b
	br	.Leat_exit			/* timeout */
2:	jal	_eris_scsi_get_phase		/* the phase, read while REQ is up */
	cmp	3, r10				/* DATA IN */
	bne	.Leat_exit			/* STATUS (or anything else): the caller's */
	out.h	r13, 0x600[r0]			/* select KING reg 1 */
	out.h	r14, 0x604[r0]			/* ACK */
	movw	TIMEOUT_LOOP, r16
3:	in.h	0x602[r0], r11
	andi	0x20, r11, r11			/* REQ low: the drive saw ACK */
	be	3f
	add	-1, r16
	bne	3b
	br	.Leat_drop_ack			/* timeout - drop ACK and bail out */
3:	out.h	r13, 0x600[r0]			/* select KING reg 1 */
	out.h	r0, 0x604[r0]			/* ACK off */
	br	.Leat_next

.Leat_exit:
	ld.w	0[sp], lp
	add	4, sp
	jmp	[lp]

.Leat_drop_ack:
	out.h	r13, 0x600[r0]			/* select KING reg 1 */
	out.h	r0, 0x604[r0]			/* de-assert ACK */
	br	.Leat_exit

/*****************************************************************************
 * u32 eris_scsi_pseudo_loop(u8 *buf, u32 n)                                 *
 *                                                                           *
 * The retail Hudson driver's CPU read (Queen of Queens 0x4656, Makeruna     *
 * 0x12105A): with KING REG.05 selected, while the bus is in DATA IN, poll   *
 * REG.05 D6 (DRQ) and take the byte from port 0x606, whose read ACKs it (the*
 * 5380's DMA-mode handshake). The caller sets TCR = I/O, ICR = 0, MODE = DMA,*
 * REG.0B = 0 and writes REG.07 first, and puts MODE and TCR back after:     *
 * eris_scsi_data_in_pseudo (cd.c) does both. On a console this loop moved   *
 * 268 KB/s for one 256 KB read and 291 KB/s streaming 2 MB, against 237 and *
 * 250 for eris_scsi_data_in, and passed with a line-rate timer IRQ writing  *
 * KING registers (SCSI test disc B05, H03, G06, F03; 2026-12-03).           *
 * Returns the bytes stored: fewer than n when the drive left DATA IN or gave *
 * no byte for 0x600000 polls (a drive retrying a marginal sector stalls).   *
 *****************************************************************************/
	.global	_eris_scsi_pseudo_loop
	.balign	4
_eris_scsi_pseudo_loop:
	mov	r6, r14
	mov	5, r10
	out.h	r10, 0x600[r0]			/* REG.05: bus & status, D6 = DRQ */
	movhi	0x60, r0, r13
	movea	0x5C, r0, r15			/* BSY, MSG, C/D, I/O */
	movea	0x44, r0, r16			/* DATA IN */
	cmp	0, r7
	be	.Lps_exit
.Lps_poll:
	in.h	0x602[r0], r11
	and	r15, r11
	cmp	r16, r11
	bne	.Lps_exit			/* the drive left DATA IN */
	in.h	0x604[r0], r12
	andi	0x40, r12, r12			/* DRQ */
	bne	.Lps_byte
	add	-1, r13
	bne	.Lps_poll
	br	.Lps_exit
.Lps_byte:
	in.h	0x606[r0], r10			/* the byte; the read ACKs it */
	st.b	r10, 0[r6]
	add	1, r6
	movhi	0x60, r0, r13
	add	-1, r7
	bne	.Lps_poll
.Lps_exit:
	mov	r6, r10
	sub	r14, r10
	jmp	[lp]
