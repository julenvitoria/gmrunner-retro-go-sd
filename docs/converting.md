# What the conversion does, made simple (with *Maldita Castilla*)

*[Leer en español](conversion.md) · [Back to the README](../README.en.md)*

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
