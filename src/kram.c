/* kram.c - libgamefx: KRAM streams to and from byte buffers (pcfx/libgamefx/README.md). MIT, as the rest of the library (LICENSE).
 *
 * A halfword-aligned buffer goes through the asm streams (king_kram_read_n / king_kram_write_n); an odd one a byte pair at a time. Byte 2k is the low half
 * of word k (the V810 is little-endian, so this is the same as reading the buffer as u16). An odd count ends with the low half of one more word. */
#include <pcfx/types.h>
#include <pcfx/king.h>

static inline void kram_select(void) { __asm__ volatile ("out.h %0, 0x600[r0]" : : "r"(0x0Eu) : "memory"); }
static inline void kram_put(u32 v) { __asm__ volatile ("out.h %0, 0x604[r0]" : : "r"(v) : "memory"); }
static inline u32 kram_get(void) { u32 v; __asm__ volatile ("in.h 0x604[r0], %0" : "=r"(v) : : "memory"); return v; }

void king_kram_read_bytes(u8 *dst, u32 bytes)
{
	u32 words = bytes >> 1;

	if (!((u32)dst & 1u)) {
		king_kram_read_n((u16 *)dst, words);
		dst += words << 1;
	} else {
		kram_select();
		for (; words; words--, dst += 2) {
			const u32 v = kram_get();
			dst[0] = (u8)v;
			dst[1] = (u8)(v >> 8);
		}
	}
	if (bytes & 1u) {
		kram_select();
		*dst = (u8)kram_get();
	}
}

void king_kram_write_bytes(const u8 *src, u32 bytes)
{
	u32 words = bytes >> 1;

	if (!((u32)src & 1u)) {
		king_kram_write_n((const u16 *)src, words);
		src += words << 1;
	} else {
		kram_select();
		for (; words; words--, src += 2)
			kram_put((u32)src[0] | ((u32)src[1] << 8));
	}
	if (bytes & 1u) {
		kram_select();
		kram_put(*src);
	}
}
