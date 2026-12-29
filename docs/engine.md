# gmrunner: technical notes

*Back to the [README](../README.md) · the console port: [port/README.md](../port/README.md)*

How the runner reads and plays a GameMaker Studio 1.x `data.win`, what was
measured on the PC prototype, and the tools. Everything here is about the
engine and holds on both builds; what is particular to the Game & Watch is in
[`port/README.md`](../port/README.md).

## Status

Validated against *Maldita Castilla* (Locomalito, 2012; arcade-cabinet
build, 288×216, 435 objects, 71 rooms, 1,779 code entries):

- all 44,373 instructions decode; the 101 engine functions it calls are
  implemented (`src/builtins.c`), none reported missing;
- boots through the arcade self-test, the intro, the title screen, the king's
  cutscene and the chapter map into level 1-1; under a scripted input the
  player walks, jumps and attacks through the whole level, the view scrolls
  with him, and he reaches level 1-2;
- runs headless at several hundred frames per second on a PC.

- mixes its sound: WAV effects and Ogg Vorbis music, the music decoded a
  chunk at a time (stb_vorbis), never unpacked whole; `--wav FILE` records
  the mix.

And against *Super Crate Box* (Vlambeer, 2010; the YoYo Games build,
**bytecode 15**, 240×160 drawn into a 960×640 window, 97 objects, 23 rooms,
374 code entries):

- all 18,635 instructions decode; every function it calls is implemented or
  stubbed as the console has it (no files, network, joysticks, Steam or DLLs);
- the name prompt, the Vlambeer logo, the menu, the tutorial, and the arcade
  levels with enemies, weapons, crates, game over and restart;
- 726-818 instructions and 106-167 K pixels a frame in levels 1-3, at 50 fps.

And against *Spelunky Classic HD* (Derek Yu's Spelunky, the community
Android build, **bytecode 16**, 320×240, 461 objects, 33 rooms, 1,216 code
entries, 137,269 instructions):

- every function it calls is implemented or stubbed; it reads its included
  files at run time -- the language's texts from JSON (`json_decode` into a
  `ds_map`), the language's font and signs from PNG (`sprite_add`,
  `font_add_sprite_ext`), the unlocked shortcuts from `spelunky.ini` -- from
  `working_directory`, the data file's directory (the APK's `assets/`
  extracted as it is), or from the pack itself (`--include`, below);
- the intro, the title room with its signs and doors, the start door into a
  generated level (tiles placed with `tile_add`) with the HUD, the player
  walking, jumping and whipping;
- about 13-14 K instructions, 1.1 K engine calls and 116 K pixels a frame in
  the first level, with 686 instances alive.

Its collision queries (`collision_point`/`collision_line` against the solid
blocks, hundreds a frame) used to test every instance: 20.6% of a
1,000-frame run's host instructions. A uniform grid over the room (32-pixel
cells) now supplies the candidates, still in creation order so the first
hit is the same instance, and the run takes 9.80 G host instructions instead
of 12.40 G (-21%), the queries 1.1%. Every write that can move a bounding
box re-files the instance; `GMR_GRID_CHECK=1` makes the PC build check each
grid answer against a full scan and abort on a difference (none in the
Spelunky, Super Crate Box and Maldita Castilla runs).

Memory, measured with massif on a 32-bit PC build with `-malign-double`
(4-byte pointers and 8-byte-aligned doubles, as on the console; without the
flag i386 packs doubles to 4 and reads low), over the same run into the
level; the pack is mapped, as flash will be. Figures include the 150 KB
RGB565 framebuffer, which the console takes from the LCD instead.

| step | peak | in the level |
|---|---|---|
| all sounds Ogg | 1,704 KB | 1,510 KB |
| effects to ADPCM (`--ogg-max`, default 10 s) | 1,526 KB | 1,507 KB |
| music too, mono 22.05 kHz (`--music-rate 22050`) | 1,351 KB | 1,333 KB |
| `Inst` 384 -> 224 bytes, `Value` 16 -> 12 | 1,107 KB | 1,095 KB |
| texture entries and strings read in the file, globals only as written | 1,021 KB | 1,009 KB |
| objects' events in one block, `Object` 128 -> 56 bytes | 915 KB | 894 KB |
| string constants shared from the file; motion apart, `Inst` 224 -> 168 | 872 KB | 856 KB |
| sprites' frame lists and masks read in the file | 839 KB | 823 KB |
| instance variables: names apart from values, grown 4 at a time | 801 KB | 782 KB |
| the IMG8 image tables read in the file | 778 KB | 769 KB |
| `Value` 12 -> 8 bytes, NaN-boxed | 726 KB | 717 KB |
| scale, angle, alpha and blend apart, `Inst` 168 -> 144 | 707 KB | 694 KB |
| `Sprite` 56 -> 36 bytes, 16-bit fields | 690 KB | 677 KB |
| instance variable names shared by object (up to 4 orders), sized at once | 669 KB | 655 KB |
| rooms' backgrounds and views read in the file | 654 KB | 643 KB |
| code entries and variable/function names read in the file | 624 KB | 617 KB |
| `room_set_view` keeps only the views it sets | 618 KB | 603 KB |

With the music left Ogg (the default pack) the same run is 722 / 716 KB:
its decoder. stb_vorbis is built with an 8-bit fast Huffman table and
without pre-expanded multiplicands, which takes Maldita Castilla's music
decoder from 174 KB to 98 (its peak 514 -> 438 KB) for 5% more decoding
work, 0.13% of the run; the mixed output is bit-identical.

Every Ogg that plays holds a Vorbis decoder (Spelunky's effects are all
Ogg: 348 KB of decoders at the peak, the music's alone 174 KB). Converted,
pixels and log are unchanged; the effects mix at 33.7 dB SNR, the mono
music against the stereo at 25.5 dB below 8 kHz; the pack is 7.1 MB, or
8.2 with the music converted. An instance's alarms and path state (152
bytes) now live apart, made on the first write: a level's 700 blocks never
set one. A `Value` is one 8-byte word: a real is its own double, a
string, array or undefined is a NaN whose top 16 bits carry the type and
whose low 48 the pointer (a NaN the game makes is the FPU's default one,
and any other is canonicalised on the way in). Spelunky's 598 bricks hold
15 variables each, so that alone is 52 KB; the host also runs 3% fewer
instructions a level frame (8.26 M), testing a type on the value's high
word instead of a byte after it.

Then the drawing, half of what was left. An image with no partial alpha
stores each pixel of its row tokens as it is (the format never puts index 0
in a token), repeats are filled two pixels a store, and a row that lands
whole on the screen -- a tile, most sprites -- is walked with no clipping
per token. A translucent rectangle is one loop with its arithmetic hoisted
instead of a `plot()` a pixel. In the level: 11.7 M host instructions a
frame -> 8.9 M (-24%), identical pixels on both targets (the 565
rectangles mix like the sprites: one step at most, in Super Crate Box).

Then the frame loop. A collision event tested its instance against every
instance alive; it now asks the collision grid for the candidates of the
instance's box, in creation order, and asks again after each event it runs
(which may move anything), going on past the last one tested -- the same
hits in the same order. And which of the ~10 events asked of every
instance every frame (steps, bounds, animation end, draws, collisions) an
object has, through its parents, is worked out once into a 16-bit mask
instead of walking the event lists. With the memory work above: 8.9 M ->
7.09 M host instructions a level frame, identical pixels and logs. The
per-ancestor object sets that `with` and collisions test against had one
slot per ancestor number and rebuilt each other ~70 times a frame: four
ways now, and an object nothing inherits from needs no set at all. And
`instance_exists` reads a count per object of live, active instances
(kept by the few writes of `dead`, `active` and `obj`) instead of
scanning: 6.24 M. A shape of 16 or more instance variable names keeps a
hash index of them (Spelunky's player looked through ~89 names for each of
~570 reads a frame): 5.67 M, for 8 KB more in the level (611 KB). The
mixer visited all 32 voices for every sample; it now runs each playing
voice over a block of 256 into 32-bit sums, clamped once (the same
output, bit for bit): 5.44 M. The VM's handlers end by decoding the next
instruction and jumping straight to its handler (labels as values), each
taking only the fields it uses, and the console build counts no ops:
5.23 M (the VM itself -19%), 1.7 KB more code.

It brought: bytecode 16 (laid out as 15); `popenv` with the offset 0xF00000,
which leaves a `with` early (`break`/`exit` inside one); a room's creation
code running as an instance of its own, whose variables last (it was `self`
-less, so a script that set `self.x` and read it back read 0);
`view_current`, 7 during Draw GUI as GameMaker 1.4 leaves it (the game draws
its HUD there only then).

Bytecode 15 differs from 14 in three places, all handled at load: the
opcodes are renumbered (a 256-byte table maps them back, and its single `cmp`
carries the comparison in bits 8-15), VARI/FUNC gained headers and VARI
20-byte entries, and a CODE entry points at its bytecode instead of holding
it. Branch offsets are 23-bit signed in both: bytecode 15 leaves bit 23 clear
on `popenv`'s backward jump.

The framebuffer is the first view's size, the game's own resolution, not the
window's. Surfaces (`surface_set_target`, `draw_surface*`) and sprites made
from them at run time are RGBA pages of their own; sprites rotate; font
assets from the FONT chunk draw as well as sprite fonts; additive and
subtractive blending.

## The second round: 23 games from PortMaster

PortMaster's ready-to-run ports carry their games' data, and 95 of them are
GameMaker games: 72 are GameMaker Studio 2 (bytecode 17, refused) and 23
Studio 1.x. All 23 convert with `gmr_prep.py`; on the PC runner, scripted
with generic keys, 20 run their 1,800 frames and 3 (Choky Suppression,
Pentasma, Rolling Bird) hang. Eleven fit the console's panel as they are
(160x144 to 320x240): Gaurodan, Hyper Princess Pitch, Smoothie Galaxy,
Tempus Locus, Jimmy's Lost Fruits Journey, Biomass: Growth, Jester's
Helper, Plague, Squeek the Meek, Not Very Pro Wrestling and Reverse Bros;
all eleven reach their game.

What they needed:

- about 250 engine functions: math (`clamp`, `lerp`, `irandom_range`...),
  strings (`string_replace_all`, `string_format`, `ord`/`chr`...),
  `array_create`, sprite/sound/room queries, text with colour, scale and
  wrapping, lines, points, triangles, health bars, sprite and surface
  parts, tile layers shown and hidden, `ds_stack`, `ds_queue`, `ds_grid`
  and the rest of `ds_list`, `position_meeting`, `collision_circle`,
  `alarm_set`, paths made at run time, `mp_grid`; stubs for shaders (they
  report compiled, and drawing goes on without them), audio groups,
  emitters, the network, the mouse, 3D and the old high-score table --
  but for `d3d_set_projection_ortho`, which scales and moves the 2D
  drawing as GameMaker does until the next view or the GUI (Choky
  Suppression's HUD is a 480x270 projection on a 960x540 GUI), and the
  display mouse, which stays where `display_mouse_set` put it (Choky
  Suppression and Dark Spasm turn by its distance from the centre). Their
  3D worlds (`d3d_draw_wall`/`_floor`, vertex buffers) are not drawn;
- `move_random`: a free place on the grid, inside the room, in 100 tries;
- GML spells colour both ways: `builtin_fn` tries `color` for `colour`;
- particle systems (`src/part.c`): types, emitters, streams and bursts,
  updated after End Step and drawn among the instances at their depth;
  built-in shapes drawn as what they roughly are (no shape textures);
- `vk_anykey` and `vk_nokey` in `keyboard_check`, `_pressed` and
  `_released` (Plague and Squeek wait for any key released);
- alarms as GameMaker 1.x counts them: one fires as it reaches 0 and reads 0
  for the rest of that frame, -1 a step later; set to 0 by hand it never
  fires (NVPW's logo waits for `alarm[0] == 0` in its Step);
- animation where GameMaker does it: every instance's `image_index` moves
  on (and Animation End fires) at the very start of a step, before Begin
  Step, so the frame Step or End Step sets is the frame drawn (the official
  HTML5 runner's `GameMaker_DoAStep`). It moved on after End Step here, one
  frame late: Maldita Castilla's old-TV overlay, which its Step sets to
  frame 0 (vignette and scanlines) or 1 (a plain dimming) from the pause
  menu's option, drew the other. The 23 games end their runs in the same
  rooms either way;
- the game's directory and save directory are known before the first room:
  a Game Start event reads its settings (Maldita Castilla's `config.ini`,
  `hiscore.ini`), and both builds named them only after it had run;
- Game End: every instance's event once when the game closes -- by
  `game_end()`, by leaving for the launcher on the console (the firmware's
  shutdown callback, while the SD card is still there), at the end of a PC
  run. It is where games save: Maldita Castilla its `config.ini` (the
  overlay, the keys), Spelunky its stats, Gaurodan its high scores; none
  of them was ever written before;
- the keyboard as GameMaker keeps it: held, pressed and released apart,
  a physical change setting them at the start of the step, and
  `keyboard_key_press`/`_release` changing only what the game sees. They
  were worked out from the held keys, so a simulated release erased a real
  press: Chip 'n Dale's gamepad object releases player 1's keys every step
  when no stick moves, and its menus never moved;
- a room larger than the framebuffer is drawn scaled down to fit in any
  game, not only in one drawn scaled (Biomass plays in 160x144 views; its
  title is a 256x144 room without one, and was cut off);
- `gmr_heap_soft` is volatile: GCC knows `calloc` reads no program memory
  and dropped the `++`/`--` around it, so a surface too large for the
  console's heap stopped the game (Biomass asks for 1024x768 in its title
  room). A surface with no room for its pixels is now lost, as GameMaker
  loses surfaces: a game that makes it again when `surface_exists` says it
  is gone makes it later at the size it needs;
- text in a game the console draws scaled down is drawn by area: each
  pixel gets the glyph pixels it covers, weighted by how much of each, and
  the square root of the area covered is its alpha -- a box downscale, a
  little brighter; each glyph starts on a whole pixel, so its strokes fall
  on the same rows in every word. Sampled at its
  centre, a stroke thinner than the step vanished (Frantic Dimension's
  2-pixel font at a third of its size could not be read); lit by any glyph
  pixel it touched, every stroke grew bold until letters ran together
  (Choky Suppression's "BCATTER BHOT", Pentasma's menu a green block). By
  area, thin strokes stay as fainter pixels (from 0.4.20 to 0.4.40 a
  division the wrong way round made any half-covered pixel solid, so letters
  still ran together): Choky Suppression, Dark
  Spasm, Frantic Dimension, Livid Meadow, Pac-Man ROM, Pentasma, Pull
  Chain, Rolling Bird and Biomass's title read better. Letters that would come out under
  7 pixels high, and that fit at their own size in the height their lines
  already have, are drawn at that size (Pentasma's: 9 pixels, not 6): each
  line wider about its own anchor, as far as the panel's edge or, from one
  side, up to the middle, and never narrower than scaled. Labels a few
  pixels tall after the scale (Choky Suppression's HUD at a third) stay
  unreadable;
- persistent rooms: one left is kept as it is -- its instances, alive but
  out of the list and of every count, its tiles, backgrounds and views --
  and starts again as it was, with no instance placed or created again and
  no creation code, only Room Start. `room_persistent` reads and sets the
  current room's flag. Gaurodan's map is such a room: made again from
  scratch, it put the player back at the first level after each one;
  Smoothie Galaxy's ship is another;
- timelines (TMLN): each moment's step and code; `timeline_index`,
  `_position`, `_speed`, `_running`, `_loop`; run after Begin Step as the
  HTML5 runner's HandleTimeLine does. Neo-Gensokyo tells its story with
  them (its intro never reached the first level), Tempus Locus and Jimmy's
  Lost Fruits use them too;
- a view following an instance as GameMaker's camera: a border of half
  the view or more centres it, otherwise one side or the other, then the
  room's edges and the view's speed. Neo-Gensokyo's 999 borders, worked out
  one side after the other, put its heroine off the screen;
- keyboard events (Keyboard, Key Press, Key Release, each closing with
  vk_anykey/vk_nokey), after the alarms, object by object as GameMaker
  1.x sends them; they were never sent (Kikai's title, Hyper Princess
  Pitch's menus). A key still held is not released by
  `keyboard_key_release` (on Windows the keyboard's repeat sets it again):
  Chip 'n Dale, made for a gamepad, releases player 1's keys every step;
- `instance_destroy()` of an instance whose Destroy event is running does
  nothing, as in GameMaker. The event was called again from inside itself:
  Plague's hit particles end theirs with it, and it ran up to 64 times one
  inside another, ~69 KB of C stack where the console has 24. The firmware
  guards only 32 bytes under the stack, so depending on where the frames fell
  it was a Memfault (the game opened from the list) or a silent write over the
  DTCM heap (opened by the probe). `vm_run` now keeps the deepest point
  (`gmr_stack_mark`, for a probe) and stops with a message naming the code
  when less than 5 KB is left. With the fix no game tried nests more than 7
  runs.
- The collision grid goes with its room. A persistent instance that died
  before the first query in the next room was looked for in it: a read
  through NULL (Frantic Dimension, second game).
- `instance_destroy(id or object[, event])`: the argument was ignored and
  the running instance destroyed (Pentasma lost its interface, Squeek's
  clouds piled up, Neo-Gensokyo's intro skip left only its HUD);
- paths with Windows separators: a backslash is a slash (Reverse Bros'
  levels are working_directory + "\\" + name);
- colours through a signed 64-bit integer (`gm_u32`): straight to an
  unsigned type, -1 is white on x86 and black on the console's ARM
  (Smoothie Galaxy's hero);
- `font_add_sprite` gives back the font already made with the same
  arguments (Jimmy's Lost Fruits makes its HUD's in every Draw and ran out
  of the 16); asset fonts drawn at their FONT scale;
- `sprite_assign`, `background_assign`, `background_replace` (from an
  included image), `place_empty`, `action_if_number`, `action_set_hspeed`
  and `_vspeed`, `font_exists`, `font_delete`, `room_goto_previous`, and
  Steam as never there;
- `argumentk` written is the script's argument (Biomass's approach() does
  argument0 += argument2 and returns it; kept in the instance, nothing
  walked);
- Draw Begin, Draw End, Draw GUI Begin and Draw GUI End (Jester's Helper's
  lives and pause, Pull Chain's fade, Smoothie Galaxy's speech);
- `action_move_to` and `action_set_alarm` relative (Rolling Bird's hit);
- regions (`instance_activate_region`, `_deactivate_region`) by the
  instance's box, not its origin (Kikai's backdrop);
- `action_another_room`, `_current_room`, `_end_game`, `_restart_game`,
  `_if_dice`, `_set_motion`, `_set_gravity`, `_move`,
  `_create_object_motion`, `_move_contact`, `_draw_text`; `motion_set`;
  `mp_linear_step`/`_object` and `mp_potential_step`/`_object` (the latter
  turning up to a right angle each side, not a potential field);
  `object_is_ancestor`, `collision_ellipse`, `draw_ellipse`/`_color`,
  `draw_roundrect_ext` (square), `draw_line_width_colour`,
  `sprite_set_offset`, `room_set_view_enabled`, `audio_pause_sound`,
  `audio_resume_sound`, `audio_sound_length`; textured primitives, sprite
  deletion and saving the game into a buffer as no-ops;
- a path of one point (length 0) ends at once (Jester's Helper stood
  still after its first move);
- a room showing more than one view draws each into its port, with
  view_current set (Frantic Dimension's play area is view 1); RGB565 only;
- `action_color` (a no-op: Rolling Bird's door names and Game Over menu
  were black on black), `action_draw_variable`, `action_path`,
  `action_linear_step`, `keyboard_set_map`, `draw_arrow`, `draw_roundrect`,
  `draw_sprite_stretched_ext`, `draw_text_ext_transformed_colour`,
  `audio_sound_get_gain`, `date_current_datetime`, `date_datetime_string`
  (by hand: the console's C library has no gmtime_r), `sha1_string_utf8`;
  `http_post_string` as no network;
- `draw_triangle` filled once a target row, only the rows on the target,
  each the union of the room rows' spans that drew into it before: the
  same pixels, a third of the time in Pac-Man ROM (its line-of-sight
  shadow was 83% of a frame);
- `string_width_ext`/`_height_ext`, `string_byte_length`, `is_undefined`,
  `script_exists`; `sprite_get_texture` -1 and textures 1x1;
- a surface of a size that did not fit once is, asked for again, made
  without pixels: it exists, is not a target and is not drawn. Lost again
  every time, Pac-Man ROM made its 800x704 noise (563,200 draw_point
  calls) every frame on the console, at under a frame a second;
- the blend modes' real factors: `bm_subtract` is (zero, inv_src_colour),
  the destination darkened by the source, not the source taken from it
  (Biomass's darkness was black), `bm_max` (src_alpha, inv_src_colour), and
  `draw_set_blend_mode_ext` any pair instead of normal;
- `draw_sprite_tiled_ext` with its scale, colour and alpha (Gaurodan lays a
  noise texture over the screen at alpha 0.04: drawn opaque, it buried
  the picture).

Maldita Castilla, Spelunky and Super Crate Box give the same logs, frames
and sound, sample for sample, as before all of it.

Then the games larger than the console's panel. The framebuffer is the
game's resolution scaled down to fit (`--fit 320x240` on the PC, the panel
on the console; `draw_fit`), and the scale is applied where room
coordinates become framebuffer pixels -- `draw_part_rot` and `draw_rect`,
through which everything else draws -- and only on the framebuffer, a
surface keeping its own pixels. The game sees its own resolution all
along. While a game is scaled the scale follows what each frame shows, the
view or a room without one, as GameMaker sizes its window to each room.
At scale 1 nothing changes: Maldita Castilla, Spelunky and Super Crate Box
give the same frames. Of the 12 larger games, Chip 'n Dale, Kikai, Livid
Meadow, Pac-Man ROM, Sokobrawn and Pull Chain draw and play scaled; Dark
Spasm's text is very small at a third; Neo-Gensokyo and Frantic Dimension
show little even at full size (not the scaling).

Choky Suppression, Pentasma and Rolling Bird (one author) hung: they carry
the GameMaker Server extension, an online service long gone, and its
buffers were stubs that read 0, so its "grow the send buffer while the
message does not fit" loop never ended. Buffers are real now (`ds.c`:
`buffer_create`, `_write`, `_read`, `_seek`, `_copy`, `_peek`/`_poke`,
`_save`/`_load` and the rest, little-endian, aligned as GameMaker aligns
them). Then the extension sent through a socket that never connected:
`network_send_raw` answering 0 made it retry for ever, answering an error
made it queue a "disconnected" `ds_map` every step that nothing reads (a
thousand in a thousand frames: the console out of memory); it answers
the whole size now, sent to nowhere, and the game plays offline. And its
`gms_protect_init` fills four 32,000-value anti-cheat tables (1 MB) that
only its server-side encryption reads: the loader makes it a script with
no code. The D&D actions they and Frantic Dimension use are in too
(`action_sound`, `action_create_object`, `action_if_object`,
`action_sprite_set`, ...). Under gwemu the three run, 280-420 KB of heap. A sprite font's space now only
advances, as GameMaker's does (Sokobrawn's has a box in that frame).

Text drawn with no font set gets GameMaker's default (Arial 12 there;
here DejaVu Sans at 14 px, `src/deffont.h`, made by `tools/mkdeffont.py`),
for `string_width` too: Jimmy's Lost Fruits Journey writes its credits,
"press Enter" and its pause screen in it, and they were missing.

Draw GUI runs in depth order, as Draw does: Neo-Gensokyo writes its story
over a transition's cover that is deeper, and in instance order the cover
came last and hid it. Primitives (`draw_primitive_begin`, `draw_vertex`,
`_end`: points, lines, strips, triangle lists, strips and fans) are drawn
in their first vertex's colour; Pac-Man ROM casts its line-of-sight
shadows with them.

Then Spelunky's languages, which crashed the console and left garbage on
the screen:

- GML strings are UTF-8 and count characters: `string_length`,
  `string_char_at`, `string_copy`, `string_delete`, `string_insert`,
  `string_pos`, `ord` and `chr` work in code points. Spelunky takes a
  language's glyph count from `string_length` of its charset and cuts the
  font image into that many frames: counted in bytes, every glyph was cut
  wrong, even in Esperanto and Spanish;
- `font_add_sprite_ext` maps code points (the ASCII ones in a table, the
  rest in a sorted list) and the text is drawn a code point at a time:
  ñ, accents and Cyrillic draw;
- `sprite_add` of an included image draws it where it lies in the pack, each
  frame a window of its columns (`draw_ximg_strip`, `img8_window`), instead
  of a copy of every frame in RAM; the same file with the same arguments is
  the sprite already made, and the same font the font already made;
- the game decodes a language's texts (`text.json`, 389 strings) at every
  change and never destroys the old map: a large flat JSON object decoded
  again while its map is unchanged is that map (its owners counted for
  `ds_map_destroy`), its keys share the previous map's strings, and a
  decoded map keeps no room to grow. A change of language took 80-90 KB
  that never came back; now 36-43 KB the first time a language is shown,
  nothing after. Under gwemu, all five languages one after the other: peak
  552 KB of 612, nothing refused (before: 66 allocations refused, the
  Russian text blank).

Not yet: real-time audio and video output (the PC build is headless),
gamepads, precise fidelity of event ordering and of collision edge cases.
The PC's timings are not the console's: those are in
[`port/README.md`](../port/README.md).

**The console port** is in [`port/`](../port/README.md): `make -C port` builds
`gmr.bin`, a Retro-Go SD external core. Under gwemu, with the real firmware,
Spelunky's pack is cached into the QSPI flash, its intro scene draws and the
game runs at its 30 frames a second. On the console: Maldita Castilla at
60 fps, Spelunky at 30 and Super Crate Box at 50.

Files and saving: a game's reads look first in the save directory
(`--save DIR`), then in the pack's included files, then beside the data file;
its writes -- text files, ini files (kept in memory while open, written on
`ini_close`), `file_delete` -- go only to the save directory, and without one
they are dropped. The console build has no PNG decoder: there `sprite_add`
takes the images the pack carries converted to IMG8, cut into the sprite's
frames in RAM.

## The Game & Watch budget, as measured on Maldita Castilla

| | measured | for the port |
|---|---|---|
| bytecode | 1,321 instructions a frame in level 1-1 (worst 1,785) | negligible at 280 MHz |
| pixels written | 217 K a frame (worst 275 K), 3.5x the screen | the real CPU cost: opaque spans must be straight copies |
| instances | 74 (worst 83), 2.2 own variables each on average | a few KB of RAM with the per-instance map |
| graphics | 1,580 images, 9.3 M pixels used (37 MB as RGBA) | all but 2 have at most 256 colours: 8 bpp with a palette per image, ~0.6 MB compressed (zlib, as a bound). Most of the area is three 1000x540 torch-darkness masks and a 576x432 old-TV overlay |
| sound | 39.4 MB of Ogg Vorbis music, 6.2 MB of mono 16-bit WAV effects | streamed from the card; music decoded in chunks (or re-encoded smaller) |

## Preparing a game for the console (tools/gmr_prep.py)

One step from what a game came as to the pack the console core reads, for
people and for scripts:

```bash
python3 tools/gmr_prep.py Spelunky.apk --out-dir sd/roms/gmr        # -> spelunky.gmr
python3 tools/gmr_prep.py maldita_castilla.zip --out-dir sd/roms/gmr --json
```

The source may be a `.zip`, an `.apk`, a `.7z` (with `py7zr`), an `.exe`
that is a self-extracting zip, a directory, or the data file itself. It finds
the game data (`data.win`, `game.droid`, `game.unx`, `game.ios`, else any
GameMaker FORM), refuses what the runner cannot read (GameMaker 8 and older,
bytecode outside 14-16), extracts only the game's own directory to a
temporary directory it removes, never runs anything from the source, refuses
archive paths that would leave it, and packs with the console's settings:
effects to ADPCM (resampled to 22,050 Hz, the console's mixing rate,
when faster: it would otherwise take every other sample of a 44.1 kHz
effect, unfiltered, and fold all above 11 kHz back down), included files carried (the build's `.exe`/`.dll` left
out), and the music to ADPCM at 22,050 Hz **when the pack then stays under
`--max-mb` (36)**, else kept as Ogg -- decided from the Ogg files' lengths
before anything is decoded; else re-encoded as mono Ogg at 22,050 Hz, at
the best quality whose estimate fits (`pack.py --music-ogg`). Spelunky:
music to ADPCM, 7.9 MB, the same bytes as `pack.py` with `--include
--music-rate 22050 --sfx-rate 22050`. Maldita Castilla: 67 min of music, mono 44.1 kHz Ogg at
78 kbit/s, which as ADPCM would make a 55 MB pack: low-passed (a 127-tap
Kaiser-windowed sinc; averaging sample pairs, as at first, left aliasing
20 dB under the music, and it was heard on the console) and re-encoded at
22,050 Hz (level 0.5, ~58 kbit/s), its 62 effects resampled the same way,
45.5 MB -> 34.2 MB; the game identical frame for frame, the mix's level
within 0.5%, and 2% fewer host instructions a frame (half the samples to
decode). `--json` prints one object (`ok`, `out`, `bytes`,
`bytecode`, `music`, `buttons`, `warnings`, `error`, ...) for a game-prep
script; the exit status is 0, 1 (failed) or 2 (usage).

A game can keep sounds outside its data file, and SOND says so: an entry with
audio index -1 is a loose file (streamed music, `mus_title.ogg`), one with the
0x64 flags and a group above 0 is entry N of `audiogroup<group>.dat`, a FORM
with an AUDO chunk of its own (without those flags that field is the old
"preload", 1 in many games, not a group). `pack.py`'s `sound_table()` finds
them by name (any case; the nearest to the data file) beside it, anywhere in
the archive or directory given, and in an `assets` directory next to the data
file's (PortMaster's layout), then inside the `.apk` that comes with the
game (seven of the ten games of `games.md` that lacked music keep it there),
adds them to SNDA and points their SOND entries
there, so the core sees one table; they are left out of INCL. Before 0.4.43
the loose ones were silent and the groups' played another sound, the data
file's own of that number. What is not found is silent, and a warning names it.

With its music in, Neo-Gensokyo showed three faults of the mixer: it starts
the title's and the level's track together, the second at gain 0, and fades
one into the other (`audio_sound_gain` with a time). Gain 0 played at 1, a
fade was a jump, and `audio_stop_sound(-1)`, a handle not set yet, stopped
every voice. Gains also work on a handle now (Pac-Man ROM's siren, which gets
nearer), and a negative one is 0.

On the console the sound is mixed once a frame, three frames ahead at most, so
a frame longer than that was silence: a change of room (Kikai's take 170 ms,
0.1 s of cut each). `change_room()` now says that long work
starts (`gmr_long`), and it and `gmr_poll()`, called all along such a frame,
keep the ring fed in real time. The next frames mix up to an eighth less until
that is given back, down to the usual queue and no further, so no sound is
skipped or repeated.

A room with another speed changes the length of the DMA's halves, and the
firmware starts the DMA again with its buffer cleared: Plague's levels run at
59 and their titles at 60, and each start of a level lost up to four frames
of sound. `audio_respeed()` changes it right after an edge and fills the new
buffer from the ring, whose tail goes back over what was still to be played.

Beside the pack it writes `<name>.keys`, the console's buttons as the game's
keys, suggested from what the game reads (`tools/gmkeys.py`: every
`keyboard_check*` argument, followed through the variables and the
`ini_read_real` defaults a game keeps its controls in, whose names say what
each key is for). Spelunky: A jump (Z), B whip (X), GAME Enter, TIME Escape,
TIME+A bomb, TIME+B rope, GAME+A item, GAME+B journal, TIME+UP pay, TIME+DOWN
flare, GAME+LEFT/RIGHT run. Maldita Castilla: A and B its `button1` and
`button2` (Z, X), GAME its start key (M) and Enter; the alphabet it reads to
type a name is left out. An existing `.keys` is never overwritten (it may
be the player's) unless `--replace-keys`; `--keys FILE` gives your own,
`--keys none` none.

No game data is in this repository, and none is distributed: each player
makes the pack from their own copy of the game.

## The pack (tools/pack.py)

```bash
python3 tools/pack.py /path/to/data.win game.gmr      # needs Pillow, numpy
build/gmrunner game.gmr --frames 3600 ...
python3 tools/pack.py assets/game.droid game.gmr --include assets   # + included files
```

`--include DIR` carries the game's included files in the pack (an INCL
chunk): images converted to IMG8, everything else unchanged, the data file
and old packs skipped. Spelunky: 52 images and 15 other files, 0.23 MB; run
from a directory holding nothing but the pack, it gives the same pixels and
log over 1,000 frames as the `game.droid` run from `assets/`.

Maldita Castilla: 1,580 images -> 2.56 MB (2 needed quantizing to 256
colours), WAV effects 6.19 -> 1.56 MB, Ogg music 39.4 MB copied; the pack is
45.2 MB against the data.win's 49.4, and the music is now nearly all of it.
Checked: the same scripted run from boot to level 1-2 on the data.win and on
the pack gives the same rooms on the same frames, the same `--stats`, and
**identical pixels in all 90 frames compared**; the sound mix keeps 84% of
its samples identical and 32.5 dB SNR where ADPCM effects play.

Super Crate Box: 395 images -> 0.18 MB, its 22.8 MB of WAV (music too) ->
5.75 MB of ADPCM; the pack is 6.45 MB against 23.5. Two scripted runs (boot
to the tutorial; level 1 played) give identical logs and pixels on the
data.win and on the pack.

A pack also carries its references resolved: every instruction naming a
variable or a function holds the VARI/FUNC index in its operand's low 24 bits
(where the data.win keeps the distance to the next use of the name, a chain
the loader has to walk and keep as a sorted map). A `PACK` chunk at the end
says so; no binary search per variable access is left.

## Memory

The game file is never copied: on the PC it is mapped read-only, as the
console will read it in place from flash, and a write into it would fault
(`Game.d` is `const`). What the runner allocates, measured with valgrind's
massif on a pack, 400 frames of play (PC, 64-bit pointers):

| | peak | of which |
|---|---|---|
| Super Crate Box, level 1 | 442 KB | framebuffer 154 KB, instances 87 KB (~360 B each), the rest tables |
| Maldita Castilla, level 1-1 | 956 KB | framebuffer 249 KB, one Ogg Vorbis decoder ~104 KB, tables |

What was cut to get there: placed instances and tiles are read from the file
when their room loads (a copy of every room's cost 166 KB in Super Crate Box);
a surface gets its pixels only once something is drawn into it (Super Crate
Box makes a 240x160 one per room and never draws into it: 460 KB); a pack
carries its variable and function references resolved (below), so the
sorted reference map is gone (120 KB in Maldita Castilla). On the console the
RGBA framebuffer goes too -- drawing goes straight to the LCD's RGB565 buffer
-- and pointers are 4 bytes, which roughly halves the tables.

`make arm` compiles the core (everything but `main.c`) for the Cortex-M7
with the console's options (`-DGMR_CONSOLE`: packs only, no PNG decoding, no
file mapping -- `game_load_mem` takes the pack where it lies) and prints the
sizes: **73 KB of code, 14 KB of static RAM**, no warnings (`-Werror`). The
static RAM was 212 KB before it was looked at: every audio voice carried a
4 KB buffer (ADPCM is now decoded a sample at a time as the voice advances;
only an Ogg voice allocates one), every nested `vm_run` put a 2,048-value
stack -- 32 KB -- on the C stack (now one shared value stack of 256 values;
the measured peak is 10, `-v` prints it) and allocated room for every
variable of the game as its locals (now a small map, made on the first
write), and the ini and the "not implemented" list were fixed arrays.

## Build and run

```bash
make                # make arm: the console build's sizes
build/gmrunner /path/to/data.win --frames 3600 --every 300 \
    --out /tmp/frames --press 3100:z --press 5200:right:900 -v
```

`--press FRAME:KEY[:LEN]` holds a key for LEN frames (default 6); KEY is
`left/right/up/down/enter/esc/space`, a letter, or a vk code; letters,
digits and space also type into `keyboard_string`. `--room NAME` starts in
that room. Every
`--every` frames the framebuffer is written as `frameNNNNN.png`, and with
`--watch OBJECT` the position, speed and sprite of that object's instances are
printed, and with `--watch OBJECT:var,var` those variables too (Neo-Gensokyo's
transition was found waiting in `inout=wait`): how a runaway value is found
without a debugger. `--fit 320x240` draws a larger game scaled down, as the
console does. `--wav FILE`
records the mixed sound (44.1 kHz stereo). `--rgb565` draws into an RGB565
framebuffer, the console's LCD format (the console build always does, into
the buffer `draw_set_fb16` gives it); the frames written are widened back
to RGBA. Its translucent pixels (sprites and `draw_rectangle` alike) are
mixed at 1/32 alpha steps, without a division, so they may differ from the RGBA run by one 565 step; opaque
pixels and everything else are the same. `--stats` prints, per room, the
mean and worst per-frame work: bytecode instructions, engine calls, instances
alive, pixels written -- the numbers the Game & Watch budget is made of.

Measured on Maldita Castilla's level 1-1 (PC, headless, scripted run): 1,321
bytecode instructions a frame (worst 1,785), 117 engine calls, 74 instances
(83), 217,000 pixels written (275,000): 3.5x the 288x216 screen. The
interpreter's share is negligible; the pixel fill is the budget the port has
to plan for.

## Tools (`tools/`, Python)

| script | what it does |
|---|---|
| `gmwin.py` | reader for `data.win` (bytecode 14 to 16): chunks, strings, sprites, texture pages, backgrounds, objects and events, rooms, paths, code, variable/function references. The reference the C loader follows |
| `disasm.py` | disassembles a code entry: `tools/disasm.py DATA.WIN gml_Object_obj_player_Step_0`, or `--grep NAME` |
| `pack.py` | converts a `data.win` into a **pack** (`.gmr`) for the Game & Watch: images become 8-bit with a palette each, row-encoded so they draw in place (IMG8 replaces TXTR); WAV effects become IMA ADPCM (SNDA replaces AUDO); with `--include`, the game's included files go in too (INCL); everything else is copied. The runner plays a pack exactly like the `data.win` |
| `compare_runs.py` | runs the runner twice with the same arguments (two builds, or a data.win and its pack) and compares the logs and every frame: `tools/compare_runs.py OLD_BIN:DATA NEW_BIN:DATA -- --frames 3000 --every 100 --press 100:z --stats`. Scratch under `build/run/`, deleted afterwards |
| `render_room.py` | draws a room's INITIAL state (no code runs) to PNG: the check that sprites, tiles and rooms are read right (needs Pillow) |
| `mkdeffont.py` | makes `src/deffont.h`, the font for text drawn with none set (GameMaker's default is Arial 12): DejaVu Sans rasterised at 14 px, printable ASCII, 1 bit a pixel. Run again only to change it |

## Layout facts worth knowing (bytecode 14)

- Pointers are absolute file offsets. Name pointers point at the characters;
  **STRG entries point at the u32 length before them.**
- One 32-bit word per instruction: opcode in bits 31-24, operand types in
  19-16 / 23-20, a 16-bit value in 15-0. Push of int32/string/variable and
  every Pop and Call carry one more word, a double two.
- Variable and function references are patched chains: VARI/FUNC entries are
  12 bytes (name, occurrences, first address) and each referencing
  instruction's operand holds the distance to the next in its low 24 bits.
- Stack order: `x[i] = v` is `push v; push inst; push i; pop [array]`;
  `e.x` is `push e; push.v [stacktop]`; a COMPOUND assignment (`e.x *= 2`,
  `a[i] += 1`) pops with `pop.i` and leaves the value ON TOP of the
  instance/index, the reverse of a plain one; call arguments are pushed last-first;
  `with` is `pushenv` (to the `popenv`) and `popenv` (back to the body).
- `rem` is GML `div` (integer division), `mod` is `mod`.

## Code (`src/`)

| file | |
|---|---|
| `gm.h` | types |
| `data.c` | `data.win` loader |
| `vm.c` | values (refcounted strings, 2-D arrays) and the interpreter |
| `inst.c` | instances, events with inheritance, motion, paths, collisions (per-pixel masks, a grid for the queries), views, rooms, the frame loop |
| `builtins.c` | built-in variables and functions |
| `ds.c` | `ds_map`, `ds_list`, `ds_stack`, `ds_queue`, `ds_grid`, `json_decode`/`json_encode`; the game's files: text files, ini files, the save directory, the pack's included files |
| `draw.c` | software renderer (scale, mirror, rotation, alpha, tint, additive blending; tiled backgrounds; surfaces; font assets and sprite fonts) |
| `part.c` | particle systems, types and emitters |
| `audio.c` | the mixer: 32 voices, WAV and streamed Ogg Vorbis, resampled to the output rate |
| `vorbis.c` | stb_vorbis compiled on its own (its one-letter macros must not reach the rest) |
| `main.c` | headless CLI |

`third_party/` holds `stb_image.h`, `stb_image_write.h` and `stb_vorbis.c`
(public domain), version in `STB_VERSION`. The image ones are PC-only (decode
the texture pages, write PNGs); the Vorbis decoder is the one the port will
use too.
