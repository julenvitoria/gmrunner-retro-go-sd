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
GAME+A, GAME+B, TIME+UP, TIME+DOWN, GAME+UP, GAME+DOWN; a "run" key is
GAME+LEFT/RIGHT (run while moving) instead. Keys beyond the slots are listed
as comments: edit the file to taste, it is plain text.
"""
import argparse
import os
import re
import sys
from collections import OrderedDict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

SETMAP = re.compile(r"call\.i\s+keyboard_set_map\(argc=2\)")
ENDS = re.compile(r"call\.i\s+(game_end|game_restart|action_end_game|action_restart_game)\(")
KEY_EVENT = re.compile(r"^gml_Object_(.+)_(Keyboard|KeyPress|KeyRelease)_(\d+)$")
CHECK = re.compile(r"call\.i\s+(keyboard_check(?:_pressed|_released|_direct)?)\(argc=1\)")
POP = re.compile(r"pop\.v(?:\.\w+)?\s+(\S+)$")
CONST = re.compile(r"push\.[eil]\s+(-?\d+)$")
VAR = re.compile(r"push\.v\s+(\S+)$")
STR = re.compile(r"""push\.s\s+(['"])(.*)\1$""")      # disasm quotes strings with '

ARROWS = {37: "LEFT", 38: "UP", 39: "RIGHT", 40: "DOWN"}
WASD = {65: "LEFT", 87: "UP", 68: "RIGHT", 83: "DOWN"}
NAMES = {8: "BACKSPACE", 9: "TAB", 13: "ENTER", 16: "SHIFT", 17: "CONTROL", 18: "ALT",
         27: "ESCAPE", 32: "SPACE", 33: "PAGEUP", 34: "PAGEDOWN", 35: "END", 36: "HOME",
         37: "LEFT", 38: "UP", 39: "RIGHT", 40: "DOWN", 45: "INSERT", 46: "DELETE"}
# what a name says, in the order the buttons are given out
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


def _short(var):
    """global.keyJumpVal -> keyJumpVal"""
    return var.split(".")[-1]


def scan(w):
    """{vk: {"uses": n, "names": [variable names]}} for every key the game reads"""
    from disasm import fmt
    direct = OrderedDict()
    direct_named = OrderedDict()        # key -> [events, object names]
    mapped = OrderedDict()              # key -> names of what keyboard_set_map maps to it
    ends = set()                        # keys whose event or check ends or restarts the game
    via = OrderedDict()                 # variable -> times passed to a check
    assigned = OrderedDict()            # variable -> constants assigned, in order seen
    for c in w.codes:
        lines = []
        for l in fmt(w, c).splitlines():
            parts = l.split(None, 1)
            lines.append(parts[1].strip() if len(parts) > 1 else "")
        m = KEY_EVENT.match(c.name)
        if m:                           # an object's key event: its key, by the object's name
            k = int(m.group(3))
            if k > 1:                   # not vk_nokey / vk_anykey
                e = direct_named.setdefault(k, [0, []])
                e[0] += 1
                if m.group(1) not in e[1]:
                    e[1].append(m.group(1))
                if any(ENDS.search(l) for l in lines):
                    ends.add(k)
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
                    # the check right before a game_end / game_restart: the
                    # key ends or restarts the game (Kikai's Escape)
                    if any(ENDS.search(n) for n in lines[i + 1:i + 6]):
                        ends.add(k)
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
    keys = OrderedDict((k, e) for k, e in keys.items()
                       if k not in (0, 1) and not 112 <= k <= 123 and 0 < k < 256)
    for k in ends:
        if k in keys:
            keys[k]["ends"] = True
    # most of the alphabet (or of the digits) read by no named variable, each
    # once or twice: a name or a code being typed, not controls
    for lo, hi, need in ((65, 90, 18), (48, 57, 8), (96, 105, 8)):
        typed = [k for k, e in keys.items() if lo <= k <= hi and not e["names"] and e["uses"] <= 2]
        if len(typed) >= need:
            for k in typed:
                keys[k]["typing"] = True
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
    pad = WASD if len(wasd) >= 3 and (not arrows or (1 in p_wasd and 1 not in p_arrows)) else ARROWS
    for k, d in sorted(pad.items(), key=lambda kv: ["UP", "DOWN", "LEFT", "RIGHT"].index(kv[1])):
        out.append(f"{d} = {key_name(k)}")
        given.append((d, k, "move"))
    # not given a button: a key whose event or check ends or restarts the
    # game (Squeek's R restarted it all, Kikai's Escape closed it); and
    # W/A/S/D when the pad is the arrows and the game reads them too, as a
    # second set of moves (Jester's Helper gave W and S to A and B)
    ends = [k for k, e in keys.items() if e.get("ends") and k not in pad]
    alt_moves = [k for k in WASD if k in keys and pad is ARROWS and len(wasd) >= 3]
    keys = OrderedDict((k, e) for k, e in keys.items() if k not in ends and k not in alt_moves)
    menu = []
    start = [k for k, e in keys.items() if k not in pad and k not in (13, 27)
             and any(re.search(START, n.lower()) for n in e["names"] + e.get("objects", []))]
    if start:                           # GAME: the game's start key, Enter too
        game = [start[0]] + ([13] if 13 in keys else [])
        menu.append(("GAME", game, "start" + (" / confirm" if 13 in keys else "")))
    elif 13 in keys:
        menu.append(("GAME", [13], "confirm"))
    if 27 in keys:
        menu.append(("TIME", [27], "back / pause"))
    taken = set(start[:1]) | {13, 27} | set(pad)
    actions = [(k, e) for k, e in keys.items() if k not in taken and not e.get("typing")]
    # read as often: the usual action keys first (Jester's Helper reads Z,
    # Space and others three times each, and Z is its "take")
    pref = [ord("Z"), ord("X"), ord("C"), ord("V"), 32]
    actions.sort(key=lambda ke: (_player(ke[1]["names"]) == 2, _role(ke[1]["names"])[0],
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
    # the attack (fire, shoot...) goes on B, always: with a jump it is there
    # already; with none, A and B trade (or it moves to B, alone)
    if lines and lines[0][2] == "attack":
        if len(lines) > 1:
            lines[0], lines[1] = ("A",) + lines[1][1:], ("B",) + lines[0][1:]
        else:
            lines[0] = ("B",) + lines[0][1:]
    for b, ks, what in lines[:2] + menu + lines[2:]:
        comment = f"  # {what}" if what else ""
        out.append(f"{b} = {', '.join(key_name(k) for k in ks)}{comment}")
        given.append((b, ks[0], what))
    if run is not None:
        for d in ("LEFT", "RIGHT"):
            dk = key_name([k for k, n in pad.items() if n == d][0])
            out.append(f"GAME+{d} = {key_name(run)}, {dk}  # run")
            given.append((f"GAME+{d}", run, "run"))
    if ends:
        out.append("")
        out.append("# not given a button: they end or restart the game")
        out.append("#   " + " ".join(key_name(k) for k in ends))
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
