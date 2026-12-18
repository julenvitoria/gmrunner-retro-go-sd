/* data.win loader (bytecode 14 to 16). Layouts: tools/gmwin.py. */
#include "gm.h"
#ifndef GMR_CONSOLE
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>

static Game *G;

static uint32_t u32(size_t o) { return rd32(G->d + o); }
static int32_t  i32(size_t o) { return (int32_t)rd32(G->d + o); }
static float    f32(size_t o) { float v; memcpy(&v, G->d + o, 4); return v; }
static const char *cstr(uint32_t p) { return p ? (const char *)G->d + p : ""; }

typedef struct { size_t off, size; } Chunk;
static Chunk chunk[32];
static char chunk_tag[32][5];
static int nchunk;

static Chunk find(const char *tag)
{
    for (int i = 0; i < nchunk; i++)
        if (!memcmp(chunk_tag[i], tag, 4))
            return chunk[i];
    Chunk none = {0, 0};
    return none;
}

/* u32 count, then count absolute pointers */
static int plist(size_t at, uint32_t **out)
{
    int n = (int)u32(at);
    *out = (uint32_t *)(G->d + at + 4);
    return n;
}

static int chunk_list(const char *tag, uint32_t **out)
{
    Chunk c = find(tag);
    if (!c.size) { *out = NULL; return 0; }
    return plist(c.off, out);
}

static uint32_t *tpag_ptrs; static int ntpag_ptrs;
static const Tpag *tpag_at(uint32_t p)
{
    /* the TPAG list is in file order, so a binary search finds an entry */
    int lo = 0, hi = ntpag_ptrs - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        uint32_t v = rd32(&tpag_ptrs[m]);
        if (v == p) return &G->tpags[m];
        if (v < p) lo = m + 1; else hi = m - 1;
    }
    return NULL;
}

static double wav_seconds(const uint8_t *a, uint32_t n)
{
    uint32_t rate = 44100, ch = 1, bits = 16, data = 0, o = 12;
    while (o + 8 <= n) {
        uint32_t cs; memcpy(&cs, a + o + 4, 4);
        if (!memcmp(a + o, "fmt ", 4)) {
            uint16_t c16, b16; memcpy(&c16, a + o + 10, 2);
            memcpy(&rate, a + o + 12, 4); memcpy(&b16, a + o + 22, 2);
            ch = c16; bits = b16;
        } else if (!memcmp(a + o, "data", 4)) {
            data = cs;
        }
        o += 8 + cs + (cs & 1);
    }
    return rate ? (double)data / (rate * ch * (bits / 8)) : 0;
}

static double ogg_seconds(const uint8_t *a, uint32_t n)
{
    /* sample rate from the identification header, length from the granule
       position of the last page */
    uint32_t rate = 0;
    for (uint32_t i = 0; i + 16 < n && i < 256; i++)
        if (a[i] == 1 && !memcmp(a + i + 1, "vorbis", 6)) {
            memcpy(&rate, a + i + 12, 4);
            break;
        }
    uint64_t gran = 0;
    for (uint32_t i = n >= 27 ? n - 27 : 0; i > 0; i--)
        if (!memcmp(a + i, "OggS", 4)) { memcpy(&gran, a + i + 6, 8); break; }
    return rate ? (double)gran / rate : 0;
}

int game_ref(const Game *g, const uint32_t *ins)
{
    if (g->refs_inline) {
        uint32_t w, o;
        w = ld32(ins);
        o = ld32(ins + 1);
        int idx = (int)(o & 0x00FFFFFF);
        return g->op14[w >> 24] == 0xDA ? (int)(idx | 0x40000000) : idx;
    }
    uint32_t w = (uint32_t)((const uint8_t *)ins - g->d);
    int lo = 0, hi = g->nrefs - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (g->ref_at[m] == w) return g->ref_idx[m];
        if (g->ref_at[m] < w) lo = m + 1; else hi = m - 1;
    }
    return -1;
}

void room_inst(const Game *g, const Room *rm, int k, RoomInst *ri)
{
    G = (Game *)g;
    uint32_t q = rd32(&rm->inst_list[k]);
    ri->x = i32(q); ri->y = i32(q + 4); ri->obj = i32(q + 8);
    ri->id = (int)u32(q + 12); ri->code = i32(q + 16);
    ri->sx = f32(q + 20); ri->sy = f32(q + 24);
    ri->color = u32(q + 28); ri->rot = f32(q + 32);
}

void room_bgs(const Game *g, const Room *rm, RoomBg out[8])
{
    memset(out, 0, 8 * sizeof(RoomBg));
    for (int k = 0; k < rm->nbg && k < 8; k++) {
        uint32_t b = rd32(&rm->bg_list[k]);
        memcpy(&out[k], g->d + b, sizeof(RoomBg));
    }
}

void room_views(const Game *g, const Room *rm, RoomView out[8])
{
    memset(out, 0, 8 * sizeof(RoomView));
    for (int k = 0; k < rm->nview && k < 8; k++) {
        uint32_t v = rd32(&rm->view_list[k]);
        memcpy(&out[k], g->d + v, sizeof(RoomView));
    }
    for (int j = 0; j < rm->nvset; j++) out[rm->vset[j].k] = rm->vset[j].v;
}

void room_tile(const Game *g, const Room *rm, int k, RoomTile *rt)
{
    G = (Game *)g;
    uint32_t t = rd32(&rm->tile_list[k]);
    rt->x = i32(t); rt->y = i32(t + 4); rt->bg = i32(t + 8);
    rt->sx = i32(t + 12); rt->sy = i32(t + 16); rt->w = i32(t + 20);
    rt->h = i32(t + 24); rt->depth = i32(t + 28); rt->id = i32(t + 32);
    rt->scx = f32(t + 36); rt->scy = f32(t + 40); rt->color = u32(t + 44);
}

int game_find_room(const Game *g, const char *name)
{
    for (int i = 0; i < g->nrooms; i++)
        if (!strcmp(g->rooms[i].name, name)) return i;
    return -1;
}

typedef struct { uint32_t at; int32_t idx; } Ref;
static int ref_cmp(const void *a, const void *b)
{
    uint32_t x = ((const Ref *)a)->at, y = ((const Ref *)b)->at;
    return x < y ? -1 : x > y;
}

/* VARI/FUNC entries: name, occurrences, first address; each referencing
   instruction's operand holds the distance to the next one in its low 24
   bits. FUNC references are stored with bit 30 set.
   Bytecode 14: both are bare arrays of 12-byte entries. Bytecode 15: VARI
   has a 12-byte header and 20-byte entries (name, instance type, id, occ,
   first); FUNC starts with its count and is followed by the code locals. */
typedef struct { size_t off; int n, stride, occ; } RefTable;
static RefTable ref_table(const Game *g, const char *tag)
{
    Chunk c = find(tag);
    if (g->bytecode < 15) return (RefTable){ c.off, (int)(c.size / 12), 12, 4 };
    if (!strcmp(tag, "VARI"))
        return (RefTable){ c.off + 12, c.size >= 12 ? (int)((c.size - 12) / 20) : 0, 20, 12 };
    return (RefTable){ c.off + 4, c.size >= 4 ? (int)u32(c.off) : 0, 12, 4 };
}

static int load_refs(const Game *g, const char *tag, Ref *refs, int nref, uint32_t flag)
{
    RefTable t = ref_table(g, tag);
    if (g->refs_inline) return nref;             /* no chains to walk */
    for (int k = 0; k < t.n; k++) {
        size_t e = t.off + (size_t)t.stride * k;
        uint32_t occ = u32(e + t.occ), addr = u32(e + t.occ + 4);
        for (uint32_t j = 0; j < occ; j++) {
            refs[nref].at = addr;
            refs[nref].idx = (int32_t)(k | flag);
            nref++;
            addr += u32(addr + 4) & 0x00FFFFFF;
        }
    }
    return nref;
}

#ifndef GMR_CONSOLE
/* the PC: map the file read-only, as the console reads it in place from
   flash -- a write into the game data faults instead of passing unnoticed */
int game_load(Game *g, const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) { perror(path); return -1; }
    struct stat st;
    if (fstat(fd, &st) < 0 || st.st_size < 16) { close(fd); fprintf(stderr, "%s: too small\n", path); return -1; }
    void *m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (m == MAP_FAILED) { perror("mmap"); return -1; }
    return game_load_mem(g, m, (size_t)st.st_size);
}
#endif

int game_load_mem(Game *g, const uint8_t *data, size_t size)
{
    memset(g, 0, sizeof *g);
    G = (Game *)g;
    nchunk = 0;
    g->d = data;
    g->size = size;
    if (memcmp(g->d, "FORM", 4)) { fprintf(stderr, "not a data.win\n"); return -1; }
    for (size_t o = 8; o + 8 <= g->size && nchunk < 32; ) {
        memcpy(chunk_tag[nchunk], g->d + o, 4);
        chunk[nchunk].off = o + 8;
        chunk[nchunk].size = u32(o + 4);
        o += 8 + chunk[nchunk].size;
        nchunk++;
    }
    size_t gen = find("GEN8").off;
    g->bytecode = g->d[gen + 1];
    if (g->bytecode < 14 || g->bytecode > 16) {
        fprintf(stderr, "bytecode version %d, this runner reads 14 to 16\n", g->bytecode);
        return -1;
    }
    memset(g->op14, 0xFE, sizeof g->op14);       /* 0xFE: unknown opcode */
    if (g->bytecode == 14) {
        for (int i = 0; i < 256; i++) g->op14[i] = (uint8_t)i;
        g->op14[0xFD] = 0xFE;                    /* 0xFD is bytecode 15's cmp, below */
    } else {
        static const uint8_t map15[][2] = {
            {0x07, 0x03}, {0x08, 0x04}, {0x09, 0x05}, {0x0A, 0x06},  /* conv mul div rem */
            {0x0B, 0x07}, {0x0C, 0x08}, {0x0D, 0x09}, {0x0E, 0x0A},  /* mod add sub and */
            {0x0F, 0x0B}, {0x10, 0x0C}, {0x11, 0x0D}, {0x12, 0x0E},  /* or xor neg not */
            {0x13, 0x0F}, {0x14, 0x10}, {0x15, 0xFD},                /* shl shr cmp */
            {0x45, 0x41}, {0x86, 0x82}, {0x9C, 0x9D}, {0x9D, 0x9E},  /* pop dup ret exit */
            {0x9E, 0x9F}, {0xB6, 0xB7}, {0xB7, 0xB8}, {0xB8, 0xB9},  /* popz b bt bf */
            {0xBA, 0xBB}, {0xBB, 0xBC},                              /* pushenv popenv */
            {0xC0, 0xC0}, {0xC1, 0xC0}, {0xC2, 0xC0}, {0xC3, 0xC0},  /* push loc glb bltn */
            {0x84, 0xC4}, {0xD9, 0xDA}, {0xFF, 0xFF},                /* pushi call break */
            /* pushi is 0xC4, its own handler in vm_run (no type switch) */
        };
        for (size_t i = 0; i < sizeof map15 / sizeof map15[0]; i++)
            g->op14[map15[i][0]] = map15[i][1];
    }
    g->name = cstr(u32(gen + 0x28));
    g->win_w = (int)u32(gen + 0x3C);
    g->win_h = (int)u32(gen + 0x40);

    uint32_t *p;
    g->nstrings = chunk_list("STRG", &p);
    g->string_list = p;               /* resolved on use: 4 bytes a string saved */

    ntpag_ptrs = g->ntpag = chunk_list("TPAG", &tpag_ptrs);
    /* the entries are 22 bytes of u16, the struct's layout, and follow one
       another (every GMS1 file seen): used where they are, in flash on the
       console (51 KB of RAM for Spelunky), else copied */
    bool inplace = g->ntpag > 0;
    uint32_t first = 0;
    for (int i = 0; i < g->ntpag && inplace; i++) {
        uint32_t v; memcpy(&v, &tpag_ptrs[i], 4);
        if (i == 0) first = v;
        inplace = v == first + (uint32_t)i * sizeof(Tpag) && v % 2 == 0;
    }
    if (inplace) g->tpags = (const Tpag *)(const void *)(g->d + first);
    else {
        Tpag *t = calloc(g->ntpag > 0 ? (size_t)g->ntpag : 1, sizeof(Tpag));
        for (int i = 0; i < g->ntpag; i++) {
            uint32_t v; memcpy(&v, &tpag_ptrs[i], 4);
            memcpy(&t[i], g->d + v, sizeof(Tpag));
        }
        g->tpags = t;
    }

    g->ntex = chunk_list("TXTR", &p);
    g->tex_png = calloc(g->ntex, sizeof(void *));
    g->tex_png_len = calloc(g->ntex, sizeof(uint32_t));
    for (int i = 0; i < g->ntex; i++) {
        uint32_t v; memcpy(&v, &p[i], 4);
        uint32_t png = u32(v + 4);
        g->tex_png[i] = g->d + png;
        /* the PNG runs to the next entry's, or the chunk end */
        uint32_t end = (uint32_t)(find("TXTR").off + find("TXTR").size);
        if (i + 1 < g->ntex) { uint32_t nx; memcpy(&nx, &p[i + 1], 4); end = u32(nx + 4); }
        g->tex_png_len[i] = end - png;
    }

    g->nsprites = chunk_list("SPRT", &p);
    g->sprites = calloc(g->nsprites, sizeof(Sprite));
    for (int i = 0; i < g->nsprites; i++) {
        uint32_t s; memcpy(&s, &p[i], 4);
        Sprite *sp = &g->sprites[i];
        sp->name = cstr(u32(s));
        int32_t f16[8] = { i32(s + 4), i32(s + 8), i32(s + 12), i32(s + 16),
                           i32(s + 20), i32(s + 24), i32(s + 48), i32(s + 52) };
        size_t o = s + 56;
        uint32_t nfr = u32(o), nmk = u32(o + 4 + 4 * (size_t)nfr);
        bool fits = nfr <= 0xFFFF && nmk <= 0xFFFF;
        for (int k = 0; k < 8; k++) fits = fits && f16[k] >= INT16_MIN && f16[k] <= INT16_MAX;
        if (!fits) { fprintf(stderr, "sprite %s: a size or count past 16 bits\n", sp->name); return -1; }
        sp->w = (int16_t)f16[0]; sp->h = (int16_t)f16[1];
        sp->bl = (int16_t)f16[2]; sp->br = (int16_t)f16[3];
        sp->bb = (int16_t)f16[4]; sp->bt = (int16_t)f16[5];
        sp->ox = (int16_t)f16[6]; sp->oy = (int16_t)f16[7];
        sp->nframes = (uint16_t)nfr;
        /* the file's list serves as it is when each offset is an entry in
           place (texture entries not copied): two allocations a sprite saved */
        bool inplace = true;
        for (int k = 0; k < sp->nframes && inplace; k++) {
            uint32_t v = u32(o + 4 + 4 * k);
            inplace = tpag_at(v) == (const Tpag *)(const void *)(g->d + v);
        }
        if (inplace) sp->frame_offs = (const uint32_t *)(const void *)(g->d + o + 4);
        else {
            const Tpag **fr = calloc(sp->nframes ? sp->nframes : 1, sizeof(Tpag *));
            for (int k = 0; k < sp->nframes; k++) fr[k] = tpag_at(u32(o + 4 + 4 * k));
            sp->frames = fr;
        }
        o += 4 + 4 * sp->nframes;
        sp->nmasks = (uint16_t)nmk;
        o += 4;
        sp->mask0 = g->d + o;
    }

    g->nbgs = chunk_list("BGND", &p);
    g->bgs = calloc(g->nbgs, sizeof(Background));
    for (int i = 0; i < g->nbgs; i++) {
        uint32_t b; memcpy(&b, &p[i], 4);
        g->bgs[i].name = cstr(u32(b));
        g->bgs[i].tpag = tpag_at(u32(b + 16));
    }

    /* FONT: name, display name, size, bold, italic, first u16, charset u8,
       aa u8, last u32, tpag, scale x, scale y, then a pointer list of
       16-byte glyphs. Line height: the tallest glyph. */
    g->nfonts = chunk_list("FONT", &p);
    g->fonts = calloc(g->nfonts ? g->nfonts : 1, sizeof(GameFont));
    for (int i = 0; i < g->nfonts; i++) {
        uint32_t f; memcpy(&f, &p[i], 4);
        GameFont *gf = &g->fonts[i];
        gf->name = cstr(u32(f));
        gf->size = (int)u32(f + 8);
        gf->tpag = tpag_at(u32(f + 28));
        gf->sx = f32(f + 32);
        gf->sy = f32(f + 36);
        if (!(gf->sx > 0 && gf->sx < 64)) gf->sx = 1;    /* older files: no scale */
        if (!(gf->sy > 0 && gf->sy < 64)) gf->sy = 1;
        uint32_t ng = u32(f + 40);
        for (uint32_t k = 0; k < ng; k++) {
            const uint8_t *gl = g->d + u32(f + 44 + 4 * k);
            uint16_t c, gh;
            memcpy(&c, gl, 2);
            memcpy(&gh, gl + 8, 2);
            if (c < 256) gf->glyph[c] = gl;
            if (gh > gf->line_h) gf->line_h = gh;
        }
    }

    g->nobjects = chunk_list("OBJT", &p);
    g->objects = calloc(g->nobjects > 0 ? (size_t)g->nobjects : 1, sizeof(Object));
    /* two passes over the events: count them, then fill one block (one
       allocation instead of one per object and type, 5,500 for Spelunky) */
    size_t nevents = 0;
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            g->events = calloc(nevents ? nevents : 1, sizeof(Event));
            nevents = 0;
        }
        for (int i = 0; i < g->nobjects; i++) {
            uint32_t ob; memcpy(&ob, &p[i], 4);
            Object *o = &g->objects[i];
            int vcount = i32(ob + 32 + 32);
            size_t ev = ob + 32 + 48 + 8 * (vcount > 0 ? vcount : 0);
            uint32_t *types;
            int nt = plist(ev, &types);
            if (pass == 1) {
                o->name = cstr(u32(ob));
                o->sprite = i32(ob + 4); o->visible = u32(ob + 8) != 0;
                o->solid = u32(ob + 12) != 0; o->depth = i32(ob + 16);
                o->persistent = u32(ob + 20) != 0; o->parent = i32(ob + 24);
                o->mask = i32(ob + 28);
                o->evs = g->events + nevents;
            }
            size_t base = nevents;
            for (int t = 0; t < EV_NTYPES; t++) {
                if (pass == 1) o->evo[t] = (uint16_t)(nevents - base);
                if (t >= nt) continue;
                uint32_t tp; memcpy(&tp, &types[t], 4);
                uint32_t *subs;
                int ns = plist(tp, &subs);
                for (int s = 0; s < ns; s++, nevents++) {
                    if (pass == 0) continue;
                    Event *e = &g->events[nevents];
                    uint32_t sp; memcpy(&sp, &subs[s], 4);
                    e->sub = (int)u32(sp);
                    e->code = -1;
                    uint32_t *acts;
                    int na = plist(sp + 4, &acts);
                    if (na > 0) {
                        uint32_t ap; memcpy(&ap, &acts[0], 4);
                        e->code = i32(ap + 32);
                    }
                }
            }
            if (pass == 1) o->evo[EV_NTYPES] = (uint16_t)(nevents - base);
        }
    }

    g->nrooms = chunk_list("ROOM", &p);
    g->rooms = calloc(g->nrooms, sizeof(Room));
    for (int i = 0; i < g->nrooms; i++) {
        uint32_t r; memcpy(&r, &p[i], 4);
        Room *rm = &g->rooms[i];
        rm->name = cstr(u32(r)); rm->caption = cstr(u32(r + 4));
        rm->w = (int)u32(r + 8); rm->h = (int)u32(r + 12);
        rm->speed = (int)u32(r + 16); rm->persistent = (int)u32(r + 20);
        rm->bgcolor = u32(r + 24); rm->draw_bgcolor = (int)u32(r + 28);
        rm->code = i32(r + 32); rm->flags = (int)u32(r + 36);
        uint32_t *l;
        rm->nbg = plist(u32(r + 40), &l);
        rm->bg_list = l;
        rm->nview = plist(u32(r + 44), &l);
        rm->view_list = l;
        rm->ninst = plist(u32(r + 48), &l);
        rm->inst_list = l;
        for (int k = 0; k < rm->ninst; k++) {
            uint32_t q; memcpy(&q, &l[k], 4);
            if ((int)u32(q + 12) > g->max_inst_id) g->max_inst_id = (int)u32(q + 12);
        }
        rm->ntiles = plist(u32(r + 52), &l);
        rm->tile_list = l;
    }

    g->npaths = chunk_list("PATH", &p);
    g->paths = calloc(g->npaths ? g->npaths : 1, sizeof(Path));
    for (int i = 0; i < g->npaths; i++) {
        uint32_t q; memcpy(&q, &p[i], 4);
        Path *pa = &g->paths[i];
        pa->name = cstr(u32(q));
        pa->smooth = (int)u32(q + 4); pa->closed = (int)u32(q + 8);
        pa->precision = (int)u32(q + 12);
        pa->n = (int)u32(q + 16);
        pa->pt = (PathPt *)(g->d + q + 20);
        double len = 0;
        for (int k = 1; k < pa->n + (pa->closed ? 1 : 0); k++) {
            PathPt a, b;
            memcpy(&a, &pa->pt[(k - 1) % pa->n], sizeof a);
            memcpy(&b, &pa->pt[k % pa->n], sizeof b);
            double dx = b.x - a.x, dy = b.y - a.y;
            len += __builtin_sqrt(dx * dx + dy * dy);
        }
        pa->length = len;
    }

    g->ncodes = chunk_list("CODE", &p);
    g->code_list = p;                            /* read with game_code() */
    /* the VM reads its words as words (ld32): a code entry off a word
       boundary would fault on the console -- none has been seen */
    if ((uintptr_t)g->d & 3 || (uintptr_t)g->code_list & 3) {
        fprintf(stderr, "the file is not word-aligned in memory\n");
        return -1;
    }
    for (int k = 0; k < g->ncodes; k++)
        if ((uintptr_t)game_code(g, k).ins & 3) {
            fprintf(stderr, "code entry %d is not word-aligned\n", k);
            return -1;
        }

    g->ntimelines = chunk_list("TMLN", &p);
    g->timelines = calloc(g->ntimelines ? g->ntimelines : 1, sizeof *g->timelines);
    for (int i = 0; i < g->ntimelines; i++) {
        /* name, moment count, then (step, pointer to the moment's action
           list) for each; an action's code entry is at +32, as an event's */
        uint32_t t; memcpy(&t, &p[i], 4);
        struct Timeline *tl = &g->timelines[i];
        int n = (int)u32(t + 4);
        tl->step = calloc(n > 0 ? (size_t)n : 1, sizeof(int));
        tl->code = calloc(n > 0 ? (size_t)n : 1, sizeof(int));
        for (int k = 0; k < n; k++) {
            tl->step[k] = i32(t + 8 + 8 * k);
            tl->code[k] = -1;
            uint32_t *acts;
            if (plist(u32(t + 12 + 8 * k), &acts) > 0) {
                uint32_t ap; memcpy(&ap, &acts[0], 4);
                tl->code[k] = i32(ap + 32);
            }
        }
        tl->n = n;
    }

    g->nscripts = chunk_list("SCPT", &p);
    g->script_names = calloc(g->nscripts ? g->nscripts : 1, sizeof(char *));
    g->script_code = calloc(g->nscripts ? g->nscripts : 1, sizeof(int));
    for (int i = 0; i < g->nscripts; i++) {
        uint32_t s; memcpy(&s, &p[i], 4);
        g->script_names[i] = cstr(u32(s));
        g->script_code[i] = i32(s + 4);
        /* The GameMaker Server extension (an online service, gone) fills
           four 32,000-value tables for its anti-cheat at start-up -- 1 MB the
           console has not got -- that only its own value encryption reads,
           which needs the server. Pentasma, Choky Suppression and Rolling
           Bird carry it; with it, they stop out of memory before a frame. */
        if (!strcmp(g->script_names[i], "gms_protect_init")) g->script_code[i] = -1;
    }

    /* IMG8: a pack's images (tools/pack.py documents the layout) */
    Chunk ci = find("IMG8");
    if (ci.size) {
        g->packed = true;
        g->nimg = (int)u32(ci.off);
        g->img8_nt = (int)u32(ci.off + 4);
        g->img8 = g->d + ci.off;                 /* its tables are read in place */
    }

    Chunk cs = find("SNDA");
    if (cs.size) {
        g->naudio = (int)u32(cs.off);
        g->audio = calloc(g->naudio ? g->naudio : 1, sizeof(void *));
        g->audio_len = calloc(g->naudio ? g->naudio : 1, sizeof(uint32_t));
        g->audio_codec = calloc(g->naudio ? g->naudio : 1, 1);
        g->audio_rate = calloc(g->naudio ? g->naudio : 1, sizeof(uint32_t));
        g->audio_frames = calloc(g->naudio ? g->naudio : 1, sizeof(uint32_t));
        for (int k = 0; k < g->naudio; k++) {
            size_t e = cs.off + u32(cs.off + 4 + 4 * k);
            uint16_t codec; memcpy(&codec, g->d + e, 2);
            g->audio_codec[k] = (uint8_t)codec;
            g->audio_rate[k] = u32(e + 4);
            g->audio_frames[k] = u32(e + 8);
            g->audio_len[k] = u32(e + 12);
            g->audio[k] = g->d + e + 16;
        }
    } else {
    g->naudio = chunk_list("AUDO", &p);
    g->audio = calloc(g->naudio ? g->naudio : 1, sizeof(void *));
    g->audio_len = calloc(g->naudio ? g->naudio : 1, sizeof(uint32_t));
    for (int i = 0; i < g->naudio; i++) {
        uint32_t a; memcpy(&a, &p[i], 4);
        g->audio_len[i] = u32(a);
        g->audio[i] = g->d + a + 4;
    }
    g->audio_codec = calloc(g->naudio ? g->naudio : 1, 1);
    }
    g->nsounds = chunk_list("SOND", &p);
    g->sounds = calloc(g->nsounds ? g->nsounds : 1, sizeof(Sound));
    for (int i = 0; i < g->nsounds; i++) {
        uint32_t s; memcpy(&s, &p[i], 4);
        Sound *so = &g->sounds[i];
        so->name = cstr(u32(s));
        so->audio = i32(s + 32);
        so->volume = f32(s + 20);
        if (so->audio >= 0 && so->audio < g->naudio) {
            const uint8_t *a = g->audio[so->audio];
            uint32_t n = g->audio_len[so->audio];
            if (g->audio_codec[so->audio] == 1)
                so->seconds = g->audio_rate[so->audio]
                    ? (double)g->audio_frames[so->audio] / g->audio_rate[so->audio] : 0;
            else
                so->seconds = !memcmp(a, "RIFF", 4) ? wav_seconds(a, n)
                            : !memcmp(a, "OggS", 4) ? ogg_seconds(a, n) : 0;
        }
    }

    /* references: count first, then fill and sort by address */
    Chunk inc = find("INCL");
    g->incl = inc.size >= 4 ? g->d + inc.off : NULL;
    g->incl_size = inc.size;
    Chunk pk = find("PACK");
    g->refs_inline = pk.size >= 8 && u32(pk.off) == 1 && (u32(pk.off + 4) & 1);
    RefTable tv = ref_table(g, "VARI"), tf = ref_table(g, "FUNC");
    int total = 0;
    if (!g->refs_inline) {
        for (int k = 0; k < tv.n; k++) total += (int)u32(tv.off + (size_t)tv.stride * k + tv.occ);
        for (int k = 0; k < tf.n; k++) total += (int)u32(tf.off + (size_t)tf.stride * k + tf.occ);
    }
    Ref *refs = calloc(total ? total : 1, sizeof(Ref));
    int nr = load_refs(g, "VARI", refs, 0, 0);
    g->nvars = tv.n;
    g->vari_tab = g->d + tv.off;
    g->vari_stride = tv.stride;
    nr = load_refs(g, "FUNC", refs, nr, 0x40000000u);
    g->nfuncs = tf.n;
    g->func_tab = g->d + tf.off;
    g->func_stride = tf.stride;
    g->func_script = calloc(tf.n > 0 ? (size_t)tf.n : 1, sizeof(int));
    for (int k = 0; k < tf.n; k++) {
        g->func_script[k] = -1;
        for (int s = 0; s < g->nscripts; s++)
            if (!strcmp(game_func_name(g, k), g->script_names[s])) { g->func_script[k] = s; break; }
    }
    qsort(refs, nr, sizeof(Ref), ref_cmp);
    g->nrefs = nr;
    g->ref_at = calloc(nr ? nr : 1, sizeof(uint32_t));
    g->ref_idx = calloc(nr ? nr : 1, sizeof(int32_t));
    for (int i = 0; i < nr; i++) { g->ref_at[i] = refs[i].at; g->ref_idx[i] = refs[i].idx; }
    free(refs);
    return 0;
}

/* INCL: u32 n, then n entries of u32 name (offset of a NUL-ended path from
   the chunk's start), u32 kind (INCL_RAW, INCL_IMG8), u32 offset, u32 size */
/* GameMaker's files were Windows files: case and slash direction do not count */
static bool incl_name_eq(const char *a, const char *b)
{
    for (;; a++, b++) {
        int x = *a == '\\' ? '/' : tolower((unsigned char)*a);
        int y = *b == '\\' ? '/' : tolower((unsigned char)*b);
        if (x != y) return false;
        if (!x) return true;
    }
}

const uint8_t *game_incl(const Game *g, const char *rel, int *kind, uint32_t *size)
{
    if (!g || !g->incl) return NULL;
    uint32_t n;
    memcpy(&n, g->incl, 4);
    for (uint32_t k = 0; k < n && 4 + 16 * (k + 1) <= g->incl_size; k++) {
        uint32_t e[4];
        memcpy(e, g->incl + 4 + 16 * k, 16);
        if (e[0] >= g->incl_size || e[2] + e[3] > g->incl_size) continue;
        if (!incl_name_eq((const char *)g->incl + e[0], rel)) continue;
        *kind = (int)e[1];
        *size = e[3];
        return g->incl + e[2];
    }
    return NULL;
}

/* ------------------------------------------------------------ rebase */

void game_rebase(Game *g, const uint8_t *data)
{
    if (!data || data == g->d) return;
    Rebase r = { g->d, g->d + g->size, data - g->d };
    REBASE(&r, g->d);
    REBASE(&r, g->name);
    REBASE(&r, g->string_list);
    REBASE(&r, g->tpags);
    REBASE(&r, tpag_ptrs);
    for (int i = 0; i < g->ntex; i++) REBASE(&r, g->tex_png[i]);
    for (int i = 0; i < g->nsprites; i++) {
        Sprite *s = &g->sprites[i];
        REBASE(&r, s->name);
        REBASE(&r, s->frame_offs);
        REBASE(&r, s->mask0);
        if (s->frames)
            for (int k = 0; k < s->nframes; k++) REBASE(&r, s->frames[k]);
    }
    for (int i = 0; i < g->nbgs; i++) {
        REBASE(&r, g->bgs[i].name);
        REBASE(&r, g->bgs[i].tpag);
    }
    for (int i = 0; i < g->nfonts; i++) {
        GameFont *f = &g->fonts[i];
        REBASE(&r, f->name);
        REBASE(&r, f->tpag);
        for (int c = 0; c < 256; c++) REBASE(&r, f->glyph[c]);
    }
    for (int i = 0; i < g->nobjects; i++) REBASE(&r, g->objects[i].name);
    for (int i = 0; i < g->nrooms; i++) {
        Room *rm = &g->rooms[i];
        REBASE(&r, rm->name);
        REBASE(&r, rm->caption);
        REBASE(&r, rm->inst_list);
        REBASE(&r, rm->tile_list);
        REBASE(&r, rm->bg_list);
        REBASE(&r, rm->view_list);
    }
    for (int i = 0; i < g->npaths; i++) {
        REBASE(&r, g->paths[i].name);
        REBASE(&r, g->paths[i].pt);       /* the file's own points, read in place */
    }
    REBASE(&r, g->code_list);
    for (int i = 0; i < g->nscripts; i++) REBASE(&r, g->script_names[i]);
    for (int i = 0; i < g->nsounds; i++) REBASE(&r, g->sounds[i].name);
    for (int i = 0; i < g->naudio; i++) REBASE(&r, g->audio[i]);
    REBASE(&r, g->img8);
    REBASE(&r, g->vari_tab);
    REBASE(&r, g->func_tab);
    REBASE(&r, g->incl);
    vm_rebase(&r);
    audio_rebase(&r);
    draw_rebase(&r);
}
