#!/usr/bin/env python3
"""Prepare a GameMaker Studio 1.x game for the Game & Watch core, in one step.

    gmr_prep.py SOURCE [--out-dir DIR | --out FILE] [--json]

SOURCE is whatever the game came as:

    a .zip, or an .exe that is a self-extracting zip (a GameMaker
             "single runtime executable" build)
    an .apk   (Android: the game is assets/game.droid)
    a .7z     (needs the py7zr module)
    a directory, or the game data file itself (data.win, game.droid,
             game.unx, game.ios)

It finds the game data in it (by those names, else any file that is a
GameMaker FORM with a GEN8 chunk; the largest when there are several),
checks it is bytecode 14, 15 or 16, and writes the .gmr pack with the
console's settings (tools/pack.py does the work):

  - every sound effect to IMA ADPCM, resampled to 22050 Hz if it is faster
    (the console mixes at 22050 and would otherwise take every other sample
    of a 44.1 kHz effect, unfiltered: Maldita Castilla's 62 are); the music (Ogg longer than --ogg-max
    seconds) too, at 22050 Hz, when the pack then stays within --max-mb
    (36 MB by default); else re-encoded as mono Ogg at 22050 Hz, at the best
    quality whose estimate fits (libsndfile levels 0.3, 0.5, 0.7; 0.7 if
    none does), unless that is no smaller than the game's own. ADPCM music needs no Vorbis
    decoder in the console's RAM (~100 KB a track playing: that is what
    lets Spelunky's levels fit) and no CPU to decode, but takes ~11 KB a
    second of music where Ogg takes 1.5-2: Maldita Castilla's 70 minutes
    would make a 51 MB pack instead of 45, more than the console's flash
    cache can comfortably hold. The decision is made from the Ogg files'
    lengths before anything is decoded; --music-rate HZ (or 0, Ogg) forces
    it. The flash cache is what is left of the external flash beside the
    firmware (about 50 MB on a 64 MB console), shared by every game cached;
  - the game's included files (the data file's directory, without the
    runtime's .exe/.dll/.so) carried in the pack, images converted;
  - the sounds a game keeps outside its data file -- streamed music as loose
    .ogg files, audio groups as audiogroup1.dat ... -- looked for by name:
    beside the data file, anywhere in SOURCE (an archive or a directory), and
    in an "assets" directory next to the data file's own (the PortMaster
    layout: gamedata/game.droid, assets/*.ogg); what is still missing, inside
    the .apk that comes with the game (PortMaster too: game.apk beside
    gamedata). Those not found are silent in the game, with a warning that
    names them.

Archives are read in place and only the game's own directory is extracted
(and those sounds' files, wherever they are), to a temporary directory beside the output that is removed afterwards
(--keep-temp keeps it); nothing from the source is ever run. Paths that
would leave that directory (absolute, "..") or are links are refused.

Beside the pack it writes <name>.keys, the console buttons as the game's keys
(src/keymap.c's format, plain text): suggested from the keys the game reads
(tools/gmkeys.py), and never over an existing one unless --replace-keys --
it may be the player's own. Copy it to /roms/gmr/ with the pack.

For scripts (a "game prep" step): --json prints one JSON object on stdout
and sends the report to stderr. Its fields: ok, source, data_file, name,
bytecode, out, bytes (pack size), data_bytes, images, quantized,
included_files, included_images, music ("adpcm@22050", "ogg@22050:0.7",
"ogg" or "none"),
music_seconds, music_kept_ogg (sounds left as Ogg), sound_files (files the
sounds outside the data file came from), sounds_missing (list), keys_file,
keys_written, buttons ({"A": "Z", "TIME+A": "A", ...} when suggested),
warnings (list), error (when ok is false). Exit status: 0 done, 1 failed,
2 bad usage. --force overwrites an existing output; without it an existing
pack is an error.

Copy the pack to /roms/gmr/ on the card, and the core to /cores/gmr.bin
(port/README.md).
"""
import argparse
import json
import os
import re
import shutil
import struct
import sys
import tempfile
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

CONSOLE_RATE = 22050      # port/gmr_main.c's SAMPLE_RATE
DATA_NAMES = ("data.win", "game.droid", "game.unx", "game.ios")
ARCHIVE_EXT = (".zip", ".apk", ".exe", ".7z")


class PrepError(Exception):
    pass


def gm_bytecode(head):
    """the bytecode version from a file's first bytes, or None if it is not
    a GameMaker FORM whose first chunk is GEN8"""
    if len(head) < 18 or head[:4] != b"FORM" or head[8:12] != b"GEN8":
        return None
    return head[17]


def file_head(path, n=64):
    with open(path, "rb") as f:
        return f.read(n)


# ------------------------------------------------------------------ archives

class Archive:
    """the members of a zip/apk/exe-zip or 7z, read without extracting all"""

    def __init__(self, path):
        self.path = path
        self.kind = None
        if path.lower().endswith(".7z"):
            try:
                import py7zr  # noqa: F401
            except ImportError:
                raise PrepError("a .7z needs the py7zr module (pip install py7zr), "
                                "or extract it and give the directory")
            import py7zr
            self.z = py7zr.SevenZipFile(path, "r")
            self.kind = "7z"
            self.members = [(i.filename, i.uncompressed, i.is_directory)
                            for i in self.z.list()]
        else:
            try:
                self.z = zipfile.ZipFile(path)       # finds an SFX zip's directory too
            except zipfile.BadZipFile:
                raise PrepError(f"{path}: not a zip archive"
                                + (" (an .exe that is not a self-extracting zip: "
                                   "a GameMaker 8 or older game, or a build this "
                                   "tool cannot open)" if path.lower().endswith(".exe") else ""))
            self.kind = "zip"
            self.members = [(i.filename, i.file_size, i.is_dir()) for i in self.z.infolist()]

    def read_head(self, name, n=64):
        if self.kind == "zip":
            with self.z.open(name) as f:
                return f.read(n)
        return None                                  # 7z: by name only

    def extract(self, names, dest):
        dest = os.path.realpath(dest)
        for name in names:
            target = os.path.realpath(os.path.join(dest, name))
            if (name.startswith(("/", "\\")) or re.match(r"^[A-Za-z]:", name)
                    or not target.startswith(dest + os.sep)):
                raise PrepError(f"refusing archive member outside the target: {name!r}")
        if self.kind == "zip":
            for name in names:
                info = self.z.getinfo(name)
                if (info.external_attr >> 16) & 0o170000 == 0o120000:
                    raise PrepError(f"refusing a link in the archive: {name!r}")
                self.z.extract(info, dest)
        else:
            self.z.reset()
            self.z.extract(path=dest, targets=list(names))

    def close(self):
        self.z.close()


def find_in_archive(arc):
    """(the data member, its directory prefix) of the game in an archive"""
    files = [(n, s) for n, s, d in arc.members if not d]
    named = [(n, s) for n, s in files if os.path.basename(n).lower() in DATA_NAMES]
    if arc.path.lower().endswith(".apk"):
        named = [(n, s) for n, s in named if n.startswith("assets/")] or named
    cands = named
    if not cands and arc.kind == "zip":                # any GameMaker FORM, by content
        cands = [(n, s) for n, s in files if s > 1024 and gm_bytecode(arc.read_head(n)) is not None]
    if not cands:
        raise PrepError(f"{arc.path}: no GameMaker Studio game data in it "
                        f"(looked for {', '.join(DATA_NAMES)})")
    name = max(cands, key=lambda c: c[1])[0]
    others = [n for n, _ in cands if n != name]
    return name, os.path.dirname(name), others


def extract_named(pack, arc, names, base, dest):
    """the archive's files with those names (lower case), the nearest to base
    of each, into dest; returns the names found"""
    found = {}
    for n, _, d in arc.members:
        b = os.path.basename(n).lower()
        if not d and b in names:
            found.setdefault(b, []).append(n)
    if found:
        arc.extract(sorted(pack.nearest(ns, base) for ns in found.values()), dest)
    return set(found)


def sound_names(pack, data):
    """the names (lower case) of the files the game's sounds are in, if any"""
    return {n[0].lower() for n in pack.sound_file_names(pack.DataWin(data)) if n}


def sounds_from_apks(pack, apks, names, dest):
    """those of names that are in the .apk files, each into a directory of
    its own under dest; an .apk that does not open is passed over"""
    for i, path in enumerate(sorted(apks)):
        if not names:
            break
        try:
            arc = Archive(path)
        except PrepError:
            continue
        try:
            names = names - extract_named(pack, arc, names, "assets",
                                          os.path.join(dest, f"apk{i}"))
        finally:
            arc.close()


def extract_sounds(pack, arc, data, prefix, tmp):
    """the sound files the game names that are not in its own directory of the
    archive (extracted already): from the rest of it, then from its .apk"""
    pre = prefix + "/" if prefix else ""
    own = {os.path.basename(n).lower() for n, _, d in arc.members if not d and n.startswith(pre)}
    names = sound_names(pack, data) - own
    if names:
        names -= extract_named(pack, arc, names, prefix, tmp)
    apks = [n for n, _, d in arc.members if not d and n.lower().endswith(".apk")]
    if names and apks:
        with tempfile.TemporaryDirectory(prefix=".apks-", dir=tmp) as t:
            arc.extract(apks, t)
            sounds_from_apks(pack, [os.path.join(t, n) for n in apks], names,
                             os.path.join(tmp, ".sounds"))


def apks_near(src, data):
    """the .apk files of a game given as a directory or as its data file: under
    the directory, beside the data file and one directory up"""
    out = set()
    if os.path.isdir(src):
        for d, _, files in os.walk(src):
            out |= {os.path.join(d, f) for f in files}
    here = os.path.dirname(os.path.abspath(data))
    for d in (here, os.path.dirname(here)):
        out |= {os.path.join(d, f) for f in os.listdir(d)}
    return {os.path.realpath(p) for p in out
            if p.lower().endswith(".apk") and os.path.isfile(p) and not os.path.islink(p)}


def find_in_dir(root):
    found = []
    for d, dirs, files in os.walk(root):
        dirs.sort()
        for f in sorted(files):
            p = os.path.join(d, f)
            if os.path.islink(p):
                continue
            if f.lower() in DATA_NAMES or (os.path.getsize(p) > 1024 and
                                           gm_bytecode(file_head(p)) is not None):
                found.append(p)
    if not found:
        raise PrepError(f"{root}: no GameMaker Studio game data in it "
                        f"(looked for {', '.join(DATA_NAMES)} and any GameMaker FORM file)")
    best = max(found, key=os.path.getsize)
    return best, [p for p in found if p != best]


def default_name(source):
    base = os.path.basename(os.path.normpath(source))
    if os.path.isfile(source):
        if base.lower() in DATA_NAMES:                # name it for its directory
            base = os.path.basename(os.path.dirname(os.path.abspath(source))) or "game"
        else:
            base = os.path.splitext(base)[0]
    name = re.sub(r"[^A-Za-z0-9._-]+", "_", base).strip("._-")
    return name or "game"


# --------------------------------------------------------------------- music

def choose_music(pack, w, blobs, a, log):
    """(the --music-rate to pack with, a label, seconds of music): the music
    as ADPCM at 22050 Hz unless that takes the pack over the budget. blobs:
    pack.sound_table()'s, the data file's own first"""
    secs = ogg_bytes = wav_bytes = wav_in = 0.0
    unknown = False
    # the game's size with every sound in it, those in other files too
    total = len(w.d) + sum(len(b) for b in blobs[len(w.list("AUDO")):])
    for snd in blobs:
        n = len(snd)
        if snd[:4] == b"RIFF":                    # -> mono 4-bit ADPCM at <= CONSOLE_RATE
            ch, rate, bits, pcm = pack.wav_info(snd)
            wav_in += n
            wav_bytes += len(pcm) / (2 * ch) / 2 * min(1.0, CONSOLE_RATE / rate) if rate else n
        if snd[:4] != b"OggS":
            continue
        t = pack.ogg_seconds(snd)
        if t is None:
            unknown = True
        elif t > a.ogg_max:
            secs += t
            ogg_bytes += n
    if not secs:
        return 0, None, "none", 0.0
    if a.music_rate != "auto":
        rate = int(a.music_rate)
        return rate, None, (f"adpcm@{rate}" if rate else "ogg"), secs
    if unknown:
        return 0, None, "ogg", secs               # no decoder here: it stays Ogg anyway
    budget = a.max_mb * 1e6
    rest = total - ogg_bytes - wav_in + wav_bytes
    adpcm = secs * 22050 / 2 * (1 + 4 / 1024)     # 4 bits a sample, a 4-byte header a block
    if rest + adpcm <= budget:
        log(f"music: {secs / 60:.1f} min -> ADPCM at 22050 Hz, pack about {(rest + adpcm) / 1e6:.1f} MB")
        return 22050, None, "adpcm@22050", secs
    # mono Vorbis at 22050 Hz: kbit/s by libsndfile level (Maldita Castilla)
    for level, kbps in ((0.3, 72), (0.5, 58), (0.7, 47)):
        est = rest + secs * kbps * 1000 / 8
        if est <= budget or level == 0.7:
            if est >= total:
                break                             # no smaller than the Ogg it has
            log(f"music: {secs / 60:.1f} min re-encoded mono Ogg at 22050 Hz, level {level}: "
                f"pack about {est / 1e6:.1f} MB (as ADPCM {(rest + adpcm) / 1e6:.1f})")
            return 0, (22050, level), f"ogg@22050:{level}", secs
    log(f"music: {secs / 60:.1f} min kept as Ogg ({ogg_bytes / 1e6:.1f} MB)")
    return 0, None, "ogg", secs


# ---------------------------------------------------------------------- keys

def write_keys(pack, data, out, name, a, log, warnings):
    """the pack's keymap beside it (<name>.keys, which the core reads):
    suggested from the keys the game reads (tools/gmkeys.py), or the file
    given; an existing one is the player's and stays unless --replace-keys"""
    path = os.path.splitext(out)[0] + ".keys"
    res = {"keys_file": path, "keys_written": False, "buttons": {}}
    if a.keys == "none":
        res["keys_file"] = None
        return res
    if os.path.exists(path) and not a.replace_keys:
        log(f"keys: {path} kept as it is (--replace-keys to write a new one)")
        return res
    if a.keys != "auto":
        if not os.path.isfile(a.keys):
            raise PrepError(f"--keys {a.keys}: no such file")
        shutil.copyfile(a.keys, path)
        log(f"keys: {a.keys} -> {path}")
        res["keys_written"] = True
        return res
    import gmkeys
    found = gmkeys.scan(pack.DataWin(data))
    text, given = gmkeys.suggest(found, name)
    with open(path, "w") as f:
        f.write(text)
    res["keys_written"] = True
    res["buttons"] = {b: gmkeys.key_name(k) for b, k, _ in given}
    log(f"keys: {path}: " + ", ".join(f"{b}={gmkeys.key_name(k)}" for b, k, _ in given
                                      if b not in ("UP", "DOWN", "LEFT", "RIGHT")))
    if not found:
        warnings.append("no keyboard reads found in the game: the keys file has the D-pad only")
    return res


# ---------------------------------------------------------------------- run

def prepare(a, log):
    warnings = []
    src = a.source
    if not os.path.exists(src):
        raise PrepError(f"{src}: no such file or directory")
    name = a.name or default_name(src)
    out = a.out or os.path.join(a.out_dir or ".", name + ".gmr")
    out_dir = os.path.dirname(os.path.abspath(out))
    if os.path.exists(out) and not a.force:
        raise PrepError(f"{out} exists (--force to overwrite)")
    os.makedirs(out_dir, exist_ok=True)

    import pack                                       # numpy, Pillow: only now
    tmp = None
    try:
        others = []
        if os.path.isdir(src):
            data, others = find_in_dir(src)
            include = os.path.dirname(data)
        elif src.lower().endswith(ARCHIVE_EXT):
            arc = Archive(src)
            try:
                member, prefix, others = find_in_archive(arc)
                # only the game's own directory (an APK's assets/): never the
                # whole archive -- an APK's code, a Windows build's runtime
                pre = prefix + "/" if prefix else ""
                names = [n for n, _, d in arc.members if not d and n.startswith(pre)]
                tmp = tempfile.mkdtemp(prefix=".gmr_prep-", dir=out_dir)
                log(f"extracting {len(names)} files of {os.path.basename(src)} ({pre or 'top level'})")
                arc.extract(names, tmp)
                data = os.path.join(tmp, member)
                if gm_bytecode(file_head(data)) in (14, 15, 16):    # else: said below
                    extract_sounds(pack, arc, data, prefix, tmp)
            finally:
                arc.close()
            include = os.path.dirname(data)
        else:
            data = src
            include = os.path.dirname(os.path.abspath(src))
        if others:
            warnings.append("other game data files, not used: "
                            + ", ".join(os.path.basename(o) for o in others))
        bc = gm_bytecode(file_head(data))
        if bc is None:
            raise PrepError(f"{data}: not GameMaker Studio game data (no FORM/GEN8)")
        if not 14 <= bc <= 16:
            raise PrepError(f"{os.path.basename(data)}: bytecode {bc}; the runner reads 14 to 16 "
                            f"(GameMaker Studio 1.x)")
        if a.no_include:
            include = None

        if include and os.path.isfile(src) and not src.lower().endswith(ARCHIVE_EXT):
            # a loose data file: everything beside it goes in as the game's included files
            # (texts, fonts, settings the game opens by name) -- say what, in case the
            # folder holds other things too
            n, size = 0, 0
            for d, _, files in os.walk(include):
                for f in files:
                    if f.lower() not in pack.SKIP and not f.lower().endswith(pack.SKIP_EXT):
                        n += 1
                        size += os.path.getsize(os.path.join(d, f))
            if n:
                warnings.append(f"every file beside {os.path.basename(data)} went in as the game's "
                                f"included files: {n} files, {size / 1e6:.1f} MB, from {include} "
                                f"(subfolders too). If that folder holds other things, keep the game "
                                f"in a folder of its own, or pass the game's .zip as downloaded")
        here = os.path.dirname(os.path.abspath(data))
        if tmp:
            roots = [tmp]
        else:
            roots = [src] if os.path.isdir(src) else []
            roots.append(os.path.join(os.path.dirname(here), "assets"))
            lack = sound_names(pack, data)
            lack -= set(pack.find_files(lack, [here, *roots], here)) if lack else set()
            apks = apks_near(src, data) if lack else ()
            if apks:
                tmp = tempfile.mkdtemp(prefix=".gmr_prep-", dir=out_dir)
                sounds_from_apks(pack, apks, lack, tmp)
                roots.append(tmp)
        w = pack.DataWin(data)
        blobs = pack.sound_table(w, [here, *roots], here)[0]
        rate, music_ogg, music, music_s = choose_music(pack, w, blobs, a, log)
        del w, blobs

        stats = pack.build_pack(data, out, a.ogg_max, rate, include, log=log, music_ogg=music_ogg,
                                sfx_rate=CONSOLE_RATE, sound_roots=roots)
        snd = stats["sounds"]
        if snd.get("no_decoder"):
            warnings.append("the soundfile module is missing: Ogg sounds were kept as Ogg, "
                            "each needing a Vorbis decoder in the console's RAM "
                            "(pip install soundfile)")
        elif snd.get("ogg_kept") and not snd.get("ogg_reencoded"):
            warnings.append(f"{snd['ogg_kept']} sounds kept as Ogg: each "
                            f"plays with a Vorbis decoder in the console's RAM")
        if stats["sounds_missing"]:
            warnings.append(f"sounds this game keeps in files of their own were not found, and are "
                            f"silent in the pack: {', '.join(stats['sounds_missing'])}. Give the "
                            f"game whole, as downloaded, with those files in it")
        if stats["bytes"] > a.max_mb * 1e6:
            warnings.append(f"the pack is {stats['bytes'] / 1e6:.1f} MB, over --max-mb "
                            f"{a.max_mb:g}: the console caches all of it in its external flash")
        if stats["quantized"]:
            warnings.append(f"{stats['quantized']} images had more than 256 colours "
                            f"and were quantized")
        keys = write_keys(pack, data, out, name, a, log, warnings)
        return {"ok": True, "source": src, "data_file": os.path.basename(data), "name": name,
                "bytecode": bc, "out": out, "bytes": stats["bytes"],
                "data_bytes": stats["data_bytes"], "images": stats["images"],
                "quantized": stats["quantized"], "included_files": stats["included_files"],
                "included_images": stats["included_images"],
                "music": music, "music_seconds": round(music_s, 1),
                "music_kept_ogg": snd.get("ogg_kept", 0),
                "sound_files": stats["sound_files"], "sounds_missing": stats["sounds_missing"], **keys, "warnings": warnings}
    finally:
        if tmp and not a.keep_temp:
            shutil.rmtree(tmp, ignore_errors=True)
        elif tmp:
            log(f"kept {tmp}")


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("source", help="zip / apk / exe / 7z / directory / data file")
    g = p.add_mutually_exclusive_group()
    g.add_argument("--out", help="the pack to write")
    g.add_argument("--out-dir", help="write <name>.gmr here (default: the current directory)")
    p.add_argument("--name", help="the pack's name (default: from the source)")
    p.add_argument("--music-rate", default="auto", metavar="HZ",
                   help="music to IMA ADPCM at HZ, or 0 to keep it Ogg; default "
                        "auto: 22050 if the pack stays within --max-mb, else Ogg")
    p.add_argument("--max-mb", type=float, default=36.0, metavar="MB",
                   help="the pack size auto aims under (default 36)")
    p.add_argument("--ogg-max", type=float, default=10.0, metavar="SECONDS",
                   help="with --music-rate 0: Ogg sounds up to this long still "
                        "become ADPCM (default 10)")
    p.add_argument("--no-include", action="store_true",
                   help="leave the game's included files out of the pack")
    p.add_argument("--keys", default="auto", metavar="auto|none|FILE",
                   help="the button mapping written beside the pack as <name>.keys: "
                        "auto (default) suggests one from the keys the game reads, "
                        "FILE copies yours, none writes none")
    p.add_argument("--replace-keys", action="store_true",
                   help="replace an existing <name>.keys (kept by default: it may be "
                        "the player's own)")
    p.add_argument("--force", action="store_true", help="overwrite an existing pack")
    p.add_argument("--keep-temp", action="store_true", help="keep the extracted files")
    p.add_argument("--json", action="store_true",
                   help="one JSON object on stdout; the report goes to stderr")
    a = p.parse_args()
    if a.music_rate != "auto" and not str(a.music_rate).isdigit():
        p.error("--music-rate takes a number of Hz, 0, or auto")

    def log(msg):
        print(msg, file=sys.stderr if a.json else sys.stdout, flush=True)

    try:
        r = prepare(a, log)
    except (PrepError, ValueError, OSError, struct.error) as e:
        if a.json:
            print(json.dumps({"ok": False, "source": a.source, "error": str(e)}))
        else:
            print(f"gmr_prep: {e}", file=sys.stderr)
        return 1
    if a.json:
        print(json.dumps(r))
    else:
        for w in r["warnings"]:
            print(f"warning: {w}")
        print(f"ready: {r['out']} ({r['bytes'] / 1e6:.2f} MB, bytecode {r['bytecode']}) "
              f"-> /roms/gmr/ on the card")
    return 0


if __name__ == "__main__":
    sys.exit(main())
