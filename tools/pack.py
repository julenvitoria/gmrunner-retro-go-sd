#!/usr/bin/env python3
"""Convert a GameMaker Studio 1.x data.win into a gmrunner pack (.gmr).

The pack is the same FORM/chunk file as the data.win -- code, objects, rooms,
sprites' geometry and masks are copied unchanged -- with the two heavy chunks
replaced by formats a Cortex-M7 can use straight from flash or the SD card:

IMG8 (replaces TXTR): every texture-page entry's stored pixels as an 8-bit
    image with its own palette. Palette entries are RGBA, so partial alpha (a
    torch's darkness mask) survives; entry 0 is fully transparent. An image
    with more than 256 RGBA colours is quantized (reported). Rows are encoded
    for drawing in place, with no buffer:
        0nnnnnnn        skip n+1 transparent pixels
        10nnnnnn ...    n+1 literal indices follow
        11nnnnnn i      index i, n+1 times
    Layout:
        u32 nimages, u32 ntpag, u32 tpag_image[ntpag], u32 offset[nimages]
        image: u16 w, u16 h, u16 npal, u16 flags (bit 0: partial alpha),
               u32 rgba[npal] (R | G<<8 | B<<16 | A<<24),
               u32 rowofs[h] (from the start of the row data), row data

SNDA (replaces AUDO): one entry per AUDO entry.
        u32 n, u32 offset[n]
        entry: u16 codec, u16 channels, u32 rate, u32 frames, u32 bytes, data
    codec 1 = IMA ADPCM, 4 bits a sample, mono, in blocks of 1024 frames,
              each block starting with i16 predictor, u8 step index, u8 0;
    codec 2 = Ogg Vorbis, copied unchanged -- but an Ogg no longer than
              --ogg-max seconds (default 10: effects, not music) is decoded
              and stored as codec 1 instead. Every Ogg that plays holds a
              Vorbis decoder of 30-150 KB in RAM, one per voice; Spelunky's
              effects are all Ogg, and they were 348 KB at its peak.
              With --music-rate HZ the longer ones (the music) are decoded
              too, resampled to HZ: no Vorbis decoder at all, for a larger
              pack (Spelunky at 22050: about 8 MB instead of 7.1).
              With --music-ogg HZ[:LEVEL] the music stays Vorbis but is
              re-encoded mono at HZ (temporary files in TMPDIR): Maldita
              Castilla's, mono 44.1 kHz at 78 kbit/s, is 47 at 22050 Hz
              and level 0.7 -- 39 MB of music to about 24 -- and half the
              samples to decode.
              With --sfx-rate HZ the effects above HZ are resampled to it
              (the same filter): the console mixes at 22050 Hz and plays a
              44.1 kHz sound by taking every other sample, which folds
              everything above 11 kHz back down. Half the bytes, too.
    After the data.win's own entries come the sounds it keeps in other files:
    the audio groups' (audiogroup1.dat ...) and the loose ones, streamed music
    mostly (mus_title.ogg ...), which SOND only names. Their SOND entries are
    pointed at them (audio index; group 0), so the runner sees one table. A
    sound whose file is not found gets index -1, silence, and is reported.

References resolved: every instruction that names a variable or a function
(push/pop of a variable, call) has its operand word's low 24 bits -- in the
data.win the distance to the next use of the same name, a chain the loader
must walk and keep as a sorted map, 120 KB in Maldita Castilla -- replaced by
the VARI/FUNC index itself. The top byte (the variable's access kind) stays.

INCL (with --include DIR, before PACK): the game's included files, which it
    opens by name -- the font sheets sprite_add loads, the locale text. Each
    image (.png .gif .jpg .bmp) becomes one IMG8 image as above, so the
    console, which has no PNG decoder, draws it straight from the pack; every
    other file is copied unchanged.
        u32 n, then n x { u32 name, u32 kind (0 raw, 1 IMG8), u32 offset,
        u32 size }; name and offset count from the chunk start, the name is
        the path relative to DIR with '/' and a NUL; blobs are 4-aligned.

PACK (appended last): u32 version (1), u32 flags (bit 0: references
resolved). Its presence is what tells the runner the chains are gone.

Run:
    python3 tools/pack.py DATA.WIN OUT.gmr [--include DIR]
needs Pillow and numpy, and soundfile to decode Ogg effects (without it
they stay Ogg, reported). The pack is the user's own derived copy of their game
and, like the data.win, is never part of this repository.
"""
import argparse
import io
import os
import struct
import sys
import time

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gmwin import DataWin  # noqa: E402

# ------------------------------------------------------------------ images


def rle_row(row):
    """Encode one row of palette indices (0 = transparent)."""
    out = bytearray()
    n = len(row)
    i = 0
    while i < n:
        v = row[i]
        j = i + 1
        while j < n and row[j] == v:
            j += 1
        run = j - i
        if v == 0:
            while run > 0:
                k = min(run, 128)
                out.append(k - 1)
                run -= k
            i = j
            continue
        if run >= 3:
            while run > 0:
                k = min(run, 64)
                out += bytes((0xC0 | (k - 1), v))
                run -= k
            i = j
            continue
        # literal: up to the next transparent pixel or run of 3+
        j = i
        while j < n and row[j] != 0:
            if j + 2 < n and row[j] == row[j + 1] == row[j + 2]:
                break
            j += 1
        if j == i:
            j = i + 1
        lit = row[i:j]
        for s in range(0, len(lit), 64):
            chunk = lit[s:s + 64]
            out.append(0x80 | (len(chunk) - 1))
            out += bytes(chunk)
        i = j
    return bytes(out)


def encode_image(rgba):
    """rgba: HxWx4 uint8 array -> (palette list, flags, index array)."""
    h, w = rgba.shape[:2]
    flat = rgba.reshape(-1, 4).copy()
    flat[flat[:, 3] == 0] = 0                     # one transparent colour
    key = (flat[:, 0].astype(np.uint32) | flat[:, 1].astype(np.uint32) << 8 |
           flat[:, 2].astype(np.uint32) << 16 | flat[:, 3].astype(np.uint32) << 24)
    uniq, inv = np.unique(key, return_inverse=True)
    quantized = False
    if len(uniq) > 256 or (len(uniq) == 256 and uniq[0] != 0):
        quantized = True
        im = Image.fromarray(rgba).quantize(255, method=Image.Quantize.FASTOCTREE)
        pal = im.getpalette("RGBA") or []
        idx = np.array(im, dtype=np.uint32).reshape(-1)
        cols = [pal[4 * k:4 * k + 4] for k in range(len(pal) // 4)]
        key = np.array([c[0] | c[1] << 8 | c[2] << 16 | c[3] << 24 for c in cols],
                       dtype=np.uint32)[idx]
        key[flat[:, 3] == 0] = 0
        uniq, inv = np.unique(key, return_inverse=True)
    # index 0 must be the transparent colour, whether or not it occurs
    if len(uniq) and uniq[0] == 0:
        palette = [int(x) for x in uniq]
        idx = inv
    else:
        palette = [0] + [int(x) for x in uniq]
        idx = inv + 1
    flags = 0
    alphas = {p >> 24 for p in palette[1:]}
    if alphas - {255}:
        flags |= 1
    return palette, flags, idx.reshape(h, w).astype(np.uint8), quantized


def image_blob(rgba):
    """one IMG8 image -> (bytes, quantized)"""
    pal, flags, idx, q = encode_image(rgba)
    rows = [rle_row(r.tolist()) for r in idx]
    rowofs, acc = [], 0
    for r in rows:
        rowofs.append(acc)
        acc += len(r)
    h, wd = idx.shape
    blob = struct.pack("<HHHH", wd, h, len(pal), flags)
    blob += struct.pack(f"<{len(pal)}I", *pal)
    blob += struct.pack(f"<{h}I", *rowofs) + b"".join(rows)
    return blob, q


def pack_images(w):
    pages = [np.array(Image.open(io.BytesIO(w.d[png:])).convert("RGBA"))
             for png, _, _ in w.textures]
    key_of = {}
    images = []
    tpag_image = []
    nquant = 0
    for t in w.tpags:
        k = (t.page, t.src_x, t.src_y, t.src_w, t.src_h, t.tgt_w, t.tgt_h)
        if k not in key_of:
            crop = pages[t.page][t.src_y:t.src_y + t.src_h, t.src_x:t.src_x + t.src_w]
            if (t.src_w, t.src_h) != (t.tgt_w, t.tgt_h) and t.tgt_w and t.tgt_h:
                crop = np.array(Image.fromarray(crop).resize(
                    (t.tgt_w, t.tgt_h), Image.NEAREST))
            blob, q = image_blob(crop)
            nquant += q
            key_of[k] = len(images)
            images.append(blob)
        tpag_image.append(key_of[k])
    head = struct.pack("<II", len(images), len(tpag_image))
    head += struct.pack(f"<{len(tpag_image)}I", *tpag_image)
    base = len(head) + 4 * len(images)
    offs, acc = [], base
    for b in images:
        offs.append(acc)
        acc += len(b) + (-len(b) % 4)
    body = b"".join(b + b"\0" * (-len(b) % 4) for b in images)
    chunk = head + struct.pack(f"<{len(images)}I", *offs) + body
    return chunk, len(images), nquant


SKIP = {"data.win", "game.droid", "game.ios", "game.unx"}
# a build's runtime, not the game's files: the console runs none of it
SKIP_EXT = (".exe", ".dll", ".so", ".dylib", ".gmr", ".apk")
IMAGE_EXT = (".png", ".gif", ".jpg", ".jpeg", ".bmp")


def pack_included(root, skip=()):
    """every file under root -> (INCL chunk, images, raw files); skip: real
    paths left out (the sound files, which are in SNDA already)"""
    entries = []
    for d, dirs, files in os.walk(root):
        dirs.sort()
        for f in sorted(files):
            if f.lower() in SKIP or f.lower().endswith(SKIP_EXT):
                continue                          # the game itself, the runtime, an old pack
            path = os.path.join(d, f)
            if os.path.realpath(path) in skip:
                continue
            rel = os.path.relpath(path, root).replace(os.sep, "/")
            data = open(path, "rb").read()
            if f.lower().endswith(IMAGE_EXT):
                rgba = np.array(Image.open(io.BytesIO(data)).convert("RGBA"))
                entries.append((rel, 1, image_blob(rgba)[0]))
            else:
                entries.append((rel, 0, data))
    names = b""
    name_at = []
    base = 4 + 16 * len(entries)
    for rel, _, _ in entries:
        name_at.append(base + len(names))
        names += rel.encode() + b"\0"
    names += b"\0" * (-(base + len(names)) % 4)
    acc = base + len(names)
    table, body = b"", b""
    for (rel, kind, data), na in zip(entries, name_at):
        table += struct.pack("<IIII", na, kind, acc + len(body), len(data))
        body += data + b"\0" * (-len(data) % 4)
    chunk = struct.pack("<I", len(entries)) + table + names + body
    nimg = sum(1 for e in entries if e[1] == 1)
    return chunk, nimg, len(entries) - nimg

# ------------------------------------------------------------------- sound


IMA_STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34,
            37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
            157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494,
            544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552,
            1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
            4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487,
            12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
            29794, 32767]
IMA_INDEX = [-1, -1, -1, -1, 2, 4, 6, 8]
BLOCK = 1024


def ima_encode(samples):
    """Mono int16 samples -> IMA ADPCM blocks (see SNDA in the docstring)."""
    out = bytearray()
    for b in range(0, len(samples), BLOCK):
        blk = samples[b:b + BLOCK]
        pred = int(blk[0])
        index = 0
        # start the step index near the block's first difference
        if len(blk) > 1:
            d = abs(int(blk[1]) - pred)
            while index < 88 and IMA_STEP[index] < d:
                index += 1
        out += struct.pack("<hBB", pred, index, 0)
        nib = []
        for s in blk:
            step = IMA_STEP[index]
            diff = int(s) - pred
            code = 0
            if diff < 0:
                code = 8
                diff = -diff
            delta = step >> 3
            if diff >= step:
                code |= 4; diff -= step; delta += step
            step >>= 1
            if diff >= step:
                code |= 2; diff -= step; delta += step
            step >>= 1
            if diff >= step:
                code |= 1; delta += step
            pred = pred - delta if code & 8 else pred + delta
            pred = max(-32768, min(32767, pred))
            index = max(0, min(88, index + IMA_INDEX[code & 7]))
            nib.append(code)
        if len(nib) & 1:
            nib.append(0)
        out += bytes(nib[k] | nib[k + 1] << 4 for k in range(0, len(nib), 2))
    return bytes(out)


def wav_info(a):
    o, ch, rate, bits = 12, 1, 44100, 16
    while o + 8 <= len(a):
        cid, cs = a[o:o + 4], struct.unpack_from("<I", a, o + 4)[0]
        if cid == b"fmt ":
            ch, rate = struct.unpack_from("<HI", a, o + 10)
            bits = struct.unpack_from("<H", a, o + 22)[0]
        elif cid == b"data":
            return ch, rate, bits, a[o + 8:o + 8 + cs]
        o += 8 + cs + (cs & 1)
    return ch, rate, bits, b""


def ogg_pcm(a):
    """an Ogg file -> (rate, mono int16 samples), or None without soundfile"""
    try:
        import soundfile
    except ImportError:
        return None
    # Vorbis may decode past full scale. libsndfile 1.2.2 does not clip that
    # when asked for int16, it wraps it round to the other sign: a click. So
    # read as float and clip here; what is in range comes out as before
    # (libsndfile scales by 32767 and rounds to even too).
    f, rate = soundfile.read(io.BytesIO(a), dtype="float32", always_2d=True)
    s = np.clip(np.rint(f * np.float32(32767)), -32768, 32767).astype(np.int16)
    del f
    if s.shape[1] > 1:
        s = s.mean(axis=1).astype(np.int16)        # as the WAV effects
    else:
        s = s[:, 0]
    return rate, np.ascontiguousarray(s)


def ogg_seconds(a):
    try:
        import soundfile
    except ImportError:
        return None
    return soundfile.info(io.BytesIO(a)).duration


def _lowpass(cut, taps=127):
    """windowed-sinc low-pass FIR, cut in cycles a sample (0.5 = Nyquist)"""
    n = np.arange(taps) - (taps - 1) / 2
    h = 2 * cut * np.sinc(2 * cut * n) * np.kaiser(taps, 8.6)
    return h / h.sum()


def _fft_filter(x, h):
    """x through the FIR h, centred (same length), by overlap-add FFTs"""
    N = 1 << 16
    L = N - len(h) + 1
    H = np.fft.rfft(h, N)
    y = np.zeros(len(x) + len(h) - 1)
    for i in range(0, len(x), L):
        seg = x[i:i + L]
        part = np.fft.irfft(np.fft.rfft(seg, N) * H, N)[:len(seg) + len(h) - 1]
        y[i:i + len(part)] += part
    d = (len(h) - 1) // 2
    return y[d:d + len(x)]


def resample(s, rate, hz):
    """mono int16 at rate -> int16 at hz: low-passed below hz's Nyquist (a
    127-tap Kaiser-windowed sinc, passband to 0.46 hz, ~80 dB stopband),
    then every (rate/hz)th sample, or linearly interpolated for a ratio that
    is not whole. Averaging pairs, as this did first, left an error 20 dB
    under Maldita Castilla's music: what was above 11 kHz folded back."""
    if hz >= rate:
        return s, rate
    f = _fft_filter(s.astype(np.float64), _lowpass(0.46 * hz / rate))
    if rate % hz == 0:
        f = f[::rate // hz]
    else:
        n = int(len(f) * hz / rate)
        f = np.interp(np.arange(n) * (rate / hz), np.arange(len(f)), f)
    return np.clip(np.round(f), -32768, 32767).astype(np.int16), hz


def ogg_encode(s, rate, level):
    """mono int16 at rate -> Ogg Vorbis bytes at libsndfile's compression
    level (0 best .. 1 smallest). Written as float32 a block at a time to a
    file: libsndfile 1.2.2 crashes encoding int16 with a compression level,
    and its virtual-file path is no better."""
    import soundfile
    import tempfile
    f = s.astype(np.float32) / 32768
    fd, path = tempfile.mkstemp(suffix=".ogg")
    os.close(fd)
    try:
        with soundfile.SoundFile(path, "w", rate, 1, format="OGG", subtype="VORBIS",
                                 compression_level=level) as o:
            for i in range(0, len(f), 65536):
                o.write(f[i:i + 65536])
        with open(path, "rb") as fh:
            return fh.read()
    finally:
        os.remove(path)


def nearest(paths, base):
    """of several files of one name, the one closest to the directory base:
    the most path in common, then the least deep, then by name"""
    b = base.replace(os.sep, "/").strip("/").split("/")

    def key(p):
        q = p.replace(os.sep, "/").strip("/").split("/")[:-1]
        k = 0
        while k < min(len(b), len(q)) and b[k] == q[k]:
            k += 1
        return -k, len(q), p
    return min(paths, key=key)


def sound_file_names(w):
    """the files beside the data.win that its sounds are in: a list, for each
    sound, of (its audio group's file, group) or (its own file, 0), or None
    when the data.win has it. The group field is one only in an entry with
    the 0x64 flags and in a file with that many groups; else it is 'preload'"""
    ngroups = w.u32(w.chunks["AGRP"][0]) if w.chunks.get("AGRP", (0, 0))[1] >= 4 else 0
    out = []
    for p in w.list("SOND"):
        flags, group, audio = w.u32(p + 4), w.i32(p + 28), w.i32(p + 32)
        if flags & 0x64 == 0x64 and 0 < group < ngroups:
            out.append((f"audiogroup{group}.dat", group))
        elif audio < 0:
            f = w.cstr(w.u32(p + 12)).replace("\\", "/").rsplit("/", 1)[-1]
            out.append((f or w.cstr(w.u32(p)) + ".ogg", 0))
        else:
            out.append(None)
    return out


def find_files(names, roots, base):
    """{name in lower case: path} of the files with those names (any case)
    under the directories roots; links are not followed"""
    want = {n.lower() for n in names}
    found = {}
    for root in roots:
        for d, _, files in os.walk(root):
            for f in files:
                path = os.path.join(d, f)
                if f.lower() in want and not os.path.islink(path):
                    found.setdefault(f.lower(), set()).add(os.path.realpath(path))
    return {n: nearest(ps, os.path.realpath(base)) for n, ps in found.items()}


def sound_table(w, roots=(), base="."):
    """every sound the game has -> (blobs, moved, used, missing): the data.win's
    AUDO entries and after them the ones in other files, looked for under
    roots; {SOND index: index in blobs, -1 if its file is missing} for the
    latter; the real paths they came from; the files not found or not read"""
    blobs = [w.d[p + 4:p + 4 + w.u32(p)] for p in w.list("AUDO")]
    names = sound_file_names(w)
    moved, used, missing = {}, set(), []
    if not any(names):
        return blobs, moved, used, missing
    files = find_files({n[0] for n in names if n}, roots, base)
    groups, at = {}, {}
    for i, (p, n) in enumerate(zip(w.list("SOND"), names)):
        if not n:
            continue
        name, group = n
        key = (name.lower(), w.i32(p + 32) if group else 0)
        if key not in at:
            at[key] = -1
            path = files.get(name.lower())
            blob = b""
            if path and group:
                if group not in groups:
                    groups[group] = read_group(path)
                if 0 <= key[1] < len(groups[group]):
                    blob = groups[group][key[1]]
            elif path:
                with open(path, "rb") as f:
                    blob = f.read()
            if blob[:4] in (b"RIFF", b"OggS"):
                at[key] = len(blobs)
                blobs.append(blob)
                used.add(path)
            elif name not in missing:
                missing.append(name)
        moved[i] = at[key]
    return blobs, moved, used, missing


def read_group(path):
    """an audiogroupN.dat (a FORM with one AUDO chunk) -> its sounds"""
    with open(path, "rb") as f:
        d = f.read()
    if len(d) < 20 or d[:4] != b"FORM" or d[8:12] != b"AUDO":
        return []
    out = []
    for i in range(min(struct.unpack_from("<I", d, 16)[0], (len(d) - 20) // 4)):
        p = struct.unpack_from("<I", d, 20 + 4 * i)[0]
        n = struct.unpack_from("<I", d, p)[0] if p + 4 <= len(d) else 0
        out.append(d[p + 4:p + 4 + n])
    return out


def pack_sounds(blobs, ogg_max=10.0, music_rate=0, music_ogg=None, sfx_rate=0):
    """blobs: the sounds as sound_table() gives them. music_ogg (hz, level): the music re-encoded as mono Ogg at hz, at that
    compression level, instead of copied (music_rate, ADPCM, wins over it).
    sfx_rate: effects (WAV, and Ogg up to ogg_max) above it resampled to it"""
    entries = []
    stats = {"sfx_resampled": 0, "wav_in": 0, "adpcm": 0, "ogg": 0, "ogg_in": 0, "ogg_adpcm": 0,
             "ogg_kept": 0, "no_decoder": False, "ogg_reencoded": 0, "ogg_reencoded_in": 0}
    for a in blobs:
        n = len(a)
        if a[:4] == b"RIFF":
            ch, rate, bits, pcm = wav_info(a)
            s = np.frombuffer(pcm[:len(pcm) - len(pcm) % (2 * ch)], dtype="<i2")
            if ch > 1:
                s = s.reshape(-1, ch).mean(axis=1).astype(np.int16)
            if bits == 16 and sfx_rate and rate > sfx_rate:
                s, rate = resample(s, rate, sfx_rate)
                stats["sfx_resampled"] += 1
            data = ima_encode(s) if bits == 16 else b""
            stats["wav_in"] += n
            stats["adpcm"] += len(data)
            entries.append(struct.pack("<HHIII", 1, 1, rate, len(s), len(data)) + data)
        elif a[:4] == b"OggS":
            secs = ogg_seconds(a) if ogg_max > 0 or music_rate or music_ogg else None
            music = secs is not None and secs > ogg_max
            pcm = ogg_pcm(a) if secs is not None and (not music or music_rate or music_ogg) else None
            if (ogg_max > 0 or music_rate or music_ogg) and secs is None:
                stats["no_decoder"] = True
            if pcm and music and not music_rate:          # music_ogg: smaller Ogg
                rate, s = pcm
                s, rate = resample(s, rate, music_ogg[0])
                data = ogg_encode(s, rate, music_ogg[1])
                stats["ogg_reencoded"] += 1
                stats["ogg_reencoded_in"] += n
                stats["ogg"] += len(data)
                stats["ogg_kept"] += 1
                entries.append(struct.pack("<HHIII", 2, 0, 0, 0, len(data)) + data)
            elif pcm:
                rate, s = pcm
                if music:
                    s, rate = resample(s, rate, music_rate)
                elif sfx_rate and rate > sfx_rate:
                    s, rate = resample(s, rate, sfx_rate)
                    stats["sfx_resampled"] += 1
                data = ima_encode(s)
                stats["ogg_in"] += n
                stats["ogg_adpcm"] += len(data)
                entries.append(struct.pack("<HHIII", 1, 1, rate, len(s), len(data)) + data)
            else:
                stats["ogg"] += n
                stats["ogg_kept"] += 1
                entries.append(struct.pack("<HHIII", 2, 0, 0, 0, n) + a)
        else:
            entries.append(struct.pack("<HHIII", 0, 0, 0, 0, 0))
    head = struct.pack("<I", len(entries))
    base = len(head) + 4 * len(entries)
    offs, acc = [], base
    for e in entries:
        offs.append(acc)
        acc += len(e) + (-len(e) % 4)
    body = b"".join(e + b"\0" * (-len(e) % 4) for e in entries)
    return head + struct.pack(f"<{len(entries)}I", *offs) + body, stats

# -------------------------------------------------------------------- main


def build_pack(data_win, out_path, ogg_max=10.0, music_rate=0, include=None, log=print,
               music_ogg=None, sfx_rate=0, sound_roots=()):
    """data_win -> the pack at out_path; returns what went into it (a dict,
    for tools/gmr_prep.py). log takes each line of the report. The sounds kept
    in other files are looked for beside the data.win and under sound_roots."""
    t0 = time.time()
    w = DataWin(data_win)
    base = os.path.dirname(os.path.abspath(data_win))
    blobs, moved, used, missing = sound_table(w, [base, *sound_roots], base)
    img, nimg, nquant = pack_images(w)
    t1 = time.time()
    snd, sstats = pack_sounds(blobs, ogg_max, music_rate, music_ogg, sfx_rate)
    t2 = time.time()
    # every chunk in its original order; TXTR -> IMG8, AUDO -> SNDA. Pointers
    # in the copied chunks are ABSOLUTE file offsets, so a chunk may only be
    # resized if nothing but replaced chunks follows it -- true of GMS1 files,
    # where TXTR and AUDO come last, and checked rather than assumed.
    order = list(w.chunks)
    first = min(order.index("TXTR"), order.index("AUDO"))
    if set(order[first:]) - {"TXTR", "AUDO"}:
        raise ValueError(f"chunks after TXTR/AUDO: {order[first:]}; "
                         f"their pointers would move -- not supported")
    out = bytearray(b"FORM\0\0\0\0")
    o = 8
    while o < len(w.d):
        tag = w.d[o:o + 4]
        size = w.u32(o + 4)
        body = w.d[o + 8:o + 8 + size]
        if tag == b"TXTR":
            tag, body = b"IMG8", img
        elif tag == b"AUDO":
            tag, body = b"SNDA", snd
        out += tag + struct.pack("<I", len(body)) + body
        o += 8 + size
    # references: the index into the operand, in place (chunks before TXTR
    # are at the same offsets in the pack as in the data.win)
    for at in (w.var_at, w.func_at):
        for addr, k in at.items():
            opw = struct.unpack_from("<I", out, addr + 4)[0]
            struct.pack_into("<I", out, addr + 4, (opw & 0xFF000000) | k)
    sond = w.list("SOND")                       # before TXTR too: in place
    for i, k in moved.items():
        struct.pack_into("<ii", out, sond[i] + 28, 0, k)
    ni = nr = 0
    if include:
        incl, ni, nr = pack_included(include, used)
        out += b"INCL" + struct.pack("<I", len(incl)) + incl
        log(f"included: {ni} images, {nr} other files -> INCL {len(incl) / 1e6:.2f} MB")
    out += b"PACK" + struct.pack("<III", 8, 1, 1)
    struct.pack_into("<I", out, 4, len(out) - 8)
    with open(out_path, "wb") as f:
        f.write(out)
    log(f"{nimg} images ({nquant} quantized) -> IMG8 {len(img) / 1e6:.2f} MB "
        f"(was TXTR {w.chunks['TXTR'][1] / 1e6:.2f} MB of PNG) in {t1 - t0:.0f} s")
    log(f"sounds: WAV {sstats['wav_in'] / 1e6:.2f} MB -> ADPCM "
        f"{sstats['adpcm'] / 1e6:.2f} MB; Ogg decoded {sstats['ogg_in'] / 1e6:.2f} MB -> "
        f"ADPCM {sstats['ogg_adpcm'] / 1e6:.2f} MB; Ogg {sstats['ogg'] / 1e6:.2f} MB "
        f"({sstats['ogg_kept']} sounds) copied in {t2 - t1:.0f} s")
    if used:
        log(f"from other files: {sum(k >= 0 for k in moved.values())} sounds in {len(used)} files")
    if missing:
        log(f"sounds NOT found, silent in the pack: {', '.join(missing)}")
    if sstats["ogg_reencoded"]:
        log(f"music: {sstats['ogg_reencoded']} Ogg {sstats['ogg_reencoded_in'] / 1e6:.2f} MB "
            f"re-encoded mono at {music_ogg[0]} Hz, level {music_ogg[1]:g}")
    if sstats["sfx_resampled"]:
        log(f"effects: {sstats['sfx_resampled']} resampled to {sfx_rate} Hz")
    if sstats["no_decoder"]:
        log("soundfile is not installed: Ogg effects kept as Ogg "
            "(each holds a Vorbis decoder in RAM while it plays)")
    log(f"{out_path}: {len(out) / 1e6:.2f} MB (data.win {len(w.d) / 1e6:.2f} MB)")
    return {"bytes": len(out), "data_bytes": len(w.d), "bytecode": w.d[w.chunks["GEN8"][0] + 1],
            "images": nimg, "quantized": nquant, "img8_bytes": len(img),
            "included_images": ni, "included_files": nr, "sounds": sstats,
            "sound_files": len(used), "sounds_missing": missing}


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("data_win")
    p.add_argument("out")
    p.add_argument("--ogg-max", type=float, default=10.0, metavar="SECONDS",
                   help="decode Ogg sounds up to this long to IMA ADPCM "
                        "(0 keeps every Ogg); default 10")
    p.add_argument("--music-rate", type=int, default=0, metavar="HZ",
                   help="decode the longer Ogg sounds (music) too, to IMA ADPCM "
                        "at HZ (22050 suits the console's speaker); default: "
                        "kept as Ogg")
    p.add_argument("--music-ogg", metavar="HZ[:LEVEL]",
                   help="re-encode the longer Ogg sounds (music) as mono Ogg at HZ, "
                        "at libsndfile compression LEVEL 0 (best) .. 1 (smallest), "
                        "default 0.7: a smaller pack, still Vorbis")
    p.add_argument("--sfx-rate", type=int, default=0, metavar="HZ",
                   help="resample effects (WAV, and the Ogg that --ogg-max "
                        "decodes) above HZ to HZ: the console mixes at 22050 "
                        "and steps over the rest unfiltered; default: kept")
    p.add_argument("--include", metavar="DIR",
                   help="the game's included files (the data.win's directory "
                        "less the data.win itself and any executable) to carry "
                        "in an INCL chunk")
    a = p.parse_args()
    mo = None
    if a.music_ogg:
        hz, _, lv = a.music_ogg.partition(":")
        mo = (int(hz), float(lv) if lv else 0.7)
    try:
        build_pack(a.data_win, a.out, a.ogg_max, a.music_rate, a.include, music_ogg=mo,
                   sfx_rate=a.sfx_rate)
    except ValueError as e:
        sys.exit(str(e))


if __name__ == "__main__":
    main()
