# gmrunner, PC prototype.
#   make          -> build/gmrunner
#   make arm      -> the runner's core compiled for the Game & Watch's
#                    Cortex-M7 (packs only, no PC file/PNG code), and its
#                    code and static RAM sizes. Needs arm-none-eabi-gcc.
CC ?= cc
CFLAGS ?= -O2 -g -Wall -Wextra -Wno-unused-parameter -std=gnu99
CORE := src/data.c src/vm.c src/inst.c src/builtins.c src/draw.c src/audio.c src/vorbis.c src/ds.c src/part.c src/fmt.c src/keymap.c
SRC := $(CORE) src/main.c
OUT := build/gmrunner

ARM_CC := arm-none-eabi-gcc
ARM_CFLAGS := -DGMR_CONSOLE -mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard -mthumb \
              -Os -ffunction-sections -fdata-sections -Wall -Wextra -Werror \
              -Wno-unused-parameter -std=gnu99
ARM_OBJ := $(patsubst src/%.c,build/arm/%.o,$(CORE))

$(OUT): $(SRC) src/gm.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(SRC) -lm

build/arm/%.o: src/%.c src/gm.h
	@mkdir -p build/arm
	$(ARM_CC) $(ARM_CFLAGS) -c $< -o $@

arm: $(ARM_OBJ)
	arm-none-eabi-size -t $(ARM_OBJ)

# number formatting (src/fmt.c) against printf; the console's button mapping;
# the sounds a game keeps outside its data.win (tools/pack.py)
test: src/fmt.c tests/fmt_test.c src/keymap.c tests/keymap_test.c src/gm.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o build/fmt_test tests/fmt_test.c src/fmt.c -lm
	build/fmt_test
	$(CC) $(CFLAGS) -o build/keymap_test tests/keymap_test.c src/keymap.c
	build/keymap_test
	@if python3 -c 'import numpy, PIL' 2>/dev/null; then python3 tests/sounds_test.py; \
	else echo "sounds: not tested (no numpy or Pillow)"; fi

clean:
	rm -rf build

.PHONY: clean arm test
