/*
        libpcfx -- A set of libraries for controlling the NEC PC-FX
                   Based on liberis by Alex Marshall

Copyright (C) 2011              Alex Marshall "trap15" <trap15@raidenii.net>
      and (C) 2024              Dave Shadoff  <GitHub ID: dshadoff>

# This code is licensed to you under the terms of the MIT license;
# see file LICENSE or http://www.opensource.org/licenses/mit-license.php
*/

/*****************************************************************************
 *  NEW Tetsukannon (HuC6261) functions                                  []  *
 *****************************************************************************/
	.global _tetsu_init
	.global	_tetsu_set_video_mode
	.global _tetsu_set_palette
	.global _tetsu_set_vdc_palette
	.global _tetsu_set_king_palette
	.global	_tetsu_set_rainbow_palette
	.global _tetsu_set_priorities
	.global	_tetsu_set_chroma_key
	.global	_tetsu_get_raster
	.global	_tetsu_get_field
	.global	_tetsu_is_displaying
	.global	_tetsu_set_cellophane_color
	.global	_tetsu_set_cellophane_sprites
	.global	_tetsu_set_cellophane_control
	.global	_tetsu_set_cellophane_coeffs

.macro	set_rrg	reg
	out.h	\reg, 0x300[r0]
.endm

.macro	set_reg reg, tmp
	movea	\reg, r0, \tmp
	set_rrg	\tmp
.endm

_tetsu_init:
	set_reg	0, r10
	out.h	r0, 0x304[r0]

	movea	0x200, r0, r6
	movea	0x88, r0, r7
	set_reg	1, r10
	out.h	r0, 0x304[r0]
	set_reg	2, r10
1:
	out.h	r7, 0x304[r0]
	add	-1, r6
	bne	1b

	movea	0x15, r0, r6
2:
	set_rrg	r6
	out.h	r0, 0x304[r0]
	add	-1, r6
	cmp	4, r6
	bne	2b

	movea	0xFF, r0, r6
	set_reg	0xA, r10
	out.h	r6, 0x304[r0]
	set_reg	0xB, r10
	out.h	r6, 0x304[r0]
	set_reg	0xC, r10
	out.h	r6, 0x304[r0]
	jmp	[lp]

_tetsu_set_video_mode:
	ld.w	0[sp], r10
	ld.w	4[sp], r11
	ld.w	8[sp], r12
	ld.w	12[sp], r13
	ld.w	16[sp], r14
	ld.w	20[sp], r15
	ld.w	24[sp], r16
	ld.w	28[sp], r17
	shl	2, r7
	shl	3, r8
	shl	6, r9
	shl	7, r10
	shl	8, r11
	shl	9, r12
	shl	10, r13
	shl	11, r14
	shl	12, r15
	shl	13, r16
	shl	14, r17
	or	r7, r6
	or	r8, r6
	or	r9, r6
	or	r10, r6
	or	r11, r6
	or	r12, r6
	or	r13, r6
	or	r14, r6
	or	r15, r6
	or	r16, r6
	or	r17, r6
	set_reg	0, r10
	out.h	r6, 0x304[r0]
	jmp	[lp]

_tetsu_set_palette:
	set_reg	1, r10
	out.h	r6, 0x304[r0]
	set_reg	2, r10
	out.h	r7, 0x304[r0]
	jmp	[lp]

/* Registers 4..7 hold palette bases halved: the low byte for the VDC backgrounds, KING BG0, BG2 and RAINBOW, the high byte for the VDC
 * sprites, BG1 and BG3. libpcfx wrote them with out.b, which drops the high byte: the sprite, BG1 and BG3 bases stayed 0 (libgamefx fix). */
_tetsu_set_vdc_palette:
	set_reg 4, r10
	shr	1, r6
	shr	1, r7
	shl	8, r7
	or	r7, r6
	out.h	r6, 0x304[r0]
	jmp	[lp]

_tetsu_set_king_palette:
	set_reg 5, r10
	shr	1, r6
	shr	1, r7
	shl	8, r7
	or	r7, r6
	out.h	r6, 0x304[r0]
	set_reg 6, r10
	shr	1, r8
	shr	1, r9
	shl	8, r9
	or	r9, r8
	out.h	r8, 0x304[r0]
	jmp	[lp]

_tetsu_set_rainbow_palette:
	set_reg 7, r10
	shr	1, r6
	out.h	r6, 0x304[r0]
	jmp	[lp]

_tetsu_set_priorities:
	ld.w	0[sp], r10
	ld.w	4[sp], r11
	ld.w	8[sp], r12
	set_reg	8, r13
	shl	4, r7
	shl	8, r12
	or	r7, r6
	or	r12, r6
	out.h	r6, 0x304[r0]
	set_reg	9, r13
	shl	4, r9
	shl	8, r10
	shl	12, r11
	or	r9, r8
	or	r10, r8
	or	r11, r8
	out.h	r8, 0x304[r0]
	jmp	[lp]

_tetsu_set_chroma_key:
	ld.w	0[sp], r10
	ld.w	4[sp], r11
	set_reg	0xA, r12
	shl	8, r6
	or	r7, r6
	out.h	r6, 0x304[r0]
	set_reg	0xB, r12
	shl	8, r8
	or	r9, r8
	out.h	r8, 0x304[r0]
	set_reg	0xC, r12
	shl	8, r10
	or	r11, r10
	out.h	r10, 0x304[r0]
	jmp	[lp]

_tetsu_get_raster:
	in.h	0x300[r0], r10
	shr	5, r10
	andi	0x1FF, r10, r10
	jmp	[lp]

_tetsu_get_field:
	in.h	0x300[r0], r10
	shr	14, r10
	andi	1, r10, r10
	jmp	[lp]

_tetsu_is_displaying:
	in.h	0x300[r0], r10
	shr	15, r10
	andi	1, r10, r10
	jmp	[lp]

_tetsu_set_cellophane_color:
	set_reg	0xD, r10
	out.h	r6, 0x304[r0]
	jmp	[lp]

_tetsu_set_cellophane_sprites:
	set_reg	0xF, r10
	movea	0x10, r0, r12
	mov	r0, r11
1:	ld.w	0[r6], r10
	add	4, r6
	shl	1, r11
	andi	1, r10, r10
	or	r10, r11
	add	-1, r12
	cmp	r12, r0
	bne	1b
	out.h	r11, 0x304[r0]
	jmp	[lp]

_tetsu_set_cellophane_control:
	ld.w	0[sp], r10
	ld.w	4[sp], r11
	ld.w	8[sp], r12
	ld.w	12[sp], r13
	ld.w	16[sp], r14
	shl	14, r6
	shl	15, r7
	shl	2, r9
	shl	4, r10
	shl	6, r11
	shl	8, r12
	shl	10, r13
	shl	12, r14
	or	r6, r7
	or	r7, r8
	or	r8, r9
	or	r9, r10
	or	r10, r11
	or	r11, r12
	or	r12, r13
	or	r13, r14
	set_reg	0xE, r10
	out.h	r14, 0x304[r0]
	jmp	[lp]

_tetsu_set_cellophane_coeffs:
	ld.w	0[sp], r10
	ld.w	4[sp], r11
	ld.w	8[sp], r12
	shl	8, r7
	shl	4, r8
	or	r9, r8
	or	r8, r7
	shl	8, r10
	shl	4, r11
	or	r12, r11
	or	r11, r10
	shl	1, r6
	add	0xE, r6
	set_rrg	r6
	out.h	r7, 0x304[r0]
	add	1, r6
	set_rrg r6
	out.h	r10, 0x304[r0]
	jmp	[lp]


/* libgamefx: void tetsu_set_palette_n(u16 first, const u16 *src, u32 n): n entries from `first` on. The palette address (register 1)
 * steps by itself after every write of register 2, so it is set once (libpcfx's tetsu_set_palette sets it, and selects both registers,
 * for every entry). */
	.global	_tetsu_set_palette_n
_tetsu_set_palette_n:
	mov	1, r10
	out.h	r10, 0x300[r0]
	out.h	r6, 0x304[r0]
	mov	2, r10
	out.h	r10, 0x300[r0]
	mov	r7, r6
	mov	r8, r7
	andi	3, r7, r11			/* the last n % 4 words one by one */
	shr	2, r7
	mov	r0, r0				/* (no flag-use stall on the branch) */
	be	2f
1:	ld.h	0[r6], r12
	ld.h	2[r6], r13
	ld.h	4[r6], r14
	ld.h	6[r6], r15
	out.h	r12, 0x304[r0]
	out.h	r13, 0x304[r0]
	out.h	r14, 0x304[r0]
	out.h	r15, 0x304[r0]
	add	-1, r7
	movea	8, r6, r6
	bne	1b
2:	cmp	0, r11
	mov	r0, r0
	be	9f
3:	ld.h	0[r6], r12
	out.h	r12, 0x304[r0]
	add	-1, r11
	movea	2, r6, r6
	bne	3b
9:	jmp	[lp]
