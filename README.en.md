# gmrunner: GameMaker games for the Game & Watch (retro-go SD)

*[Leer en español](README.md)*

A **GameMaker Studio 1.x** game runner as an external core for the
**retro-go SD** firmware. It plays each game from its own `data.win`
(bytecode 14 to 16; an Android APK's `game.droid` is the same file).

- **No game is included.** Everyone makes the pack (`.gmr`) from their own
  copy of the game; there is no game data in this repository.
- Graphics with transparency, rotation and surfaces; Ogg Vorbis music and
  sound effects; the game's own saves and retro-go's save states.
- It shows up in the retro-go launcher as the **GameMaker** tab.

## On the SD card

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

- It takes the game as downloaded: `.zip`, `.apk`, `.7z`, a self-extracting
  `.exe`, a folder or the bare `data.win`. It never runs anything from it.
- It converts graphics and sound to the console's formats and, if the music
  does not fit, re-encodes it (mono, 22 kHz) so the pack stays under 36 MB.
- It also writes the `.keys`, buttons suggested from the keys the game reads
  (fire or attack always on B). An existing one is left alone (it may be
  yours) unless `--replace-keys`.
- **Not supported:** GameMaker 8 and older, GameMaker Studio 2.
- A game with a screen larger than 320×240 is drawn smaller to fit (640×480
  at half, 960×540 at a third): it plays, but small text may be hard to
  read.

### What the conversion does, made simple (with *Maldita Castilla*)

The game comes as a `.zip`, and inside it there is a file, `data.win`, which
is like a **box with the whole game in it**: the pictures, the sounds, the
music and the instructions that say what everything does. *Maldita
Castilla*'s weighs 49 MB, and the console is much smaller than a PC, so
`gmr_prep.py` tidies it up to make it fit:

1. **It takes the box out of the `.zip`.** It only looks; it never runs
   anything from the game.
2. **The pictures (1,580).** On a PC every dot of colour is written down as
   4 numbers. But nearly every picture uses few colours, so each one gets its
   own **box of 256 numbered crayons** and every dot is written down as just
   its crayon's number: 4 times less. The see-through parts are not written
   down at all. They come to 2.6 MB and look the same.
3. **The sound effects (62).** The console plays sound at 22,050 "sound
   snapshots" a second, and the effects had twice that: every other one is
   dropped, after first taking out the highest squeaks, which the console
   could not play and would come out as noise. Then, instead of writing down
   each snapshot whole, only **how much it changed** since the last one is
   written down (ADPCM). From 6.2 MB to 1.6.
4. **The music (67 minutes, 39 MB).** This is the big one. All the games
   share about 50 MB on the console, and the music as it was leaves no room
   for others. It is recorded again **in mono at 22,050 a second**, like the
   effects, with the same filter first. It sounds the same on the console's
   speaker and takes a lot less room.
5. **The game's instructions** are copied as they are, with an index so the
   console finds things without searching.
6. **The buttons.** It looks at which keys the game uses and writes the
   `.keys`: jump on A, fire on B.

The result: `maldita-castilla.gmr`, **34.2 MB** instead of 49, and the game
plays exactly the same (checked frame by frame on a PC).

## Setting the buttons (`.keys`)

A text file beside the pack, with the same name. An example:

```ini
# /roms/gmr/spelunky.keys
A          = Z               # jump
B          = X               # whip
START      = ENTER
SELECT     = ESCAPE
SELECT+A   = A               # a chord: hold SELECT, then A -> bomb
SELECT+B   = S               # rope
START+LEFT = SHIFT, LEFT     # up to 3 keys at once: run
```

- **Buttons:** `UP DOWN LEFT RIGHT A B GAME TIME`, plus `START SELECT` on the
  Zelda console.
- **Keys:** a letter or digit, `ENTER ESCAPE SPACE SHIFT CONTROL ALT TAB
  BACKSPACE UP DOWN LEFT RIGHT HOME END PAGEUP PAGEDOWN INSERT DELETE
  F1`…`F12`, or GameMaker's key code.
- In a chord the first buttons are held and the last one fires it. A button
  used in chords gives its own key only when released without having made
  one.
- Without a `.keys`: D-pad = arrows, A = Z, B = X, GAME = Enter,
  TIME = Escape (on the Zelda console, also START = Space and
  SELECT = Shift).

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

Measured on the console (the Zelda Game & Watch, over ST-Link) with cores
0.4.20 to 0.4.35; later versions have only made them faster. The speed is
the game's steps a second against what it asks for.

**Fine, at their speed:**

| Game | On the console | Notes |
|---|---|---|
| *Maldita Castilla* (Locomalito) | 60/60 | With the game's filter too; played to level 2 |
| *Chip 'n Dale* | 60/60 | |
| *Biomass: Growth* | 60/60 | A 3 MB surface does not fit; it does not show |
| *Gaurodan* (Locomalito) | 60/60 | Fire on B |
| *Reverse Bros* | 60/60 | |
| *Pull Chain* | 60/60 | |
| *Jester's Helper* | 60/60 | |
| *Sokobrawn* | 60/60 | |
| *Not Very Pro Wrestling* | 60/60 | A starts it (left and right at once) |
| *Squeek the Meek* | 59/59 | |
| *Plague* | 59/59 | |
| *Kikai* | 57-59/60 | |
| *Livid Meadow* | 58/60 | The game's hints say B to jump; here it is A |
| *Super Crate Box* (Vlambeer) | 50/50 | The logo intro runs at about 33 |
| *Hyper Princess Pitch* | 40/40 | |
| *Smoothie Galaxy* | 30/30 | TIME is the pause (P) |
| *Spelunky Classic HD* | 30/30 | A 0.7 s pause as each level is made |
| *Jimmy's Lost Fruits Journey* | 30/30 | |

**Playable, but not quite:**

| Game | On the console | What it does |
|---|---|---|
| *Pac-Man ROM* | 26/30 in the maze | A 4 s pause on entering it (the game makes noise in a loop) |
| *Tempus Locus* | 21-30/30 | The first room runs at 21; the second at its speed |
| *Frantic Dimension* | 48-60/60 | About 15 s slow while the stage is made |
| *Rolling Bird* | 47/60 | The game's logic alone no longer fits a frame |
| *Neo-Gensokyo* | 32-49/60 | 32 with many bullets on screen; dialogue 47-49 |
| *Pentasma* | 22-26/60 | The GML interpreter is what holds it back |

**Not playable:**

| Game | Why |
|---|---|
| *Choky Suppression* | Its world is 3D and is not drawn; menus and HUD are |
| *Dark Spasm* | Its world is 3D and is not drawn; the menus are |

What the second table lacks can be fixed, but each needs its own work
(the GML interpreter, 3D...): it will be done if someone asks. What was
measured and optimised is in the commit messages of 0.4.20 to 0.4.35.

## More

- [docs/development.md](docs/development.md): building the core, CI and
  releases, and the technical documentation.
- GPL v2, like retro-go ([COPYING](COPYING)). The games are their authors'
  and this licence does not cover them. The default font comes from DejaVu
  Sans (Bitstream Vera licence, notice in `src/deffont.h`).
