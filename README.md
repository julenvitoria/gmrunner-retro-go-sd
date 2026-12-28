# gmrunner: GameMaker games for the Game & Watch (retro-go SD)

*[Leer en español](README.es.md)*

A **GameMaker Studio 1.x** game runner as an external core for the
**retro-go SD** firmware. It plays each game from its own `data.win`
(bytecode 14 to 16; an Android APK's `game.droid` is the same file).

- **No game is included.** Everyone makes the pack (`.gmr`) from their own
  copy of the game; there is no game data in this repository.
- **You do not need the game's source or project files.** The compiled game,
  as it is downloaded or bought, is all it takes (what `gmr_prep.py` accepts
  is below); it says so if a game is not GameMaker Studio 1.x.
- Graphics with transparency, rotation and surfaces; Ogg Vorbis music and
  sound effects; the game's own saves and retro-go's save states.
- It shows up in the retro-go launcher as the **GameMaker** tab.

## On the SD card

You need retro-go SD firmware v2.0.0-rc1 or later.

```
/cores/gmr.bin                     <- the core
/roms/gmr/maldita-castilla.gmr     <- each game, as a .gmr pack
/roms/gmr/maldita-castilla.keys    <- its buttons (optional), same name
```

The first time a game is opened, retro-go copies the pack into the console's
flash (a few seconds, more for a bigger pack); after that it starts straight
away. All games share that flash: about 50 MB on a 64 MB console with the
stock firmware kept. That is why a pack is kept to 36 MB at most.

## Making a game's `.gmr`

With [`gmr_prep.py`](tools/gmr_prep.py) (also in each
[release](https://github.com/julenvitoria/gmrunner-retro-go-sd/releases)'s
`gmrunner-tools-*.zip`), Python 3 and its dependencies:

```
pip install -r tools/requirements.txt
python3 tools/gmr_prep.py maldita_castilla.zip --out-dir sd/roms/gmr
```

(`maldita_castilla.zip` is the game as downloaded from
[Locomalito's page](https://locomalito.com/games/maldita-castilla). Each game
comes from its author; no pack is shared here.)

- It takes the game as downloaded: `.zip`, `.apk`, `.7z`, a self-extracting
  `.exe`, a folder or the bare `data.win`. It never runs anything from it.
- It converts graphics and sound to the console's formats and, if the music
  does not fit, re-encodes it (mono, 22 kHz) so the pack stays under 36 MB.
- Music that comes in files of its own (`.ogg` beside the `data.win`, in
  another folder of the download or in the `.apk` that comes with it) goes in
  too: give it the game whole. If one is missing it says which.
- It also writes the `.keys`, buttons suggested from the keys the game reads
  (fire or attack always on B). An existing one is left alone (it may be
  yours) unless `--replace-keys`.
- **Not supported:** GameMaker 8 and older, GameMaker Studio 2.
- A game with a screen larger than 320×240 is drawn smaller to fit (640×480
  at half, 960×540 at a third): it plays, but small text may be hard to
  read.
- What it does inside, made simple: [docs/converting.md](docs/converting.md).

## Setting the buttons (`.keys`)

A text file beside the pack, with the same name, that says which of the
game's keys each button gives (`A = Z`, `SELECT+A = A`...). `gmr_prep.py`
suggests one; the format and how to change it are in
[docs/buttons.md](docs/buttons.md). Without a `.keys`: D-pad = arrows,
A = Z, B = X, GAME = Enter, TIME = Esc.

## Controls

| Button | What it does |
|---|---|
| Those in the `.keys` | The game's keys |
| **PAUSE/SET** | retro-go's menu: save and load, quit, and **Info** with the core's version |
| **PAUSE/SET + D-pad** | Volume (left/right) and brightness (up/down) |

## Saves

- **The game's own** (high scores, saved games, options) go to
  `/data/gmr/<pack name>/`.
- **retro-go's:** from the menu (**PAUSE/SET**) save to any of its slots and
  come back to it whenever you like; power off and the console carries on
  where you left it when switched on.
- **They only work with the same `gmr.bin`.** After a core update older
  saves are refused: nothing is loaded and the game carries on as it was.
- If other games were opened meanwhile and the pack had to be copied into
  the flash again, the save still works.

## Tested games

26 games tested on the console: 18 run fine at their speed (among them
*Maldita Castilla*, *Spelunky* and *Super Crate Box*), 6 are playable but
not quite right, and 2 cannot be played because they are 3D. The list,
with each one's speed and what it does, is in [docs/games.md](docs/games.md).

## More

- [docs/games.md](docs/games.md): the tested games, one by one.
- [docs/buttons.md](docs/buttons.md): the `.keys` format.
- [docs/converting.md](docs/converting.md): what the conversion does, made
  simple.
- [docs/development.md](docs/development.md): building the core, CI and
  releases, and the technical documentation.

## Licence

Copyright (C) 2026 julenvitoria. GPL v2, like retro-go
([COPYING](COPYING)). The games are their authors' and this licence does
not cover them. Parts that come from others keep their own licences; their
notices are together in [LICENSES.txt](LICENSES.txt), which also goes with
each release:

| Part | Licence |
|---|---|
| The runner, the console port and `tools/` | GPL v2 |
| `port/sdk`: the core SDK of sylverb's Retro-Go SD firmware | GPL v2 ([details](port/sdk/LICENSES.md)) |
| Its STM32H7 HAL (STMicroelectronics) | BSD-3-Clause |
| Its CMSIS (Arm, and STMicroelectronics' device files) | Apache-2.0 |
| Its FatFs headers (ChaN) | FatFs licence (BSD-style, in the headers) |
| Its `bilinear.h` (OpenMV) | MIT (in the file) |
| `third_party/tlsf`: TLSF memory allocator (Matt Conte) | BSD-3-Clause ([LICENSE](third_party/tlsf/LICENSE)) |
| `third_party/stb_*`: stb_vorbis, stb_image, stb_image_write | MIT or public domain (in each file) |
| The default font (`src/deffont.h`), from DejaVu Sans | Bitstream Vera licence (in the file) |
| In `gmr.bin`, from Arm's GCC: newlib's math library | BSD-style, several (in [LICENSES.txt](LICENSES.txt)) |
| In `gmr.bin`, from Arm's GCC: libgcc | GPL v3 with the GCC Runtime Library Exception |

Not affiliated with or endorsed by GameMaker's owners; "GameMaker" is their
trademark.
