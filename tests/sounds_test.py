#!/usr/bin/env python3
"""tools/pack.py's sound_table(): the sounds a game keeps outside its data.win.
A made-up SOND/AGRP/AUDO, no game's data. Run by make test (needs numpy, Pillow)."""
import os
import struct
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import pack  # noqa: E402


def wav(tag):
    return b"RIFF" + tag


class Fake:
    """as much of gmwin.DataWin as sound_table() reads"""

    def __init__(self, sounds, audo, ngroups):
        self.d, self.lists, self.chunks = bytearray(16), {}, {}
        self.chunks["AGRP"] = (len(self.d), 4)
        self.d += struct.pack("<I", ngroups)
        self.lists["SOND"], self.lists["AUDO"] = [], []
        for name, flags, file, group, audio in sounds:
            at = []
            for s in (name, file):
                at.append(len(self.d))
                self.d += s.encode() + b"\0"
            self.lists["SOND"].append(len(self.d))
            self.d += struct.pack("<IIIIIffii", at[0], flags, 0, at[1], 0, 1, 0, group, audio)
        for a in audo:
            self.lists["AUDO"].append(len(self.d))
            self.d += struct.pack("<I", len(a)) + a
        self.d = bytes(self.d)

    def list(self, name):
        return self.lists[name]

    def u32(self, o):
        return struct.unpack_from("<I", self.d, o)[0]

    def i32(self, o):
        return struct.unpack_from("<i", self.d, o)[0]

    def cstr(self, p):
        return self.d[p:self.d.index(b"\0", p)].decode()


def group_file(blobs):
    head = 20 + 4 * len(blobs)
    at, body = [], b""
    for b in blobs:
        at.append(head + len(body))
        body += struct.pack("<I", len(b)) + b
    body = struct.pack("<I", len(blobs)) + struct.pack(f"<{len(blobs)}I", *at) + body
    return b"FORM" + struct.pack("<I", len(body) + 8) + b"AUDO" + struct.pack("<I", len(body)) + body


def put(root, rel, data):
    path = os.path.join(root, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def main():
    w = Fake([("own", 0x65, "own.wav", 0, 0),
              ("preload", 0x00, "preload.wav", 1, 1),          # an old entry: 1 is not a group
              ("grouped", 0x65, "grouped.wav", 1, 1),
              ("music", 0x64, "Music.ogg", 0, -1),
              ("again", 0x64, "sub\\music.ogg", 0, -1),        # the same file
              ("lost", 0x64, "lost.ogg", 0, -1),
              ("nogroup", 0x65, "nogroup.wav", 2, 0)],
             [wav(b"own"), wav(b"preload")], 3)
    with tempfile.TemporaryDirectory() as t:
        put(t, "gamedata/audiogroup1.dat", group_file([wav(b"g0"), wav(b"g1")]))
        put(t, "assets/music.ogg", b"OggS near")
        put(t, "assets/deeper/still/MUSIC.OGG", b"OggS far")
        base = os.path.join(t, "gamedata")
        blobs, moved, used, missing = pack.sound_table(w, [base, t], base)
        assert blobs == [wav(b"own"), wav(b"preload"), wav(b"g1"), b"OggS near"], blobs
        assert moved == {2: 2, 3: 3, 4: 3, 5: -1, 6: -1}, moved
        assert sorted(os.path.basename(p) for p in used) == ["audiogroup1.dat", "music.ogg"], used
        assert missing == ["lost.ogg", "audiogroup2.dat"], missing
    # the file in the game's own directory before a nearer-named one elsewhere
    assert pack.nearest(["a/b/x/y.ogg", "a/y.ogg", "z/y.ogg"], "a/b") == "a/b/x/y.ogg"
    print("sounds: all passed")


if __name__ == "__main__":
    main()
