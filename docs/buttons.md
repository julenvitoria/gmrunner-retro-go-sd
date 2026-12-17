# Setting the buttons (`.keys`)

*[Leer en español](botones.md) · [Back to the README](../README.md)*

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

A few rules for particular games:

- **"Button 1" and "button 2":** when a game names its keys so and names
  no attack, button 1 is the fire and goes on B (Locomalito's *Maldita
  Castilla* and *Gaurodan*: fire in `key_button1`, jump in `key_button2`).
- **Esc that also ends the game:** if Esc closes the game in some state (a
  second Esc while paused) and the game pauses on P, TIME gives P instead,
  so a second tap of TIME does not close it (*Smoothie Galaxy*).
- **W/A/S/D:** the D-pad gives W/A/S/D instead of the arrows when the game
  moves with those (it reads fewer than three arrows, or its names say
  W/A/S/D are player 1's: *Chip 'n Dale*).
- **Left and right at once:** two opposite moves the game checks held
  together, which a D-pad cannot press, get one button that gives both
  (*Not Very Pro Wrestling* starts so).
