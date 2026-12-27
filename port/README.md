# gmrunner on the Game & Watch (Retro-Go SD external core)

`make -C port` builds `port/gmr.bin`, a Retro-Go SD **external core**: copy it
to `/cores/` on the card and the launcher shows a **GameMaker** tab listing
`/roms/gmr/*.gmr`: packs made with `tools/gmr_prep.py` from the game as it
was downloaded (zip, apk, 7z, a directory), see the [main README](../README.md)
and, for the details, [docs/engine.md](../docs/engine.md).

| file | what |
|---|---|
| `gmr_main.c` | `app_main`: the heap, loading the pack, the frame loop, screen, sound, keys |
| `gmr_heap.c` | `malloc`/`free` for the runner: TLSF (`third_party/tlsf`) over RAM_EMU |
| `gmr_libc.c` | the two libc calls nothing else provides (`atof`, `strdup`) |
| `sdk/` | the core SDK, vendored as DosAT-retro-go-sd ships it (`sdk/SDK_VERSION`) |
| `assets/` | the launcher's 1-bit logos |

## How it fits

- **The pack** is cached by the firmware from the SD card into the QSPI flash
  (`odroid_overlay_cache_file_in_flash`) and read in place, as the PC build
  reads a mapped file: nothing of the game is copied to RAM.
- **Memory.** The core's code (~208 KB) and BSS (~41 KB) are linked into
  RAM_EMU (724 KB); the rest is the runner's heap, with the core's DTCM and
  part of the firmware's AHB heap added (capped at 96 and 44 KB, for save
  states): 612 KB in all (`gmr_heap_size`). The firmware's own `malloc`
  alone (AHB, ~56 KB) is far too small and the RAM_EMU pool cannot free, so
  the core brings TLSF. Most of the code is `-O2`; what a game calls a few
  times a frame at most -- the data structures, the particles and the
  second round of engine functions -- is `-Os` (at `-O2` they took ~45 KB
  more of the heap), and the blend factor modes are out of line (inlined,
  they made `plot()` and `draw_rect()` 15 KB). Spelunky: 438 KB at most
  under gwemu, nothing refused.
  Out of memory, the core first gives its off-screen frame back and draws
  straight into the LCD (`gmr_direct`); refused again, it stops the game with
  an "out of memory" screen (`gmr_heap_exhausted`). It used to hand NULL to
  a runner that mostly does not test for it, and on the STM32H7 a write
  through NULL lands in ITCM: Spelunky, changing language until the heap
  ran out, ended in a HardFault in `tlsf_free` seconds later. Allocations
  whose callers cope -- a surface's pixels, a decoder for an Ogg sound, an
  included image for `sprite_add` -- are marked `gmr_heap_soft` and still
  just fail.
- **ITCM** (`gmr_core.ld`, a segment of its own in the core's file). The
  code of every frame -- the interpreter, the instances, the drawing, the
  allocator -- runs from the 64 KB of ITCM: ~62 KB of it used, and as much
  more heap in RAM_EMU. What those files hold and a frame does not need is
  marked `COLD` and stays in RAM_EMU; an ITCM that overflows stops the link.
  Its first 512 bytes are left as zeros, for reads through NULL. DTCM is a
  heap of its own, small blocks first, once the game is loaded, and the
  bytecode run most is copied there (`hot_run`, src/vm.c).
- **Screen.** The LCD's buffers are strongly-ordered memory (the firmware's
  MPU: no cache, no write buffer, every access waits for the bus), so the
  runner draws its frame into an off-screen buffer in cached RAM, copied
  whole into the LCD's back buffer, centred on the 320x240 panel with a black
  border, when a frame is shown (~125 K cycles). If memory runs short the
  core gives that buffer back and draws straight into the back buffer
  (`gmr_direct`). A game larger than the panel is drawn scaled down to fit
  (`draw_fit`: the frame above is the scaled one, Sokobrawn's 960x768 at
  300x240), and while it is, the scale is worked out every frame from what
  the frame shows -- the view, or a room without one -- since GameMaker
  sizes its window to each room (Sokobrawn's and Pull Chain's menus are 3x
  their levels). Under gwemu: Sokobrawn and Livid Meadow (384x216 at
  320x180) at 60 frames a second, 180 KB of heap.
- **Frame skip.** When the firmware's pacer is behind it does not show a
  frame: the game still runs it, Draw events and all, but nothing is drawn
  to the frame (`draw_skip`; at most 3 in a row). The game's state does not
  depend on it: on the PC `--draw-every 2` or `3` gives the same frames
  where drawn and the same logs.
- **Sound.** The runner's mix at 22,050 Hz, summed to mono, scaled by the
  menu volume, one DMA half-buffer per game frame; the loop is paced by the
  firmware at the room's speed. Muted, the ring is played at volume 0, so
  it keeps draining: with the firmware's "silent" flag it did not, and
  every game ran at ~14 frames a second with the volume at 0.
- **Keys.** `/roms/gmr/<pack name>.keys`, a text file beside the pack, maps
  the buttons to the game's keys (`src/keymap.c`): `A = Z`, `GAME = ENTER`,
  and chords whose last button fires them while the others are held --
  `TIME+A = A` (Spelunky's bomb), `GAME+RIGHT = SHIFT, RIGHT` (running). A
  button held for a chord gives nothing of its own; tapped alone it gives
  its key on release. `tools/gmr_prep.py` writes one from the keys the game
  reads (`tools/gmkeys.py`); without one: D-pad -> arrows, A -> Z, B -> X,
  GAME -> Enter, TIME -> Escape (Zelda's START/SELECT -> Space/Shift).
  PAUSE/SET is the firmware's menu. `gmr_keys_loaded` says how many mappings
  were read.
- **Saves** go to `/data/gmr/<pack name>/`.
- **Save states** (the pause menu's Save / Reload, and the state Power off
  leaves for the next start-up): the core's data and BSS and its heap
  regions, written as they are between two frames (free heap blocks zeroed
  first, 256-byte chunks of zeros left out: Maldita Castilla's intro
  ~330 KB) and read back over the same addresses. That holds only while the
  memory is where it was, so the header records it -- a CRC of the core's
  code and every region -- and a state that does not match (another core
  build) is refused, not loaded. The pack may have moved: the flash cache is
  a ring, and games cached since may have overwritten it, so it was cached
  again elsewhere. Then, the same pack (size, CRC of its first and last
  64 KB), every pointer into it is moved after it (`game_rebase`: the
  Game's, string constants', playing voices' and Ogg decoders'); the PC's
  `--rebase-at FRAME` moves the file mid-run and makes the old copy
  unreadable, and Maldita Castilla (pack and data.win), Spelunky and Super
  Crate Box play on frame for frame, sound and all. The heap's DTCM and
  AHB parts are rounded to 4 KB and capped (96 and 44 KB), as the firmware's
  own use of AHB moves its free space from one start-up to another. Under
  gwemu: saved from the menu, reloaded after another start-up; Power off,
  and the next start-up resumed there; and a probe's save-then-load
  (`gmr_ss_request = 3`) gives the same game state a frame after either
  (`gmr_ss_hash_save` = `gmr_ss_hash_load`).
- The flash cache is ~50 MB on a 64 MB console with the stock firmware kept,
  shared by every cached game: `gmr_prep.py` aims a pack at 36 MB at most
  (Maldita Castilla: 34.2 MB, its music re-encoded).
- **Sound** is mixed at 22,050 Hz, and a voice at another rate is stepped
  through without a filter: `gmr_prep.py` resamples (low-passed) whatever
  is faster when it packs, so nothing is stepped over on the console.
  A frame's mix goes into a 4,096-sample ring that the firmware's SAI DMA
  interrupt plays from (`pcm_attach`/`pcm_fill`), at most three frames
  queued; a frame draws only with more than one queued, else it runs
  without drawing and the queue refills. Written straight into the DMA
  half, as at first, a frame over 16.7 ms left the half playing the sound
  of two frames before and the next frame wrote over the one after: under
  gwemu `--icount 2`, Maldita Castilla to level 1-1, 294 halves overwritten
  and 301 played stale in 5,595 frames, and 199 stretches of the SAI's
  recording a copy of the audio 33 ms before -- the crackle heard on the
  console. With the ring: none, no silence (`gmr_snd_under`, the samples
  the DMA did not find, is 0), and as many frames drawn (5,413 of 5,752).
  The launcher's resume-at-boot asks to start paused; with no save state to
  hold still for, the core starts running.

- **A sound DMA that does not run.** The frame loop waits for the SAI
  DMA's interrupt to take a half of the queue (`audio_pace`). On the
  console, from v0.4.1 on, Maldita Castilla reset by watchdog every time
  at its first frames: the DMA had not started, and the wait had no end.
  It depended on timing alone (7 KB more code that the game never runs
  brought it on; a build printing a line a phase took it away; gwemu has
  no such timing). The wait now refreshes the watchdog and, after 200 ms
  with the DMA standing still, drops the queue and starts the sound again,
  printing `the sound DMA stood still` (`gmr_snd_stalls` counts it). A
  probe sets `gmr_snd_test_stall = 1` to stop the DMA on purpose: under
  gwemu the old wait froze at that frame, the new one goes on.
- **A diagnostic build**, its log naming every phase of every frame (the
  crash screen shows the log's tail): `make -C port EXTRA_DEFS=-DGMR_TRACE
  BUILD_DIR=build-trace PACKED_BIN=gmr-trace.bin` (`TRACE()` in the
  runner, `gmr_trace()` here).

## Testing under gwemu (tier 2)

With DosAT-retro-go-sd checked out beside this repository (its scripts and
its firmware build in `references/game-and-watch-retro-go-sd/build`), gwemu on
`PATH` and `pip install gnwmanager`:

```bash
G=$PWD                                  # this repository
cd ../DosAT-retro-go-sd
python3 scripts/sdcard.py --image $G/build/run/sd.img --size-mb 128 \
    --core $G/port/gmr.bin --core-name gmr \
    --rom $G/build/run/game.gmr --rom-dir gmr --config-out $G/build/run/CONFIG
python3 scripts/probe.py --retrogo --sd $G/build/run/sd.img \
    --elf $G/port/build/gmr_core.elf --timeline timelines/start-preselected-game.tl \
    --watch gmr_stage,gmr_frames,gmr_heap_used,gmr_heap_peak --samples 8 --interval 4
```

`/CONFIG` preselects the game, so the firmware launches it at boot.
`gmr_stage` is how far start-up got (2 heap, 3 pack cached, 4 loaded,
5 running, 0xDEAD failed, with the reason on screen and in the log);
`gmr_frames` the game frames run; `gmr_heap_used`/`_peak` the heap.
gwemu does not model timing: frame rates and CPU load there are not
measurements.

Spelunky (`--music-rate 22050` pack, 7.9 MB), `timelines/spelunky-level.tl`
(the PC regression's presses): the firmware caches the pack into flash, the
intro and the title draw, GAME passes the intro, the player walks to the
START door and into the first level -- the same level as on the PC (741
instances), HUD and all -- runs, jumps and whips, at the game's 30 frames a
second in gwemu. Heap: 279 KB on the title, 437 KB in the level, 450 KB at
most, of 552; no allocation refused (`gmr_heap_fails`). Sound: gwemu's
recording of the SAI (`probe.py --audio-wav`) is silent through the intro,
as on the PC, and carries the music from the title on, at the level the
menu volume (31 of 255 by default) gives the PC's mix (`gmr_snd_*` watch
the mix and what was written). Super Crate Box (240x160, centred) boots to
its name prompt, and A types a `z` into it.

Maldita Castilla (bytecode 14, 288x216 centred, `gmr_prep.py` from its
folder: first 45.5 MB with its music as Ogg, ~65 s of gwemu time to cache;
now 29.6 MB, the music re-encoded mono at 22 kHz, ~35 s): the firmware
caches the pack into flash, then the ROM check, intro, title, the king's
cutscene and the map run at 60 frames a second, and with A (Z) pressed
every few seconds and then right and jumps, the player reaches level 1-1 and
plays it (score, lives, timer). The Ogg music decodes on the console (the
mix carries it from the intro on); heap 216 KB at most, nothing refused.

With the `spelunky.keys` that `gmr_prep.py` writes (A jump, B whip, TIME+A
bomb, TIME+B rope, GAME+A item, GAME+LEFT/RIGHT run...), all 16 mappings
load and TIME+A throws a bomb in the level (the HUD's 4 bombs drop to 3, and
the player, standing on it, dies of it).

**Speed, Maldita Castilla level 1-1** -- the heaviest of the three: 208 K
pixels a frame at 60 fps under an old-TV overlay of partial alpha over the
whole screen. Host instructions a frame 7.03 M -> 5.10 M (branch-free
translucent stores, the scaled overlay blended straight from its row).
Under gwemu, `probe.py --icount 0` makes the core's DWT counters
(`gmr_cyc_mean`/`_max`, the game's work a frame; `gmr_cyc_present`, the
copy) count executed instructions: about 4.5 M a drawn frame. With
`--icount 2` (4 ns an instruction, ~250 M a second: a little faster than
the console, whose cycles a DosAT instruction takes 1.4 of) the firmware's
pacer acts as on the console would: the game holds its 60 frames a second
and shows ~53 (`gmr_frames`, `gmr_skipped`, `gmr_tick`). gwemu models no
cache, so what drawing off-screen saves on the console is not in that
figure; a measurement on the console is: its pause menu shows FPS and
BUSY. Up to v0.4.6 BUSY also counted the wait for the panel's previous
swap (the firmware's `lcd_sleep_while_swap_pending()` sleeps with a bare
`__WFI` the CPU monitor never hears of): it read ~93% in Maldita Castilla
with the overlay on or off. The core now waits through `cpumon_sleep()`
(`wait_swap`), so BUSY is the frame's work.

A game slower than real time never gets its sound queue ahead of the
frame, and `audio_can_draw()` refused every frame: Pac-Man ROM, Pentasma
and Neo-Gensokyo ran with the screen still on "Caching game file". At most
3 frames in a row now go undrawn. What a game is behind by is remembered,
two frames at most (`DEBT`), and made up for by frames not drawn: a game
whose drawn frame lasts more than the queue lost a little at each one
(Pentasma: 55 frames a second, 60 with it). The heap gives up the off-screen frame
only for an allocation the game cannot go on without, and only when that
with all that is free could hold it -- never for one its caller copes
without (a surface, an Ogg decoder): TLSF rounds a large request up past
the very block just freed, and the frame could not be had again (Tempus
Locus lost it at its first step for a surface that never fitted). To run that measurement without re-caching a large pack under icount,
boot once normally with `--keep-temp` and start the icount run from the
kept `extflash.bin` (a `--firmware-dir` holding it) and `sdcard.img`.

**Where the console's time goes** -- not where the PC's does. Sampling the
PC of the console's binary under gwemu (`probe.py --icount 2 --samples 900
--interval 0.08 --reg lr`, the samples in level 1-1 mapped to source lines
with `arm-none-eabi-addr2line` on a `make OPT="-O2 -g"` build, whose binary
is the same) found, besides drawing: `memcpy` calls for every file word the
VM read (`-mno-unaligned-access`: see gm.h's `ld32`/`rd32`), string
constants made and freed every frame with a `strlen` over the external
flash, `strcmp`/`strlen` through the firmware's table, per-pixel mask tests
for boxes, and a scan of every instance for each `obj.var`. With those gone
(and tighter translucent loops), the work a frame in level 1-1, in units of
1024 DWT cycles (`gmr_work_k`, `gmr_work_drawn_k` and `gmr_drawn` summed
over the level's ~5,800 frames): drawn 4,835 -> 4,121, not drawn 682 ->
430. What is left of a drawn frame is mostly blending: the old-TV overlay
(62 K pixels) and the storm clouds drawn at alpha 0.9 (~60 K, ~11
instructions each). The overlay's loop takes two pixels a 32-bit load and
store, each spread with a halfword pack (`PKHBT`/`PKHTB`): 12 instructions
a pixel where one at a time took 15. With the overlay switched off in the
game's pause menu ("DISABLE OVERLAY") it is a single colour at alpha 80:
each of its rows is then blended as one colour, no lookups, at about 7.5
instructions a pixel. Both checked against the one-pixel blend, on the
host and as Cortex-M7 code under an emulator, at every alignment.

Two things the console's C library does differently: it has no floating
point in printf (numbers are written by `src/fmt.c`, on both builds, checked
against printf by `make test`), and GCC turns a `malloc` + `memset` into a
call to `calloc` (so `calloc` must not be built that way).
