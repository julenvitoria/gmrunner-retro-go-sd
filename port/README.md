# gmrunner on the Game & Watch (Retro-Go SD external core)

`make -C port` builds `port/gmr.bin`, a Retro-Go SD **external core**: copy it
to `/cores/` on the card and the launcher shows a **GameMaker** tab listing
`/roms/gmr/*.gmr`: packs made with `tools/gmr_prep.py` from the game as it
was downloaded (zip, apk, 7z, a directory), see the main README.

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
- **Memory.** The core's code (~140 KB at `-O2`) and BSS (~26 KB) are linked
  into RAM_EMU (724 KB); the rest, ~550 KB, is the runner's heap. The
  firmware's own `malloc` is the AHB heap (~56 KB), far too small, and the
  RAM_EMU pool cannot free, so the core brings TLSF. Spelunky in a level needs
  ~470 KB with its music converted (`--music-rate 22050`); with Ogg music
  (~570 KB) it does not fit yet.
- **Screen.** The runner draws RGB565 straight into the LCD's back buffer,
  its frame centred on the 320x240 panel; games larger than the panel are
  refused for now (no scaling yet).
- **Sound.** The runner's mix at 22,050 Hz, summed to mono, scaled by the
  menu volume, one DMA half-buffer per game frame; the loop is paced by the
  firmware at the room's speed.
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
- **Not yet:** save states, scaling, frame skipping.
  A 45 MB pack fills most of the flash cache (~50 MB on a 64 MB console
  with the stock firmware kept), shared by every cached game.
  The launcher's resume-at-boot asks to start paused; with no save state to
  hold still for, the core starts running.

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

Spelunky (`--music-rate 22050` pack, 8.2 MB), `timelines/spelunky-level.tl`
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
folder: 45.5 MB, music kept as Ogg): the firmware takes ~65 s of gwemu time
to cache the pack into flash, then the ROM check, intro, title, the king's
cutscene and the map run at 60 frames a second, and with A (Z) pressed
every few seconds and then right and jumps, the player reaches level 1-1 and
plays it (score, lives, timer). The Ogg music decodes on the console (the
mix carries it from the intro on); heap 216 KB at most, nothing refused.

With the `spelunky.keys` that `gmr_prep.py` writes (A jump, B whip, TIME+A
bomb, TIME+B rope, GAME+A item, GAME+LEFT/RIGHT run...), all 16 mappings
load and TIME+A throws a bomb in the level (the HUD's 4 bombs drop to 3, and
the player, standing on it, dies of it).

Two things the console's C library does differently: it has no floating
point in printf (numbers are written by `src/fmt.c`, on both builds, checked
against printf by `make test`), and GCC turns a `malloc` + `memset` into a
call to `calloc` (so `calloc` must not be built that way).
