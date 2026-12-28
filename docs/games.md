# Tested games

*[Leer en español](juegos.md) · [Back to the README](../README.md)*

Measured on the console (the Zelda Game & Watch, over ST-Link) with cores
0.4.20 to 0.4.37; later versions have only made them faster. The speed is
the game's steps a second against what it asks for. All 26 start and
respond to the buttons.

No game and no pack is included or shared here: everyone downloads each game
from its author's page and makes the pack from that copy (where a link is
given, that is the official download).

**Fine, at their speed:**

| Game | On the console | Notes |
|---|---|---|
| [*Maldita Castilla*](https://locomalito.com/games/maldita-castilla) (Locomalito) | 60/60 | With the game's filter too; played to level 2 |
| *Chip 'n Dale* | 60/60 | |
| *Biomass: Growth* | 60/60 | A 3 MB surface does not fit; it does not show |
| [*Gaurodan*](https://locomalito.com/games/gaurodan) (Locomalito) | 60/60 | Fire on B |
| *Reverse Bros* | 60/60 | |
| *Pull Chain* | 60/60 | |
| *Jester's Helper* | 60/60 | |
| *Sokobrawn* | 60/60 | |
| *Not Very Pro Wrestling* | 60/60 | A starts it (left and right at once) |
| *Squeek the Meek* | 59/59 | |
| *Plague* | 59/59 | |
| *Kikai* | 57-59/60 | |
| *Pentasma* | 58-60/60 | With 0.4.42; 53 with many enemies; one frame in 3 or 4 is drawn |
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

**Music that was missing.** Up to the tools of 0.4.42 the packs of ten of
these games lacked the sounds the game keeps outside its data file (loose
`.ogg` music, audio groups): *Biomass: Growth*, *Hyper Princess Pitch*,
*Jester's Helper*, *Jimmy's Lost Fruits Journey* (nearly all of its sounds),
*Kikai*, *Neo-Gensokyo*, *Not Very Pro Wrestling*, *Plague*, *Reverse Bros*
and *Tempus Locus*. Make those packs again with the tools of 0.4.43, from the
game whole as downloaded, and use the 0.4.43 core.

**Not playable:**

| Game | Why |
|---|---|
| *Choky Suppression* | Its world is 3D and is not drawn; menus and HUD are |
| *Dark Spasm* | Its world is 3D and is not drawn; the menus are |

**How much faster** (from the first measurement, with 0.4.20, to 0.4.37):

| Game | 0.4.20 | 0.4.37 |
|---|---|---|
| *Chip 'n Dale* | 45/60 | 60/60 |
| *Biomass: Growth* | 45/60 | 60/60 |
| *Tempus Locus* | 9-10/30 | 21-30/30 |
| *Pac-Man ROM* | 15.6/30 | 26/30 |
| *Frantic Dimension* (text) | 16-36/60 | 54-60/60 |
| *Neo-Gensokyo* | 19-27/60 | 32-49/60 |
| *Rolling Bird* | 33/60 | 47/60 |
| *Pentasma* | 16-19/60 | 36/60 (0.4.42: 58-60/60) |

The optimisations draw exactly the same frames in the 26 games: they do
the same with less work.

What the second table lacks can be fixed, but each needs its own work
(the GML interpreter, 3D...): it will be done if someone asks. What was
measured and optimised is in the commit messages of 0.4.20 to 0.4.35.
