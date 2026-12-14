#!/usr/bin/env python3
"""Run the runner twice with the same arguments and compare the results:
the printed log (room changes, --stats, the closing line) and every frame
written. The check behind every change that must not alter what a game does
-- a refactor, a pack instead of the data.win, an old build against a new one.

    python3 tools/compare_runs.py OLD_BIN:DATA NEW_BIN:DATA -- --frames 3000 \
        --every 100 --press 100:z --stats

--audio also records each run's sound mix (--wav) and compares the
samples. Either side may name only a data file (":game.gmr" or "game.gmr" uses
build/gmrunner). --out is supplied here; do not pass it. The frames go to a
scratch directory under build/run/ that is deleted afterwards unless
--keep-temp. Exit status 0 when both logs and all frames match.
"""
import argparse
import atexit
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DEFAULT_BIN = os.path.join(ROOT, "build", "gmrunner")


def side(spec):
    if ":" in spec:
        b, d = spec.split(":", 1)
        return (b or DEFAULT_BIN), d
    return DEFAULT_BIN, spec


def log_lines(text):
    # the header names the data file's sizes, which differ for a pack
    return [l for l in text.splitlines() if "code entries" not in l]


def main():
    argv = sys.argv[1:]
    rest = []
    if "--" in argv:
        k = argv.index("--")
        argv, rest = argv[:k], argv[k + 1:]
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("a", help="BIN:DATA (or DATA) of the reference run")
    p.add_argument("b", help="BIN:DATA (or DATA) of the run under test")
    p.add_argument("--keep-temp", action="store_true")
    p.add_argument("--audio", action="store_true", help="compare the sound mix too")
    a = p.parse_args(argv)
    if "--out" in rest or "--wav" in rest:
        p.error("--out and --wav are chosen by this script")

    os.makedirs(os.path.join(ROOT, "build", "run"), exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="cmp-", dir=os.path.join(ROOT, "build", "run"))
    if not a.keep_temp:
        atexit.register(shutil.rmtree, tmp, True)

    procs, outs = [], []
    for name, spec in (("a", a.a), ("b", a.b)):
        b, d = side(spec)
        out = os.path.join(tmp, name)
        os.makedirs(out)
        outs.append(out)
        extra = ["--wav", os.path.join(tmp, name + ".wav")] if a.audio else []
        procs.append(subprocess.Popen([b, d, "--out", out] + extra + rest,
                                      stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                      text=True))
    logs = [log_lines(pr.communicate()[0]) for pr in procs]

    ok = True
    if logs[0] != logs[1]:
        ok = False
        print("LOGS DIFFER")
        for x, y in zip(logs[0], logs[1]):
            if x != y:
                print("  a:", x)
                print("  b:", y)
                break
        if len(logs[0]) != len(logs[1]):
            print(f"  {len(logs[0])} lines against {len(logs[1])}")
    else:
        print(f"logs identical ({len(logs[0])} lines)")
        for l in logs[0]:
            if l.startswith(("frame ", "ran ")):
                print("  " + l)

    fa = sorted(f for f in os.listdir(outs[0]) if f.endswith(".png"))
    fb = sorted(f for f in os.listdir(outs[1]) if f.endswith(".png"))
    if fa != fb:
        ok = False
        print(f"frame sets differ: {len(fa)} against {len(fb)}")
    if fa:
        from PIL import Image, ImageChops
        bad = [f for f in fa if f in fb and ImageChops.difference(
            Image.open(os.path.join(outs[0], f)).convert("RGB"),
            Image.open(os.path.join(outs[1], f)).convert("RGB")).getbbox()]
        print(f"{len(fa)} frames, {len(bad)} different" + (f": {bad[:5]}" if bad else ""))
        ok = ok and not bad
    if a.audio:
        wa, wb = (open(os.path.join(tmp, n + ".wav"), "rb").read() for n in ("a", "b"))
        if wa == wb:
            print(f"sound identical ({(len(wa) - 44) // 4} stereo frames)")
        else:
            import array
            sa, sb = array.array("h", wa[44:]), array.array("h", wb[44:])
            n = min(len(sa), len(sb))
            diff = sum(1 for k in range(n) if sa[k] != sb[k])
            print(f"SOUND DIFFERS: {diff} of {n} samples"
                  + (f", lengths {len(sa)} and {len(sb)}" if len(sa) != len(sb) else ""))
            ok = False
    if a.keep_temp:
        print("kept", tmp)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
