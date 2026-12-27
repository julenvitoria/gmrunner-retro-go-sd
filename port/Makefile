# gmrunner as a Retro-Go SD external core.
#
#   make -C port            build + pack -> port/gmr.bin (copy to /cores/ on the card)
#   make -C port clean
#
# The runner's sources (../src, everything but the PC's main.c) are built
# with -DGMR_CONSOLE; gmr_main.c is the firmware side (video, audio, input,
# the frame loop) and gmr_heap.c the allocator. Rules: sdk/Makefile, the
# SDK vendored from sylverb/game-and-watch-retro-go-sd external_cores
# (sdk/SDK_VERSION), the same snapshot DosAT-retro-go-sd ships.

CORE_NAME  := gmr
CORE_ENTRY := app_main

CORE_C_SOURCES := \
gmr_main.c \
gmr_heap.c \
gmr_libc.c \
../src/data.c \
../src/vm.c \
../src/inst.c \
../src/builtins.c \
../src/draw.c \
../src/audio.c \
../src/vorbis.c \
../src/ds.c \
../src/part.c \
../src/fmt.c \
../src/keymap.c

CORE_C_INCLUDES := -I../src -I../third_party/tlsf

# COVERFLOW and the cheat fields must match the release firmware's layout of
# retro_emulator_file_t (ACTIVE_FILE): COVERFLOW fields sit before cheat_*.
# The heap is ours (gmr_heap.c, TLSF over RAM_EMU): the SDK's malloc goes to
# the firmware's AHB heap, ~56 KB, and the runner needs several hundred.
CORE_C_DEFS := \
-DGMR_CONSOLE \
-DCOVERFLOW=1 \
-DCHEAT_CODES=1 \
-DMAX_CHEAT_CODES=13 \
-DGW_CORE_BRIDGE_DISABLE_SDK_MALLOC \
-std=gnu99 \
$(EXTRA_DEFS)

# a diagnostic build beside the normal one, its log tracing the first
# frames: make -C port EXTRA_DEFS=-DGMR_TRACE BUILD_DIR=build-trace PACKED_BIN=gmr-trace.bin

# The interpreter and the blitter are the frame's cost: speed over size.
OPT := -O2

# libm (sin, cos, atan2, fmod, ...) from the toolchain's newlib, hard-float.
CORE_LDLIBS := -lm

GNW_CORE_SDK := sdk
# with the code of every frame in ITCM
CORE_LDSCRIPT := gmr_core.ld
BUILD_DIR := build

include $(GNW_CORE_SDK)/Makefile

PACKED_BIN := gmr.bin
PAD_LOGO := assets/pad.png
HEADER_LOGO := assets/header.png
# the version the pause menu's Info shows: a git tag when there is one,
# else VERSION (X.Y.Z, raised with each core handed out)
CORE_VERSION ?= $(shell git describe --tags --dirty 2>/dev/null || cat VERSION 2>/dev/null || echo NOTAG)

.PHONY: pack
pack: $(TARGET_BIN) $(PAD_LOGO) $(HEADER_LOGO)
	$(V)$(ECHO) [ PACK CORE ] $(PACKED_BIN)
	$(V)python3 $(GNW_CORE_SDK)/tools/pack_core.py \
		--elf $(TARGET_ELF) --bin $(TARGET_BIN) \
		--system-name "GameMaker" --dirname gmr \
		--extensions "gmr" \
		--core-name "gmrunner" \
		--version "$(CORE_VERSION)" \
		--pad-logo $(PAD_LOGO) \
		--header-logo $(HEADER_LOGO) \
		--out $(PACKED_BIN)

all: pack

clean::
	$(V)rm -f $(PACKED_BIN)

# Data structures and particles are called a few times a frame at most:
# size over speed (they would take ~25 KB more of the heap's RAM at -O2).
$(BUILD_DIR)/ds.o $(BUILD_DIR)/part.o: OPT := -Os
# the interpreter's dispatch at the end of every handler, as it is written:
# GCC joins them all into one (its jump never guessed right) unless told
$(BUILD_DIR)/vm.o: OPT := -O2 -fno-gcse -fno-crossjumping --param max-goto-duplication-insns=40
