# Spelunky (a pack with /CONFIG preselecting it). The firmware caches the
# pack and the game's frame 0 falls ~12.2 s into this timeline; at 30
# frames a second these are the PC regression's presses (spel-press:
# 100:enter 250:enter 700:left:70 800:up:6 1000:right:60 1100:z:8
# 1150:left:100 1200:z:8 1300:x:5). GAME is Enter, A is Z, B is X.
15.5 hold game 0.2
20.5 hold game 0.2
30.0 screenshot 01-title.png
35.5 hold left 2.3
38.0 screenshot 02-at-start-door.png
38.9 hold up 0.2
40.0 screenshot 03-entering.png
44.0 screenshot 04-level.png
45.5 hold right 2.0
48.0 screenshot 05-moved-right.png
48.9 hold a 0.27
49.2 screenshot 06-jump.png
50.5 hold left 3.3
52.2 hold a 0.27
54.0 screenshot 07-moved-left.png
55.5 hold b 0.17
55.8 screenshot 08-whip.png
57.0 screenshot 09-end.png
58.0 quit
