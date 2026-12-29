#!/usr/bin/env python3
"""The keys a GameMaker Studio 1.x game reads, and the console mapping to give it.

    gmkeys.py DATA.WIN            the keys, and the .keys file it would get
    gmkeys.py DATA.WIN --write GAME.keys

scan() walks every code entry for keyboard_check, _pressed, _released and
_direct calls, and every object's Keyboard, Key Press and Key Release event
(gml_Object_NAME_KeyPress_16: shift; Hyper Princess Pitch changes weapon
and pauses only so), and takes their key: a constant (vk_left, ord("Z"), a
number), or a variable, followed to the constants assigned to it
(Spelunky keeps its controls in globals: global.keyJumpVal = ord("Z")) --
whose name then says what the key is for. F1-F12 (debugging), vk_nokey and
vk_anykey are left out.

suggest() writes a keymap (src/keymap.c's format) for the Game & Watch's
buttons. The D-pad is the arrows, or W/A/S/D when the game reads those and
no arrows -- or when its names say W/A/S/D are player 1's and the arrows
are not (Chip 'n Dale: p1_left = A, p2_left = vk_left). A second player's
keys are given out last. Enter goes to GAME and Escape to TIME (both, with chords on
them, fire as a tap: on release). The game's other keys go by what their
names say first -- jump, attack/fire/shoot, run, bomb, rope, item/use --
then by how often they are read, to A, B, then the chords TIME+A, TIME+B,
GAME+A, GAME+B, TIME+UP, TIME+DOWN, GAME+UP, GAME+DOWN -- among keys of no known
role, one held in a variable the game names before one read by its code
alone (Spelunky's pay and flare before its debug 8, M, N, Y); a "run" key
is GAME+LEFT/RIGHT (run while moving) instead. Every GAME and TIME line is
given again on START and SELECT, the Zelda console's (the Mario console
has neither), while the file stays within src/keymap.c's 32 mappings. Keys beyond the slots are listed
as comments: edit the file to taste, it is plain text.

A key that ends the game gets no button: its Key event calls game_end, or a
check of it guards one straight away -- the body its bf (through a && / ||)
branches over, with no further test before the game_end (Kikai's Escape,
Pac-Man's "Escape or Q", Alt+F4). So does a key read only to restart it (a
debug R; Gaurodan's Ctrl+Shift+R, which deletes config.ini first). A key
whose check reaches a game_end only past more tests -- a menu's confirm on
its Quit line, Smoothie Galaxy's Escape that pauses and quits when paused --
keeps its button, except Escape, which gives TIME to P when the game reads
P: a second tap of TIME must not close the game.

Nor do a key that jumps to a room named test/debug (Neo-Gensokyo's W to
"testing"), a key read only as "not held" (its Alt, kept from Alt+Enter),
or a Key event with no code (Jester's Helper's R, G and Shift; Rev Bros'
Space and N): the game reads none of them for play. Keys read only by code
that edits text (keyboard_string) or by the GameMaker Server extension
(gms_*, __chat_* names) are a chat's: Choky Suppression's, Pentasma's and
Rolling Bird's Tab, Shift, Backspace, Delete and Ctrl.

The D-pad is W/A/S/D, too, when the game reads fewer than three arrows
(Choky Suppression's and Pentasma's Left and Right move the chat's
cursor), and those arrows get no button. A W/A/S/D key named for
something else is no second set of moves (Rolling Bird: A shoots, S jumps,
D super-jumps); and the attack goes on B even from past two jumps. Two
opposite moves the game checks held together ("Left and Right"), which a
D-pad cannot press, get one button that gives both (NVPW starts so).
"""
import argparse
import os
import re
import sys
from collections import OrderedDict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

SETMAP = re.compile(r"call\.i\s+keyboard_set_map\(argc=2\)")
QUITS = re.compile(r"call\.i\s+(game_end|action_end_game)\(")
RESTARTS = re.compile(r"call\.i\s+(game_restart|action_restart_game)\(")
BRANCH = re.compile(r"(bf|bt|b)\.d\s+->\s+(\d+)$")
KEY_EVENT = re.compile(r"^gml_Object_(.+)_(Keyboard|KeyPress|KeyRelease)_(\d+)$")
CHECK = re.compile(r"call\.i\s+(keyboard_check(?:_pressed|_released|_direct)?)\(argc=1\)")
POP = re.compile(r"pop\.v(?:\.\w+)?\s+(\S+)$")
CONST = re.compile(r"push\.[eil]\s+(-?\d+)$")
VAR = re.compile(r"push\.v\s+(\S+)$")
TEXT = re.compile(r"keyboard_string|keyboard_lastchar")
STR = re.compile(r"""push\.s\s+(['"])(.*)\1$""")      # disasm quotes strings with '

ARROWS = {37: "LEFT", 38: "UP", 39: "RIGHT", 40: "DOWN"}
WASD = {65: "LEFT", 87: "UP", 68: "RIGHT", 83: "DOWN"}
NAMES = {8: "BACKSPACE", 9: "TAB", 13: "ENTER", 16: "SHIFT", 17: "CONTROL", 18: "ALT",
         27: "ESCAPE", 32: "SPACE", 33: "PAGEUP", 34: "PAGEDOWN", 35: "END", 36: "HOME",
         37: "LEFT", 38: "UP", 39: "RIGHT", 40: "DOWN", 45: "INSERT", 46: "DELETE"}
# what a name says, in the order the buttons are given out
# what a game's keys do where its code gives them no name, by GEN8's name:
# key -> (button, what). Kikai's Z shoots left and X right, and on the console
# B is the left one of the two
KNOWN = {"Kikai": {ord("Z"): ("B", "shoot left"), ord("X"): ("A", "shoot right")}}
ROLES = [("jump", r"jump"), ("attack", r"attack|fire|shoot|action|whip|swing|hit|punch|sword"),
         ("button 1", r"button_?1|btn_?1|action_?1|key_?a\b"),
         ("button 2", r"button_?2|btn_?2|action_?2|key_?b\b"),
         ("run", r"run|dash|sprint"), ("bomb", r"bomb|special|power"),
         ("rope", r"rope|secondary"), ("item", r"item|use|interact|weapon|switch|change"),
         ("button 3", r"button_?3|btn_?3|action_?3")]
START = r"start|pause"
# a name that says which player the key is for: p1_left, player2_jump, 1p...
P1 = r"(?<![a-z0-9])(?:p|pl|player)_?1(?![0-9])|(?<![0-9])1p(?![a-z])"
P2 = r"(?<![a-z0-9])(?:p|pl|player)_?2(?![0-9])|(?<![0-9])2p(?![a-z])"
SLOTS = ["A", "B", "TIME+A", "TIME+B", "GAME+A", "GAME+B",
         "TIME+UP", "TIME+DOWN", "GAME+UP", "GAME+DOWN"]


def key_name(k):
    if 48 <= k <= 57 or 65 <= k <= 90:
        return chr(k)
    if 112 <= k <= 123:
        return f"F{k - 111}"
    return NAMES.get(k, str(k))


def _const_before(lines, i):
    """the constant pushed just before line i: a vk number or ord("X")"""
    for p in reversed(lines[max(0, i - 4):i]):
        if p.startswith("conv"):
            continue
        m = CONST.match(p)
        if m:
            return int(m.group(1))
        if p.startswith("call.i") and "ord(argc=1)" in p:
            for q in reversed(lines[max(0, i - 6):i]):
                s = STR.match(q)
                if s and s.group(2):
                    return ord(s.group(2)[0].upper())
            return None
        return None
    return None


def _ini_default(lines, i):
    """line i calls ini_read_real(section, key, default): the default's
    constant, the first of its arguments pushed"""
    j = i
    strings = 0
    while j > 0 and strings < 2:                     # back over key and section
        j -= 1
        if lines[j].startswith("conv"):
            continue
        if STR.match(lines[j]):
            strings += 1
            continue
        return None
    while j > 0 and lines[j - 1].startswith("conv"):
        j -= 1
    return _const_before(lines, j)


def _guarded(lines, at, i):
    """The lines a check at lines[i] guards: the body its condition branches
    over, through a short-circuit && / || to the final bf (Pac-Man's
    "Escape or Q" game_end, Smoothie Galaxy's Escape-while-paused game_end)."""
    for j in range(i + 1, min(i + 4, len(lines))):
        m = BRANCH.match(lines[j])
        if m:
            break
        if not lines[j].startswith("conv"):
            return []
    else:
        return []
    t = at.get(int(m.group(2)), len(lines))     # past the last line: the end
    if t >= len(lines):
        return lines[j + 1:] if m.group(1) == "bf" else []
    # the && / || join: push.e 0|1, then the bf that guards the body
    if CONST.match(lines[t]) and t + 1 < len(lines):
        m2 = BRANCH.match(lines[t + 1])
        if m2 and m2.group(1) == "bf":
            e = at.get(int(m2.group(2)), len(lines))
            return lines[t + 2:e]
    if m.group(1) == "bf":
        return lines[j + 1:t]
    m2 = BRANCH.match(lines[t])     # the || operand's b to the guarding bf
    if m2 and m2.group(1) == "bf":
        return lines[t + 1:at.get(int(m2.group(2)), len(lines))]
    return []


TEST_ROOM = re.compile(r"test|debug", re.I)
WARP = re.compile(r"call\.i\s+\w*(room|goto)\w*\(argc=\d\)", re.I)


def _warps_to_test(rooms, body):
    """True when these lines go to a room named test/debug: a constant room
    passed to a room_goto (or a game's own changeRoom) -- Neo-Gensokyo's W"""
    for n, x in enumerate(body):
        m = CONST.match(x)
        if m and 0 <= int(m.group(1)) < len(rooms) and TEST_ROOM.search(rooms[int(m.group(1))]):
            nxt = [y for y in body[n + 1:n + 3] if not y.startswith("conv")]
            if nxt and WARP.match(nxt[0]):
                return True
    return False


def _short(var):
    """global.keyJumpVal -> keyJumpVal"""
    return var.split(".")[-1]


def scan(w):
    """{vk: {"uses": n, "names": [variable names]}} for every key the game reads"""
    from disasm import fmt
    direct = OrderedDict()
    direct_named = OrderedDict()        # key -> [events, object names]
    mapped = OrderedDict()              # key -> names of what keyboard_set_map maps to it
    quits = set()                       # keys whose event or check ends the game
    quits_later = set()                 # keys that end it only in some state (a menu, a pause)
    debug = set()                       # keys that jump to a test room
    negated = {}                        # key -> checks of it read as "not held"
    rooms = [r.name for r in w.rooms]
    texty = {}                          # key -> reads in text-editing or online-library code
    pairs = []                          # (k1, k2) read as "k1 and k2 held"
    restarts = {}                       # key -> checks / events of it that restart the game
    via = OrderedDict()                 # variable -> times passed to a check
    assigned = OrderedDict()            # variable -> constants assigned, in order seen
    for c in w.codes:
        lines, at = [], {}
        for l in fmt(w, c).splitlines():
            parts = l.split(None, 1)
            if parts and parts[0].isdigit():
                at[int(parts[0])] = len(lines)
            lines.append(parts[1].strip() if len(parts) > 1 else "")
        # code that edits text (keyboard_string, keyboard_lastchar) or is the
        # GameMaker Server extension: Choky Suppression's and Pentasma's
        # online chat reads Tab, Shift, Backspace, Delete, Left and Right
        edits = c.name.startswith("gml_Script_gms_") or any(TEXT.search(l) for l in lines)
        m = KEY_EVENT.match(c.name)
        if m:                           # an object's key event: its key, by the object's name
            k = int(m.group(3))
            if k > 1 and any(lines):    # not vk_nokey / vk_anykey, nor an empty event
                e = direct_named.setdefault(k, [0, []])
                e[0] += 1
                if m.group(1) not in e[1]:
                    e[1].append(m.group(1))
                if _warps_to_test(rooms, lines):
                    debug.add(k)
                if any(QUITS.search(l) for l in lines):
                    quits.add(k)
                elif any(RESTARTS.search(l) for l in lines):
                    restarts[k] = restarts.get(k, 0) + 1
        for i, l in enumerate(lines):
            if SETMAP.match(l):
                # keyboard_set_map(variable, KEY): the game reads KEY for what
                # the variable names (Hyper Princess Pitch: firekey -> control)
                args = [p for p in lines[max(0, i - 4):i] if not p.startswith("conv")][-2:]
                if len(args) == 2:
                    kc, kv = CONST.match(args[0]), VAR.match(args[1])
                    if kc and kv:
                        mapped.setdefault(int(kc.group(1)), []).append(_short(kv.group(1)))
                continue
            if CHECK.match(l):
                k = _const_before(lines, i)
                if k is not None:
                    direct[k] = direct.get(k, 0) + 1
                    if edits:
                        texty[k] = texty.get(k, 0) + 1
                    # a check guarding a game_end: the key ends the game
                    # (Kikai's Escape) -- straight away, or only past more
                    # tests (Smoothie Galaxy's Escape while paused; a menu's
                    # confirm on its Quit line); guarding a game_restart:
                    # counted, as Pac-Man's credits restart on Enter, which
                    # it also starts with
                    # "k1 && k2": a bf past this check straight into a check
                    # of another key, not negated (NVPW starts on Left and
                    # Right together)
                    nxt = [x for x in lines[i + 1:i + 9] if not x.startswith("conv")]
                    if len(nxt) >= 4 and BRANCH.match(nxt[0]) and nxt[0].startswith("bf") \
                            and CONST.match(nxt[1]) and CHECK.match(nxt[2]) and nxt[3] != "not.b.d":
                        k2 = int(CONST.match(nxt[1]).group(1))
                        pr = tuple(sorted((k, k2)))
                        if k2 != k and pr not in pairs:
                            pairs.append(pr)
                    body = _guarded(lines, at, i)
                    if _warps_to_test(rooms, body):
                        debug.add(k)
                    # "and not Alt": a modifier the game only tells apart
                    if [x for x in lines[i + 1:i + 3] if not x.startswith("conv")][:1] == ["not.b.d"]:
                        negated[k] = negated.get(k, 0) + 1
                    q = next((n for n, x in enumerate(body) if QUITS.search(x)), None)
                    if q is not None:
                        if any(BRANCH.match(x) for x in body[:q]):
                            quits_later.add(k)
                        else:
                            quits.add(k)
                    elif any(RESTARTS.search(n) for n in body):
                        restarts[k] = restarts.get(k, 0) + 1
                else:
                    for p in reversed(lines[max(0, i - 3):i]):
                        if p.startswith("conv"):
                            continue
                        m = VAR.match(p)
                        if m and not m.group(1).startswith(("local.", "self.argument")):
                            via[_short(m.group(1))] = via.get(_short(m.group(1)), 0) + 1
                        break
                continue
            m = POP.match(l)
            if m:
                k = _const_before(lines, i)
                prev = [p for p in lines[max(0, i - 2):i] if not p.startswith("conv")]
                if k is None and prev and prev[-1].startswith("call.i") and "ini_read_real(argc=3)" in prev[-1]:
                    k = _ini_default(lines, lines.index(prev[-1], max(0, i - 2)))
                if k is not None:
                    assigned.setdefault(_short(m.group(1)), [])
                    if k not in assigned[_short(m.group(1))]:
                        assigned[_short(m.group(1))].append(k)
    keys = OrderedDict()
    for k, n in direct.items():
        keys.setdefault(k, {"uses": 0, "names": []})["uses"] += n
    for k, names in mapped.items():
        if k in keys or k in direct_named:
            e = keys.setdefault(k, {"uses": 0, "names": []})
            e["names"].extend(v for v in names if v not in e["names"])
    for k, (n, objs) in direct_named.items():
        e = keys.setdefault(k, {"uses": 0, "names": []})
        e["uses"] += n
        e.setdefault("objects", []).extend(o for o in objs if o not in e.get("objects", []))
    for v, n in via.items():
        ks = [k for k in assigned.get(v, []) if k not in (0, 1, 10)]
        if not ks:
            continue
        k = ks[0]                       # the first assigned: the default binding
        e = keys.setdefault(k, {"uses": 0, "names": []})
        e["uses"] += n
        e["names"].append(v)
        if v.startswith("__"):          # a library's own: __chat_teamkey
            texty[k] = texty.get(k, 0) + n
    keys = OrderedDict((k, e) for k, e in keys.items()
                       if k not in (0, 1) and not 112 <= k <= 123 and 0 < k < 256)
    # ends the game, or does nothing but restart it (a debug key)
    for k in keys:
        if k in quits or restarts.get(k, 0) >= keys[k]["uses"]:
            keys[k]["ends"] = True
        elif k in quits_later:
            keys[k]["quits_later"] = True
        if k in debug:
            keys[k]["debug"] = True
        if negated.get(k, 0) >= keys[k]["uses"]:
            keys[k]["only_not"] = True
        if texty.get(k, 0) >= keys[k]["uses"]:
            keys[k]["typing"] = True
    keys.pairs = [p for p in pairs if p[0] in keys and p[1] in keys]
    # most of the alphabet (or of the digits) read by no named variable, each
    # once or twice: a name or a code being typed, not controls
    for lo, hi, need in ((65, 90, 18), (48, 57, 8), (96, 105, 8)):
        typed = [k for k, e in keys.items() if lo <= k <= hi and not e["names"] and e["uses"] <= 2]
        if len(typed) >= need:
            for k in typed:
                keys[k]["typing"] = True
    for k, known in KNOWN.get(w.game_name, {}).items():
        if k in keys:
            keys[k]["known"] = known
    return keys


def _player(names):
    """1 or 2 when the names say whose key it is, else 0"""
    text = " ".join(names).lower()
    return 2 if re.search(P2, text) else 1 if re.search(P1, text) else 0


def _role(names):
    text = " ".join(names).lower()
    for i, (role, rx) in enumerate(ROLES):
        if re.search(rx, text):
            return i, role
    return len(ROLES), None


def suggest(keys, title=""):
    """(the .keys text, [(button, key, what)] as given out)"""
    pairs = getattr(keys, "pairs", [])
    out = [f"# gmrunner: the console's buttons as {title or 'the game'}'s keys",
           "# (written by tools/gmkeys.py from the keys the game reads; edit freely).",
           "# BUTTON[+BUTTON...] = KEY[, KEY, KEY]  -- in a chord the last button fires it,",
           "# the ones before are held; held for a chord they give nothing of their own,",
           "# tapped alone they give their key on release.", ""]
    given = []
    used = set(keys)
    arrows, wasd = used & set(ARROWS), used & set(WASD)
    p_arrows = {_player(keys[k]["names"]) for k in arrows}
    p_wasd = {_player(keys[k]["names"]) for k in wasd}
    # W/A/S/D when the arrows are not all read (Choky Suppression moves on
    # W/A/S/D; its Left and Right move the chat's cursor)
    pad = WASD if len(wasd) >= 3 and (len(arrows) < 3 or (1 in p_wasd and 1 not in p_arrows)) else ARROWS
    for k, d in sorted(pad.items(), key=lambda kv: ["UP", "DOWN", "LEFT", "RIGHT"].index(kv[1])):
        out.append(f"{d} = {key_name(k)}")
        given.append((d, k, "move"))
    # not given a button: a key whose event or check ends or restarts the
    # game (Squeek's R restarted it all, Kikai's Escape closed it); and
    # W/A/S/D when the pad is the arrows and the game reads them too, as a
    # second set of moves (Jester's Helper gave W and S to A and B)
    ends = [k for k, e in keys.items() if e.get("ends") and k not in pad]
    # -- unless its names say it is something else (Rolling Bird: A shoots,
    # S jumps, D super-jumps; its moves are the arrows)
    def moves(k):
        ns = [n.lower() for n in keys[k]["names"]]      # upkey, p2_left: not superjumpkey
        return not ns or any(re.search(r"(^|_|\.|move)(up|down|left|right)(_?key)?($|_)", n) for n in ns)
    alt_moves = [k for k in WASD if k in keys and pad is ARROWS and len(wasd) >= 3 and moves(k)]
    alt_moves += [k for k in ARROWS if k in keys and pad is WASD]   # a cursor's Left/Right
    # and a key that goes to a test room, or read only as "not held" (Neo-
    # Gensokyo's W to "testing", its Alt that keeps Alt+Enter from pausing)
    debug = [k for k, e in keys.items() if e.get("debug") and k not in pad and k not in ends]
    only_not = [k for k, e in keys.items() if e.get("only_not") and k not in pad
                and k not in ends and k not in debug]
    keys = OrderedDict((k, e) for k, e in keys.items()
                       if k not in ends and k not in alt_moves and k not in debug and k not in only_not)
    menu = []
    start = [k for k, e in keys.items() if k not in pad and k not in (13, 27)
             and any(re.search(START, n.lower()) for n in e["names"] + e.get("objects", []))]
    if start:                           # GAME: the game's start key, Enter too
        game = [start[0]] + ([13] if 13 in keys else [])
        menu.append(("GAME", game, "start" + (" / confirm" if 13 in keys else "")))
    elif 13 in keys:
        menu.append(("GAME", [13], "confirm"))
    # TIME: Escape -- unless it also ends the game in some state (Smoothie
    # Galaxy quits on a second Escape) and P, the usual pause, is there
    p_ok = 80 in keys and 80 not in pad and not start[:1] == [80]
    if 27 in keys and keys[27].get("quits_later") and p_ok:
        menu.append(("TIME", [80], "pause"))
        ends.append(27)
    elif 27 in keys and not keys[27].get("typing"):     # not only a chat's
        menu.append(("TIME", [27], "back / pause"))
    taken = set(start[:1]) | {13, 27} | set(pad) | {k for b, ks, w in menu for k in ks}
    actions = [(k, e) for k, e in keys.items() if k not in taken and not e.get("typing")]
    # read as often: the usual action keys first (Jester's Helper reads Z,
    # Space and others three times each, and Z is its "take")
    pref = [ord("Z"), ord("X"), ord("C"), ord("V"), 32]
    # and a key held in a variable the game names (Spelunky's keyPayVal,
    # keyFlareVal) before one read by its code alone, however often (its 8,
    # M, N, Y). An object's Key event is no such name: put first, Tempus
    # Locus's R and Shift took A and B from its X and Space.
    actions.sort(key=lambda ke: (_player(ke[1]["names"]) == 2, _role(ke[1]["names"])[0],
                                 not ke[1]["names"],
                                 -ke[1]["uses"], pref.index(ke[0]) if ke[0] in pref else 99))
    slots = list(SLOTS)
    run = None
    lines, extra = [], []
    for k, e in actions:
        what = _role(e["names"])[1] or (", ".join(e["names"]) if e["names"] else "")
        if what == "run" and run is None:
            run = k
            continue
        if not slots:
            extra.append((k, e, what))
            continue
        b = slots.pop(0)
        lines.append((b, [k], what))
    # two opposite moves the game wants held together, which a D-pad cannot
    # do: one button gives both (NVPW starts on Left and Right at once)
    for k1, k2 in pairs:
        if k1 in pad and k2 in pad and {pad[k1], pad[k2]} in ({"LEFT", "RIGHT"}, {"UP", "DOWN"}) \
                and slots:
            lines.append((slots.pop(0), [k1, k2], "both at once"))
    # the attack (fire, shoot...) goes on B, always: with a jump it is there
    # already; with none, A and B trade (or it moves to B, alone)
    # -- or, after two jumps, from its chord (Rolling Bird: jump, super jump, shoot).
    # With no attack named, "button 1" is the fire button: Locomalito's games
    # (Maldita Castilla, Gaurodan) keep fire in key_button1, jump in key_button2
    if lines and not any(l[2] == "attack" for l in lines):
        lines = [(b, ks, "attack" if what == "button 1" else what) for b, ks, what in lines]
    if lines and lines[0][2] == "attack":
        if len(lines) > 1:
            lines[0], lines[1] = ("A",) + lines[1][1:], ("B",) + lines[0][1:]
        else:
            lines[0] = ("B",) + lines[0][1:]
    elif len(lines) > 2 and lines[1][2] != "attack":
        ai = next((n for n, l in enumerate(lines) if l[2] == "attack"), None)
        if ai is not None:
            lines[1], lines[ai] = (lines[1][0],) + lines[ai][1:], (lines[ai][0],) + lines[1][1:]
    known = {b: k for k, e in keys.items() for b, _ in [e.get("known", ("", ""))] if b}
    if {ks[0] for _, ks, _ in lines[:2]} == set(known.values()) and len(known) == 2:
        lines[:2] = [(b, [known[b]], keys[known[b]]["known"][1]) for b in ("A", "B")]
    for b, ks, what in lines[:2] + menu + lines[2:]:
        comment = f"  # {what}" if what else ""
        out.append(f"{b} = {', '.join(key_name(k) for k in ks)}{comment}")
        given.append((b, ks[0], what))
    if run is not None:
        for d in ("LEFT", "RIGHT"):
            dk = key_name([k for k, n in pad.items() if n == d][0])
            out.append(f"GAME+{d} = {key_name(run)}, {dk}  # run")
            given.append((f"GAME+{d}", run, "run"))
    # the Zelda console's START and SELECT give what GAME and TIME give, chords
    # too (the Mario console has neither, and never presses them); within
    # src/keymap.c's 32 mappings
    twins = []
    for l in out:
        m = re.match(r"^(GAME|TIME)(\+\S+)? = (.*)$", l)
        if m:
            twins.append(("START" if m.group(1) == "GAME" else "SELECT") + (m.group(2) or "") + " = " + m.group(3))
    n_maps = sum(1 for l in out if l and not l.startswith("#"))
    if twins and n_maps + len(twins) <= 32:
        out.append("")
        out.append("# the Zelda console's START and SELECT, as GAME and TIME")
        out.extend(twins)
    if ends:
        out.append("")
        out.append("# not given a button: they end or restart the game")
        out.append("#   " + " ".join(key_name(k) for k in ends))
    if debug:
        out.append("")
        out.append("# not given a button, debugging (a test room): " + " ".join(key_name(k) for k in debug))
    if only_not:
        out.append("")
        out.append("# not given a button, read only as not held: " + " ".join(key_name(k) for k in only_not))
    if alt_moves:
        out.append("")
        out.append("# not given a button, moves too: " + " ".join(key_name(k) for k in alt_moves))
    if extra:
        out.append("")
        out.append("# not given a button (no slot left):")
        for k, e, what in extra:
            out.append(f"#   {key_name(k)}" + (f"  ({what})" if what else ""))
    typing = [k for k, e in keys.items() if e.get("typing")]
    if typing:
        out.append("")
        out.append(f"# also read, as if typing a name or a code: "
                   f"{' '.join(key_name(k) for k in typing)}")
    return "\n".join(out) + "\n", given


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("data_win")
    p.add_argument("--write", metavar="FILE.keys", help="write the suggested keymap here")
    a = p.parse_args()
    from gmwin import DataWin
    w = DataWin(a.data_win)
    keys = scan(w)
    for k, e in keys.items():
        print(f"{key_name(k):>10}  read {e['uses']:3d} times  {' '.join(e['names'])}")
    text, _ = suggest(keys, os.path.splitext(os.path.basename(a.data_win))[0])
    if a.write:
        with open(a.write, "w") as f:
            f.write(text)
        print(f"wrote {a.write}")
    else:
        print()
        print(text, end="")


if __name__ == "__main__":
    main()
