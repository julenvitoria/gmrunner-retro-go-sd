"""Reader for GameMaker Studio 1.x `data.win` files (bytecode versions 14, 15).

The prototype runner (this repository) is validated against this module: it is the
reference for what each chunk holds. Layouts follow the public reverse-
engineering of the format (UndertaleModTool's "GMS1 / bytecode 14" paths) and
were checked against a real file: every CODE word decodes to a known opcode and
every variable/function reference chain resolves.

Nothing here executes anything from the file. Pointers in the file are
ABSOLUTE file offsets; a string pointer points at the characters, with the
length as a u32 just before them.
"""

import struct
from dataclasses import dataclass, field

# bytecode 14 opcodes (top byte of an instruction word)
OPS = {
    0x03: "conv", 0x04: "mul", 0x05: "div", 0x06: "rem", 0x07: "mod",
    0x08: "add", 0x09: "sub", 0x0A: "and", 0x0B: "or", 0x0C: "xor",
    0x0D: "neg", 0x0E: "not", 0x0F: "shl", 0x10: "shr",
    0x11: "clt", 0x12: "cle", 0x13: "ceq", 0x14: "cne", 0x15: "cge",
    0x16: "cgt", 0x41: "pop", 0x82: "dup", 0x9D: "ret", 0x9E: "exit",
    0x9F: "popz", 0xB7: "b", 0xB8: "bt", 0xB9: "bf", 0xBB: "pushenv",
    0xBC: "popenv", 0xC0: "push", 0xDA: "call", 0xFF: "break",
}
# bytecode 15 renumbered them; instructions() reports bytecode-14 numbers.
# Its single cmp (0x15) carries the kind 1..6 (lt..gt) in bits 8-15, which
# becomes 0x10 + kind. pushloc/pushglb/pushbltn and pushi become push.
OP15_TO_14 = {
    0x07: 0x03, 0x08: 0x04, 0x09: 0x05, 0x0A: 0x06, 0x0B: 0x07, 0x0C: 0x08,
    0x0D: 0x09, 0x0E: 0x0A, 0x0F: 0x0B, 0x10: 0x0C, 0x11: 0x0D, 0x12: 0x0E,
    0x13: 0x0F, 0x14: 0x10, 0x45: 0x41, 0x86: 0x82, 0x9C: 0x9D, 0x9D: 0x9E,
    0x9E: 0x9F, 0xB6: 0xB7, 0xB7: 0xB8, 0xB8: 0xB9, 0xBA: 0xBB, 0xBB: 0xBC,
    0xC0: 0xC0, 0xC1: 0xC0, 0xC2: 0xC0, 0xC3: 0xC0, 0x84: 0xC0, 0xD9: 0xDA,
    0xFF: 0xFF,
}
# operand data types (low nibble = type1, high nibble = type2)
T_DOUBLE, T_FLOAT, T_INT32, T_INT64, T_BOOL, T_VAR, T_STRING, T_INST, T_INT16 = \
    0, 1, 2, 3, 4, 5, 6, 7, 0xF
TYPE_NAMES = {0: "d", 1: "f", 2: "i", 3: "l", 4: "b", 5: "v", 6: "s",
              7: "inst", 0xF: "e"}
EXTRA_BYTES = {T_DOUBLE: 8, T_FLOAT: 4, T_INT32: 4, T_INT64: 8, T_BOOL: 4,
               T_VAR: 4, T_STRING: 4, T_INT16: 0}
INSTANCE_NAMES = {-1: "self", -2: "other", -3: "all", -4: "noone",
                  -5: "global", -6: "builtin", -7: "local"}
EVENT_TYPES = ["Create", "Destroy", "Alarm", "Step", "Collision", "Keyboard",
               "Mouse", "Other", "Draw", "KeyPress", "KeyRelease", "Trigger"]


@dataclass
class Tpag:
    src_x: int
    src_y: int
    src_w: int
    src_h: int
    tgt_x: int
    tgt_y: int
    tgt_w: int
    tgt_h: int
    bound_w: int
    bound_h: int
    page: int


@dataclass
class Sprite:
    name: str
    width: int
    height: int
    bbox: tuple          # left, right, bottom, top
    transparent: int
    smooth: int
    preload: int
    bbox_mode: int
    sep_masks: int
    origin_x: int
    origin_y: int
    frames: list         # [Tpag]
    masks: list          # [bytes], one bit per pixel, rows padded to bytes


@dataclass
class Background:
    name: str
    transparent: int
    smooth: int
    preload: int
    tpag: Tpag


@dataclass
class Action:
    lib_id: int
    action_id: int
    kind: int
    exe_type: int
    code_id: int
    arg_count: int
    who: int
    relative: int
    is_not: int


@dataclass
class GameObject:
    name: str
    sprite: int
    visible: int
    solid: int
    depth: int
    persistent: int
    parent: int
    mask: int
    events: dict = field(default_factory=dict)   # (type, subtype) -> [Action]


@dataclass
class RoomBackground:
    enabled: int
    foreground: int
    bg: int
    x: int
    y: int
    tile_x: int
    tile_y: int
    speed_x: int
    speed_y: int
    stretch: int


@dataclass
class RoomView:
    enabled: int
    view_x: int
    view_y: int
    view_w: int
    view_h: int
    port_x: int
    port_y: int
    port_w: int
    port_h: int
    border_x: int
    border_y: int
    speed_x: int
    speed_y: int
    follow: int


@dataclass
class RoomInstance:
    x: int
    y: int
    obj: int
    inst_id: int
    creation_code: int
    scale_x: float
    scale_y: float
    color: int
    rotation: float


@dataclass
class RoomTile:
    x: int
    y: int
    bg: int
    src_x: int
    src_y: int
    w: int
    h: int
    depth: int
    inst_id: int
    scale_x: float
    scale_y: float
    color: int


@dataclass
class Room:
    name: str
    caption: str
    width: int
    height: int
    speed: int
    persistent: int
    bg_color: int
    draw_bg_color: int
    creation_code: int
    flags: int
    backgrounds: list
    views: list
    instances: list
    tiles: list


@dataclass
class Code:
    name: str
    offset: int          # file offset of the first instruction word
    length: int


class _PackedRefs:
    """var_at/func_at for a pack: the referencing instruction's operand word
    holds the VARI/FUNC index in its low 24 bits (pack.py resolves them)."""
    def __init__(self, w):
        self.w = w

    def __getitem__(self, addr):
        return self.w.u32(addr + 4) & 0x00FFFFFF


class DataWin:
    def __init__(self, path):
        self.d = open(path, "rb").read()
        d = self.d
        if d[:4] != b"FORM":
            raise ValueError("not a data.win (no FORM header)")
        self.chunks = {}
        o = 8
        while o < len(d):
            tag = d[o:o + 4].decode("latin1")
            size = self.u32(o + 4)
            self.chunks[tag] = (o + 8, size)
            o += 8 + size
        gen = self.chunks["GEN8"][0]
        self.bytecode_version = d[gen + 1]
        if self.bytecode_version not in (14, 15, 16):
            raise ValueError(f"bytecode version {self.bytecode_version}; "
                             f"this reader is for 14 to 16")
        self.game_name = self.cstr(self.u32(gen + 0x28))
        self.window_w = self.u32(gen + 0x3C)
        self.window_h = self.u32(gen + 0x40)
        # STRG entries point at the u32 length, not at the characters (unlike
        # every name pointer elsewhere in the file)
        self.strings = [self.cstr(p + 4) for p in self.list("STRG")]
        self.tpags = [self._tpag(p) for p in self.list("TPAG")]
        self._tpag_at = {p: i for i, p in enumerate(self.list("TPAG"))}
        self.textures = [self._txtr(p) for p in self.list("TXTR")]
        self.sprites = [self._sprite(p) for p in self.list("SPRT")]
        self.backgrounds = [self._background(p) for p in self.list("BGND")]
        self.objects = [self._object(p) for p in self.list("OBJT")]
        self.rooms = [self._room(p) for p in self.list("ROOM")]
        if self.bytecode_version >= 15:
            # locals u16, args u16, then a pointer relative to itself
            self.codes = [Code(self.cstr(self.u32(p)),
                               p + 12 + self.i32(p + 12) + self.u32(p + 16),
                               self.u32(p + 4)) for p in self.list("CODE")]
        else:
            self.codes = [Code(self.cstr(self.u32(p)), p + 8, self.u32(p + 4))
                          for p in self.list("CODE")]
        self.scripts = [(self.cstr(self.u32(p)), self.i32(p + 4))
                        for p in self.list("SCPT")]
        self.var_names, self.var_at = self._refs("VARI")
        self.func_names, self.func_at = self._refs("FUNC")

    # -- primitives -------------------------------------------------------
    def u32(self, o):
        return struct.unpack_from("<I", self.d, o)[0]

    def i32(self, o):
        return struct.unpack_from("<i", self.d, o)[0]

    def f32(self, o):
        return struct.unpack_from("<f", self.d, o)[0]

    def cstr(self, p):
        if not p:
            return ""
        e = self.d.index(b"\0", p)
        return self.d[p:e].decode("latin1")

    def list(self, name, at=None):
        """A pointer list: u32 count, then count absolute pointers."""
        if at is None:
            if name not in self.chunks:          # a pack (pack.py) has no TXTR/AUDO
                return []
            o, size = self.chunks[name]
            if size == 0:
                return []
        else:
            o = at
        n = self.u32(o)
        return [self.u32(o + 4 + 4 * i) for i in range(n)]

    # -- chunk entries ----------------------------------------------------
    def _tpag(self, p):
        v = struct.unpack_from("<11H", self.d, p)
        return Tpag(*v)

    def _txtr(self, p):
        png = self.u32(p + 4)
        if self.d[png:png + 8] != b"\x89PNG\r\n\x1a\n":
            raise ValueError("TXTR entry does not point at a PNG")
        w, h = struct.unpack_from(">II", self.d, png + 16)
        return (png, w, h)

    def tpag_index(self, ptr):
        return self._tpag_at.get(ptr, -1)

    def _sprite(self, p):
        u, i = self.u32, self.i32
        name = self.cstr(u(p))
        w, h = u(p + 4), u(p + 8)
        bbox = (i(p + 12), i(p + 16), i(p + 20), i(p + 24))
        transparent, smooth, preload = u(p + 28), u(p + 32), u(p + 36)
        bbox_mode, sep = u(p + 40), u(p + 44)
        ox, oy = i(p + 48), i(p + 52)
        o = p + 56
        n = u(o)
        frames = [self.tpags[self.tpag_index(u(o + 4 + 4 * k))]
                  for k in range(n)]
        o += 4 + 4 * n
        nmask = u(o)
        o += 4
        stride = (w + 7) // 8
        masks = []
        for _ in range(nmask):
            masks.append(self.d[o:o + stride * h])
            o += stride * h
        return Sprite(name, w, h, bbox, transparent, smooth, preload,
                      bbox_mode, sep, ox, oy, frames, masks)

    def _background(self, p):
        u = self.u32
        return Background(self.cstr(u(p)), u(p + 4), u(p + 8), u(p + 12),
                          self.tpags[self.tpag_index(u(p + 16))])

    def _object(self, p):
        u, i = self.u32, self.i32
        obj = GameObject(self.cstr(u(p)), i(p + 4), u(p + 8), u(p + 12),
                         i(p + 16), u(p + 20), i(p + 24), i(p + 28))
        # physics block: 12 fields, then the polygon (vertex count at +32+32)
        o = p + 32
        vcount = i(o + 32)
        o += 48 + 8 * max(vcount, 0)
        # 12 event types, each a pointer list of (subtype, actions)
        for etype, ep in enumerate(self.list(None, at=o)):
            for sub_ptr in self.list(None, at=ep):
                sub = u(sub_ptr)
                acts = []
                for ap in self.list(None, at=sub_ptr + 4):
                    acts.append(Action(u(ap), u(ap + 4), u(ap + 8), u(ap + 24),
                                       i(ap + 32), u(ap + 36), i(ap + 40),
                                       u(ap + 44), u(ap + 48)))
                obj.events[(etype, sub)] = acts
        return obj

    def _room(self, p):
        u, i, f = self.u32, self.i32, self.f32
        r = Room(self.cstr(u(p)), self.cstr(u(p + 4)), u(p + 8), u(p + 12),
                 u(p + 16), u(p + 20), u(p + 24), u(p + 28), i(p + 32),
                 u(p + 36), [], [], [], [])
        bgp, vp, ip, tp = u(p + 40), u(p + 44), u(p + 48), u(p + 52)
        for b in self.list(None, at=bgp):
            r.backgrounds.append(RoomBackground(
                u(b), u(b + 4), i(b + 8), i(b + 12), i(b + 16), u(b + 20),
                u(b + 24), i(b + 28), i(b + 32), u(b + 36)))
        for v in self.list(None, at=vp):
            r.views.append(RoomView(*[i(v + 4 * k) for k in range(14)]))
        for q in self.list(None, at=ip):
            r.instances.append(RoomInstance(
                i(q), i(q + 4), i(q + 8), u(q + 12), i(q + 16), f(q + 20),
                f(q + 24), u(q + 28), f(q + 32)))
        for t in self.list(None, at=tp):
            r.tiles.append(RoomTile(
                i(t), i(t + 4), i(t + 8), i(t + 12), i(t + 16), i(t + 20),
                i(t + 24), i(t + 28), u(t + 32), f(t + 36), f(t + 40),
                u(t + 44)))
        return r

    def _refs(self, chunk):
        """VARI/FUNC entries: name, occurrences, first address. The operand
        words of the referencing instructions form a chain: the low 24 bits
        of each are the distance to the next one. Bytecode 14: bare arrays of
        12-byte entries. Bytecode 15: VARI has a 12-byte header and 20-byte
        entries (name, instance type, id, occ, first); FUNC starts with its
        count (the code locals follow the entries)."""
        o, size = self.chunks[chunk]
        packed = "PACK" in self.chunks           # a pack: each operand holds the index itself
        if self.bytecode_version < 15:
            n, stride, occ_at = size // 12, 12, 4
        elif chunk == "VARI":
            o, n, stride, occ_at = o + 12, max(size - 12, 0) // 20, 20, 12
        else:
            o, n, stride, occ_at = o + 4, self.u32(o) if size else 0, 12, 4
        names, at = [], {}
        for k in range(n):
            e = o + stride * k
            names.append(self.cstr(self.u32(e)))
            if packed:
                continue
            occ, addr = self.u32(e + occ_at), self.u32(e + occ_at + 4)
            for _ in range(occ):
                at[addr] = k
                addr += self.u32(addr + 4) & 0x00FFFFFF
        if packed:
            at = _PackedRefs(self)
        return names, at

    # -- code -------------------------------------------------------------
    def instructions(self, code):
        """Yield (addr, op, t1, t2, low16, operand) for a Code entry. operand
        is the decoded extra value (number, string, ('var', name, kind),
        ('func', name), or a branch target address)."""
        d = self.d
        a, end = code.offset, code.offset + code.length
        while a < end:
            w = self.u32(a)
            op = w >> 24
            if self.bytecode_version >= 15:
                op = 0x10 + ((w >> 8) & 0xFF) if op == 0x15 \
                    else OP15_TO_14.get(op, 0x100 + op)
            t1, t2 = (w >> 16) & 0xF, (w >> 20) & 0xF
            low = w & 0xFFFF
            operand = None
            size = 4
            if op in (0xB7, 0xB8, 0xB9, 0xBB, 0xBC):
                off = w & 0x007FFFFF          # 23-bit signed (see vm.c)
                if off & 0x400000:
                    off -= 0x800000
                operand = a + off * 4
                if op == 0xBC and w & 0xFFFFFF == 0xF00000:
                    operand = "exit"          # popenv leaving the with early
            elif op == 0xC0:
                size += EXTRA_BYTES.get(t1, 0)
                if t1 == T_DOUBLE:
                    operand = struct.unpack_from("<d", d, a + 4)[0]
                elif t1 == T_FLOAT:
                    operand = struct.unpack_from("<f", d, a + 4)[0]
                elif t1 in (T_INT32, T_BOOL):
                    operand = self.i32(a + 4)
                elif t1 == T_INT64:
                    operand = struct.unpack_from("<q", d, a + 4)[0]
                elif t1 == T_STRING:
                    operand = self.strings[self.u32(a + 4)]
                elif t1 == T_VAR:
                    operand = ("var", self.var_names[self.var_at[a]],
                               self.u32(a + 4) >> 24)
                elif t1 == T_INT16:
                    operand = struct.unpack_from("<h", d, a)[0]
            elif op == 0x41:
                size += 4
                operand = ("var", self.var_names[self.var_at[a]],
                           self.u32(a + 4) >> 24)
            elif op == 0xDA:
                size += 4
                operand = ("func", self.func_names[self.func_at[a]])
            yield a, op, t1, t2, low, operand
            a += size
