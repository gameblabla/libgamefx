# libgamefx: the PC-FX V810 library, a fork of libpcfx (README.md). It builds on its own, in this tree or outside it.
#
#   make                                  libgamefx.a and crt0.o into ./build
#   make BUILD=/some/dir                  the same, into another directory
#   make -C /path/to/libgamefx            build from anywhere (the output goes to the directory make runs in)
#   make -f /path/to/libgamefx/Makefile   the same, from any directory
#   make clean                            remove the outputs of this BUILD
#
# The toolchain is the GNU V810 one (v810-gcc 4.9.4, v810-as, v810-ar), or V810 LLVM when V810_LLVM is set (see below). It is looked for in /opt/v810-gcc, then in
# $(TK)/toolchain/v810-gcc; set V810_GCC to use another install. Flags are those of the FE_game build (pcfx/Makefile,
# $(GFX_LIB)), so BUILD=<FE_game>/build/pcfx/libgamefx gives the same archive that build links against.

SRC       := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
BUILD     ?= $(CURDIR)/build

TK        ?= $(HOME)/Documents/DEV/pcfx_toolchain

ifneq ($(V810_LLVM),)
# clang from github.com/gameblabla/v810-llvm-pcfx (V810_LLVM = its install). The v810-unknown-pcfx target keeps the v810-gcc ABI
# and the leading "_" on symbols, so the archive links with GCC-built code and with newlib/libgcc from v810-gcc. Link with ld.lld.
GCC       := $(V810_LLVM)/bin/clang --target=v810-unknown-pcfx
AS        := $(GCC) -c
AR        := $(V810_LLVM)/bin/llvm-ar
GCCONLY   :=
ifeq ($(wildcard $(V810_LLVM)/bin/clang),)
$(error no clang at $(V810_LLVM)/bin/clang: set V810_LLVM=... to a v810-llvm-pcfx install)
endif
else
V810_GCC  ?= $(if $(wildcard /opt/v810-gcc/bin/v810-gcc),/opt/v810-gcc,$(TK)/toolchain/v810-gcc)
GCC       := $(V810_GCC)/bin/v810-gcc
AS        := $(V810_GCC)/bin/v810-as
AR        := $(V810_GCC)/bin/v810-ar
GCCONLY   := -mno-prolog-function

ifeq ($(wildcard $(GCC)),)
$(error no V810 toolchain at $(V810_GCC): set V810_GCC=... to the install that has bin/v810-gcc, v810-as and v810-ar, or V810_LLVM=...)
endif
endif

CFLAGS    ?= -O3              # the level of the FE_game build; cdda.c is built with CDDA_CFLAGS
CDDA_CFLAGS ?= -Os
COMMON    := -I$(SRC)include -Wall $(GCCONLY) -ffunction-sections -fdata-sections

# libpcfx's member order (the archive is linked in this order by the FE_game build)
GFX_OBJS  := v810.o tetsu.o king.o romfont.o bkupmem.o std.o timer.o cd.o contrlr.o vdc.o sound.o scsi.o filesys.o filesys_asm.o cdda.o kram.o llvm_rt.o
OBJS      := $(addprefix $(BUILD)/,$(GFX_OBJS))
LIB       := $(BUILD)/libgamefx.a
CRT0      := $(BUILD)/crt0.o       # the programs' start-up code, linked first by their own link lines
HDRS      := $(wildcard $(SRC)include/*/*.h)

.PHONY: all clean
all: $(LIB) $(CRT0)

$(BUILD):
	mkdir -p $@

$(BUILD)/%.o: $(SRC)src/%.S | $(BUILD)
	$(AS) $< -o $@
$(BUILD)/cdda.o: $(SRC)src/cdda.c $(HDRS) | $(BUILD)
	$(GCC) $(CDDA_CFLAGS) $(COMMON) -c $< -o $@
$(BUILD)/%.o: $(SRC)src/%.c $(HDRS) | $(BUILD)
	$(GCC) $(CFLAGS) $(COMMON) -c $< -o $@

$(LIB): $(OBJS)
	rm -f $@
	$(AR) rcs $@ $(OBJS)

clean:
	rm -f $(OBJS) $(LIB) $(CRT0)
	-rmdir $(BUILD) 2>/dev/null
