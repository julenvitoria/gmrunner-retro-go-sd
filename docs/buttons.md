# Setting the buttons (`.keys`)

*[Leer en español](botones.md) · [Back to the README](../README.en.md)*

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

## How they are suggested

`gmr_prep.py` writes the `.keys` with [`tools/gmkeys.py`](../tools/gmkeys.py),
which reads the keys the game checks and works out from its variables'
names what each is for: fire or attack always on B, Enter on GAME, Esc on
TIME, the rest on chords. Keys that end or restart the game, debugging
keys and a chat's keys get no button, and the GAME and TIME lines are
repeated on START and SELECT for the Zelda console. The keys it gives no
button are listed as comments at the end. Where the game does not say
what a key is for it is a guess: edit the file to taste.
