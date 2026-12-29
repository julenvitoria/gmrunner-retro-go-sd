/* gmrunner -- a GameMaker Studio 1.x (bytecode 14 and 15) runner, PC prototype.
 *
 * Plays a game from its own data.win. Nothing of the game is in this tree:
 * the user brings the file. The reference for every layout read here is
 * tools/gmwin.py, which was checked against a real file first.
 *
 * Written for a later port to the Game & Watch (STM32H7B0, Cortex-M7, ~1 MB
 * of RAM): plain C99, no threads, no OS beyond stdio. The PC build keeps the
 * whole file in memory; the port will not, which is why every table below is
 * an index into the file rather than a copy of it.
 */
#ifndef GM_H
#define GM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

/* the console: code no frame runs, or few games, left out of ITCM, where
   port/gmr_core.ld puts the rest of vm.c, inst.c and draw.c */
#ifdef GMR_CONSOLE
#define COLD __attribute__((noinline, section(".text_cold")))
#else
#define COLD
#endif

/* memory without wait states, or NULL when there is none left (the console: port/gmr_heap.c) */
#ifdef GMR_CONSOLE
void *gmr_fast_malloc(size_t n);
#else
#include <stdlib.h>
#define gmr_fast_malloc(n) malloc(n)
#endif

/* ---------------------------------------------------------------- values */

enum { V_REAL = 0, V_STR, V_ARR, V_UNDEF };

/* Strings are immutable once made. A string constant of the game (push.s)
   is not copied: its text stays in the file (flash on the console) and one
   GmStr is shared by every use while any lives -- Spelunky's 598 bricks
   each held their own copy of "type". key is the constant's index then,
   -1 for a string made at run time, whose text follows the header. */
typedef struct GmStr {
    int rc;
    int len;
    int key;
    char *s;
} GmStr;

struct GmArr;

/* 8 bytes, NaN-boxed: a real is its own double; a string, an array or
   undefined is a NaN whose top 16 bits (0xFFFD, 0xFFFE, 0xFFFF) give the
   type and whose low 48 bits hold the pointer -- enough for a 32-bit target
   and for a 64-bit host's user addresses. A NaN the game itself makes is
   the FPU's default one (0x7FF8... or 0xFFF8...), and v_real()/v_setr()
   canonicalise any other, so no real reads as a tag. All-zero bits are the
   real 0, as before. Read the type with vt(), never by looking at .u, and
   write a real through .r only with an FPU result (or v_setr()).
   (12 bytes with a type byte; 16 before that: Spelunky's 598 bricks have
   15 variables each.) */
typedef union Value {
    double r;
    uint64_t u;
} Value;

#define V_TAGBITS(t) ((uint64_t)(0xFFFCu | (unsigned)(t)) << 48)
static inline int vt(Value v)
{
    unsigned top = (unsigned)(v.u >> 48);
    return top > 0xFFFCu ? (int)(top & 3u) : V_REAL;
}
static inline GmStr *vs(Value v) { return (GmStr *)(uintptr_t)(v.u & 0xFFFFFFFFFFFFull); }
static inline struct GmArr *va(Value v) { return (struct GmArr *)(uintptr_t)(v.u & 0xFFFFFFFFFFFFull); }
static inline Value v_mks(GmStr *s) { Value v; v.u = V_TAGBITS(V_STR) | (uint64_t)(uintptr_t)s; return v; }
static inline Value v_mka(struct GmArr *a) { Value v; v.u = V_TAGBITS(V_ARR) | (uint64_t)(uintptr_t)a; return v; }
static inline void v_setr(Value *v, double r) { v->r = r == r ? r : (double)__builtin_nan(""); }
_Static_assert(sizeof(Value) == 8, "Value is 8 bytes");

/* GMS1 arrays: up to two dimensions, rows grown on write. Copy semantics
   are by reference here (the game never relies on copy-on-write). */
typedef struct GmArr {
    int rc;
    int nrows;
    struct { int n; Value *v; } *rows;
} GmArr;

/* inline: the builtins return a real through it hundreds of thousands of
   times a frame (builtin_get alone was 5% of Pentasma on the console) */
static inline Value v_real(double r) { Value v; v.r = r == r ? r : (double)__builtin_nan(""); return v; }
Value v_undef(void);
Value v_str(const char *s);
Value v_strn(const char *s, int n);
Value v_strconst(uint32_t k);                 /* the game's string constant k, shared */
void v_inc(Value v);
void v_dec(Value v);
double v_num(Value v);
const char *v_cstr(Value v);         /* "" for non-strings */
bool v_truthy(Value v);
Value v_tostring(Value v);           /* new reference */

/* printf's "%.<prec>f" and "%.15g", without printf's floating point (the
   console's C library has none): fmt.c */
int gm_fmt_fixed(char *b, size_t cap, double x, int prec);
int gm_fmt_g15(char *b, size_t cap, double x);

/* ------------------------------------------------------------ data.win */

/* Words of the game file. memcpy(&v, p, 4) is a call on the console: the
   core is built with -mno-unaligned-access, so GCC cannot widen a copy from
   a pointer it does not know is aligned -- it was every instruction the VM
   dispatched. GMS1's chunks, lists and code are word-aligned (game_load_mem
   checks the code): ld32 reads such a word as it is; rd32 any address,
   assembling the bytes when it is not aligned. */
typedef uint32_t __attribute__((may_alias)) u32_alias;
static inline uint32_t ld32(const uint32_t *p) { return *(const u32_alias *)(const void *)p; }
static inline uint32_t rd32(const void *p)
{
    const uint8_t *b = (const uint8_t *)p;
    if (!((uintptr_t)b & 3)) return *(const u32_alias *)(const void *)b;
    return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}
/* 64 bits from two aligned words (a double or an int64 operand) */
static inline uint64_t ld64w(const uint32_t *p) { return ld32(p) | (uint64_t)ld32(p + 1) << 32; }

typedef struct Tpag {
    uint16_t sx, sy, sw, sh, tx, ty, tw, th, bw, bh, page;
} Tpag;
_Static_assert(sizeof(Tpag) == 22, "Tpag is the file's TPAG entry, used in place");

/* 36 bytes (56 with ints: Spelunky has 820); every field is checked to
   fit at load */
typedef struct Sprite {
    const char *name;
    int16_t w, h;
    int16_t bl, br, bb, bt;          /* bbox left, right, bottom, top */
    int16_t ox, oy;
    uint16_t nframes, nmasks;
    /* frame k: frames[k] when there is that array (a sprite made at run
       time, or a file whose texture entries are copied); else the entry at
       the file offset frame_offs[k] -- the file's own list, no RAM */
    const Tpag **frames;
    const uint32_t *frame_offs;
    const uint8_t *mask0;            /* nmasks masks one after another in the
                                        file, 1 bit per pixel, rows padded */
    uint8_t mask_full;               /* inst.c: 0 not known, 1 every mask fills
                                        the bbox (a box test is exact), 2 not */
} Sprite;

/* a font asset (FONT chunk): glyphs are rectangles of one texture entry */
typedef struct GameFont {
    const char *name;
    const Tpag *tpag;
    int size, line_h;
    /* the scale it is drawn at: GameMaker 1.4 keeps a font made at one
       size and draws it at another (Jimmy's Lost Fruits' at half) */
    float sx, sy;
    const uint8_t *glyph[256];       /* 16 bytes: char x y w h shift offset pad */
} GameFont;

typedef struct Background {
    const char *name;
    const Tpag *tpag;
} Background;

/* events: Create 0, Destroy 1, Alarm 2, Step 3, Collision 4, Keyboard 5,
   Mouse 6, Other 7, Draw 8, KeyPress 9, KeyRelease 10, Trigger 11 */
enum { EV_CREATE, EV_DESTROY, EV_ALARM, EV_STEP, EV_COLLISION, EV_KEYBOARD,
       EV_MOUSE, EV_OTHER, EV_DRAW, EV_KEYPRESS, EV_KEYRELEASE, EV_TRIGGER,
       EV_NTYPES };

typedef struct Event {
    int sub;
    int code;                        /* index into codes, -1 none */
} Event;

/* 56 bytes on ARM (was 128): every object's events sit in one block,
   g->events; an object's events of type t are evs[evo[t] .. evo[t + 1]) */
typedef struct Object {
    const char *name;
    int sprite, depth, parent, mask;
    bool visible, solid, persistent;
    uint16_t evo[EV_NTYPES + 1];
    const Event *evs;
} Object;

static inline int obj_nev(const Object *o, int t) { return o->evo[t + 1] - o->evo[t]; }
static inline const Event *obj_ev(const Object *o, int t) { return o->evs + o->evo[t]; }

typedef struct RoomBg {
    int enabled, foreground, bg, x, y, htiled, vtiled, hspeed, vspeed, stretch;
} RoomBg;

typedef struct RoomView {
    int enabled, xview, yview, wview, hview, xport, yport, wport, hport;
    int hborder, vborder, hspeed, vspeed, object;
} RoomView;

typedef struct RoomInst {
    int x, y, obj, id, code;
    float sx, sy;
    uint32_t color;
    float rot;
} RoomInst;

typedef struct RoomTile {
    int x, y, bg, sx, sy, w, h, depth, id;
    float scx, scy;
    uint32_t color;
} RoomTile;

typedef struct Room {
    const char *name, *caption;
    int w, h, speed, persistent;
    uint32_t bgcolor;
    int draw_bgcolor, code, flags;
    /* placed instances and tiles stay in the file: pointer lists, read with
       room_inst()/room_tile() when the room loads (a copy of every room's
       would cost 166 KB of RAM in Super Crate Box); so do its backgrounds
       and views, read with room_bgs()/room_views() (760 bytes a room), but
       for the views room_set_view() gave it: nvset of them, each with its
       index (Spelunky sets view 0 of 29 rooms) */
    int ninst, ntiles, nbg, nview, nvset;
    const uint32_t *inst_list, *tile_list, *bg_list, *view_list;
    struct RoomViewSet { int k; RoomView v; } *vset;
} Room;

typedef struct PathPt { float x, y, speed; } PathPt;
typedef struct Path {
    const char *name;
    int smooth, closed, precision, n;
    PathPt *pt;
    double length;
    int cap;                         /* > 0: a path made at run time, pt on the heap */
} Path;

typedef struct Code {
    const char *name;
    const uint32_t *ins;             /* little-endian words, in the file */
    int nwords;
} Code;

typedef struct Sound {
    const char *name;
    int audio;                       /* AUDO index, -1 none */
    double seconds;                  /* length */
    float volume;
} Sound;

typedef struct Game {
    const uint8_t *d;                /* the file, mapped read-only */
    size_t size;
    const char *name;
    int win_w, win_h;
    int nstrings; const uint32_t *string_list;  /* STRG's offsets, in the file: game_string() */
    int ntpag; const Tpag *tpags;    /* in the file when its entries are contiguous */
    int ntex; const uint8_t **tex_png; uint32_t *tex_png_len;
    int nsprites; Sprite *sprites;
    int nbgs; Background *bgs;
    int nobjects; Object *objects;
    Event *events;                   /* every object's, in one block */
    int nrooms; Room *rooms;
    int npaths; Path *paths;
    int ncodes; const uint32_t *code_list;   /* the CODE chunk's pointer list: game_code() */
    int nscripts; const char **script_names; int *script_code;
    /* timelines (TMLN): each moment's step and code entry, in step order */
    int ntimelines; struct Timeline { int n; int *step; int *code; } *timelines;
    int nsounds; Sound *sounds;
    int naudio; const uint8_t **audio; uint32_t *audio_len;
    /* a pack (tools/pack.py) instead of a data.win: IMG8 replaces TXTR and
       SNDA replaces AUDO. audio_codec: 0 = as in a data.win (WAV or Ogg by
       its magic), 1 = IMA ADPCM mono, 2 = Ogg Vorbis */
    bool packed;
    int nimg; const uint8_t *img8; int img8_nt;  /* the IMG8 chunk: game_tpag_img() */
    uint8_t *audio_codec; uint32_t *audio_rate, *audio_frames;
    /* bytecode 15 renumbered the opcodes; the VM switches on bytecode-14
       numbers, so every word's top byte goes through op14[]. 0xFD marks
       bytecode 15's single cmp, whose kind (1..6 = lt..gt) is in bits 8-15
       and becomes 0x10 + kind, which is exactly bytecode 14's clt..cgt
       (vm.c's op_cmp15: the remap only on a cmp, not on every dispatch). */
    int bytecode; uint8_t op14[256];
    /* VARI/FUNC entries stay in the file: game_var_name()/game_func_name() */
    int nvars; const uint8_t *vari_tab; int vari_stride;
    int nfonts; GameFont *fonts;
    int max_inst_id;                 /* of the instances placed in rooms */
    int nfuncs; const uint8_t *func_tab; int func_stride;
    int *func_script;                /* FUNC index -> SCPT index, or -1 */
    /* the patched reference of each Push/Pop/Call: instruction word index
       within the file -> VARI/FUNC index (kept as a sorted map) */
    int nrefs; uint32_t *ref_at; int32_t *ref_idx;
    /* a pack (PACK chunk, flag bit 0) has the index in the operand's low 24
       bits instead: no map, no search */
    bool refs_inline;
    const uint8_t *incl; uint32_t incl_size;   /* a pack's included files (INCL) */
} Game;

int  game_load(Game *g, const char *path);   /* 0 ok, prints the reason (PC) */
/* the game file is now at data (the same bytes, elsewhere): every pointer
   into it -- the Game's, string constants', voices' -- follows it. For a
   save state loaded where the file was cached at another address. */
void game_rebase(Game *g, const uint8_t *data);
typedef struct { const uint8_t *lo, *hi; ptrdiff_t delta; } Rebase;  /* [lo, hi] */
static inline const void *rebase_ptr(const Rebase *r, const void *p)
{
    const uint8_t *q = (const uint8_t *)p;
    return q && q >= r->lo && q <= r->hi ? (const void *)(q + r->delta) : p;
}
/* a number to the bits GameMaker keeps of it (a colour, a key): through a
   signed 64-bit integer, as its runner does. Straight to an unsigned type
   the two machines differ -- x86 wraps -1 round to 0xFFFFFFFF, the
   console's ARM saturates it to 0: Smoothie Galaxy draws its hero with
   colour -1, white on the PC and black on the console. */
static inline uint32_t gm_u32(double d) { return (uint32_t)(int64_t)d; }

#define REBASE(r, p) ((p) = (__typeof__(p))(uintptr_t)rebase_ptr((r), (p)))
void vm_rebase(const Rebase *r);       /* vm.c: string constants */
void audio_rebase(const Rebase *r);    /* audio.c: the voices */
void vorbis_rebase(void *vb, const unsigned char *lo, const unsigned char *hi, long delta);
void draw_rebase(const Rebase *r);     /* draw.c: images read in the file, caches keyed by a pointer */
int  game_load_mem(Game *g, const uint8_t *data, size_t size);  /* in place */
int  game_ref(const Game *g, const uint32_t *ins); /* -1 if none */
int  game_find_room(const Game *g, const char *name);
void room_inst(const Game *g, const Room *rm, int k, RoomInst *out);
void room_tile(const Game *g, const Room *rm, int k, RoomTile *out);
void room_bgs(const Game *g, const Room *rm, RoomBg out[8]);
void room_views(const Game *g, const Room *rm, RoomView out[8]);

/* ------------------------------------------------------------ instances */

#define NALARM 12

/* What most instances never use -- a Spelunky level's 700 blocks set no
   alarm and follow no path -- kept apart and made on the first write
   (inst_ext): 152 bytes an instance saved. Without it the alarms read -1,
   path_position/speed/orientation 0 and path_scale 1. */
typedef struct InstExt {
    double alarm[NALARM];
    double path_pos, path_speed, path_scale, path_orient;
    double path_x0, path_y0;
    int path_end;
    /* its timeline: -1 none; stopped until timeline_running is set */
    double tl_pos, tl_speed;
    int tl_index;
    bool tl_running, tl_loop;
} InstExt;

/* Motion, apart for the same reason: a block never moves (56 bytes) */
typedef struct InstMove {
    double hspeed, vspeed, friction, gravity, gravity_dir;
    double speed, dir;               /* kept with hspeed/vspeed: GML keeps a
                                        direction even while speed is 0 */
} InstMove;

/* How it is drawn, apart too: a block is never scaled, turned, faded or
   tinted (36 bytes) */
typedef struct InstLook {
    double xscale, yscale, angle, alpha;
    int blend;
} InstLook;

typedef struct Inst {
    int id, obj;
    bool active, dead, created;
    double x, y, xprev, yprev, xstart, ystart;
    int sprite, mask;
    double image_index, image_speed;
    int depth;
    bool visible, solid, persistent;
    int path;                        /* -1: none */
    InstExt *ext;                    /* NULL until an alarm or path is written */
    InstMove *mv;                    /* NULL until a speed, gravity or friction is */
    InstLook *lk;                    /* NULL until a scale, angle, alpha or blend is */
    /* the instance's own variables, as a small map: an object uses 2.2 of
       Maldita Castilla's 239 variable names on average (13 at most), so a
       slot per name was 3.8 KB an instance for ~40 B of data. vs holds cap
       Values. Their names: while vshape, the first nvs of that shape of
       its object (inst.c) -- the instances of an object make their
       variables in one order or a few, and Spelunky's 598 bricks have 15
       each -- else cap 16-bit names after the Values, in the same block */
    Value *vs;
    uint16_t nvs, cap;
    /* the collision grid (inst.c): creation order, the cells it is in */
    uint32_t seq, gstamp;
    int16_t gc[4];                   /* cell range x0, y0, x1, y1 */
    uint8_t gstate;                  /* 0 not in the grid, 1 in cells, 2 in the big list */
    bool gdirty;
    bool dying;                      /* its Destroy event is running */
    uint8_t vshape;                  /* names in the object's shape vshape - 1; 0 its own (see vs) */
} Inst;

Value *inst_var(Inst *i, int var, bool create);   /* NULL if absent */
bool inst_unshare(Inst *i);                       /* before i->obj changes; false if out of memory */
InstExt *inst_ext(Inst *i);                       /* made on demand; NULL if out of memory */
InstMove *inst_mvw(Inst *i);                      /* to write: made on demand; NULL if out of memory */
extern const InstMove inst_mv0;                   /* what an instance with none reads */
static inline const InstMove *inst_mv(const Inst *i) { return i->mv ? i->mv : &inst_mv0; }
InstLook *inst_lkw(Inst *i);                      /* to write: made on demand; NULL if out of memory */
extern const InstLook inst_lk0;                   /* scale 1, angle 0, alpha 1, blend white */
static inline const InstLook *inst_lk(const Inst *i) { return i->lk ? i->lk : &inst_lk0; }

/* ------------------------------------------------------------ runtime */

#define VIEWS 8
#define BGS 8

typedef struct Font {
    int sprite, first;
    bool prop;
    int sep;
    /* font_add_sprite_ext: the frame of each code point of its map string,
       0xFFFF none -- below 256 by index, above in a sorted list */
    uint16_t *map;
    uint32_t *xcp;
    uint16_t *xfr;
    int nx;
} Font;

/* the next code point of a UTF-8 string (GML's strings are UTF-8), *p
   moved past it; a stray byte is itself */
static inline uint32_t utf8_next(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p;
    uint32_t c = s[0];
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    for (int k = 1; k <= n; k++) {
        if ((s[k] & 0xC0) != 0x80) { n = 0; break; }
    }
    if (n) {
        c &= 0x3F >> n;
        for (int k = 1; k <= n; k++) c = c << 6 | (s[k] & 0x3F);
    }
    *p += n + 1;
    return c;
}

typedef struct Runtime {
    Game *g;
    int ninst, cap;
    Inst **inst;                     /* creation order */
    int next_id;
    int room, pending_room;
    /* the current room's persistence (room_persistent, from the room's own
       flag when it starts), and each persistent room as it was left: its
       instances, alive but out of the list, its tiles, backgrounds and
       views. A room found here starts again as it was. */
    bool room_persistent;
    struct RoomKeep {
        Inst **inst; int ninst;
        RoomTile *tiles; int ntiles;
        RoomBg bg[BGS]; double bg_alpha[BGS];
        RoomView view[VIEWS]; bool views_enabled;
        bool kept;
    } *keep;
    bool restart, quit, ended;        /* ended: runtime_game_end() has run */
    int room_w, room_h;
    char room_caption[128];
    RoomView view[VIEWS];
    bool views_enabled;
    RoomBg bg[BGS];
    double bg_alpha[BGS];
    Room *cur;
    int ntiles; RoomTile *tiles;     /* live copy: tile_layer_* edit it */
    /* globals: only the variables written as globals get a Value (all
       names did: 2,480 x 12 bytes for Spelunky); gslot[var] is its index
       + 1, 0 none (it reads 0) */
    Value *globals;
    uint16_t *gslot;
    struct ObjShapes **shapes;       /* per object, made on demand (inst.c) */
    int *live;                       /* per object: instances neither dead nor inactive */
    int nglobals, capglobals;
    double score, lives, health;
    uint64_t frame;
    /* input, indexed by vk code. key: what the platform holds down this
       frame (written before each runtime_frame), key_prev: at the last one.
       kdown/kpressed/kreleased: what the game sees, kept apart as GameMaker
       keeps them -- a physical change sets them at the start of the step,
       keyboard_key_press/_release change kdown and nothing physical
       (Chip 'n Dale releases player 1's keys every step when no gamepad
       moves, and a press read after that is still a press) */
    uint8_t key[256], key_prev[256];
    uint8_t kdown[256], kpressed[256], kreleased[256];
    uint8_t keymap[256];             /* keyboard_set_map: key k held holds keymap[k] too */
    int keyboard_lastkey;
    char keyboard_string[1024];      /* typed text: letters, digits, space */
    int view_current;                /* 0 while drawing, 7 in Draw GUI (as GMS 1.4) */
    char work_dir[256];
    char save_dir[256];              /* --save: where the game's writes go; "" drops them */
    int nximg; uint8_t **ximg;       /* images made at run time from INCL (XIMG_PAGE) */              /* working_directory: the data file's, with a / */
    /* drawing state */
    uint32_t draw_color;
    double draw_alpha;
    int halign, valign, font;        /* font: assets first, then added ones */
    int blend_mode;                  /* 0 normal, 1 add, 3 subtract */
    int nfonts; Font fonts[16];      /* font_add_sprite: index g->nfonts + k */
    /* render target: the framebuffer, or a surface between
       surface_set_target and surface_reset_target */
    uint32_t *tgt; int tgt_w, tgt_h, tgt_surface;
    /* an RGB565 framebuffer (the console's LCD format; --rgb565 on the PC)
       instead of the RGBA one: tgt16 is set while it is the target */
    uint16_t *fb16, *tgt16; int fb16_stride;
    double tgt_ox, tgt_oy;           /* draw_ox/oy to restore */
    /* RGBA images made at run time: surfaces and sprite_create_from_surface.
       A Tpag whose page has DYN_PAGE set reads dyn[page & 0x7FFF]. */
    int ndyn;
    /* A surface gets its pixels only when something is drawn into it
       (dyn_pixels): Super Crate Box makes a 240x160 one every room and
       never draws into it. */
    /* nopix: a surface of a size that did not fit once already -- it is
       there, drawing into it does nothing and it is not drawn */
    struct DynPage { int w, h; uint32_t *px; bool used, surface, nopix; } *dyn;
    /* ini */
    char ini_path[256];
    /* framebuffer of the first view's size, RGBA */
    int fb_w, fb_h;                      /* the game's resolution, as it sees it */
    int scr_w, scr_h;                    /* the framebuffer: fb_w x fb_h scaled by sc */
    /* the view being drawn, when a room shows more than one: its port in
       the framebuffer, where draw_target_fb() points (RGB565 only) */
    bool vp_on; int vp_x, vp_y, vp_w, vp_h;
    double sc;                           /* < 1: a game larger than the panel, drawn smaller */
    double sc_base;                      /* the scale its first view or room got */
    double sc_pass;                      /* this view's or the GUI's, before a projection */
    int tile_hidden[8], ntile_hidden;     /* tile_layer_hide's depths, this room */
    bool action_relative;                /* action_set_relative */
    uint8_t bm_src, bm_dst;              /* blend_mode 5: the factors, bm_zero 1 .. bm_src_alpha_sat 11 */
    uint32_t *fb;
    uint32_t **pages; int *page_w, *page_h;
    uint64_t rng;
    int verbose;
    /* work counters, reset by the caller each frame (--stats) */
    uint64_t st_ops, st_pixels, st_calls;
} Runtime;

extern Runtime *R;

Inst *inst_create(int obj, double x, double y, bool run_create);
Inst *inst_by_id(int id);
void  inst_destroy(Inst *i, bool run_event);
/* every write of active, dead or obj goes through these: they keep the
   count of live, active instances per object that target_any() reads */
void  inst_set_active(Inst *i, bool on);
void  inst_set_obj(Inst *i, int obj);
void  event_perform(Inst *self, Inst *other, int type, int sub);
void  event_inherited(Inst *self, Inst *other);
bool  object_is(int obj, int ancestor);  /* obj == ancestor or descends */
extern uint32_t inst_epoch;              /* inst.c: see compact() */
const Sprite *inst_mask_sprite(const Inst *i);
void  inst_bbox(const Inst *i, double x, double y,
                double *l, double *t, double *r, double *b);
bool  inst_collide(const Inst *a, double ax, double ay, const Inst *b);
bool  inst_point(const Inst *i, double px, double py);
void  inst_sync_polar(Inst *i);         /* speed/dir from hspeed/vspeed */
void  room_goto(int room);
void  runtime_frame(void);
/* work_dir: the data file's directory, with a /; save_dir: where the game's
   files are written and read first ("" none). Both before the first room:
   a Game Start event reads its settings (Maldita Castilla's config.ini). */
int   runtime_init(Game *g, const char *work_dir, const char *save_dir);
/* the game closes: every instance's Game End event, once (where a game
   saves its settings: Maldita Castilla's config.ini) */
void  runtime_game_end(void);
/* the drawing size runtime_init() will pick: the first room with views on
   gives its view 0's, else the window's (so the console can place it) */
void  game_fb_size(const Game *g, int *w, int *h);

/* The console's buttons as the game's keys, from a per-game text file:
   keymap.c says how. */
enum { KB_UP, KB_DOWN, KB_LEFT, KB_RIGHT, KB_A, KB_B, KB_GAME, KB_TIME, KB_START, KB_SELECT, KB_N };
#define KM_MAX 32
#define KM_TAP_FRAMES 4                 /* a modifier's own key, let go alone */
typedef struct { uint16_t buttons; uint8_t trigger, nkeys, key[3]; } KmEntry;  /* trigger: a chord's last button */
typedef struct {
    int n;
    KmEntry e[KM_MAX];                  /* chords first, the bigger first */
    uint16_t modifiers;                 /* buttons held for some chord (all but its last) */
    uint16_t prev, chorded;             /* last frame's buttons; modifiers used in a chord this hold */
    uint8_t tap[KB_N];
} Keymap;
void keymap_default(Keymap *m);
/* the mappings read, or -1 with err set ("line 3: no key FOO") */
int  keymap_parse(Keymap *m, const char *text, char *err, size_t errcap);
/* this frame's buttons (bit KB_x) set their keys in key[256], which the
   caller has cleared; lastkey takes the last one set */
void keymap_apply(Keymap *m, unsigned pressed, uint8_t *key, int *lastkey);

/* What the platform provides (the PC's main.c, the console's port):
   making a directory for the game's saves, and a call now and then during a
   long frame (instance creation, script calls) -- the console feeds its
   watchdog there, as a room's creation can outlast it. */
int   gmr_mkdir(const char *path);
void  gmr_long(void);                   /* a long piece of work starts, within a frame: another room */
void  gmr_poll(void);
/* The C stack: every event or script inside another takes ~1.1 KB of it, and
   the console has 24. vm_run calls gmr_stack_deep when it is deeper than
   gmr_stack_mark (0: never, the PC): there it moves the mark, or stops the
   game with a message if little is left. */
extern uintptr_t gmr_stack_mark;
void  gmr_stack_deep(uintptr_t sp, const char *code);
/* the frame's game logic is done and its Draw events come next: the
   console waits here for the LCD buffer it will draw into (the logic has
   run meanwhile) and points the framebuffer at it */
void  gmr_before_draw(void);
/* a diagnostic build (-DGMR_TRACE): where the first frames are, in the
   platform's log (the console's crash screen shows its tail) */
#ifdef GMR_TRACE
void  gmr_trace(const char *what);
#define TRACE(s) gmr_trace(s)
#else
#define TRACE(s) ((void)0)
#endif

/* targets of `with`, `instance_number` and friends: an instance id, an
   object index (with descendants), or all (-3) */
int   target_list(int target, Inst *self, Inst *other, Inst ***out);
/* the instances of target (an object or -3, all) whose bounding box may meet
   the box l..r, t..b, in the order target_list gives them; -1 when the grid
   cannot answer (another kind of target, a box that is not finite) */
int   grid_query(double l, double t, double r, double b, int target, Inst ***out);
/* an instance's bounding box may have changed: its x, y, sprite, mask or
   scale was written. Every such write must call it, or the grid is stale */
void  inst_moved(Inst *i);
bool  target_any(int target, Inst *self, Inst *other);

/* VM */
Value vm_run(int code, Inst *self, Inst *other, int argc, Value *argv);
void vm_new_room(void);                      /* another room: its busiest code is found again */
bool vm_code_draw_only(int code);           /* writes only locals, calls only draws and pure reads */
Value builtin_get(Inst *self, int var, int index, bool *handled);
bool  builtin_set(Inst *self, int var, int index, Value v);
int   builtin_var_id(const char *name);      /* -1 if not a builtin var */
typedef Value (*BuiltinFn)(Inst *self, Inst *other, int argc, Value *argv);
BuiltinFn ds_fn(const char *name);  /* ds.c: ds_map, ds_list, JSON, text files */
uint8_t *files_read(const char *path, size_t *size);   /* whole file, NUL-ended */
bool files_exist(const char *path);
enum { INCL_RAW = 0, INCL_IMG8 = 1 };
/* an included file of a pack by its path under working_directory */
/* the name of VARI/FUNC entry k (in range): its first word, in the file */
static inline const char *game_ref_name(const Game *g, const uint8_t *tab, int stride, int k)
{
    uint32_t o;
    o = rd32(tab + (size_t)stride * k);
    return o ? (const char *)g->d + o : "";
}
static inline const char *game_var_name(const Game *g, int k)
{
    return game_ref_name(g, g->vari_tab, g->vari_stride, k);
}
static inline const char *game_func_name(const Game *g, int k)
{
    return game_ref_name(g, g->func_tab, g->func_stride, k);
}

/* code entry k (in range), read in the file: name, length in bytes, and
   for bytecode 15 locals u16, args u16, then a pointer relative to itself
   and an offset (a table of 1,216 of them was 14.6 KB in Spelunky) */
static inline Code game_code(const Game *g, int k)
{
    uint32_t c, w[5] = { 0 };
    c = ld32(&g->code_list[k]);
    w[0] = rd32(g->d + c);
    w[1] = rd32(g->d + c + 4);
    if (g->bytecode >= 15) { w[3] = rd32(g->d + c + 12); w[4] = rd32(g->d + c + 16); }
    Code r;
    r.name = w[0] ? (const char *)g->d + w[0] : "";
    r.nwords = (int)(w[1] / 4);
    r.ins = (const uint32_t *)(const void *)(g->bytecode >= 15 ? g->d + c + 12 + (int32_t)w[3] + w[4]
                                                                : g->d + c + 8);
    return r;
}

/* a pack's IMG8 image for texture entry k, read in the chunk's own tables
   (u32 nimages, u32 ntpag, u32 tpag_image[ntpag], u32 offset[nimages]);
   NULL when it has none */
static inline const uint8_t *game_tpag_img(const Game *g, int k)
{
    if (!g->img8 || k < 0 || k >= g->img8_nt) return NULL;
    uint32_t idx, off;
    memcpy(&idx, g->img8 + 8 + 4 * (size_t)k, 4);
    if (idx >= (uint32_t)g->nimg) return NULL;
    memcpy(&off, g->img8 + 8 + 4 * (size_t)g->img8_nt + 4 * (size_t)idx, 4);
    return g->img8 + off;
}

/* a sprite's frame k (k in range) and mask m */
static inline const Tpag *sprite_frame(const Game *g, const Sprite *s, int k)
{
    if (s->frames) return s->frames[k];
    uint32_t v;
    v = rd32(s->frame_offs + k);
    return (const Tpag *)(const void *)(g->d + v);
}
static inline const uint8_t *sprite_mask(const Sprite *s, int m)
{
    return s->mask0 + (size_t)m * (size_t)((s->w + 7) / 8) * (size_t)s->h;
}

/* string constant k (STRG points at its length, the text follows) */
/* a STRG entry's length: it is stored before its bytes */
static inline int game_string_len(const Game *g, uint32_t k)
{
    if (k >= (uint32_t)g->nstrings) return 0;
    uint32_t v, n;
    v = ld32(g->string_list + k);
    if (!v) return 0;
    n = rd32(g->d + v);
    return (int)n;
}

static inline const char *game_string(const Game *g, uint32_t k)
{
    if (k >= (uint32_t)g->nstrings) return "";
    uint32_t v = ld32(g->string_list + k);
    return v ? (const char *)g->d + v + 4 : "";
}
const uint8_t *game_incl(const Game *g, const char *rel, int *kind, uint32_t *size);
uint32_t *draw_load_image(const char *path, int *w, int *h);  /* RGBA, NULL if not */
BuiltinFn builtin_fn(const char *name);
BuiltinFn part_fn(const char *name);           /* part.c */
void  part_update_all(void);
void  part_draw_begin(void);
void  part_draw_until(int depth);
void  unimplemented(const char *what);

/* drawing */
void  draw_init(void);
void  draw_clear(uint32_t rgb);
void  draw_sprite(int spr, int frame, double x, double y, double xs, double ys,
                  double angle, uint32_t blend, double alpha);
void  draw_part(const Tpag *t, int sx, int sy, int sw, int sh, double x,
                double y, double xs, double ys, uint32_t blend, double alpha);
void  draw_background(int bg, double x, double y, bool htile, bool vtile,
                      double alpha);
void  draw_text(double x, double y, const char *s);
void  draw_text_scaled(double x, double y, const char *s, double xs, double ys);
void  draw_text_wrap(double x, double y, const char *s, double sep, double w, double xs, double ys);
void  draw_line(double x1, double y1, double x2, double y2, uint32_t c, double alpha);
void  draw_triangle(double x1, double y1, double x2, double y2, double x3, double y3,
                    bool outline, uint32_t c, double alpha);
void  text_size(const char *s, int *w, int *h);
void  text_size_ext(const char *s, double sep, double w, int *tw, int *th);
void  draw_part_rot(const Tpag *t, int sx, int sy, int sw, int sh, double px, double py,
                    double x, double y, double xs, double ys, double angle,
                    uint32_t blend, double alpha);
int   dyn_new(int w, int h, bool surface);   /* index, -1 if out of memory */
void  draw_target_fb(void);                  /* draw into the framebuffer again */
extern bool draw_skip;                       /* this frame not shown: no pixels to the framebuffer */
bool draw_skipping(void);                     /* draw_skip, and the target is the screen */
extern bool draw_count_pixels;               /* R->st_pixels counts translucent pixels too */
extern int draw_rgb565;                      /* set before runtime_init */
/* the largest framebuffer (the panel), 0 none: a game larger than it is
   drawn scaled down to fit (set before runtime_init) */
extern int draw_fit_w, draw_fit_h;
double draw_fit(int w, int h, int *sw, int *sh);  /* the scale for a w x h game, its size drawn */
double draw_cur_scale(void);                  /* the scale of the current target (1 on a surface) */
/* the console's LCD buffer: drawing goes straight there (before runtime_init) */
void  draw_set_fb16(uint16_t *px, int stride);
/* > 0: an allocation that may fail (port/gmr_heap.c). volatile: GCC knows
   malloc and calloc read no program memory, and dropped the ++ and -- around
   them as dead stores -- a surface too large for the heap stopped the game
   (Biomass's 1024x768) instead of not being drawn */
extern volatile int gmr_heap_soft;
uint32_t *dyn_pixels(int k);                 /* allocates a surface's on first use */
void  dyn_free(int k);
#define DYN_PAGE 0x8000
#define XIMG_PAGE 0x4000                     /* Tpag page: R->ximg[page & 0x3FFF] */
/* an included IMG8 image cut into n frames side by side, each an IMG8 of
   its own in RAM (the palette copied, the rows re-encoded): the first's
   index in R->ximg, -1 if out of memory; removeback makes the bottom-left
   pixel's index transparent */
int   draw_ximg_frames(const uint8_t *img, int n, bool removeback, int *fw, int *h);
/* the same image read where it lies -- in the pack -- not copied: its index
   in R->ximg, each frame a window of it (Tpag sx = its first column) */
int   draw_ximg_strip(const uint8_t *img, int n, int *fw, int *h);
const char *files_rel(const char *path);   /* a path relative to working_directory */
void  draw_circle(double x, double y, double r, bool outline, uint32_t c, double alpha);
void  draw_rect(double x1, double y1, double x2, double y2, uint32_t c,
                double alpha);
int   fb_write_png(const char *path);
extern double draw_ox, draw_oy;      /* room -> framebuffer offset */

double gm_random(double n);
bool  tile_depth_hidden(int depth);

/* audio (audio.c) */
void  audio_init(void);
int   audio_play(int sound, bool loop);      /* handle, -1 if not played */
void  audio_stop(int which);                 /* handle or sound */
void  audio_stop_all(void);
bool  audio_playing(int which);
void  audio_set_volume(int which, double vol, double ms);   /* handle or sound; ms: a fade */
double audio_get_volume(int which);
void  audio_pause_all(bool pause);
void  audio_pause_one(int which, bool pause);   /* handle or sound */
void  audio_mix(int16_t *out, int frames, int out_rate);  /* stereo */

#endif
