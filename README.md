# libgamefx

A fork of **libpcfx** (Alex Marshall's liberis, extended by Dave Shadoff and others; MIT licence, see `LICENSE`) kept in this tree
and tuned for this game: a 3D tactics RPG that streams its data from the CD, redraws KING bitmaps every field and runs raster
interrupts while it does.

Forked from `pcfx_toolchain/vendor/libpcfx` at commit `dd8873d` ("v810: make irq_restore(irq_disable()) restore the old IRQ
state", 2026-09-22). The function names and headers are the same (`<pcfx/*.h>`, `<eris/*.h>`), so code written for libpcfx
builds against it unchanged.

## Build

`make -C pcfx` builds it into `build/pcfx/libgamefx/libgamefx.a` and links every program with it (`-lgamefx`). The `.S` files
are assembled by `v810-as`.

On its own, outside the game tree: `make` here builds `build/libgamefx.a` and `build/crt0.o`. `make -f /path/to/libgamefx/Makefile BUILD=/some/dir`
builds from anywhere, into any directory. It needs the GNU V810 toolchain (v810-gcc, v810-as, v810-ar): `V810_GCC` names its install, default
`/opt/v810-gcc`. `make clean` removes the outputs.

The programs start with `src/crt0.S` (`build/pcfx/libgamefx/crt0.o`). The KRAM lab and the hardware test disc stay on upstream libpcfx: their
results are pinned to console captures of those builds.

## Measuring it

`make -C pcfx gfxbench` builds the bench and test disc twice from one source (`pcfx/src/prog/gfxbench.c`): against libpcfx
(`build/pcfx_gfxb/old/gfxb.cue`) and against libgamefx (`build/pcfx_gfxb/new/gfxb.cue`). `pcfx/tools/gfxbench.sh` boots both headless and
prints the two columns side by side; it fails if a libgamefx test fails or a disc read delivers other bytes than libpcfx's. On a console the
same numbers are on the screen.

## Changes from libpcfx

At the fork all four programs linked with it were byte-identical to the libpcfx build.

### Bugs fixed

Each one is a test on the bench disc (libpcfx fails all five, libgamefx passes them).

| function | libpcfx | libgamefx |
|---|---|---|
| `tetsu_set_vdc_palette`, `tetsu_set_king_palette` | wrote TETSU registers 4..6 with `out.b`: the high byte (VDC sprite base, KING BG1 and BG3 bases) stayed 0 | `out.h` |
| `king_set_bat_cg_addr` | register `0x20 + 2 * bg`: BG2 wrote 0x26/0x27 (nothing), BG3 wrote BG2's 0x28/0x29 | BG2 0x28/0x29, BG3 0x2A/0x2B |
| `timer_stop` | cleared control bit 0 (the interrupt enable): the counter kept running | clears bit 1 |
| `irq_get_level` | returned PSW bits 16..19 in place (level << 16) | 0..15, as `irq_set_level` takes it |
| `eris_scsi_data_out` | stepped the pointer before the first byte: sent `buf[1..len-1]` and left the drive waiting in DATA OUT; unbounded REQ waits | sends `buf[0..len-1]`, every wait bounded |
| `crt0` | `movea 0x8001` sign-extends to 0xFFFF8001: the start-up cache clear cleared nothing | `ori` |
| `crt0` | left the RAINBOW transfer of the BIOS start-up screen running (a cartridge boot does not stop it; it takes most of KRAM's bandwidth) | KING register 0x40 = 0 at start-up |

### CD-DA (`eris/cdda.h`), 2026-12-28

libpcfx's player sent `D8` with PLAY = 1 and `D9` behind it and waited for the drive inside `eris_cdda_music_pump`. It is now the method of Rusty,
Z-Fighter and FE_game: `D8` seek and pause, its answer, `D9` (repeated alone when refused), one `DD`; positions from the disc's TOC. The pump sends one
command or looks once for its answer. In pcfxemu, on the same program, a track change held the frame loop for 10 to 17 fields before (up to 65 with a
CD-R's seek times), now for none (2 or 3 with a CD-R's). This version has not run on a console; the three games' own drivers have.

Programs written for the old functions build and run unchanged. What differs:

- `CDDA_MODE_NORMAL` is 3 (stereo, once). It was 1, which the drive's manual gives as "left channel only".
- A data read no longer restarts the track: the music goes on from where it was.
- `eris_cdda_play` returns 0 also when the drive did not answer, and returns when the track plays, which can take seconds.
- `eris_cdda_music_init` reads the TOC and returns 1 or 0 (it returned nothing).
- `eris_cd_read*` take the answer of a music command in flight first. A program that reads with its own `eris_scsi_command` calls `eris_cdda_before_read()`.
- New: `eris_cdda_music_pump_fields`, `eris_cdda_music_over`, `eris_cdda_first_track`, `_last_track`, `_data_track`, `_track_lba`, `eris_cdda_music_debug`.
- `cdda.o` is 5.4 KB of code (1.4 before); it is linked only into programs that use it.

### Speed

Measured by `pcfx/tools/gfxbench.sh` (pcfxemu, the hardware-fitted timing model; ns per operation, the disc rows in ms, the drive kept
reading for 7 s first so its motor is at speed):

| row | libpcfx | libgamefx | speedup | what changed |
|---|---:|---:|---:|---|
| palette entry x256 | 1588 | 1124 | 1.41x | `tetsu_set_palette` inline |
| palette, bulk | 1541 | 349 | 4.41x | `tetsu_set_palette_n`: address set once (the palette steps it), four entries a loop |
| `irq_restore(irq_disable())` | 1817 | 746 | 2.44x | inline |
| KRAM write x4096 | 886 | 607 | 1.46x | `king_kram_write` inline |
| KRAM write, bulk | 932 | 560 | 1.67x | `king_kram_write_n` |
| KRAM read x4096 | 1491 | 1130 | 1.32x | `king_kram_read` inline |
| KRAM read, bulk | 1491 | 852 | 1.75x | `king_kram_read_n` |
| VDC register | 935 | 560 | 1.67x | `vdc_setreg` inline |
| VRAM write x4096 | 1025 | 606 | 1.69x | `vdc_vram_write` inline |
| VRAM write, bulk | 1072 | 327 | 3.28x | `vdc_vram_write_n` |
| SCSI phase | 1259 | 979 | 1.29x | one status read and a 64-byte table, inline |
| pad read | 73539 | 73550 | 1.00x | (the pad's own serial time) |
| BG scroll | 1818 | 1118 | 1.63x | `king_set_scroll` inline |
| BG BAT/CG address | 1632 | 1119 | 1.46x | `king_set_bat_cg_addr` inline (and fixed) |
| CD -> RAM, PIO, 256 KB | 2116 ms | 1403 ms | 1.51x | `eris_scsi_data_in` rewritten |
| CD -> KRAM, PIO, 64 KB | 683 ms | 523 ms | 1.30x | the same, a sector a call, `king_kram_write_n` |
| CD -> RAM, DMA, 256 KB (32 KB window) | 1706 ms | 1618 ms | 1.05x | `eris_cd_read_dma`'s copy-out streamed by `king_kram_read_bytes` |
| CD -> KRAM, DMA, 64 KB | 421 ms | 388 ms | 1.09x | (the stamps and probes inline) |

In the game (the same disc linked against two libraries that differ only in `eris_scsi_data_in`, booted with `pcfx/tests/smoke_story.cmd`,
`g_pfx_reads` logged every field): the title's loads finish 48 fields (0.8 s) sooner, and the 35th read of the story intro 177 fields (3 s) sooner.

`eris_scsi_data_in`: libpcfx called `eris_scsi_get_phase` (a call and a chain of compares) for every byte and selected KING register 1
twice a byte. libgamefx reads the status once a byte (`(status & 0x7E) == 0x64` is "a byte offered in DATA IN"), selects register 1 once,
stores the byte while the drive takes ACK, and puts no conditional branch straight after a flag-writing instruction (the V810 holds such a
branch 2 clocks). The timeouts are libpcfx's.

### The DMA paths: where their time goes

The copy-out is not what makes a DMA read to RAM slow; the commands are. Measured on the bench disc (libgamefx, the same 256 KB):

| read | ms |
|---|---:|
| one READ(10), one count-0 DMA straight into KRAM | 1028 |
| eight READ(10)s of 32 KB into KRAM, back to back, no copy-out | 1481 |
| `eris_cd_read_dma`, 128 KB window (2 commands) | 1216 |
| `eris_cd_read_dma`, 32 KB window (8 commands) | 1618 |
| `eris_cd_read_dma`, 16 KB window (16 commands) | 2153 |
| `eris_cd_read` (PIO, one command) | 1444 |

Every READ(10) after the first costs about 65 ms, most of a turn of the disc, whether or not the CPU copies anything in between: the drive
stops at the end of a command and waits for the next sector to come round again. So a DMA read to RAM is only as fast as its window is
large, and below about 64 KB it is slower than PIO. One command drained in chunks avoids it: `eris_cd_read_hudson` (below) reads the same
256 KB through a 32 KB window in 1072..1090 ms. The doom matrix's counted arms failed on a console (docs/CD_DMA_MATRIX_RESULTS.md), but in the
manual's shape, not the retail driver's; the Hudson shape is not yet run on a console (`make -C pcfx cdbench`). The bulk copy-out saves
about 10 ms a 32 KB piece. Callers should give `eris_cd_read_dma` the largest window they can spare, and read straight into KRAM
(`eris_cd_read_kram`) when the data's home is KRAM anyway.

The bounce window's address is a CPU cursor: it carries the page in D31, like `eris_cd_read_kram`'s (`0x80000000 | word` for page 1). Without
it the stamps, probes and copy-out go to page 0 while the engine writes the page set by `king_set_kram_pages`, and every read fails its check.

### Inline functions

The small register functions are `static inline` asm in the headers, under the same names (`#define irq_disable gfx_irq_disable`, ...):
`irq_disable/enable/restore/set_mask`, `in8/16/32`, `out8/16/32`, `tetsu_set_palette`, `tetsu_get_raster/field`, `tetsu_is_displaying`,
`tetsu_set_vdc_palette`, `tetsu_set_king_palette`, `king_set_kram_read/write`, `king_kram_read/write`, `king_set_kram_pages`,
`king_set_bg_mode`, `king_set_bat_cg_addr`, `king_set_scroll`, `king_enable/disable_microprogram`, `king_set_kram_mode`, `vdc_setreg`,
`vdc_set_vram_write`, `vdc_vram_write`, `vdc_status`, `timer_set_period`, `timer_read_counter`, `timer_read/write_control`,
`eris_scsi_get_phase`. The library still has the out-of-line ones (for asm callers). `-DGAMEFX_NO_INLINE` turns the inline versions off;
`LIBGAMEFX` (from `<pcfx/types.h>`) tells code it builds against libgamefx.

### Additions

`tetsu_set_palette_n(first, src, n)`, `king_kram_write_n(src, n)`, `king_kram_read_n(dst, n)`, `king_kram_fill_n(value, n)`,
`vdc_vram_write_n(chip, src, n)`: asm streams, one register select, four words a loop. `eris_scsi_phase_lut`: the phase table.

`eris_cd_read_hudson(lba, buf, size, scratch, words)` / `eris_cd_read_hudson_blk(..., block, ...)`: CD to RAM as the retail games' Hudson driver
reads (libpcfx docs/RETAIL_SCSI_TRACE.md): one READ(10), counted chunks re-armed mid-phase with the driver's sequences (TCR, ICR, MODE = 2, REG.0B read,
REG.09, REG.0A = bytes + 1, REG.0B = 3, REG.07), the end polled on KING status D13 instead of taken as the interrupt, MODE walked 3, 1, 0 after each; the
two halves of the window ping-pong, so a chunk is copied out while the next fills. At the end REG.0B = 0 and REG.07 is read: a caller's interrupt handler
does not ack the SCSI DMA or the 5380 as the driver's does, and without it the game's viewer stormed. `_blk` takes the drive's block length (2324 for
Mode 2 Form 2). Only `size` bytes are written to buf.

`king_kram_read_bytes(dst, bytes)`, `king_kram_write_bytes(src, bytes)` (`src/kram.c`): the KRAM streams for byte buffers of any alignment
(byte 2k is the low half of word k, as the V810 reads a u16); an aligned buffer goes through the asm streams.

Streams of computed values, inline: `tetsu_palette_at(first)` then `tetsu_palette_put(colour)`; `king_kram_stream()` then
`king_kram_put(word)` / `king_kram_get()`; `vdc_vram_stream(chip)` then `vdc_vram_put(chip, word)`. Each selects its data register once,
so each later access is one port access. An interrupt handler that selects another register of the same chip in between has to put the
select back (the game's handlers do: KING's select is restored, the card view's leaves VDC 0 on its data register, and none writes TETSU).
