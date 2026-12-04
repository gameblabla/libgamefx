/*
        libpcfx -- A set of libraries for controlling the NEC PC-FX
                   Based on liberis by Alex Marshall

Copyright (C) 2011              Alex Marshall "trap15" <trap15@raidenii.net>
      and (C) 2024              Dave Shadoff  <GitHub ID: dshadoff>

# This code is licensed to you under the terms of the MIT license;
# see file LICENSE or http://www.opensource.org/licenses/mit-license.php
*/

/* 
 * Controls the KING processor.
 */

#ifndef _LIBPCFX_KING_H_
#define _LIBPCFX_KING_H_

#include <pcfx/types.h>

/* KING microprogram opcode generator.
 *
 * off:  Offset.
 * type: Type of access.
 * rot:  Rotate processing.
 * bg:   Which background to operate on.
 * nop : Whether this is a NOP opcode or not.
 */
#define KING_CODE(off, type, rot, bg, nop) \
		(((off & 7) << 0) | ((type & 3) << 3) | ((rot & 1) << 5) | \
		((bg & 3) << 6) | ((nop & 1) << 8))

/* KING microprogram opcodes.
 */
typedef enum {
	KING_CODE_BG0_CG_0    = KING_CODE(0, 0, 0, 0, 0), /* Background 0, CG, +0 */
	KING_CODE_BG0_CG_1    = KING_CODE(1, 0, 0, 0, 0), /* Background 0, CG, +1 */
	KING_CODE_BG0_CG_2    = KING_CODE(2, 0, 0, 0, 0), /* Background 0, CG, +2 */
	KING_CODE_BG0_CG_3    = KING_CODE(3, 0, 0, 0, 0), /* Background 0, CG, +3 */
	KING_CODE_BG0_CG_4    = KING_CODE(4, 0, 0, 0, 0), /* Background 0, CG, +4 */
	KING_CODE_BG0_CG_5    = KING_CODE(5, 0, 0, 0, 0), /* Background 0, CG, +5 */
	KING_CODE_BG0_CG_6    = KING_CODE(6, 0, 0, 0, 0), /* Background 0, CG, +6 */
	KING_CODE_BG0_CG_7    = KING_CODE(7, 0, 0, 0, 0), /* Background 0, CG, +7 */
	KING_CODE_BG0_BATCG_0 = KING_CODE(0, 1, 0, 0, 0), /* Background 0, BAT->CG, +0 */
	KING_CODE_BG0_BATCG_1 = KING_CODE(1, 1, 0, 0, 0), /* Background 0, BAT->CG, +1 */
	KING_CODE_BG0_BATCG_2 = KING_CODE(2, 1, 0, 0, 0), /* Background 0, BAT->CG, +2 */
	KING_CODE_BG0_BATCG_3 = KING_CODE(3, 1, 0, 0, 0), /* Background 0, BAT->CG, +3 */
	KING_CODE_BG0_BATCG_4 = KING_CODE(4, 1, 0, 0, 0), /* Background 0, BAT->CG, +4 */
	KING_CODE_BG0_BATCG_5 = KING_CODE(5, 1, 0, 0, 0), /* Background 0, BAT->CG, +5 */
	KING_CODE_BG0_BATCG_6 = KING_CODE(6, 1, 0, 0, 0), /* Background 0, BAT->CG, +6 */
	KING_CODE_BG0_BATCG_7 = KING_CODE(7, 1, 0, 0, 0), /* Background 0, BAT->CG, +7 */
	KING_CODE_BG0_BAT_0   = KING_CODE(0, 2, 0, 0, 0), /* Background 0, BAT, +0 */
	KING_CODE_BG0_BAT_1   = KING_CODE(1, 2, 0, 0, 0), /* Background 0, BAT, +1 */
	KING_CODE_BG0_BAT_2   = KING_CODE(2, 2, 0, 0, 0), /* Background 0, BAT, +2 */
	KING_CODE_BG0_BAT_3   = KING_CODE(3, 2, 0, 0, 0), /* Background 0, BAT, +3 */
	KING_CODE_BG0_BAT_4   = KING_CODE(4, 2, 0, 0, 0), /* Background 0, BAT, +4 */
	KING_CODE_BG0_BAT_5   = KING_CODE(5, 2, 0, 0, 0), /* Background 0, BAT, +5 */
	KING_CODE_BG0_BAT_6   = KING_CODE(6, 2, 0, 0, 0), /* Background 0, BAT, +6 */
	KING_CODE_BG0_BAT_7   = KING_CODE(7, 2, 0, 0, 0), /* Background 0, BAT, +7 */
	KING_CODE_BG1_CG_0    = KING_CODE(0, 0, 0, 1, 0), /* Background 1, CG, +0 */
	KING_CODE_BG1_CG_1    = KING_CODE(1, 0, 0, 1, 0), /* Background 1, CG, +1 */
	KING_CODE_BG1_CG_2    = KING_CODE(2, 0, 0, 1, 0), /* Background 1, CG, +2 */
	KING_CODE_BG1_CG_3    = KING_CODE(3, 0, 0, 1, 0), /* Background 1, CG, +3 */
	KING_CODE_BG1_CG_4    = KING_CODE(4, 0, 0, 1, 0), /* Background 1, CG, +4 */
	KING_CODE_BG1_CG_5    = KING_CODE(5, 0, 0, 1, 0), /* Background 1, CG, +5 */
	KING_CODE_BG1_CG_6    = KING_CODE(6, 0, 0, 1, 0), /* Background 1, CG, +6 */
	KING_CODE_BG1_CG_7    = KING_CODE(7, 0, 0, 1, 0), /* Background 1, CG, +7 */
	KING_CODE_BG1_BATCG_0 = KING_CODE(0, 1, 0, 1, 0), /* Background 1, BAT->CG, +0 */
	KING_CODE_BG1_BATCG_1 = KING_CODE(1, 1, 0, 1, 0), /* Background 1, BAT->CG, +1 */
	KING_CODE_BG1_BATCG_2 = KING_CODE(2, 1, 0, 1, 0), /* Background 1, BAT->CG, +2 */
	KING_CODE_BG1_BATCG_3 = KING_CODE(3, 1, 0, 1, 0), /* Background 1, BAT->CG, +3 */
	KING_CODE_BG1_BATCG_4 = KING_CODE(4, 1, 0, 1, 0), /* Background 1, BAT->CG, +4 */
	KING_CODE_BG1_BATCG_5 = KING_CODE(5, 1, 0, 1, 0), /* Background 1, BAT->CG, +5 */
	KING_CODE_BG1_BATCG_6 = KING_CODE(6, 1, 0, 1, 0), /* Background 1, BAT->CG, +6 */
	KING_CODE_BG1_BATCG_7 = KING_CODE(7, 1, 0, 1, 0), /* Background 1, BAT->CG, +7 */
	KING_CODE_BG1_BAT_0   = KING_CODE(0, 2, 0, 1, 0), /* Background 1, BAT, +0 */
	KING_CODE_BG1_BAT_1   = KING_CODE(1, 2, 0, 1, 0), /* Background 1, BAT, +1 */
	KING_CODE_BG1_BAT_2   = KING_CODE(2, 2, 0, 1, 0), /* Background 1, BAT, +2 */
	KING_CODE_BG1_BAT_3   = KING_CODE(3, 2, 0, 1, 0), /* Background 1, BAT, +3 */
	KING_CODE_BG1_BAT_4   = KING_CODE(4, 2, 0, 1, 0), /* Background 1, BAT, +4 */
	KING_CODE_BG1_BAT_5   = KING_CODE(5, 2, 0, 1, 0), /* Background 1, BAT, +5 */
	KING_CODE_BG1_BAT_6   = KING_CODE(6, 2, 0, 1, 0), /* Background 1, BAT, +6 */
	KING_CODE_BG1_BAT_7   = KING_CODE(7, 2, 0, 1, 0), /* Background 1, BAT, +7 */
	KING_CODE_BG2_CG_0    = KING_CODE(0, 0, 0, 2, 0), /* Background 2, CG, +0 */
	KING_CODE_BG2_CG_1    = KING_CODE(1, 0, 0, 2, 0), /* Background 2, CG, +1 */
	KING_CODE_BG2_CG_2    = KING_CODE(2, 0, 0, 2, 0), /* Background 2, CG, +2 */
	KING_CODE_BG2_CG_3    = KING_CODE(3, 0, 0, 2, 0), /* Background 2, CG, +3 */
	KING_CODE_BG2_CG_4    = KING_CODE(4, 0, 0, 2, 0), /* Background 2, CG, +4 */
	KING_CODE_BG2_CG_5    = KING_CODE(5, 0, 0, 2, 0), /* Background 2, CG, +5 */
	KING_CODE_BG2_CG_6    = KING_CODE(6, 0, 0, 2, 0), /* Background 2, CG, +6 */
	KING_CODE_BG2_CG_7    = KING_CODE(7, 0, 0, 2, 0), /* Background 2, CG, +7 */
	KING_CODE_BG2_BATCG_0 = KING_CODE(0, 1, 0, 2, 0), /* Background 2, BAT->CG, +0 */
	KING_CODE_BG2_BATCG_1 = KING_CODE(1, 1, 0, 2, 0), /* Background 2, BAT->CG, +1 */
	KING_CODE_BG2_BATCG_2 = KING_CODE(2, 1, 0, 2, 0), /* Background 2, BAT->CG, +2 */
	KING_CODE_BG2_BATCG_3 = KING_CODE(3, 1, 0, 2, 0), /* Background 2, BAT->CG, +3 */
	KING_CODE_BG2_BATCG_4 = KING_CODE(4, 1, 0, 2, 0), /* Background 2, BAT->CG, +4 */
	KING_CODE_BG2_BATCG_5 = KING_CODE(5, 1, 0, 2, 0), /* Background 2, BAT->CG, +5 */
	KING_CODE_BG2_BATCG_6 = KING_CODE(6, 1, 0, 2, 0), /* Background 2, BAT->CG, +6 */
	KING_CODE_BG2_BATCG_7 = KING_CODE(7, 1, 0, 2, 0), /* Background 2, BAT->CG, +7 */
	KING_CODE_BG2_BAT_0   = KING_CODE(0, 2, 0, 2, 0), /* Background 2, BAT, +0 */
	KING_CODE_BG2_BAT_1   = KING_CODE(1, 2, 0, 2, 0), /* Background 2, BAT, +1 */
	KING_CODE_BG2_BAT_2   = KING_CODE(2, 2, 0, 2, 0), /* Background 2, BAT, +2 */
	KING_CODE_BG2_BAT_3   = KING_CODE(3, 2, 0, 2, 0), /* Background 2, BAT, +3 */
	KING_CODE_BG2_BAT_4   = KING_CODE(4, 2, 0, 2, 0), /* Background 2, BAT, +4 */
	KING_CODE_BG2_BAT_5   = KING_CODE(5, 2, 0, 2, 0), /* Background 2, BAT, +5 */
	KING_CODE_BG2_BAT_6   = KING_CODE(6, 2, 0, 2, 0), /* Background 2, BAT, +6 */
	KING_CODE_BG2_BAT_7   = KING_CODE(7, 2, 0, 2, 0), /* Background 2, BAT, +7 */
	KING_CODE_BG3_CG_0    = KING_CODE(0, 0, 0, 3, 0), /* Background 3, CG, +0 */
	KING_CODE_BG3_CG_1    = KING_CODE(1, 0, 0, 3, 0), /* Background 3, CG, +1 */
	KING_CODE_BG3_CG_2    = KING_CODE(2, 0, 0, 3, 0), /* Background 3, CG, +2 */
	KING_CODE_BG3_CG_3    = KING_CODE(3, 0, 0, 3, 0), /* Background 3, CG, +3 */
	KING_CODE_BG3_CG_4    = KING_CODE(4, 0, 0, 3, 0), /* Background 3, CG, +4 */
	KING_CODE_BG3_CG_5    = KING_CODE(5, 0, 0, 3, 0), /* Background 3, CG, +5 */
	KING_CODE_BG3_CG_6    = KING_CODE(6, 0, 0, 3, 0), /* Background 3, CG, +6 */
	KING_CODE_BG3_CG_7    = KING_CODE(7, 0, 0, 3, 0), /* Background 3, CG, +7 */
	KING_CODE_BG3_BATCG_0 = KING_CODE(0, 1, 0, 3, 0), /* Background 3, BAT->CG, +0 */
	KING_CODE_BG3_BATCG_1 = KING_CODE(1, 1, 0, 3, 0), /* Background 3, BAT->CG, +1 */
	KING_CODE_BG3_BATCG_2 = KING_CODE(2, 1, 0, 3, 0), /* Background 3, BAT->CG, +2 */
	KING_CODE_BG3_BATCG_3 = KING_CODE(3, 1, 0, 3, 0), /* Background 3, BAT->CG, +3 */
	KING_CODE_BG3_BATCG_4 = KING_CODE(4, 1, 0, 3, 0), /* Background 3, BAT->CG, +4 */
	KING_CODE_BG3_BATCG_5 = KING_CODE(5, 1, 0, 3, 0), /* Background 3, BAT->CG, +5 */
	KING_CODE_BG3_BATCG_6 = KING_CODE(6, 1, 0, 3, 0), /* Background 3, BAT->CG, +6 */
	KING_CODE_BG3_BATCG_7 = KING_CODE(7, 1, 0, 3, 0), /* Background 3, BAT->CG, +7 */
	KING_CODE_BG3_BAT_0   = KING_CODE(0, 2, 0, 3, 0), /* Background 3, BAT, +0 */
	KING_CODE_BG3_BAT_1   = KING_CODE(1, 2, 0, 3, 0), /* Background 3, BAT, +1 */
	KING_CODE_BG3_BAT_2   = KING_CODE(2, 2, 0, 3, 0), /* Background 3, BAT, +2 */
	KING_CODE_BG3_BAT_3   = KING_CODE(3, 2, 0, 3, 0), /* Background 3, BAT, +3 */
	KING_CODE_BG3_BAT_4   = KING_CODE(4, 2, 0, 3, 0), /* Background 3, BAT, +4 */
	KING_CODE_BG3_BAT_5   = KING_CODE(5, 2, 0, 3, 0), /* Background 3, BAT, +5 */
	KING_CODE_BG3_BAT_6   = KING_CODE(6, 2, 0, 3, 0), /* Background 3, BAT, +6 */
	KING_CODE_BG3_BAT_7   = KING_CODE(7, 2, 0, 3, 0), /* Background 3, BAT, +7 */
	KING_CODE_ROTATE      = KING_CODE(0, 0, 1, 0, 0), /* Rotate background */
	KING_CODE_NOP         = KING_CODE(0, 0, 0, 0, 1), /* No Operation */
} king_opcode;

/* Color mode for a KING background.
 */
typedef enum {
	KING_BGMODE_NONE           = 0x0, /* Nothing */
	KING_BGMODE_4_PAL          = 0x1, /* Paletted 4 color mode */
	KING_BGMODE_16_PAL         = 0x2, /* Paletted 16 color mode */
	KING_BGMODE_256_PAL        = 0x3, /* Paletted 256 color mode */
	KING_BGMODE_64K            = 0x4, /* Non-paletted 65536 color mode */
	KING_BGMODE_16M            = 0x5, /* Non-paletted 16777216 color mode */
	KING_BGMODE_BAT            = 0x8, /* OR this for a Block Attribute Table mode */
	KING_BGMODE_64K_BAT_EXTDOT = 0xE, /* Block Attribute Tabled 65536
						color mode. EXTDOT? */
	KING_BGMODE_16M_BAT_EXTDOT = 0xF, /* Block Attribute Tabled 16777216
						color mode. EXTDOT? */
} king_bgmode;

/* Background priority.
 */
typedef enum {
	KING_BGPRIO_HIDE = 0, /* The background is hidden. */
	KING_BGPRIO_0    = 1, /* Farthest back background. */
	KING_BGPRIO_1    = 2, /* 2nd to back background. */
	KING_BGPRIO_2    = 3, /* 2nd to front background. */
	KING_BGPRIO_3    = 4, /* Farthest forward background. */
} king_bgprio;

/* Background axis size.
 */
typedef enum {
	KING_BGSIZE_8    = 3,  /* 8px axis. */
	KING_BGSIZE_16   = 4,  /* 16px axis. */
	KING_BGSIZE_32   = 5,  /* 32px axis. */
	KING_BGSIZE_64   = 6,  /* 64px axis. */
	KING_BGSIZE_128  = 7,  /* 128px axis. */
	KING_BGSIZE_256  = 8,  /* 256px axis. */
	KING_BGSIZE_512  = 9,  /* 512px axis. */
	KING_BGSIZE_1024 = 10, /* 1024px axis. Only available on BG0. */
} king_bgsize;

/* KING background.
 */
typedef enum {
	KING_BG0    = 0, /* Background 0 */
	KING_BG0SUB = 1, /* Background 0 (sub) */
	KING_BG1    = 2, /* Background 1 */
	KING_BG2    = 3, /* Background 2 */
	KING_BG3    = 4, /* Background 3 */
} king_bg;

/* Initialize KING.
 */
void king_init(void);

/* Set KRAM read address.
 *
 * addr: New read address.
 * incr: How many 16bit words to increase on every read.
 */
void king_set_kram_read(u32 addr, int incr);

/* Set KRAM write address.
 *
 * addr: New write address.
 * incr: How many 16bit words to increase on every write.
 */
void king_set_kram_write(u32 addr, int incr);

/* Read from KRAM.
 *
 * return: Value read from KRAM.
 */
u16 king_kram_read(void);

/* Write to KRAM.
 *
 * data: Value to write to KRAM.
 */
void king_kram_write(u16 data);

/* Set the KRAM page for various peripherals.
 *
 * scsi:    The KRAM page used for SCSI. (0 ~ 1)
 * bg:      The KRAM page used for backgrounds. (0 ~ 1)
 * rainbow: The KRAM page used for RAINBOW. (0 ~ 1)
 * adpcm:   The KRAM page used for the ADPCM. (0 ~ 1)
 */
void king_set_kram_pages(u8 scsi, u8 bg, u8 rainbow, u8 adpcm);

/* Set color modes for the backgrounds.
 *
 * bg0: Color mode for background 0.
 * bg1: Color mode for background 1.
 * bg2: Color mode for background 2.
 * bg3: Color mode for background 3.
 */
void king_set_bg_mode(king_bgmode bg0, king_bgmode bg1, king_bgmode bg2,
			king_bgmode bg3);

/* Set priorities for the backgrounds.
 *
 * bg0:   Priority for background 0.
 * bg1:   Priority for background 1.
 * bg2:   Priority for background 2.
 * bg3:   Priority for background 3.
 * bgrot: Background 0 rotation enable.
 */
void king_set_bg_prio(king_bgprio bg0, king_bgprio bg1, king_bgprio bg2,
			king_bgprio bg3, int bgrot);

/* Set background sizes.
 *
 * bg:    Which background to set the size of (BG0SUB is not allowed).
 * h:     Height of the background.
 * w:     Width of the background.
 * sub_h: Height of the sub background (BG0 only).
 * sub_w: Width of the sub background (BG0 only).
 */
void king_set_bg_size(king_bg bg, king_bgsize h, king_bgsize w,
			king_bgsize sub_h, king_bgsize sub_w);

/* Set background BAT and CG addresses.
 *
 * bg:  Which background to set the size of.
 * bat: The KRAM address for the BAT.
 * cg:  The KRAM address of the CG.
 */
void king_set_bat_cg_addr(king_bg bg, u32 bat, u32 cg);

/* Set background scrolling.
 *
 * bg: Which background to scroll (BG0SUB is not allowed).
 * x:  Signed X value correlating to the upper-left corner of the BG.
 * y:  Signed Y value correlating to the upper-left corner of the BG.
 */
void king_set_scroll(king_bg bg, s16 x, s16 y);

/* Write the KING microprogram.
 *
 * data: Array containing microprogram.
 * addr: Address to start writing the microprogram.
 * len:  How many opcodes to write.
 */
void king_write_microprogram(u16* data, u8 addr, u8 len);

/* Write the KING microprogram.
 *
 * data: Opcode to fill microprogram with.
 * addr: Address to start writing the microprogram.
 * len:  How many opcodes to write.
 */
void king_fill_microprogram(u16 data, u8 addr, u8 len);

/* Enable the KING microprogram.
 */
void king_enable_microprogram(void);

/* Disable the KING microprogram.
 */
void king_disable_microprogram(void);

/* Set the KRAM mode register ($61, KRAM_MODE).
 *
 * mode: Raw value to write to KING register 0x61.
 */
void king_set_kram_mode(u16 mode);

/* libgamefx: bulk KRAM streams (asm, four words a loop, one register select). The cursor and its increment are set first with
 * king_set_kram_write / king_set_kram_read. */
void king_kram_write_n(const u16 *src, u32 n);
void king_kram_read_n(u16 *dst, u32 n);
void king_kram_fill_n(u16 value, u32 n);
/* libgamefx: the same for byte buffers of any alignment (byte 2k = the low half of word k; an odd count ends with one more word's low half) */
void king_kram_read_bytes(u8 *dst, u32 bytes);
void king_kram_write_bytes(const u8 *src, u32 bytes);

#ifndef __ASSEMBLER__
/* libgamefx: a stream of computed words. king_kram_stream() selects the data register once (after king_set_kram_write/read), then every
 * king_kram_put / king_kram_get is one port access. An interrupt handler that selects another KING register must put the select back. */
static inline void king_kram_stream(void) { __asm__ volatile ("out.h %0, 0x600[r0]" : : "r"(0x0Eu) : "memory"); }
static inline void king_kram_put(u16 data) { __asm__ volatile ("out.h %0, 0x604[r0]" : : "r"((u32)data) : "memory"); }
static inline u16 king_kram_get(void) { u32 v; __asm__ volatile ("in.h 0x604[r0], %0" : "=r"(v) : : "memory"); return (u16)v; }
#endif

#if !defined(GAMEFX_NO_INLINE) && !defined(__ASSEMBLER__)
/* libgamefx: inline versions of the register calls */
static inline void gfx_king_reg_(u32 reg, u32 value) {
	__asm__ volatile ("out.h %0, 0x600[r0]\n\tout.h %1, 0x604[r0]" : : "r"(reg), "r"(value) : "memory");
}
static inline void gfx_king_set_kram_read(u32 addr, int incr) {
	__asm__ volatile ("out.h %0, 0x600[r0]\n\tout.w %1, 0x604[r0]" : : "r"(0x0Cu), "r"(addr | (((u32)incr & 0x3FFu) << 18)) : "memory");
}
static inline void gfx_king_set_kram_write(u32 addr, int incr) {
	__asm__ volatile ("out.h %0, 0x600[r0]\n\tout.w %1, 0x604[r0]" : : "r"(0x0Du), "r"(addr | (((u32)incr & 0x3FFu) << 18)) : "memory");
}
static inline u16 gfx_king_kram_read(void) {
	u32 v;
	__asm__ volatile ("out.h %1, 0x600[r0]\n\tin.h 0x604[r0], %0" : "=r"(v) : "r"(0x0Eu) : "memory");
	return (u16)v;
}
static inline void gfx_king_kram_write(u16 data) { gfx_king_reg_(0x0Eu, data); }
static inline void gfx_king_set_kram_pages(u8 scsi, u8 bg, u8 rainbow, u8 adpcm) {
	__asm__ volatile ("out.h %0, 0x600[r0]\n\tout.w %1, 0x604[r0]" : : "r"(0x0Fu),
	                  "r"((u32)scsi | ((u32)bg << 4) | ((u32)adpcm << 8) | ((u32)rainbow << 12)) : "memory");
}
static inline void gfx_king_set_bg_mode(king_bgmode bg0, king_bgmode bg1, king_bgmode bg2, king_bgmode bg3) {
	gfx_king_reg_(0x10u, (u32)bg0 | ((u32)bg1 << 4) | ((u32)bg2 << 8) | ((u32)bg3 << 12));
}
static inline void gfx_king_set_bat_cg_addr(king_bg bg, u32 bat, u32 cg) {     /* BG0 0x20, BG0SUB 0x22, BG1 0x24, BG2 0x28, BG3 0x2A */
	const u32 r = 0x20u + 2u * (u32)bg + ((u32)bg >= 3u ? 2u : 0u);
	gfx_king_reg_(r, bat);
	gfx_king_reg_(r + 1u, cg);
}
static inline void gfx_king_set_scroll(king_bg bg, s16 x, s16 y) {            /* BG0 (and BG0SUB) 0x30, BG1 0x32, BG2 0x34, BG3 0x36 */
	const u32 r = 0x30u + 2u * ((u32)bg ? (u32)bg - 1u : 0u);
	gfx_king_reg_(r, (u16)x);
	gfx_king_reg_(r + 1u, (u16)y);
}
static inline void gfx_king_enable_microprogram(void) { gfx_king_reg_(0x15u, 1u); }
static inline void gfx_king_disable_microprogram(void) { gfx_king_reg_(0x15u, 0u); }
static inline void gfx_king_set_kram_mode(u16 mode) { gfx_king_reg_(0x61u, mode); }
#define king_set_kram_read gfx_king_set_kram_read
#define king_set_kram_write gfx_king_set_kram_write
#define king_kram_read gfx_king_kram_read
#define king_kram_write gfx_king_kram_write
#define king_set_kram_pages gfx_king_set_kram_pages
#define king_set_bg_mode gfx_king_set_bg_mode
#define king_set_bat_cg_addr gfx_king_set_bat_cg_addr
#define king_set_scroll gfx_king_set_scroll
#define king_enable_microprogram gfx_king_enable_microprogram
#define king_disable_microprogram gfx_king_disable_microprogram
#define king_set_kram_mode gfx_king_set_kram_mode
#endif

#endif

