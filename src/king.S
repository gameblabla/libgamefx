/*
        libpcfx -- A set of libraries for controlling the NEC PC-FX
                   Based on liberis by Alex Marshall

Copyright (C) 2011              Alex Marshall "trap15" <trap15@raidenii.net>
      and (C) 2024              Dave Shadoff  <GitHub ID: dshadoff>

# This code is licensed to you under the terms of the MIT license;
# see file LICENSE or http://www.opensource.org/licenses/mit-license.php
*/

/*****************************************************************************
 * HuC6272 (KING) functions                                              []  *
 *****************************************************************************/
	.global	_king_init
	.global	_king_set_kram_read
	.global	_king_set_kram_write
	.global	_king_kram_read
	.global	_king_kram_write
	.global	_king_set_kram_pages
	.global	_king_set_bg_mode
	.global	_king_set_bg_prio
	.global	_king_set_bg_size
	.global	_king_set_bat_cg_addr
	.global	_king_set_scroll
	.global _king_write_microprogram
	.global _king_fill_microprogram
	.global	_king_enable_microprogram
	.global _king_disable_microprogram
	.global	_king_set_kram_mode

.macro	set_rrg	reg
	out.h	\reg, 0x600[r0]
.endm

.macro	set_reg reg, tmp
	movea	\reg, r0, \tmp
	set_rrg	\tmp
.endm

_king_init:
	mov	1, r10
1:	mov	r10, r11
	shl	31, r11
	mov	1, r12
2:	mov	r12, r13
	shl	17, r13
	set_reg	0xD, r15
	or	r13, r11
	movhi	4, r0, r13
	or	r13, r11
	out.w	r11, 0x604[r0]
	set_reg	0xE, r15
	movhi	2, r0, r13
3:	out.h	r0, 0x604[r0]
	add	-1, r13
	bne	3b
	add	-1, r12
	bge	2b
	add	-1, r10
	bge	1b
	movea	0x80, r0, r10
	set_reg	1, r15
	out.h	r10, 0x604[r0]
	out.h	r0, 0x604[r0]
	jmp	[lp]

/* REG.0C (KRP) / REG.0D (KWP), per the HuC6272 manual's register figures:
 * D17-0 = KRAM word address (A/B bank bit at D17, KA16..KA0 below), D27-18 =
 * the 10-bit signed address-increment field, D31 = the CPU-access page bit.
 * The increment MUST be masked to its 10 bits here: a negative C int shifted
 * left 18 sign-extends across D28-D31 and silently flips the PAGE bit (and
 * three reserved bits), sending every subsequent access to the wrong page. */
_king_set_kram_read:
	andi	0x3FF, r7, r7
	shl	18, r7
	set_reg	0xC, r10
	or	r7, r6
	out.w	r6, 0x604[r0]
	jmp	[lp]

_king_set_kram_write:
	andi	0x3FF, r7, r7
	shl	18, r7
	set_reg	0xD, r10
	or	r7, r6
	out.w	r6, 0x604[r0]
	jmp	[lp]

_king_kram_read:
	set_reg	0xE, r10
	in.h	0x604[r0], r10
	jmp	[lp]

_king_kram_write:
	set_reg	0xE, r10
	out.h	r6, 0x604[r0]
	jmp	[lp]

/* void king_set_kram_pages(u8 scsi, u8 bg, u8 rainbow, u8 adpcm)
 *
 * KRAM Page Register (REG.0F). Per the HuC6272 manual the fields are NIBBLES,
 * not bytes:  D0=SCP (SCSI), D4=BGP (BG), D8=SOP (HuC6230 ADPCM),
 * D12=RAP (HuC6271 RAINBOW). (There is no CPU read/write page field here --
 * CPU page lives in REG.0C/0D bit D31.)  The previous packing put each field at
 * a BYTE (bits 0/8/16/24), so any non-zero bg/rainbow/adpcm routed the wrong
 * engine (the DOOM port had to bypass this wrapper with a raw register write to
 * get the RAINBOW onto its page). r6=scsi, r7=bg, r8=rainbow, r9=adpcm. */
_king_set_kram_pages:
	set_reg	0xF, r10
	shl	4, r7			/* bg     -> D4  (BGP) */
	shl	12, r8			/* rainbow-> D12 (RAP) */
	shl	8, r9			/* adpcm  -> D8  (SOP) */
	or	r7, r6			/* scsi stays at D0 (SCP) */
	or	r8, r6
	or	r9, r6
	out.w	r6, 0x604[r0]
	jmp	[lp]

_king_set_bg_mode:
	set_reg	0x10, r10
	shl	4, r7
	shl	8, r8
	shl	12, r9
	or	r7, r6
	or	r8, r6
	or	r9, r6
	out.h	r6, 0x604[r0]
	jmp	[lp]

_king_set_bg_prio:
	set_reg	0x12, r10
	ld.w	0[sp], r11
	shl	3, r7
	shl	6, r8
	shl	9, r9
	shl	12, r11
	or	r7, r6
	or	r8, r6
	or	r9, r6
	or	r11, r6
	out.h	r6, 0x604[r0]
	jmp	[lp]

_king_set_bg_size:
	ld.w	0[sp], r10
	shl	4, r8
	shl	8, r9
	shl	12, r10
	or	r8, r7
	or	r9, r7
	or	r10, r7
	movea	0x2C, r0, r10
	cmp	0, r6
	be	1f
	add	-1, r6
1:	add	r10, r6
	set_rrg	r6
	out.h	r7, 0x604[r0]
	jmp	[lp]

/* BAT/CG register pairs: BG0 0x20, BG0SUB 0x22, BG1 0x24, BG2 0x28, BG3 0x2A (0x26/0x27 do not exist). libpcfx used 0x20 + 2 * bg, so
 * BG2 wrote nowhere and BG3 wrote BG2's pair (libgamefx fix). */
_king_set_bat_cg_addr:
	cmp	3, r6
	setf	ge, r11				/* BG2, BG3: 2 more */
	movea	0x20, r0, r10
	shl	1, r11
	shl	1, r6
	add	r10, r6
	add	r11, r6
	set_rrg	r6
	out.h	r7, 0x604[r0]
	add	1, r6
	set_rrg	r6
	out.h	r8, 0x604[r0]
	jmp	[lp]

_king_set_scroll:
	movea	0x30, r0, r10
	cmp	0, r6
	be	1f
	add	-1, r6
1:	shl	1, r6
	add	r10, r6
	set_rrg	r6
	out.h	r7, 0x604[r0]
	add	1, r6
	set_rrg	r6
	out.h	r8, 0x604[r0]
	jmp	[lp]

_king_write_microprogram:
	set_reg	0x13, r10
	out.h	r7, 0x604[r0]
	set_reg	0x14, r10
1:
	ld.h	0[r6], r10
	out.h	r10, 0x604[r0]
	add	2, r6
	add	-1, r8
	bne	1b
	jmp	[lp]

_king_fill_microprogram:
	set_reg	0x13, r10
	out.h	r7, 0x604[r0]
	set_reg	0x14, r10
1:
	out.h	r6, 0x604[r0]
	add	-1, r8
	bne	1b
	jmp	[lp]

_king_enable_microprogram:
	mov	1, r11
	set_reg	0x15, r10
	out.h	r11, 0x604[r0]
	jmp	[lp]

_king_disable_microprogram:
	set_reg	0x15, r10
	out.h	r0, 0x604[r0]
	jmp	[lp]

_king_set_kram_mode:
	set_reg	0x61, r10
	out.h	r6, 0x604[r0]
	jmp	[lp]

/*****************************************************************************
 * libgamefx: bulk KRAM streams. One register select, then the data port only, four words a loop; the words are read from RAM in a group
 * (the V810 pays less for a load that follows a load). The KRAM cursor and its increment are the caller's (king_set_kram_write/read).
 *****************************************************************************/
	.global	_king_kram_write_n
	.global	_king_kram_read_n
	.global	_king_kram_fill_n

/* void king_kram_write_n(const u16 *src, u32 n) */
_king_kram_write_n:
	movea	0xE, r0, r10
	out.h	r10, 0x600[r0]
	andi	3, r7, r11			/* the last n % 4 words one by one */
	shr	2, r7
	mov	r0, r0				/* (no flag-use stall on the branch) */
	be	2f
1:	ld.h	0[r6], r12
	ld.h	2[r6], r13
	ld.h	4[r6], r14
	ld.h	6[r6], r15
	out.h	r12, 0x604[r0]
	out.h	r13, 0x604[r0]
	out.h	r14, 0x604[r0]
	out.h	r15, 0x604[r0]
	add	-1, r7
	movea	8, r6, r6
	bne	1b
2:	cmp	0, r11
	mov	r0, r0
	be	9f
3:	ld.h	0[r6], r12
	out.h	r12, 0x604[r0]
	add	-1, r11
	movea	2, r6, r6
	bne	3b
9:	jmp	[lp]

/* void king_kram_read_n(u16 *dst, u32 n) */
_king_kram_read_n:
	movea	0xE, r0, r10
	out.h	r10, 0x600[r0]
	andi	3, r7, r11
	shr	2, r7
	mov	r0, r0
	be	2f
1:	in.h	0x604[r0], r12
	in.h	0x604[r0], r13
	in.h	0x604[r0], r14
	in.h	0x604[r0], r15
	st.h	r12, 0[r6]
	st.h	r13, 2[r6]
	st.h	r14, 4[r6]
	st.h	r15, 6[r6]
	add	-1, r7
	movea	8, r6, r6
	bne	1b
2:	cmp	0, r11
	mov	r0, r0
	be	9f
3:	in.h	0x604[r0], r12
	st.h	r12, 0[r6]
	add	-1, r11
	movea	2, r6, r6
	bne	3b
9:	jmp	[lp]

/* void king_kram_fill_n(u16 value, u32 n) */
_king_kram_fill_n:
	movea	0xE, r0, r10
	out.h	r10, 0x600[r0]
	andi	7, r7, r11
	shr	3, r7
	mov	r0, r0
	be	2f
1:	out.h	r6, 0x604[r0]
	out.h	r6, 0x604[r0]
	out.h	r6, 0x604[r0]
	out.h	r6, 0x604[r0]
	out.h	r6, 0x604[r0]
	out.h	r6, 0x604[r0]
	out.h	r6, 0x604[r0]
	out.h	r6, 0x604[r0]
	add	-1, r7
	bne	1b
2:	cmp	0, r11
	mov	r0, r0
	be	9f
3:	out.h	r6, 0x604[r0]
	add	-1, r11
	bne	3b
9:	jmp	[lp]
