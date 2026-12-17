# Tested games

*[Leer en español](juegos.md) · [Back to the README](../README.en.md)*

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
