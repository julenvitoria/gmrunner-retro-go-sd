/* Software renderer into an RGBA framebuffer of the first view's size (the
 * game's own resolution, not the window's).
 *
 * The PC prototype decodes the game's texture pages with stb_image and keeps
 * them whole; a pack (tools/pack.py) gives 8-bit images instead, read in
 * place. Surfaces and sprites made at run time are RGBA "dynamic pages".
 * Pixels are packed R | G<<8 | B<<16 | A<<24, the byte order stb uses.
 */
#include "gm.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef GMR_CONSOLE                  /* the console reads packs only */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "../third_party/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image_write.h"
#endif

double draw_ox, draw_oy;
#ifdef GMR_CONSOLE
int draw_rgb565 = 1;
#else
int draw_rgb565;
#endif
static uint16_t *ext_fb16;
static int ext_stride;

/* A frame the platform will not show (the console's frame skip): the
   game's Draw events still run -- games keep state there -- but nothing is
   written to the framebuffer. Drawing into a surface goes on as ever: it
   may be read later. */
bool draw_skip;
static inline bool skipping(void) { return draw_skip && R->tgt_surface < 0; }
bool draw_skipping(void) { return skipping(); }

/* Draw into px from now on (the console: the LCD's back buffer, a different
   one every frame); before runtime_init, draw_init takes it instead of
   allocating one. */
/* > 0 while an allocation may fail because its caller copes: the console's
   heap stops the game on any other refusal (port/gmr_heap.c) */
volatile int gmr_heap_soft;

void draw_set_fb16(uint16_t *px, int stride)
{
    ext_fb16 = px;
    ext_stride = stride;
    if (R && R->fb16 && px) {
        bool on_fb = R->tgt16 == R->fb16;
        R->fb16 = px;
        R->fb16_stride = stride;
        if (on_fb) R->tgt16 = px;
    }
}

void draw_target_fb(void)
{
    R->tgt = R->fb;
    R->tgt16 = R->fb16;
    R->tgt_w = R->scr_w; R->tgt_h = R->scr_h; R->tgt_surface = -1;
    if (R->vp_on && R->fb16) {
        R->tgt16 = R->fb16 + R->vp_y * R->fb16_stride + R->vp_x;
        R->tgt_w = R->vp_w; R->tgt_h = R->vp_h;
    }
}

static inline uint16_t to565(int r, int g, int b)
{
    return (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
}

/* A game larger than the panel is drawn scaled down to fit, as one scale
   applied where room coordinates become framebuffer pixels -- in
   draw_part_rot and draw_rect, everything else draws through them -- and
   only on the framebuffer: a surface keeps its own pixels. The game sees
   its own resolution all along. */
int draw_fit_w, draw_fit_h;

COLD double draw_fit(int w, int h, int *sw, int *sh)
{
    double s = 1;
    if (draw_fit_w > 0 && draw_fit_h > 0 && w > 0 && h > 0 && (w > draw_fit_w || h > draw_fit_h)) {
        double a = (double)draw_fit_w / w, b = (double)draw_fit_h / h;
        s = a < b ? a : b;
    }
    *sw = s == 1 ? w : (int)floor(w * s + 1e-9);
    *sh = s == 1 ? h : (int)floor(h * s + 1e-9);
    if (*sw < 1) *sw = 1;
    if (*sh < 1) *sh = 1;
    return s;
}

double draw_cur_scale(void) { return R->tgt_surface < 0 ? R->sc : 1; }

COLD void draw_init(void)
{
    Game *g = R->g;
    R->sc = R->sc_base = draw_fit(R->fb_w, R->fb_h, &R->scr_w, &R->scr_h);
    if (draw_rgb565) {
        R->fb16 = ext_fb16 ? ext_fb16 : calloc((size_t)R->scr_w * R->scr_h, 2);
        R->fb16_stride = ext_fb16 ? ext_stride : R->scr_w;
    } else {
        R->fb = calloc((size_t)R->scr_w * R->scr_h, 4);
    }
    draw_target_fb();
    R->pages = calloc(g->ntex ? g->ntex : 1, sizeof(uint32_t *));
    R->page_w = calloc(g->ntex ? g->ntex : 1, sizeof(int));
    R->page_h = calloc(g->ntex ? g->ntex : 1, sizeof(int));
#ifndef GMR_CONSOLE
    for (int i = 0; i < g->ntex; i++) {
        int w, h, n;
        R->pages[i] = (uint32_t *)stbi_load_from_memory(g->tex_png[i],
                          (int)g->tex_png_len[i], &w, &h, &n, 4);
        R->page_w[i] = w;
        R->page_h[i] = h;
        if (!R->pages[i]) fprintf(stderr, "texture %d: %s\n", i, stbi_failure_reason());
    }
#endif
}

/* surface sizes that did not fit: asked for again, the surface is made
   without pixels (nopix) rather than lost again -- it exists, it is not a
   target and it is not drawn. Pac-Man ROM makes its
   800x704 noise whenever the surface is gone -- 563,200 draw_point calls,
   every frame on the console, at under a frame a second */
static int failed[8][2], nfailed;

int dyn_new(int w, int h, bool surface)
{
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return -1;
    int k = 0;
    while (k < R->ndyn && R->dyn[k].used) k++;          /* reuse a freed slot */
    if (k == R->ndyn) {
        if (k >= XIMG_PAGE - 1) return -1;
        R->dyn = realloc(R->dyn, sizeof(*R->dyn) * (size_t)(k + 1));
        R->ndyn++;
    }
    R->dyn[k].w = w;
    R->dyn[k].h = h;
    R->dyn[k].surface = surface;
    R->dyn[k].px = NULL;
    R->dyn[k].used = true;
    R->dyn[k].nopix = false;
    if (surface)
        for (int f = 0; f < nfailed; f++)
            if (failed[f][0] == w && failed[f][1] == h) R->dyn[k].nopix = true;
    if (!surface && !dyn_pixels(k)) { R->dyn[k].used = false; return -1; }
    return k;
}

uint32_t *dyn_pixels(int k)
{
    if (k < 0 || k >= R->ndyn || !R->dyn[k].used) return NULL;
    if (R->dyn[k].nopix) return NULL;
    if (!R->dyn[k].px) {                          /* a surface without pixels is not drawn */
        gmr_heap_soft++;
        R->dyn[k].px = calloc((size_t)R->dyn[k].w * R->dyn[k].h, 4);
        gmr_heap_soft--;
        /* no room for it: the surface is lost, as GameMaker loses
           surfaces, and surface_exists says so -- a game that makes it
           again when it is gone (Biomass's lighting, asked for at
           1024x768 in its title room, which has no view) then makes it
           the size it needs later (the 160x144 view of its levels) */
        if (!R->dyn[k].px && R->dyn[k].surface) {
            R->dyn[k].used = false;
            int f = 0;
            while (f < nfailed && !(failed[f][0] == R->dyn[k].w && failed[f][1] == R->dyn[k].h)) f++;
            if (f == nfailed && nfailed < 8) {
                failed[nfailed][0] = R->dyn[k].w;
                failed[nfailed][1] = R->dyn[k].h;
                nfailed++;
            }
        }
    }
    return R->dyn[k].px;
}

void dyn_free(int k)
{
    if (k < 0 || k >= R->ndyn) return;
    free(R->dyn[k].px);
    R->dyn[k].px = NULL;
    R->dyn[k].used = false;
}

/* n 32-bit words of vv from q on, two a 64-bit store where q allows (the
   console's SRAM bus is 64 bits: half the stores of a fill) */
static inline void fill_words(uint32_t *q, uint32_t vv, int n)
{
    if (n > 0 && ((uintptr_t)q & 4)) { *q++ = vv; n--; }
    uint64_t v2 = vv | (uint64_t)vv << 32;
    uint64_t *p = (uint64_t *)(void *)q;
    for (int k = 0; k < n >> 1; k++) p[k] = v2;
    if (n & 1) q[n - 1] = vv;
}

void draw_clear(uint32_t bgr)
{
    if (skipping()) return;
    if (R->tgt16) {
        uint16_t c = to565(bgr & 0xFF, (bgr >> 8) & 0xFF, (bgr >> 16) & 0xFF);
        uint32_t cc = c | (uint32_t)c << 16;
        for (int y = 0; y < R->tgt_h; y++) {
            uint16_t *d = &R->tgt16[y * R->fb16_stride];
            int x = 0, w = R->tgt_w;
            if (((uintptr_t)d & 2) && w > 0) d[x++] = c;     /* to a word boundary */
            fill_words((uint32_t *)(void *)&d[x], cc, (w - x) >> 1);
            x += (w - x) & ~1;
            if (x < w) d[x] = c;
        }
        return;
    }
    uint32_t c = (bgr & 0xFFFFFF) | 0xFF000000u, *d = R->tgt;
    for (int k = 0, n = R->tgt_w * R->tgt_h; k < n; k++) d[k] = c;
}

/* blend into an RGB565 pixel: the RGBA arithmetic on the pixel's channels
   widened to 8 bits */
/* a blend factor (bm_zero 1 .. bm_src_alpha_sat 11) for one channel, 0-255 */
static inline int bm_factor(int f, int s, int d, int sa, int da)
{
    switch (f) {
    case 2: return 255;
    case 3: return s;
    case 4: return 255 - s;
    case 5: return sa;
    case 6: return 255 - sa;
    case 7: return da;
    case 8: return 255 - da;
    case 9: return d;
    case 10: return 255 - d;
    case 11: return sa < 255 - da ? sa : 255 - da;
    default: return 0;
    }
}
/* blend mode 5: src * F_src + dst * F_dst, the factors R->bm_src / bm_dst.
   GameMaker 1.x's bm_subtract is (bm_zero, bm_inv_src_colour) -- the
   destination darkened by the source, not the source taken from it -- and
   bm_max (bm_src_alpha, bm_inv_src_colour) */
static __attribute__((noinline)) int bm_mix(int s, int d, int sa, int da)
{
    int v = (s * bm_factor(R->bm_src, s, d, sa, da) + d * bm_factor(R->bm_dst, s, d, sa, da)) / 255;
    return v > 255 ? 255 : v;
}
/* the factor modes out of line: rare, and inlined they made plot() and
   draw_rect() several KB each */
static __attribute__((noinline)) void mix_ext(int *dr, int *dg, int *db, int *da,
                                              int r, int g, int b, int a)
{
    int na = bm_mix(a, *da, a, *da);
    *dr = bm_mix(r, *dr, a, *da); *dg = bm_mix(g, *dg, a, *da); *db = bm_mix(b, *db, a, *da);
    *da = na;
}

/* blend into an RGB565 pixel: the RGBA arithmetic on the pixel's channels
   widened to 8 bits */
static inline void blend16(uint16_t *d, int r, int g, int b, int a, int mode)
{
    if (mode == 0 && a >= 255) { *d = to565(r, g, b); return; }
    int p = *d;
    int dr = (p >> 8 & 0xF8) | p >> 13, dg = (p >> 3 & 0xFC) | (p >> 9 & 3);
    int db = (p << 3 & 0xF8) | (p >> 2 & 7);
    if (mode == 1) {
        dr += r * a / 255; dg += g * a / 255; db += b * a / 255;
        if (dr > 255) dr = 255;
        if (dg > 255) dg = 255;
        if (db > 255) db = 255;
    } else if (mode == 5) {
        int da = 255;
        mix_ext(&dr, &dg, &db, &da, r, g, b, a);
    } else {
        dr += (r - dr) * a / 255;
        dg += (g - dg) * a / 255;
        db += (b - db) * a / 255;
    }
    *d = to565(dr, dg, db);
}

static inline void plot(int x, int y, uint32_t src, uint32_t tint, double alpha)
{
    if ((unsigned)x >= (unsigned)R->tgt_w || (unsigned)y >= (unsigned)R->tgt_h || skipping()) return;
    int a = (int)(((src >> 24) & 0xFF) * alpha);
    if (a <= 0) return;
    if (a > 255) a = 255;
    int r = src & 0xFF, g = (src >> 8) & 0xFF, b = (src >> 16) & 0xFF;
    if ((tint & 0xFFFFFF) != 0xFFFFFF) {
        r = r * (tint & 0xFF) / 255;
        g = g * ((tint >> 8) & 0xFF) / 255;
        b = b * ((tint >> 16) & 0xFF) / 255;
    }
    R->st_pixels++;
    if (R->tgt16) { blend16(&R->tgt16[y * R->fb16_stride + x], r, g, b, a, R->blend_mode); return; }
    uint32_t *d = &R->tgt[y * R->tgt_w + x];
    int dr = *d & 0xFF, dg = (*d >> 8) & 0xFF, db = (*d >> 16) & 0xFF;
    int da = (*d >> 24) & 0xFF;
    if (R->blend_mode == 1) {                    /* bm_add */
        dr += r * a / 255; dg += g * a / 255; db += b * a / 255;
        if (dr > 255) dr = 255;
        if (dg > 255) dg = 255;
        if (db > 255) db = 255;
    } else if (R->blend_mode == 5) {             /* factors: bm_subtract, bm_max, _ext */
        mix_ext(&dr, &dg, &db, &da, r, g, b, a);
    } else if (a >= 255) {
        *d = (uint32_t)r | g << 8 | b << 16 | 0xFF000000u;
        return;
    } else {
        dr += (r - dr) * a / 255;
        dg += (g - dg) * a / 255;
        db += (b - db) * a / 255;
        da += (255 - da) * a / 255;              /* surfaces keep coverage */
    }
    *d = (uint32_t)dr | dg << 8 | db << 16 | (uint32_t)(R->tgt == R->fb ? 255 : da) << 24;
}

/* plot() for a draw with no tint and normal blending, inside the target:
   the same arithmetic without the checks -- an opaque colour is stored as
   it is, a translucent one blended -- anything else is plot's */
static inline bool simple_draw(uint32_t tint, double alpha)
{
    return (tint & 0xFFFFFF) == 0xFFFFFF && R->blend_mode == 0;
}
/* ---- a pack's images (IMG8): 8-bit rows with an RGBA palette ---------- */

typedef struct {
    int w, h, npal, flags;
    const uint8_t *pal;              /* u32 RGBA entries */
    const uint8_t *rowofs, *rows;
    int x0, full;                    /* a window: columns [x0, x0 + w) of rows full wide */
} Img8;

static void img8_open(const uint8_t *p, Img8 *m)
{
    uint16_t hdr[4];
    memcpy(hdr, p, 8);
    m->w = hdr[0]; m->h = hdr[1]; m->npal = hdr[2]; m->flags = hdr[3];
    m->pal = p + 8;
    m->rowofs = m->pal + 4 * m->npal;
    m->rows = m->rowofs + 4 * m->h;
    m->x0 = 0;
    m->full = m->w;
}

/* narrow an opened image to columns [x0, x0 + w) (a strip's frame) */
static void img8_window(Img8 *m, int x0, int w)
{
    if (x0 < 0 || w <= 0 || x0 + w > m->full) return;
    m->x0 = x0;
    m->w = w;
}

/* a run's bytes: short runs (most of an image's: a pixel-art sprite's
   rows are runs of a few pixels) in a loop, long ones by the library.
   memset and memcpy called for every run were 20 to 44% of Frantic
   Dimension's, Chip 'n Dale's and Rolling Bird's time on the console. */
static inline void run_fill(uint8_t *d, int v, int n)
{
    if (n > 16) { memset(d, v, (size_t)n); return; }
    for (int k = 0; k < n; k++) d[k] = (uint8_t)v;
}
static inline void run_copy(uint8_t *d, const uint8_t *s, int n)
{
    if (n > 16) { memcpy(d, s, (size_t)n); return; }
    for (int k = 0; k < n; k++) d[k] = s[k];
}

/* decode row y into idx[0..w) (0 = transparent) */
static void img8_row_window(const Img8 *m, int y, uint8_t *idx);
static void img8_row(const Img8 *m, int y, uint8_t *idx)
{
    if (m->x0 || m->w != m->full) { img8_row_window(m, y, idx); return; }
    uint32_t o;
    o = rd32(m->rowofs + 4 * y);
    const uint8_t *r = m->rows + o;
    int x = 0;
    while (x < m->w) {
        uint8_t c = *r++;
        int n = (c & 0x7F) + 1;
        if (!(c & 0x80)) {                       /* skip */
            if (x + n > m->w) n = m->w - x;
            run_fill(idx + x, 0, n);
        } else if (!(c & 0x40)) {                /* literal */
            n = (c & 0x3F) + 1;
            if (x + n > m->w) n = m->w - x;
            run_copy(idx + x, r, n);
            r += (c & 0x3F) + 1;
        } else {                                 /* repeat */
            n = (c & 0x3F) + 1;
            if (x + n > m->w) n = m->w - x;
            run_fill(idx + x, *r++, n);
        }
        x += n;
    }
}

/* columns [c0, c1) of row y into idx[c0..c1) -- the tokens before them only
   read past, none after them read at all. A large image drawn smaller shows
   a part of each row: Chip 'n Dale draws its 2048-wide backgrounds at 0.4,
   320 columns of them, and decoding every row whole was over a third of
   its work on the PC. */
static void img8_row_part(const Img8 *m, int y, uint8_t *idx, int c0, int c1)
{
    if (c0 <= 0 && c1 >= m->w) { img8_row(m, y, idx); return; }
    const uint8_t *r = m->rows + rd32(m->rowofs + 4 * y);
    int a = m->x0 + c0, b = m->x0 + c1, x = 0;
    while (x < b && x < m->full) {
        uint8_t c = *r++;
        int n;
        if (!(c & 0x80)) {                       /* skip */
            n = (c & 0x7F) + 1;
            if (x + n > a) {
                int lo = x > a ? x : a, hi = x + n < b ? x + n : b;
                if (hi > lo) run_fill(idx + lo - m->x0, 0, hi - lo);
            }
        } else if (!(c & 0x40)) {                /* literal */
            n = (c & 0x3F) + 1;
            if (x + n > a) {
                int lo = x > a ? x : a, hi = x + n < b ? x + n : b;
                if (hi > lo) run_copy(idx + lo - m->x0, r + (lo - x), hi - lo);
            }
            r += n;
        } else {                                 /* repeat */
            n = (c & 0x3F) + 1;
            if (x + n > a) {
                int lo = x > a ? x : a, hi = x + n < b ? x + n : b;
                if (hi > lo) run_fill(idx + lo - m->x0, *r, hi - lo);
            }
            r++;
        }
        x += n;
    }
}

/* img8_row for a window: the full row's tokens, the window's columns kept */
static void img8_row_window(const Img8 *m, int y, uint8_t *idx)
{
    uint32_t o;
    o = rd32(m->rowofs + 4 * y);
    const uint8_t *r = m->rows + o;
    int x = 0, a = m->x0, b = m->x0 + m->w;
    while (x < b && x < m->full) {
        uint8_t c = *r++;
        int n;
        const uint8_t *lit = NULL;
        int rep = 0;
        if (!(c & 0x80)) n = (c & 0x7F) + 1;
        else if (!(c & 0x40)) { n = (c & 0x3F) + 1; lit = r; r += n; }
        else { n = (c & 0x3F) + 1; rep = *r++; }
        int lo = x > a ? x : a, hi = x + n < b ? x + n : b;
        for (int k = lo; k < hi; k++) idx[k - a] = lit ? lit[k - x] : (uint8_t)rep;
        x += n;
    }
    for (int k = x > a ? x - a : 0; k < m->w; k++) idx[k] = 0;   /* a short row: transparent */
}

/* the index a whole row repeats -- its tokens all repeats of one value --
   or -1 (a window, a skip, a literal, two values) */
static int img8_row_rep(const Img8 *m, int y)
{
    if (m->x0 || m->w != m->full) return -1;
    uint32_t o;
    o = rd32(m->rowofs + 4 * y);
    const uint8_t *r = m->rows + o;
    int x = 0, v = -1;
    while (x < m->w) {
        uint8_t c = *r++;
        if ((c & 0xC0) != 0xC0) return -1;
        if (v >= 0 && *r != v) return -1;
        v = *r++;
        x += (c & 0x3F) + 1;
    }
    return v;
}

/* An image file as RGBA pixels (sprite_add); the console build has no
   decoder: its packs would carry such files converted */
uint32_t *draw_load_image(const char *path, int *w, int *h)
{
#ifndef GMR_CONSOLE
    size_t n;
    uint8_t *f = files_read(path, &n);
    if (!f) return NULL;
    int ch;
    uint32_t *px = (uint32_t *)stbi_load_from_memory(f, (int)n, w, h, &ch, 4);
    free(f);
    return px;
#else
    (void)path; (void)w; (void)h;
    return NULL;
#endif
}

/* ---- sampling one texture entry, in its full-bounds coordinates ------- */

typedef struct {
    const Tpag *t;
    const uint32_t *pg; int pw;      /* RGBA: a texture page or a dynamic page */
    bool img8; Img8 m; int row; uint8_t idx[4096 + 1];   /* + a transparent 0 past the row */
} Src;

static bool src_open(Src *s, const Tpag *t)
{
    s->t = t;
    s->img8 = false;
    if (t->page & DYN_PAGE) {
        int k = t->page & 0x7FFF;
        if (k >= R->ndyn || !R->dyn[k].px) return false;   /* never drawn into */
        s->pg = R->dyn[k].px;
        s->pw = R->dyn[k].w;
        return true;
    }
    if ((t->page & 0xC000) == XIMG_PAGE) {
        int k = t->page & 0x3FFF;
        if (k >= R->nximg) return false;
        img8_open(R->ximg[k], &s->m);
        if (t->sx || t->bw < s->m.w) img8_window(&s->m, t->sx, t->bw);   /* a strip's frame */
        if (s->m.w > (int)sizeof s->idx - 1) return false;
        s->img8 = true;
        s->row = -1;
        return true;
    }
    if (R->g->packed) {
        int k = (int)(t - R->g->tpags);
        const uint8_t *im = k < R->g->ntpag ? game_tpag_img(R->g, k) : NULL;
        if (!im) return false;
        img8_open(im, &s->m);
        if (s->m.w > (int)sizeof s->idx - 1) return false;
        s->img8 = true;
        s->row = -1;
        return true;
    }
    if (t->page >= R->g->ntex || !R->pages[t->page]) return false;
    s->pg = R->pages[t->page];
    s->pw = R->page_w[t->page];
    return true;
}

/* texel at bounds position (bx, by); false where nothing is stored */
static inline bool src_texel(Src *s, int bx, int by, uint32_t *c)
{
    const Tpag *t = s->t;
    int tx = bx - t->tx, ty = by - t->ty;
    if (tx < 0 || ty < 0 || tx >= t->tw || ty >= t->th) return false;
    if (s->img8) {
        if (tx >= s->m.w || ty >= s->m.h) return false;
        if (ty != s->row) { img8_row(&s->m, ty, s->idx); s->row = ty; }
        if (!s->idx[tx]) return false;
        memcpy(c, s->m.pal + 4 * s->idx[tx], 4);
        return true;
    }
    *c = s->pg[(t->sy + ty * t->sh / t->th) * s->pw + t->sx + tx * t->sw / t->tw];
    return true;
}

/* one row of indices in IMG8's row encoding (tools/pack.py rle_row) */
static size_t rle_row(const uint8_t *row, int n, uint8_t *out)
{
    size_t o = 0;
    int i = 0;
    while (i < n) {
        int v = row[i], j = i + 1;
        while (j < n && row[j] == v) j++;
        int run = j - i;
        if (v == 0 || run >= 3) {
            while (run > 0) {
                int k = run < (v ? 64 : 128) ? run : (v ? 64 : 128);
                if (v) { out[o++] = (uint8_t)(0xC0 | (k - 1)); out[o++] = (uint8_t)v; }
                else out[o++] = (uint8_t)(k - 1);
                run -= k;
            }
            i = j;
            continue;
        }
        j = i;
        while (j < n && row[j] && !(j + 2 < n && row[j] == row[j + 1] && row[j] == row[j + 2])) j++;
        if (j == i) j = i + 1;
        for (int s0 = i; s0 < j; s0 += 64) {
            int k = j - s0 < 64 ? j - s0 : 64;
            out[o++] = (uint8_t)(0x80 | (k - 1));
            memcpy(out + o, row + s0, (size_t)k);
            o += (size_t)k;
        }
        i = j;
    }
    return o;
}

int draw_ximg_strip(const uint8_t *img, int n, int *fw_out, int *h_out)
{
    Img8 m;
    img8_open(img, &m);
    if (m.w <= 0 || m.h <= 0 || m.w > 4096) return -1;
    if (n < 1 || n > m.w) n = 1;
    uint8_t **nx = realloc(R->ximg, sizeof(uint8_t *) * (size_t)(R->nximg + 1));
    if (!nx || R->nximg + 1 >= XIMG_PAGE) return -1;
    R->ximg = nx;
    R->ximg[R->nximg] = (uint8_t *)(uintptr_t)img;
    *fw_out = m.w / n;
    *h_out = m.h;
    return R->nximg++;
}

COLD int draw_ximg_frames(const uint8_t *img, int n, bool removeback, int *fw_out, int *h_out)
{
    Img8 m;
    img8_open(img, &m);
    if (m.w <= 0 || m.h <= 0 || m.w > 4096) return -1;
    if (n < 1 || n > m.w) n = 1;
    int fw = m.w / n, h = m.h;
    uint8_t *idx = malloc((size_t)m.w * (size_t)h);
    uint8_t *enc = malloc((size_t)fw * 2 + 8);
    uint8_t **nx = realloc(R->ximg, sizeof(uint8_t *) * (size_t)(R->nximg + n));
    if (!idx || !enc || !nx || R->nximg + n >= XIMG_PAGE) { free(idx); free(enc); return -1; }
    R->ximg = nx;
    for (int y = 0; y < h; y++) img8_row(&m, y, idx + (size_t)y * m.w);
    if (removeback) {
        uint8_t back = idx[(size_t)(h - 1) * m.w];
        if (back) for (size_t k = 0; k < (size_t)m.w * h; k++) if (idx[k] == back) idx[k] = 0;
    }
    int first = R->nximg;
    for (int f = 0; f < n; f++) {
        /* rows first, to size the blob */
        size_t total = 0;
        for (int y = 0; y < h; y++) total += rle_row(idx + (size_t)y * m.w + f * fw, fw, enc);
        size_t head = 8 + 4 * (size_t)m.npal + 4 * (size_t)h;
        uint8_t *b = malloc(head + total);
        if (!b) break;
        uint16_t hdr[4] = { (uint16_t)fw, (uint16_t)h, (uint16_t)m.npal, (uint16_t)m.flags };
        memcpy(b, hdr, 8);
        memcpy(b + 8, m.pal, 4 * (size_t)m.npal);
        uint32_t acc = 0;
        for (int y = 0; y < h; y++) {
            size_t len = rle_row(idx + (size_t)y * m.w + f * fw, fw, b + head + acc);
            memcpy(b + 8 + 4 * (size_t)m.npal + 4 * (size_t)y, &acc, 4);
            acc += (uint32_t)len;
        }
        R->ximg[R->nximg++] = b;
    }
    free(idx);
    free(enc);
    if (R->nximg - first < n) return -1;
    *fw_out = fw;
    *h_out = h;
    return first;
}

/* A simple draw's palette, prepared once per image and alpha (the last one
   is kept: tiles and glyphs repeat the same image): dpal holds each entry
   with plot()'s effective alpha (int)(a * alpha), clamped; dpal16 its
   RGB565 colour; dmix and dinv the same colour for a translucent store on
   the RGB565 target, spread (0x07E0F81F: green in the top half, a gap above
   red and blue) and multiplied by a 5-bit alpha, and 32 - that alpha. The
   565 mix is the console's: two multiplies and no division, at 1/32 alpha
   steps, visually the RGBA blend; the RGBA target keeps plot()'s exact
   arithmetic. */
static uint32_t dpal[256];
static uint16_t dpal16[256];
/* count the pixels drawn for --stats (main.c): off, the translucent loops
   skip the per-pixel test that counting needs */
bool draw_count_pixels;
/* entry k: dmi[2k] the mix, dmi[2k + 1] the inverse alpha (one 64-bit
   load for both on the console) */
static uint32_t dmi[2 * 256];
/* every entry but 0 fully opaque: an image's literal and repeat tokens never
   hold index 0 (tools/pack.py and rle_row send it as a skip), so each of
   their pixels is a plain store */
static bool dopaque;
#define SPREAD 0x07E0F81Fu
#define MIX_HALF 0x02008010u                    /* 16 in each field: rounded */

static inline uint32_t spread565(uint32_t p) { return (p | p << 16) & SPREAD; }

static const uint8_t *pal_last;           /* draw_palette's: dpal is for it */
static void gcache_clear(void);
void draw_rebase(const Rebase *r)
{
    pal_last = NULL;
    gcache_clear();
    for (int k = 0; k < R->nximg; k++) REBASE(r, R->ximg[k]);   /* a strip's image, in the pack */
}

static void draw_palette(const Img8 *m, double alpha, uint32_t tint)
{
    static double last_alpha;
    static uint32_t last_tint;
    tint &= 0xFFFFFF;
    if (m->pal == pal_last && alpha == last_alpha && tint == last_tint) return;
    pal_last = m->pal;
    last_alpha = alpha;
    last_tint = tint;
    int n = m->npal < 256 ? m->npal : 256;
    dopaque = true;
    for (int k = 0; k < n; k++) {
        uint32_t c;
        memcpy(&c, m->pal + 4 * k, 4);
        if (tint != 0xFFFFFF) {                  /* plot()'s tint, on the entry */
            uint32_t r = (c & 0xFF) * (tint & 0xFF) / 255, g = ((c >> 8) & 0xFF) * ((tint >> 8) & 0xFF) / 255;
            uint32_t b = ((c >> 16) & 0xFF) * ((tint >> 16) & 0xFF) / 255;
            c = (c & 0xFF000000u) | r | g << 8 | b << 16;
        }
        int a = alpha == 1 ? (int)(c >> 24) : (int)(((c >> 24) & 0xFF) * alpha);
        if (a < 0) a = 0;
        if (a > 255) a = 255;
        dpal[k] = (c & 0xFFFFFF) | (uint32_t)a << 24;
        dpal16[k] = to565(c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF);
        int a5 = (a + 4) >> 3;
        dmi[2 * k] = spread565(dpal16[k]) * (uint32_t)a5;
        dmi[2 * k + 1] = (uint32_t)(32 - a5);
        if (k && a != 255) dopaque = false;
    }
    dpal[0] &= 0xFFFFFF;                         /* index 0 is always transparent */
    dmi[0] = 0;
    dmi[1] = 32;
    /* the rounding folded in: put565's blend is then one multiply-add */
    for (int k = 0; k < n; k++) dmi[2 * k] += MIX_HALF;
}

/* n copies of v from d on, two pixels a 32-bit store */
static inline void fill16(uint16_t *d, uint16_t v, int n)
{
    if (n < 8) { for (int k = 0; k < n; k++) d[k] = v; return; }
    if ((uintptr_t)d & 2) { *d++ = v; n--; }
    fill_words((uint32_t *)(void *)d, v | (uint32_t)v << 16, n >> 1);
    if (n & 1) d[n - 1] = v;
}

/* palette entry idx stored at d on the RGB565 target, with no branch: the
   blend is exact at both ends -- an entry with alpha 252 or more has
   dinv 0 and dmix its own colour times 32 (+ the rounding, which >> 5
   drops), so it is stored as it is, the RGB565 an opaque one has; one under
   4 has dinv 32 and dmix 0 (+ rounding), so d stays what it was -- the
   results of the branching version, pixel for pixel. */
static inline void put565(uint16_t *d, int idx)
{
    uint32_t x = (spread565(*d) * dmi[2 * idx + 1] + dmi[2 * idx]) >> 5 & SPREAD;
    *d = (uint16_t)(x | x >> 16);
}

/* The translucent loops on their own, with their tables in registers: in
   draw_part_rot GCC ran out of them and reloaded a table address (or spilled
   the mix to the stack) every pixel -- 18 instructions a pixel on the
   console where these take 12-14. An entry the blend would store as it is
   (inverse alpha 0) is stored, or filled, without it: the same pixels. */
static __attribute__((noinline)) void blend_lit(uint16_t *restrict d, int step,
                                                const uint8_t *restrict lit, int n)
{
    const uint32_t *restrict t = dmi;
    const uint16_t *restrict p16 = dpal16;
    for (int k = 0; k < n; k++, d += step) {
        unsigned i = lit[k];
        uint32_t inv = t[2 * i + 1];
        if (!inv) { *d = p16[i]; continue; }
        uint32_t x = (spread565(*d) * inv + t[2 * i]) >> 5 & SPREAD;
        *d = (uint16_t)(x | x >> 16);
    }
}

/* the blend of one pixel already spread (spread565), as put565's */
static inline uint32_t mix565(uint32_t sp, uint32_t inv, uint32_t mix)
{
    uint32_t x = (sp * inv + mix) >> 5 & SPREAD;
    return x | x >> 16;
}

/* The two pixels of a 32-bit word, each spread on its own: a halfword pack
   (PKHBT/PKHTB on the console) and a mask, no 16-bit load or store. With
   them the loops below take two pixels a load and a store: on the console
   about 11 instructions a pixel for blend_cols where one at a time took 15,
   and 8 for blend_rep where it took 13. */
typedef uint32_t __attribute__((may_alias, aligned(4))) word2;   /* two pixels, aligned */
#define OPAQUE(v) __asm__("" : "+r"(v))   /* GCC is not to fold it back into another */   /* two pixels, aligned */
#if defined(__ARM_ARCH_7EM__)
static inline uint32_t pkhbt16(uint32_t a, uint32_t b)    /* a's low half, b's low half on top */
{ uint32_t r; __asm__("pkhbt %0, %1, %2, lsl #16" : "=r"(r) : "r"(a), "r"(b)); return r; }
static inline uint32_t pkhtb16(uint32_t a, uint32_t b)    /* a's high half, b's high half below */
{ uint32_t r; __asm__("pkhtb %0, %1, %2, asr #16" : "=r"(r) : "r"(a), "r"(b)); return r; }
#else
static inline uint32_t pkhbt16(uint32_t a, uint32_t b) { return (a & 0xFFFF) | b << 16; }
static inline uint32_t pkhtb16(uint32_t a, uint32_t b) { return (a & 0xFFFF0000u) | b >> 16; }
#endif
static inline uint32_t spread_lo(uint32_t w) { return pkhbt16(w, w) & SPREAD; }
static inline uint32_t spread_hi(uint32_t w) { return pkhtb16(w, w) & SPREAD; }
static inline uint32_t ld2(const uint16_t *d) { return *(const word2 *)(const void *)d; }
static inline void st2(uint16_t *d, uint32_t lo, uint32_t hi) { *(word2 *)(void *)d = pkhbt16(lo, hi); }

static __attribute__((noinline)) void blend_rep(uint16_t *restrict d, int step, int n,
                                                uint32_t inv, uint32_t mix)
{
    if (step == 1) {
        if ((uintptr_t)d & 2 && n > 0) { *d = (uint16_t)mix565(spread565(*d), inv, mix); d++; n--; }
        for (; n >= 2; n -= 2, d += 2) {
            uint32_t w = ld2(d);
            st2(d, mix565(spread_lo(w), inv, mix), mix565(spread_hi(w), inv, mix));
        }
    }
    for (int k = 0; k < n; k++, d += step) *d = (uint16_t)mix565(spread565(*d), inv, mix);
}

/* a scaled row: destination pixel k shows the row's column colmap[k] */
static __attribute__((noinline)) void blend_cols(uint16_t *restrict d, const uint8_t *restrict idx,
                                                 const int16_t *restrict colmap, int n)
{
    /* the mix and the inverse alpha through two bases, each loaded with the
       index scaled in the addressing mode: no add for the second word */
    const uint32_t *tm = dmi, *ti = dmi + 1;
    OPAQUE(ti);
    uint16_t *end = d + n;
    if ((uintptr_t)d & 2 && d < end) {
        unsigned i = idx[*colmap++];
        *d = (uint16_t)mix565(spread565(*d), ti[2 * i], tm[2 * i]);
        d++;
    }
    for (; d + 1 < end; d += 2, colmap += 2) {
        unsigned i0 = idx[colmap[0]], i1 = idx[colmap[1]];
        uint32_t w = ld2(d);
        st2(d, mix565(spread_lo(w), ti[2 * i0], tm[2 * i0]),
               mix565(spread_hi(w), ti[2 * i1], tm[2 * i1]));
    }
    if (d < end) {
        unsigned i = idx[*colmap];
        *d = (uint16_t)mix565(spread565(*d), ti[2 * i], tm[2 * i]);
    }
}

static inline void put32(uint32_t *d, int idx)
{
    uint32_t c = dpal[idx];
    int a = (int)(c >> 24);
    if (a == 255) { *d = c; return; }
    int r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF;
    int dr = *d & 0xFF, dg = (*d >> 8) & 0xFF, db = (*d >> 16) & 0xFF;
    int da = (*d >> 24) & 0xFF;
    dr += (r - dr) * a / 255;
    dg += (g - dg) * a / 255;
    db += (b - db) * a / 255;
    da += (255 - da) * a / 255;
    *d = (uint32_t)dr | dg << 8 | db << 16 | (uint32_t)(R->tgt == R->fb ? 255 : da) << 24;
}

/* How a row of an image is stored: through plot() with the image's own
   palette (tint, blend mode), a simple draw on either target, or PUT_DPAL:
   plot()'s blend (normal or additive) from dpal, which holds the tint and
   the effective alpha plot() works out per pixel -- the same pixels. Tempus
   Locus's lights are additive and its shadows tinted and translucent: half
   its work on the PC went through plot(). */
enum { PUT_PLOT, PUT_565, PUT_32, PUT_DPAL };

/* plot() for a pixel inside the target, not skipping, with blend mode 0 or
   1, of a dpal entry c whose alpha is not 0 */
static inline void put_dpal(int X, int Y, uint32_t c)
{
    int a = (int)(c >> 24), r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF;
    if (R->tgt16) { blend16(&R->tgt16[Y * R->fb16_stride + X], r, g, b, a, R->blend_mode); return; }
    uint32_t *d = &R->tgt[Y * R->tgt_w + X];
    int dr = *d & 0xFF, dg = (*d >> 8) & 0xFF, db = (*d >> 16) & 0xFF, da = (*d >> 24) & 0xFF;
    if (R->blend_mode == 1) {
        dr += r * a / 255; dg += g * a / 255; db += b * a / 255;
        if (dr > 255) dr = 255;
        if (dg > 255) dg = 255;
        if (db > 255) db = 255;
    } else if (a >= 255) {
        *d = (uint32_t)r | g << 8 | b << 16 | 0xFF000000u;
        return;
    } else {
        dr += (r - dr) * a / 255;
        dg += (g - dg) * a / 255;
        db += (b - db) * a / 255;
        da += (255 - da) * a / 255;
    }
    *d = (uint32_t)dr | dg << 8 | db << 16 | (uint32_t)(R->tgt == R->fb ? 255 : da) << 24;
}

static int put_mode(const Img8 *m, uint32_t tint, double alpha)
{
    if (R->blend_mode == 1) { draw_palette(m, alpha, tint); return PUT_DPAL; }
    if (R->blend_mode != 0) return PUT_PLOT;
    draw_palette(m, alpha, tint);
    /* tinted: through the tinted palette only when every entry is opaque --
       plot()'s tint then its store, the same pixels; a translucent entry
       would take the 565 mix's 1/32 steps where plot() blends exactly.
       Pentasma tints its stars and radar a frame: a third of its work. */
    if ((tint & 0xFFFFFF) != 0xFFFFFF && !dopaque) return PUT_DPAL;
    return R->tgt16 ? PUT_565 : PUT_32;
}

/* n pixels of row Y from X on, X stepping by step (1, or -1 mirrored);
   pixel k is lit[k] (rep when lit is NULL), 0 transparent; tokens: the
   pixels come from an IMG8 token, so none is 0. The mode is a
   constant in each caller's copy, so each target gets its own loop. */
static inline __attribute__((always_inline)) void put_run(
    int mode, const uint8_t *pal, int X, int Y, int step, const uint8_t *lit, int rep,
    int n, uint32_t tint, double alpha, bool tokens)
{
    if (mode == PUT_DPAL) {
        long cnt = 0;
        for (int k = 0; k < n; k++, X += step) {
            uint32_t c = dpal[lit ? lit[k] : rep];
            if (!(c >> 24)) continue;
            cnt++;
            put_dpal(X, Y, c);
        }
        R->st_pixels += cnt;
        return;
    }
    if (mode == PUT_PLOT) {
        for (int k = 0; k < n; k++, X += step) {
            int idx = lit ? lit[k] : rep;
            if (!idx) continue;
            uint32_t c;
            c = rd32(pal + 4 * idx);
            plot(X, Y, c, tint, alpha);
        }
        return;
    }
    long cnt = 0;
    if (mode == PUT_565 && tokens && dopaque) {
        uint16_t *row = &R->tgt16[Y * R->fb16_stride];
        if (lit) for (int k = 0; k < n; k++, X += step) row[X] = dpal16[lit[k]];
        else {
            fill16(step > 0 ? &row[X] : &row[X - n + 1], dpal16[rep], n);
        }
        cnt = n;
    } else if (mode == PUT_32 && tokens && dopaque) {
        uint32_t *row = &R->tgt[Y * R->tgt_w];
        if (lit) for (int k = 0; k < n; k++, X += step) row[X] = dpal[lit[k]];
        else {
            uint32_t v = dpal[rep];
            if (step > 0) for (int k = 0; k < n; k++) row[X + k] = v;
            else for (int k = 0; k < n; k++) row[X - k] = v;
        }
        cnt = n;
    } else if (mode == PUT_565) {
        /* every pixel through put565, with no test: a transparent one leaves
           its pixel as it was. A repeat's palette entry is looked up once. */
        uint16_t *row = &R->tgt16[Y * R->fb16_stride];
        if (lit) {
            blend_lit(&row[X], step, lit, n);
            if (draw_count_pixels)
                for (int k = 0; k < n; k++) cnt += (dpal[lit[k]] >> 24) != 0;
        } else if (dpal[rep] >> 24) {
            uint32_t inv = dmi[2 * rep + 1];
            if (!inv) fill16(step > 0 ? &row[X] : &row[X - n + 1], dpal16[rep], n);
            else blend_rep(&row[X], step, n, inv, dmi[2 * rep]);
            cnt = n;
        }
    } else {
        uint32_t *row = &R->tgt[Y * R->tgt_w];
        for (int k = 0; k < n; k++, X += step) {
            int idx = lit ? lit[k] : rep;
            if (!(dpal[idx] >> 24)) continue;
            cnt++;
            put32(&row[X], idx);
        }
    }
    R->st_pixels += cnt;
}

/* draw_img8_fast's rows, one copy per store mode */
static inline __attribute__((always_inline)) void fast_rows(
    int mode, Src *s, int sw, int sh, int cx, int cy, int iw, int ih, int jx0, int jy0,
    int xs, int ys, uint32_t blend, double alpha)
{
    const Img8 *m = &s->m;
    for (int j = 0; j < sh; j++) {
        int ty = j - jy0;                       /* image row */
        if (ty < 0 || ty >= ih) continue;
        int Y = ys > 0 ? j - cy : cy - j;
        if ((unsigned)Y >= (unsigned)R->tgt_h) continue;
        /* image columns [a, b) are inside the rectangle and land inside
           the target: X = tx + jx0 - cx, or cx - jx0 - tx when mirrored */
        int a = -jx0 > 0 ? -jx0 : 0, b = sw - jx0 < iw ? sw - jx0 : iw;
        /* a window: image column tx is column tx + x0 of the full row */
        a += m->x0; b += m->x0;
        int ca = (xs > 0 ? cx - jx0 : cx - jx0 - R->tgt_w + 1) + m->x0;
        int cb = ca + R->tgt_w;
        if (a < ca) a = ca;
        if (b > cb) b = cb;
        if (a >= b) continue;
        uint32_t o;
        o = rd32(m->rowofs + 4 * ty);
        const uint8_t *r = m->rows + o;
        int x = 0;
        if (mode != PUT_PLOT && mode != PUT_DPAL && dopaque && a == 0 && b == m->w && m->w == m->full) {
            /* the whole row lands: every token is stored as it is, with no
               clipping; pixel x goes to p0 + x (p0 - x mirrored) */
            int X0 = xs > 0 ? jx0 - cx : cx - jx0;
            long cnt = 0;
            if (mode == PUT_565) {
                uint16_t *p0 = &R->tgt16[Y * R->fb16_stride + X0];
                while (x < b) {
                    uint8_t c = *r++;
                    if (!(c & 0x80)) { x += (c & 0x7F) + 1; continue; }
                    int n = (c & 0x3F) + 1;
                    if (c & 0x40) fill16(xs > 0 ? p0 + x : p0 - x - n + 1, dpal16[*r++], n);
                    else if (xs > 0) { for (int k = 0; k < n; k++) p0[x + k] = dpal16[r[k]]; r += n; }
                    else { for (int k = 0; k < n; k++) p0[-x - k] = dpal16[r[k]]; r += n; }
                    x += n;
                    cnt += n;
                }
            } else {
                uint32_t *p0 = &R->tgt[Y * R->tgt_w + X0];
                while (x < b) {
                    uint8_t c = *r++;
                    if (!(c & 0x80)) { x += (c & 0x7F) + 1; continue; }
                    int n = (c & 0x3F) + 1, st = xs > 0 ? 1 : -1;
                    if (c & 0x40) { uint32_t v = dpal[*r++]; for (int k = 0; k < n; k++) p0[st * (x + k)] = v; }
                    else { for (int k = 0; k < n; k++) p0[st * (x + k)] = dpal[r[k]]; r += n; }
                    x += n;
                    cnt += n;
                }
            }
            R->st_pixels += cnt;
            continue;
        }
        while (x < b) {
            uint8_t c = *r++;
            int n;
            const uint8_t *lit = NULL;
            int rep = 0;
            if (!(c & 0x80)) { x += (c & 0x7F) + 1; continue; }
            n = (c & 0x3F) + 1;
            if (!(c & 0x40)) { lit = r; r += n; } else rep = *r++;
            int lo = x > a ? x : a, hi = x + n < b ? x + n : b;
            if (lo < hi) {
                int jj = lo - m->x0 + jx0;      /* rectangle column */
                put_run(mode, m->pal, xs > 0 ? jj - cx : cx - jj, Y, xs > 0 ? 1 : -1,
                        lit ? lit + (lo - x) : NULL, rep, hi - lo, blend, alpha, true);
            }
            x += n;
        }
    }
}

/* The common case on a pack: no rotation, scale 1 or -1 (mirrored). The
   general path's mapping, worked out exactly: destination column X shows
   column j = X + floor(0.5 - X0) of the rectangle (j = floor(X0 - 0.5) - X
   when mirrored), the same for rows. So each source row is walked once
   through its RLE tokens, transparent runs are skipped whole, and nothing
   is divided. Identical pixels to the general path. */
static void draw_img8_fast(Src *s, int sx, int sy, int sw, int sh, double X0, double Y0,
                           int xs, int ys, uint32_t blend, double alpha)
{
    const Tpag *t = s->t;
    const Img8 *m = &s->m;
    int cx = xs > 0 ? (int)floor(0.5 - X0) : (int)floor(X0 - 0.5);
    int cy = ys > 0 ? (int)floor(0.5 - Y0) : (int)floor(Y0 - 0.5);
    int iw = m->w < t->tw ? m->w : t->tw, ih = m->h < t->th ? m->h : t->th;
    /* rectangle column j is image column j + sx - tx */
    int jx0 = t->tx - sx, jy0 = t->ty - sy;
    const int mode = put_mode(m, blend, alpha);
    if (mode == PUT_565) fast_rows(PUT_565, s, sw, sh, cx, cy, iw, ih, jx0, jy0, xs, ys, blend, alpha);
    else if (mode == PUT_32) fast_rows(PUT_32, s, sw, sh, cx, cy, iw, ih, jx0, jy0, xs, ys, blend, alpha);
    else if (mode == PUT_DPAL) fast_rows(PUT_DPAL, s, sw, sh, cx, cy, iw, ih, jx0, jy0, xs, ys, blend, alpha);
    else fast_rows(PUT_PLOT, s, sw, sh, cx, cy, iw, ih, jx0, jy0, xs, ys, blend, alpha);
}

/* Any other scale without rotation: the general path's own expressions
   (u = dx / xs + px, with dx = X + 0.5 - X0), evaluated once per destination
   column and once per row instead of per pixel, and each source row decoded
   once. Same floating-point values, so the same pixels. */
/* Text drawn smaller than its font: every destination pixel shows the first
   coloured pixel of the block of the glyph it covers, not the one at its
   centre. Sampled, a stroke thinner than the step vanished: Frantic
   Dimension's 2-pixel font at a third of its size kept a stroke in three,
   and its menu could not be read. On only while draw_text draws glyphs, in
   a game the console draws scaled down: one drawn at its size keeps
   GameMaker's sampling. */
static bool glyph_cover;
/* The per-call tables of the drawing loops below, in one place: no two of
   them are ever in use at once (none calls another), and each its own
   static took 18 KB more of the console's BSS -- 20 KB of heap -- in 0.4.22.
   AREA_W: draw_img8_area draws only into the framebuffer (it needs a scale
   under 1, which a surface target never has), at most the panel's width. */
#define AREA_W 640
#define ROT_MAX 12288                   /* draw_img8_rot: the most pixels of image it decodes */
#define SCR_N 1024
#define TRI_TAB 512                     /* tri_rows' table: target rows (the panel has 240) */
#ifndef TRI_N
#define TRI_N SCR_N                 /* draw_triangle's rows a piece (a test sets it smaller) */
#endif
static union {
    struct { float u0s[AREA_W], u1s[AREA_W], ar[AREA_W], ag[AREA_W], ab[AREA_W], aa[AREA_W];
             int16_t clo[AREA_W], chi[AREA_W]; } area;         /* draw_img8_area */
    int16_t colmap16[SCR_N];                                     /* draw_img8_scaled */
    struct { int32_t colmap[SCR_N]; uint8_t alut[256], tlut[3][256]; } rgba; /* draw_part_rot, RGBA */
    struct { int16_t sxa[TRI_N], sxb[TRI_N]; } tri;             /* draw_triangle */
    uint8_t img[ROT_MAX + 4096];                                 /* draw_img8_rot: the image, a row */
} scr;

/* Glyphs already averaged. In a game scaled down each starts on a whole
   pixel, so the same letter at the same scale is the same coverage wherever
   it goes: Pentasma's menu is some 150 letters a frame, 30 different. Only
   those of one colour (a font's) that fit in GC_PX; the rest are averaged
   every time, as before. */
#define GC_N 64
#define GC_WAYS 4
#define GC_PX 60
typedef struct {
    const uint8_t *pal;                 /* the image; NULL: empty */
    const Tpag *t;
    float xs, ys;
    int16_t sx, sy, sw, sh;
    uint32_t col;                       /* 0xBBGGRR */
    uint32_t used;                      /* when last drawn: the oldest of its set goes */
    uint8_t w, h;
    int8_t state;                       /* 1 cov holds it, -1 cannot be kept */
    uint8_t cov[GC_PX];
} Glyph;
static Glyph *gcache;                   /* GC_N, made at the first letter drawn smaller: a
                                           game without any keeps those 6 KB */
static bool gcache_no;                  /* there was no room: every letter averaged each time */
static uint32_t gused;
static Glyph *gfill;                    /* draw_img8_area: store there, draw nothing */
static void gcache_clear(void) { if (gcache) memset(gcache, 0, GC_N * sizeof *gcache); }

/* A glyph drawn smaller: each target pixel gets the glyph pixels it covers,
   weighted by the area of each it covers -- their colour, and their alpha
   times that area as its alpha -- as a good downscale does. Sampling the
   nearest pixel lost the 1-pixel strokes of a font drawn a third of its
   size (Dark Spasm's, Frantic Dimension's); lighting a pixel any glyph
   pixel touched kept them but fattened every stroke, until letters ran
   together (Choky Suppression's menus at 2/3: "BCATTER BHOT"). The alpha is
   the square root of the area covered: a stroke that fills 2/3 of a pixel
   lit at 2/3 of its value looks much dimmer than that on the panel. Until
   0.4.40 the sum was multiplied by the source pixels per target pixel, not
   divided: any pixel half covered came out solid, bold again. */
__attribute__((optimize("no-tree-loop-distribute-patterns")))   /* keep the zeroing loop a loop */
static bool draw_img8_area(Src *s, int sx, int sy, int sw, int sh, double px, double py,
                           double X0, double Y0, double xs, double ys, int dx0, int dx1,
                           int dy0, int dy1, uint32_t blend, double alpha)
{
    const Tpag *t = s->t;
    float *u0s = scr.area.u0s, *u1s = scr.area.u1s, *ar = scr.area.ar, *ag = scr.area.ag,
          *ab = scr.area.ab, *aa = scr.area.aa;
    int16_t *clo = scr.area.clo, *chi = scr.area.chi;
    int n = dx1 - dx0;
    if (n > AREA_W || xs <= 0 || ys <= 0) return false;
    int iw = s->m.w < t->tw ? s->m.w : t->tw, ih = s->m.h < t->th ? s->m.h : t->th;
    int ox = sx - t->tx, oy = sy - t->ty;        /* source -> image coordinates */
    int cmin = 1 << 30, cmax = -1;             /* the image columns read: the glyph's, not the atlas row */
    bool any = false;
    for (int k = 0; k < n; k++) {
        double u0 = (dx0 + k - X0) / xs + px, u1 = (dx0 + k + 1 - X0) / xs + px;
        u0s[k] = (float)u0; u1s[k] = (float)u1;
        int a = (int)floor(u0), b = (int)ceil(u1) - 1;
        if (a < 0) a = 0;
        if (b > sw - 1) b = sw - 1;
        if (a + ox < 0) a = -ox;
        if (b + ox > iw - 1) b = iw - 1 - ox;
        clo[k] = (int16_t)a; chi[k] = (int16_t)b;
        any |= a <= b;
        if (a <= b && a + ox < cmin) cmin = a + ox;   /* image columns */
        if (a <= b && b + ox > cmax) cmax = b + ox;
    }
    if (!any) return true;
    int part = -1;                               /* the row this call decoded (a part of) */
    float area = (float)(xs * ys * 255);         /* aa[k] of a pixel wholly covered -> 255 * 255 */
    /* on the panel, plain blending, no tint: plot()'s checks left out (the
       target rows and columns are inside it) */
    const bool fast = R->tgt16 && R->blend_mode == 0 && (blend & 0xFFFFFF) == 0xFFFFFF &&
                      dx0 >= 0 && dy0 >= 0 && dx1 <= R->tgt_w && dy1 <= R->tgt_h;
    for (int Y = dy0; Y < dy1; Y++) {
        double v0 = (Y - Y0) / ys + py, v1 = (Y + 1 - Y0) / ys + py;
        int r0 = (int)floor(v0), r1 = (int)ceil(v1) - 1;
        if (r0 < 0) r0 = 0;
        if (r1 > sh - 1) r1 = sh - 1;
        if (r0 + oy < 0) r0 = -oy;
        if (r1 + oy > ih - 1) r1 = ih - 1 - oy;
        if (r0 > r1) continue;
        /* a glyph's few columns: a loop, not four memset calls a row (memset
           was 10% of Neo-Gensokyo's dialogue on the console) */
        for (int k = 0; k < n; k++) aa[k] = ar[k] = ag[k] = ab[k] = 0;
        for (int r = r0; r <= r1; r++) {
            float wy = (float)(fmin(r + 1, v1) - fmax(r, v0));
            if (wy <= 0) continue;
            int ty = r + oy;
            if (ty != s->row && ty != part) {       /* the columns read, not the font atlas's row */
                img8_row_part(&s->m, ty, s->idx, cmin, cmax + 1);
                part = ty;
                s->row = cmin <= 0 && cmax + 1 >= s->m.w ? ty : -1;
            }
            for (int k = 0; k < n; k++)
                for (int c = clo[k]; c <= chi[k]; c++) {
                    int idx = s->idx[c + ox];
                    if (!idx) continue;
                    uint32_t col;
                    memcpy(&col, s->m.pal + 4 * idx, 4);
                    float w = wy * (fminf((float)(c + 1), u1s[k]) - fmaxf((float)c, u0s[k]));
                    if (w <= 0) continue;
                    w *= (float)(col >> 24);
                    aa[k] += w;
                    ar[k] += w * (float)(col & 0xFF);
                    ag[k] += w * (float)((col >> 8) & 0xFF);
                    ab[k] += w * (float)((col >> 16) & 0xFF);
                }
        }
        for (int k = 0; k < n; k++) {
            if (aa[k] <= 0) continue;
            float cov = sqrtf(aa[k] * area);      /* 0..255 */
            if (cov > 255) cov = 255;
            uint32_t src = (uint32_t)(ar[k] / aa[k] + 0.5f) | (uint32_t)(ag[k] / aa[k] + 0.5f) << 8 |
                           (uint32_t)(ab[k] / aa[k] + 0.5f) << 16 | (uint32_t)(cov + 0.5f) << 24;
            if (gfill) {
                if (gfill->col == ~0u) gfill->col = src & 0xFFFFFF;
                else if (gfill->col != (src & 0xFFFFFF)) { gfill->state = -1; return true; }
                gfill->cov[(Y - dy0) * n + k] = (uint8_t)(src >> 24);
                continue;
            }
            if (fast) {                          /* plot() and blend16() for this case, inline */
                int a = (int)((src >> 24) * alpha);
                if (a <= 0) continue;
                if (a > 255) a = 255;
                R->st_pixels++;
                int r = src & 0xFF, g = (src >> 8) & 0xFF, b = (src >> 16) & 0xFF;
                uint16_t *d = &R->tgt16[Y * R->fb16_stride + dx0 + k];
                if (a >= 255) { *d = to565(r, g, b); continue; }
                int q = *d;
                int dr = (q >> 8 & 0xF8) | q >> 13, dg = (q >> 3 & 0xFC) | (q >> 9 & 3);
                int db = (q << 3 & 0xF8) | (q >> 2 & 7);
                dr += (r - dr) * a / 255;
                dg += (g - dg) * a / 255;
                db += (b - db) * a / 255;
                *d = to565(dr, dg, db);
                continue;
            }
            plot(dx0 + k, Y, src, blend, alpha);
        }
    }
    return true;
}

static bool draw_img8_scaled(Src *s, int sx, int sy, int sw, int sh, double px, double py,
                             double X0, double Y0, double xs, double ys, int dx0, int dx1,
                             int dy0, int dy1, uint32_t blend, double alpha)
{
    const Tpag *t = s->t;
    int16_t *colmap = scr.colmap16;             /* image column per X, -1 none */
    if (dx1 - dx0 > SCR_N) return false;        /* general path */
    int iw = s->m.w < t->tw ? s->m.w : t->tw, ih = s->m.h < t->th ? s->m.h : t->th;
    bool any = false;
    int cmin = s->m.w, cmax = -1;               /* the columns read: decoded, no more */
    for (int X = dx0; X < dx1; X++) {
        double u = (X + 0.5 - X0) / xs + px;
        int tx = -1;
        if (u >= 0 && u < sw) {
            tx = sx + (int)u - t->tx;
            if (tx < 0 || tx >= iw) tx = -1;
        }
        colmap[X - dx0] = (int16_t)(tx < 0 ? s->m.w : tx);    /* past the row: index 0 */
        any |= tx >= 0;
        if (tx >= 0 && tx < cmin) cmin = tx;
        if (tx > cmax) cmax = tx;
    }
    if (!any) return true;
    /* every column inside the row: a row of one index blends as a repeat */
    bool inrow = true;
    for (int k = 0; inrow && k < dx1 - dx0; k++) inrow = colmap[k] < s->m.w;
    const int mode = put_mode(&s->m, blend, alpha);
    int part = -1;                               /* the row this call decoded (a part of) */
    for (int Y = dy0; Y < dy1; Y++) {
        double v = (Y + 0.5 - Y0) / ys + py;
        if (v < 0 || v >= sh) continue;
        int ty = sy + (int)v - t->ty;
        if (ty < 0 || ty >= ih) continue;
        int n = dx1 - dx0;
        /* a row of one colour, translucent: a repeat's blend, no lookups
           a pixel (Maldita Castilla's overlay with the overlay switched off
           is one colour at alpha 80 over the whole screen) */
        int rep = mode == PUT_565 && !dopaque && inrow && !draw_count_pixels
                ? img8_row_rep(&s->m, ty) : -1;
        if (rep >= 0) {
            uint16_t *row = &R->tgt16[Y * R->fb16_stride + dx0];
            uint32_t inv = dmi[2 * rep + 1];
            if (!inv) fill16(row, dpal16[rep], n);
            else if (inv < 32) blend_rep(row, 1, n, inv, dmi[2 * rep]);
            continue;
        }
        if (ty != s->row && ty != part) {        /* the part the colmap reads */
            img8_row_part(&s->m, ty, s->idx, cmin, cmax + 1);
            part = ty;
            s->row = cmin <= 0 && cmax + 1 >= s->m.w ? ty : -1;   /* a part: no one else's row */
        }
        s->idx[s->m.w] = 0;
        if (mode == PUT_565) {                   /* straight from the row, through colmap */
            uint16_t *row = &R->tgt16[Y * R->fb16_stride + dx0];
            if (dopaque) {
                for (int k = 0; k < n; k++) {
                    int idx = s->idx[colmap[k]];
                    if (idx) row[k] = dpal16[idx];
                }
            } else {
                blend_cols(row, s->idx, colmap, n);
            }
            if (draw_count_pixels)
                for (int k = 0; k < n; k++) R->st_pixels += (dpal[s->idx[colmap[k]]] >> 24) != 0;
            continue;
        }
        /* the row through colmap into a run: idx 0 where no column */
        static uint8_t run[1024];
        for (int k = 0; k < n; k++) run[k] = s->idx[colmap[k]];
        if (mode == PUT_32) put_run(PUT_32, s->m.pal, dx0, Y, 1, run, 0, n, blend, alpha, false);
        else if (mode == PUT_DPAL) put_run(PUT_DPAL, s->m.pal, dx0, Y, 1, run, 0, n, blend, alpha, false);
        else put_run(PUT_PLOT, s->m.pal, dx0, Y, 1, run, 0, n, blend, alpha, false);
    }
    return true;
}

/* A rotated image: the general loop's inverse map and test, a pixel at a
   time, the same arithmetic, so the same pixels -- but the part of the image
   it can reach decoded once, not a row each time the sampled row changes,
   and an opaque entry stored straight, not through plot(). Neo-Gensokyo
   draws some 260 rotated bullets a frame: over half its work on the PC. */
static bool draw_img8_rot(Src *s, int sx, int sy, int sw, int sh, double px, double py,
                          double X0, double Y0, double xs, double ys, double ca, double sa,
                          int dx0, int dx1, int dy0, int dy1, uint32_t blend, double alpha)
{
    const Tpag *t = s->t;
    int iw = s->m.w < t->tw ? s->m.w : t->tw, ih = s->m.h < t->th ? s->m.h : t->th;
    /* the image's columns and rows the rectangle covers */
    int c0 = sx - t->tx, c1 = sx + sw - 1 - t->tx, r0 = sy - t->ty, r1 = sy + sh - 1 - t->ty;
    if (c0 < 0) c0 = 0;
    if (r0 < 0) r0 = 0;
    if (c1 > iw - 1) c1 = iw - 1;
    if (r1 > ih - 1) r1 = ih - 1;
    if (c0 > c1 || r0 > r1) return true;         /* nothing stored there */
    int bw = c1 - c0 + 1, bh = r1 - r0 + 1;
    if (bw * bh > ROT_MAX || s->m.w > 4096) return false;
    uint8_t *img = scr.img, *row = scr.img + ROT_MAX;
    for (int r = 0; r < bh; r++) {
        img8_row_part(&s->m, r0 + r, row, c0, c1 + 1);
        memcpy(img + r * bw, row + c0, (size_t)bw);
    }
    s->row = -1;
    const int mode = put_mode(&s->m, blend, alpha);
    /* the inverse map at each row's first pixel, then a step a pixel: two
       divisions a pixel were most of a rotated draw on the console */
    const double du = ca / xs, dv = sa / ys;
    for (int Y = dy0; Y < dy1; Y++) {
        double dy = Y + 0.5 - Y0;
        uint16_t *d16 = mode == PUT_565 ? &R->tgt16[Y * R->fb16_stride] : NULL;
        double dx0f = dx0 + 0.5 - X0;
        double u = (ca * dx0f - sa * dy) / xs + px, v = (sa * dx0f + ca * dy) / ys + py;
        /* the pixels of the row where u and v can be inside, a pixel wider
           each side (the test below still decides): a rotated rectangle
           fills about half its bounding box */
        int ka = 0, kb = dx1 - dx0 - 1;
        const double lim[2][3] = { { u, du, sw }, { v, dv, sh } };
        for (int q = 0; q < 2 && ka <= kb; q++) {
            double s0 = lim[q][0], st = lim[q][1], hi = lim[q][2];
            if (st == 0) { if (s0 < 0 || s0 >= hi) kb = -1; continue; }
            double k0 = (0 - s0) / st, k1 = (hi - s0) / st;
            if (k0 > k1) { double tk = k0; k0 = k1; k1 = tk; }
            if (k1 < -2 || k0 > kb + 2) { kb = -1; continue; }   /* never inside on this row */
            /* a step near 0 (a rotation of almost 180) puts the ends far off:
               bounded before the int, which would overflow */
            if (k0 < -2) k0 = -2;
            if (k1 > kb + 2) k1 = kb + 2;
            int a = (int)floor(k0) - 1, b = (int)ceil(k1) + 1;
            if (a > ka) ka = a;
            if (b < kb) kb = b;
        }
        if (ka > kb) continue;
        u += ka * du; v += ka * dv;
        for (int X = dx0 + ka; X <= dx0 + kb; X++, u += du, v += dv) {
            if (u < 0 || v < 0 || u >= sw || v >= sh) continue;
            int tx = sx + (int)u - t->tx, ty = sy + (int)v - t->ty;
            if (tx < c0 || ty < r0 || tx > c1 || ty > r1) continue;
            int idx = img[(ty - r0) * bw + (tx - c0)];
            if (!idx) continue;
            if (d16 && (dpal[idx] >> 24) == 255) {    /* plot()'s store of an opaque pixel */
                d16[X] = dpal16[idx];
                if (draw_count_pixels) R->st_pixels++;
                continue;
            }
            if (mode == PUT_DPAL) {
                if (dpal[idx] >> 24) { R->st_pixels++; put_dpal(X, Y, dpal[idx]); }
                continue;
            }
            uint32_t c;
            memcpy(&c, s->m.pal + 4 * idx, 4);
            plot(X, Y, c, blend, alpha);
        }
    }
    return true;
}

/* Draw the rectangle (sx,sy,sw,sh) of a texture entry's FULL bounds (bw x
   bh, of which only tw x th at tx,ty is stored). The rectangle's point
   (px,py), relative to its corner, lands at room position (x,y); it is
   scaled by xs,ys and rotated by angle degrees counter-clockwise about it. */
/* draw_img8_area through gcache; X0, Y0 whole numbers. false: not kept, to
   be drawn by the caller. The same pixels as without it. */
static bool draw_glyph_cached(Src *s, int sx, int sy, int sw, int sh, double X0, double Y0,
                              double xs, double ys, uint32_t blend, double alpha)
{
    if (xs <= 0 || ys <= 0) return false;
    int w = (int)ceil(sw * xs), h = (int)ceil(sh * ys);
    if (w < 1 || h < 1 || w * h > GC_PX || gcache_no) return false;
    if (!gcache) {
        gmr_heap_soft++;                         /* no room: done without */
        gcache = calloc(GC_N, sizeof *gcache);
        gmr_heap_soft--;
        if (!gcache) { gcache_no = true; return false; }
    }
    unsigned hk = ((unsigned)sx * 31 ^ (unsigned)sy * 1021 ^ (unsigned)((uintptr_t)s->t >> 2)) * 2654435761u;
    float fx = (float)xs, fy = (float)ys;
    Glyph *g = NULL, *set = &gcache[(hk >> 16) % (GC_N / GC_WAYS) * GC_WAYS], *old = set;
    for (int k = 0; k < GC_WAYS; k++) {
        Glyph *e = set + k;
        if (e->t == s->t && e->sx == sx && e->sy == sy && e->pal == s->m.pal && e->sw == sw &&
            e->sh == sh && e->xs == fx && e->ys == fy) { g = e; break; }
        if (!e->pal || (old->pal && (int)(e->used - old->used) < 0)) old = e;
    }
    if (!g) {
        g = old;
        g->pal = s->m.pal; g->t = s->t; g->xs = fx; g->ys = fy;
        g->sx = (int16_t)sx; g->sy = (int16_t)sy; g->sw = (int16_t)sw; g->sh = (int16_t)sh;
        g->col = ~0u; g->w = (uint8_t)w; g->h = (uint8_t)h; g->state = 1;
        memset(g->cov, 0, sizeof g->cov);
        gfill = g;
        if (!draw_img8_area(s, sx, sy, sw, sh, 0, 0, 0, 0, xs, ys, 0, w, 0, h, blend, alpha))
            g->state = -1;
        gfill = NULL;
    }
    g->used = ++gused;
    if (g->state < 0) return false;
    if (g->col == ~0u) return true;              /* nothing in it */
    int x0 = (int)X0, y0 = (int)Y0;
    int ka = x0 < 0 ? -x0 : 0, kb = x0 + w > R->tgt_w ? R->tgt_w - x0 : w;
    int ra = y0 < 0 ? -y0 : 0, rb = y0 + h > R->tgt_h ? R->tgt_h - y0 : h;
    if (!R->tgt16 || R->blend_mode != 0) {
        for (int q = ra; q < rb; q++)
            for (int k = ka; k < kb; k++)
                if (g->cov[q * w + k]) plot(x0 + k, y0 + q, g->col | (uint32_t)g->cov[q * w + k] << 24, blend, alpha);
        return true;
    }
    int r = g->col & 0xFF, gr = (g->col >> 8) & 0xFF, b = (g->col >> 16) & 0xFF;
    if ((blend & 0xFFFFFF) != 0xFFFFFF) {
        r = r * (int)(blend & 0xFF) / 255;
        gr = gr * (int)((blend >> 8) & 0xFF) / 255;
        b = b * (int)((blend >> 16) & 0xFF) / 255;
    }
    const bool whole = alpha == 1;
    for (int q = ra; q < rb; q++) {
        const uint8_t *c = g->cov + q * w;
        uint16_t *d = &R->tgt16[(y0 + q) * R->fb16_stride + x0];
        for (int k = ka; k < kb; k++) {
            int a = c[k];
            if (!a) continue;
            if (!whole && (a = (int)(a * alpha)) <= 0) continue;
            if (a > 255) a = 255;
            R->st_pixels++;
            blend16(&d[k], r, gr, b, a, 0);
        }
    }
    return true;
}

void draw_part_rot(const Tpag *t, int sx, int sy, int sw, int sh, double px, double py,
                   double x, double y, double xs, double ys, double angle,
                   uint32_t blend, double alpha)
{
    if (!t || xs == 0 || ys == 0 || sw <= 0 || sh <= 0 || skipping()) return;
    /* an alpha that leaves no pixel any (plot()'s (int)(a * alpha) is 0 for
       every entry, a <= 255): nothing to walk. Neo-Gensokyo draws a
       full-screen additive sprite at alpha 0 every frame -- 77,000 pixels
       through plot() to store none, a third of its work on the PC */
    if ((int)(255 * alpha) <= 0) return;
    double a = angle == 0 ? 0 : fmod(angle, 360) * M_PI / 180;   /* fmod is a call */
    double ca = a ? cos(a) : 1, sa = a ? sin(a) : 0;
    double X0 = x + draw_ox, Y0 = y + draw_oy;
    double sc = draw_cur_scale();
    if (sc != 1) { X0 *= sc; Y0 *= sc; xs *= sc; ys *= sc; }
    /* in a game scaled down a glyph starts on a whole pixel: its strokes fall
       on the same pixels in every place, not smeared over two rows (or drawn
       double) in one word and crisp in the next */
    if (sc < 1 && glyph_cover && a == 0) {
        X0 = floor(X0 + 0.5);
        Y0 = floor(Y0 + 0.5);
    }
    /* destination bounds: the four corners, forward-mapped. Every path
       below draws inside them, so a draw that misses the target (most of
       a large room's instances) stops here, before any setup. */
    double mnx = 1e30, mny = 1e30, mxx = -1e30, mxy = -1e30;
    if (a == 0) {                                /* not turned: two corners say it, the same sums */
        const double qx0 = X0 + (0 - px) * xs, qx1 = X0 + (sw - px) * xs;
        const double qy0 = Y0 + (0 - py) * ys, qy1 = Y0 + (sh - py) * ys;
        if (qx0 < qx1) { mnx = qx0; mxx = qx1; } else if (qx0 >= qx1) { mnx = qx1; mxx = qx0; }
        if (qy0 < qy1) { mny = qy0; mxy = qy1; } else if (qy0 >= qy1) { mny = qy1; mxy = qy0; }
    } else
    for (int k = 0; k < 4; k++) {
        double lx = ((k & 1) ? sw : 0) - px, ly = ((k & 2) ? sh : 0) - py;
        double qx = X0 + ca * lx * xs + sa * ly * ys;
        double qy = Y0 - sa * lx * xs + ca * ly * ys;
        /* plain compares, as fmin/fmax (a NaN leaves the bound), without
           their library calls */
        if (qx < mnx) mnx = qx;
        if (qx > mxx) mxx = qx;
        if (qy < mny) mny = qy;
        if (qy > mxy) mxy = qy;
    }
    int dx0 = (int)floor(mnx), dx1 = (int)ceil(mxx);
    int dy0 = (int)floor(mny), dy1 = (int)ceil(mxy);
    if (dx0 < 0) dx0 = 0;
    if (dy0 < 0) dy0 = 0;
    if (dx1 > R->tgt_w) dx1 = R->tgt_w;
    if (dy1 > R->tgt_h) dy1 = R->tgt_h;
    if (dx0 >= dx1 || dy0 >= dy1) return;
    static Src s;
    if (!src_open(&s, t)) return;
    if (s.img8 && a == 0 && (xs == 1 || xs == -1) && (ys == 1 || ys == -1)) {
        /* the pivot only moves the rectangle's corner */
        draw_img8_fast(&s, sx, sy, sw, sh, X0 - px * xs, Y0 - py * ys,
                       (int)xs, (int)ys, blend, alpha);
        return;
    }
    if (s.img8 && a == 0 && glyph_cover && sc < 1 && (xs < 1 || ys < 1) && px == 0 && py == 0 &&
        draw_glyph_cached(&s, sx, sy, sw, sh, X0, Y0, xs, ys, blend, alpha))
        return;
    if (s.img8 && a == 0 && glyph_cover && sc < 1 && (xs < 1 || ys < 1) &&
        draw_img8_area(&s, sx, sy, sw, sh, px, py, X0, Y0, xs, ys, dx0, dx1, dy0, dy1,
                       blend, alpha))
        return;
    if (s.img8 && a == 0 &&
        draw_img8_scaled(&s, sx, sy, sw, sh, px, py, X0, Y0, xs, ys, dx0, dx1, dy0, dy1,
                         blend, alpha))
        return;
    if (s.img8 && a != 0 &&
        draw_img8_rot(&s, sx, sy, sw, sh, px, py, X0, Y0, xs, ys, ca, sa, dx0, dx1, dy0, dy1,
                      blend, alpha))
        return;
    if (!s.img8 && a == 0 && dx1 - dx0 <= SCR_N) {
        /* an RGBA page (a surface) unrotated: the loop below with the
           texel's column worked out once a column and its row once a row,
           not per pixel -- the same arithmetic, so the same pixels. Pac-Man
           ROM's two screen-sized CRT surfaces, drawn translucent every frame,
           were a third of its work on the PC. */
        int32_t *colmap = scr.rgba.colmap;
        const Tpag *t = s.t;
        /* on the panel, normal or additive blending, inside the target:
           plot()'s per-pixel checks, its double alpha and its tint divisions
           left out (tables, the same arithmetic). Tempus Locus draws its
           light surfaces tinted, translucent and additive every frame. */
        int mode = R->blend_mode;
        bool fast = (mode == 0 || mode == 1) &&
                    dx0 >= 0 && dy0 >= 0 && dx1 <= R->tgt_w && dy1 <= R->tgt_h;
        bool tinted = (blend & 0xFFFFFF) != 0xFFFFFF;
        uint8_t *alut = scr.rgba.alut;
        uint8_t (*tlut)[256] = scr.rgba.tlut;
        if (fast) {
            for (int k = 0; k < 256; k++) {
                int a = (int)(k * alpha);
                alut[k] = (uint8_t)(a < 0 ? 0 : a > 255 ? 255 : a);
            }
            if (tinted)
                for (int k = 0; k < 256; k++) {
                    tlut[0][k] = (uint8_t)(k * (blend & 0xFF) / 255);
                    tlut[1][k] = (uint8_t)(k * ((blend >> 8) & 0xFF) / 255);
                    tlut[2][k] = (uint8_t)(k * ((blend >> 16) & 0xFF) / 255);
                }
        }
        for (int X = dx0; X < dx1; X++) {
            double u = (X + 0.5 - X0) / xs + px;
            int c = -1;
            if (!(u < 0 || u >= sw)) {
                int tx = sx + (int)u - t->tx;
                if (tx >= 0 && tx < t->tw) c = t->sx + tx * t->sw / t->tw;
            }
            colmap[X - dx0] = c;
        }
        for (int Y = dy0; Y < dy1; Y++) {
            double v = (Y + 0.5 - Y0) / ys + py;
            if (v < 0 || v >= sh) continue;
            int ty = sy + (int)v - t->ty;
            if (ty < 0 || ty >= t->th) continue;
            const uint32_t *row = s.pg + (size_t)(t->sy + ty * t->sh / t->th) * s.pw;
            if (fast && !R->tgt16) {             /* plot() on an RGBA target, inline */
                uint32_t *d = &R->tgt[Y * R->tgt_w];
                bool fb = R->tgt == R->fb;
                for (int X = dx0; X < dx1; X++) {
                    int c = colmap[X - dx0];
                    if (c < 0) continue;
                    uint32_t p = row[c];
                    int a = alut[p >> 24];
                    if (a <= 0) continue;
                    R->st_pixels++;
                    int r = p & 0xFF, g = (p >> 8) & 0xFF, b = (p >> 16) & 0xFF;
                    if (tinted) { r = tlut[0][r]; g = tlut[1][g]; b = tlut[2][b]; }
                    if (mode == 0 && a >= 255) { d[X] = (uint32_t)r | g << 8 | b << 16 | 0xFF000000u; continue; }
                    uint32_t q = d[X];
                    int dr = q & 0xFF, dg = (q >> 8) & 0xFF, db = (q >> 16) & 0xFF, da = q >> 24;
                    if (mode == 1) {
                        dr += r * a / 255; dg += g * a / 255; db += b * a / 255;
                        if (dr > 255) dr = 255;
                        if (dg > 255) dg = 255;
                        if (db > 255) db = 255;
                    } else {
                        dr += (r - dr) * a / 255;
                        dg += (g - dg) * a / 255;
                        db += (b - db) * a / 255;
                        da += (255 - da) * a / 255;
                    }
                    d[X] = (uint32_t)dr | dg << 8 | db << 16 | (uint32_t)(fb ? 255 : da) << 24;
                }
                continue;
            }
            if (fast) {                          /* plot() and blend16() for this case, inline */
                uint16_t *d = &R->tgt16[Y * R->fb16_stride];
                for (int X = dx0; X < dx1; X++) {
                    int c = colmap[X - dx0];
                    if (c < 0) continue;
                    uint32_t p = row[c];
                    int a = alut[p >> 24];
                    if (a <= 0) continue;
                    R->st_pixels++;
                    int r = p & 0xFF, g = (p >> 8) & 0xFF, b = (p >> 16) & 0xFF;
                    if (tinted) { r = tlut[0][r]; g = tlut[1][g]; b = tlut[2][b]; }
                    if (a >= 255 && mode == 0) { d[X] = to565(r, g, b); continue; }
                    int q = d[X];
                    int dr = (q >> 8 & 0xF8) | q >> 13, dg = (q >> 3 & 0xFC) | (q >> 9 & 3);
                    int db = (q << 3 & 0xF8) | (q >> 2 & 7);
                    if (mode == 1) {             /* blend16's bm_add */
                        dr += r * a / 255; dg += g * a / 255; db += b * a / 255;
                        d[X] = to565(dr > 255 ? 255 : dr, dg > 255 ? 255 : dg, db > 255 ? 255 : db);
                        continue;
                    }
                    dr += (r - dr) * a / 255;
                    dg += (g - dg) * a / 255;
                    db += (b - db) * a / 255;
                    d[X] = to565(dr, dg, db);
                }
                continue;
            }
            for (int X = dx0; X < dx1; X++) {
                int c = colmap[X - dx0];
                if (c >= 0) plot(X, Y, row[c], blend, alpha);
            }
        }
        return;
    }
    for (int Y = dy0; Y < dy1; Y++) {
        double dy = Y + 0.5 - Y0;
        for (int X = dx0; X < dx1; X++) {
            double dx = X + 0.5 - X0;
            double u = (ca * dx - sa * dy) / xs + px;     /* inverse map */
            double v = (sa * dx + ca * dy) / ys + py;
            if (u < 0 || v < 0 || u >= sw || v >= sh) continue;
            uint32_t c;
            if (src_texel(&s, sx + (int)u, sy + (int)v, &c)) plot(X, Y, c, blend, alpha);
        }
    }
}

void draw_part(const Tpag *t, int sx, int sy, int sw, int sh, double x, double y,
               double xs, double ys, uint32_t blend, double alpha)
{
    draw_part_rot(t, sx, sy, sw, sh, 0, 0, x, y, xs, ys, 0, blend, alpha);
}

void draw_sprite(int spr, int frame, double x, double y, double xs, double ys,
                 double angle, uint32_t blend, double alpha)
{
    Game *g = R->g;
    if (spr < 0 || spr >= g->nsprites) return;
    const Sprite *s = &g->sprites[spr];
    if (s->nframes <= 0) return;
    frame = ((frame % s->nframes) + s->nframes) % s->nframes;
    const Tpag *t = sprite_frame(R->g, s, frame);
    if (!t) return;
    draw_part_rot(t, 0, 0, t->bw, t->bh, s->ox, s->oy, x, y, xs, ys, angle,
                  blend, alpha * R->draw_alpha);
}

void draw_background(int bg, double x, double y, bool htile, bool vtile, double alpha)
{
    Game *g = R->g;
    if (bg < 0 || bg >= g->nbgs || !g->bgs[bg].tpag) return;
    const Tpag *t = g->bgs[bg].tpag;
    int w = t->bw, h = t->bh;
    if (w <= 0 || h <= 0) return;
    double vx = -draw_ox, vy = -draw_oy;
    double x0 = x, y0 = y, x1 = x + 1, y1 = y + 1;
    double sc = draw_cur_scale();                /* the target's extent in room units */
    if (htile) { x0 = x - ceil((x - vx) / w) * w; x1 = vx + R->tgt_w / sc; }
    if (vtile) { y0 = y - ceil((y - vy) / h) * h; y1 = vy + R->tgt_h / sc; }
    for (double yy = y0; yy < y1; yy += h)
        for (double xx = x0; xx < x1; xx += w)
            draw_part(t, 0, 0, w, h, xx, yy, 1, 1, 0xFFFFFF, alpha);
}

/* clipped to the target once; an opaque colour with normal blending is a
   plain fill, anything else goes through plot() */
static void rect_px(int xa, int ya, int xb, int yb, uint32_t c, double alpha);
void draw_rect(double x1, double y1, double x2, double y2, uint32_t c, double alpha)
{
    if (skipping()) return;
    int xa = (int)(x1 + draw_ox), xb = (int)(x2 + draw_ox);
    int ya = (int)(y1 + draw_oy), yb = (int)(y2 + draw_oy);
    double sc = draw_cur_scale();
    if (sc != 1) {                               /* pixels [x1, x2] scaled; at least one */
        xa = (int)floor((x1 + draw_ox) * sc); xb = (int)ceil((x2 + 1 + draw_ox) * sc) - 1;
        ya = (int)floor((y1 + draw_oy) * sc); yb = (int)ceil((y2 + 1 + draw_oy) * sc) - 1;
        if (xb < xa) xb = xa;
        if (yb < ya) yb = ya;
    }
    rect_px(xa, ya, xb, yb, c, alpha);
}

/* rect_px with the factor blend (mode 5): one colour on every pixel, so
   each channel's result depends on that channel of the pixel alone -- when
   neither factor reads the destination's alpha -- and is looked up in a
   table built once for the colour, alpha and factors. plot() worked it out
   a channel at a time through bm_mix: Tempus Locus's light, three circles
   a frame subtracted from a 960x720 surface row by row, was over half its
   work on the PC. The same values: the table is bm_mix's. */
static bool rect_ext(int xa, int ya, int xb, int yb, uint32_t c, double alpha)
{
    int bs = R->bm_src, bd = R->bm_dst;
    if (bs == 7 || bs == 8 || bs == 11 || bd == 7 || bd == 8 || bd == 11) return false;
    int a = (int)(255 * alpha);                 /* plot()'s, for an opaque source */
    if (a <= 0) return true;
    if (a > 255) a = 255;
    int r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF;
    static uint8_t lr[256], lg[256], lb[256], la[256];
    static int key[6] = { -1 };
    if (key[0] != r || key[1] != g || key[2] != b || key[3] != a || key[4] != bs || key[5] != bd) {
        for (int d = 0; d < 256; d++) {
            lr[d] = (uint8_t)bm_mix(r, d, a, 0);
            lg[d] = (uint8_t)bm_mix(g, d, a, 0);
            lb[d] = (uint8_t)bm_mix(b, d, a, 0);
            la[d] = (uint8_t)bm_mix(a, d, a, d);
        }
        key[0] = r; key[1] = g; key[2] = b; key[3] = a; key[4] = bs; key[5] = bd;
    }
    R->st_pixels += (long)(xb - xa + 1) * (yb - ya + 1);
    if (R->tgt16) {                             /* blend16's: channels widened to 8 bits */
        for (int y = ya; y <= yb; y++) {
            uint16_t *d = &R->tgt16[y * R->fb16_stride];
            for (int x = xa; x <= xb; x++) {
                int p = d[x];
                int dr = (p >> 8 & 0xF8) | p >> 13, dg = (p >> 3 & 0xFC) | (p >> 9 & 3);
                int db = (p << 3 & 0xF8) | (p >> 2 & 7);
                d[x] = to565(lr[dr], lg[dg], lb[db]);
            }
        }
        return true;
    }
    bool fb = R->tgt == R->fb;
    for (int y = ya; y <= yb; y++) {
        uint32_t *d = &R->tgt[y * R->tgt_w];
        for (int x = xa; x <= xb; x++) {
            uint32_t p = d[x];
            d[x] = (uint32_t)lr[p & 0xFF] | (uint32_t)lg[(p >> 8) & 0xFF] << 8 |
                   (uint32_t)lb[(p >> 16) & 0xFF] << 16 | (uint32_t)(fb ? 255 : la[p >> 24]) << 24;
        }
    }
    return true;
}

/* the pixels [xa, xb] x [ya, yb] of the target, clipped to it */
static void rect_px(int xa, int ya, int xb, int yb, uint32_t c, double alpha)
{
    if (xa < 0) xa = 0;
    if (ya < 0) ya = 0;
    if (xb >= R->tgt_w) xb = R->tgt_w - 1;
    if (yb >= R->tgt_h) yb = R->tgt_h - 1;
    if (xa > xb || ya > yb) return;
    uint32_t src = (c & 0xFFFFFF) | 0xFF000000u;
    if ((int)(255 * alpha) <= 0) return;        /* plot() would store none */
    if (R->blend_mode == 5 && rect_ext(xa, ya, xb, yb, c, alpha)) return;
    if (R->blend_mode == 1 && R->tgt16) {
        /* additive on the panel: plot()'s blend16 with what it works out per
           pixel worked out once. Tempus Locus's lights, additive circles,
           were half its work on the PC, through plot() a pixel at a time. */
        int a = (int)(255 * alpha);
        if (a > 255) a = 255;
        int r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF;
        int ar = r * a / 255, ag = g * a / 255, ab = b * a / 255;
        R->st_pixels += (long)(xb - xa + 1) * (yb - ya + 1);
        for (int y = ya; y <= yb; y++) {
            uint16_t *d = &R->tgt16[y * R->fb16_stride];
            for (int x = xa; x <= xb; x++) {
                int p = d[x];
                int dr = ((p >> 8 & 0xF8) | p >> 13) + ar;
                int dg = ((p >> 3 & 0xFC) | (p >> 9 & 3)) + ag;
                int db = ((p << 3 & 0xF8) | (p >> 2 & 7)) + ab;
                d[x] = to565(dr > 255 ? 255 : dr, dg > 255 ? 255 : dg, db > 255 ? 255 : db);
            }
        }
        return;
    }
    if (R->blend_mode == 1) {                   /* the same on an RGBA target (a light surface) */
        int a = (int)(255 * alpha);
        if (a > 255) a = 255;
        int r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF;
        int ar = r * a / 255, ag = g * a / 255, ab = b * a / 255;
        uint32_t keep = R->tgt == R->fb ? 0 : 0xFF000000u, set = R->tgt == R->fb ? 0xFF000000u : 0;
        R->st_pixels += (long)(xb - xa + 1) * (yb - ya + 1);
        for (int y = ya; y <= yb; y++) {
            uint32_t *d = &R->tgt[y * R->tgt_w];
            for (int x = xa; x <= xb; x++) {
                uint32_t q = d[x];
                int dr = (int)(q & 0xFF) + ar, dg = (int)(q >> 8 & 0xFF) + ag, db = (int)(q >> 16 & 0xFF) + ab;
                d[x] = (uint32_t)(dr > 255 ? 255 : dr) | (uint32_t)(dg > 255 ? 255 : dg) << 8 |
                       (uint32_t)(db > 255 ? 255 : db) << 16 | (q & keep) | set;
            }
        }
        return;
    }
    if (R->blend_mode != 0) {
        for (int y = ya; y <= yb; y++)
            for (int x = xa; x <= xb; x++) plot(x, y, src, 0xFFFFFF, alpha);
        return;
    }
    int a = (int)(255 * alpha);                 /* plot()'s alpha */
    if (a <= 0) return;
    R->st_pixels += (long)(xb - xa + 1) * (yb - ya + 1);
    int r = c & 0xFF, g = (c >> 8) & 0xFF, bl = (c >> 16) & 0xFF;
    if (a < 255) {
        if (R->tgt16) {                         /* the 565 mix, as put565 */
            uint32_t a5 = (uint32_t)(a + 4) >> 3, inv = 32 - a5;
            uint32_t mix = spread565(to565(r, g, bl)) * a5 + MIX_HALF;
            for (int y = ya; y <= yb; y++) {
                uint16_t *d = &R->tgt16[y * R->fb16_stride];
                for (int x = xa; x <= xb; x++) {
                    uint32_t m = (spread565(d[x]) * inv + mix) >> 5 & SPREAD;
                    d[x] = (uint16_t)(m | m >> 16);
                }
            }
            return;
        }
        uint32_t full = R->tgt == R->fb ? 0xFF000000u : 0;
        for (int y = ya; y <= yb; y++) {         /* plot()'s arithmetic */
            uint32_t *d = &R->tgt[y * R->tgt_w];
            for (int x = xa; x <= xb; x++) {
                uint32_t p = d[x];
                int dr = p & 0xFF, dg = (p >> 8) & 0xFF, db = (p >> 16) & 0xFF;
                int da = (p >> 24) & 0xFF;
                dr += (r - dr) * a / 255;
                dg += (g - dg) * a / 255;
                db += (bl - db) * a / 255;
                da += (255 - da) * a / 255;
                d[x] = (uint32_t)dr | dg << 8 | db << 16 | (full ? full : (uint32_t)da << 24);
            }
        }
        return;
    }
    if (R->tgt16) {
        uint16_t v = to565(r, g, bl);
        for (int y = ya; y <= yb; y++) fill16(&R->tgt16[y * R->fb16_stride + xa], v, xb - xa + 1);
        return;
    }
    for (int y = ya; y <= yb; y++) {
        uint32_t *d = &R->tgt[y * R->tgt_w];
        for (int x = xa; x <= xb; x++) d[x] = src;
    }
}

/* a filled disc as one span per row, or its outline as points every
   pixel along the circumference */
COLD void draw_circle(double x, double y, double r, bool outline, uint32_t c, double alpha)
{
    if (r <= 0 || skipping()) return;
    if (!outline) {
        for (double dy = -r; dy <= r; dy++) {
            double h = sqrt(r * r - dy * dy);
            draw_rect(x - h, y + dy, x + h, y + dy, c, alpha);
        }
        return;
    }
    int n = (int)(2 * M_PI * r) + 4;
    for (int k = 0; k < n; k++) {
        double a = 2 * M_PI * k / n, px = x + r * cos(a), py = y + r * sin(a);
        draw_rect(px, py, px, py, c, alpha);
    }
}

/* ---- text ------------------------------------------------------------- */

/* Two kinds of font: an asset (FONT chunk, glyph rectangles in one texture
   entry) and a sprite font (font_add_sprite: character c is frame c -
   first; a proportional one advances by the stored width of the glyph's
   image, a monospaced one by the sprite width). '#' is a line break in GMS1
   strings. */
static const GameFont *cur_asset(void)
{
    int f = R->font;
    return f >= 0 && f < R->g->nfonts ? &R->g->fonts[f] : NULL;
}

static const Font *cur_sprite_font(void)
{
    int f = R->font - R->g->nfonts;
    if (f < 0 || f >= R->nfonts) return NULL;
    const Font *ft = &R->fonts[f];
    return ft->sprite >= 0 && ft->sprite < R->g->nsprites ? ft : NULL;
}

/* a sprite font's frame for character c, -1 none */
static int font_frame(const Font *f, int c)
{
    if (f->map) {
        if (c < 256) return f->map[c] == 0xFFFF ? -1 : f->map[c];
        int lo = 0, hi = f->nx - 1;
        while (lo <= hi) {
            int m = (lo + hi) / 2;
            if (f->xcp[m] == (uint32_t)c) return f->xfr[m];
            if (f->xcp[m] < (uint32_t)c) lo = m + 1; else hi = m - 1;
        }
        return -1;
    }
    return c - f->first;
}

/* no font set: GameMaker's default, here DejaVu Sans at 14 px (deffont.h,
   tools/mkdeffont.py); a character outside printable ASCII as '?' */
#include "deffont.h"
static int def_glyph(int c) { return c >= 32 && c < 127 ? c - 32 : '?' - 32; }

static double glyph_adv(int c)
{
    const GameFont *a = cur_asset();
    if (!a && !cur_sprite_font()) return deffont_adv[def_glyph(c)];
    if (a) {
        const uint8_t *gl = c < 256 ? a->glyph[c] : NULL;
        int16_t shift;
        if (!gl) return 0;
        memcpy(&shift, gl + 10, 2);
        return shift * a->sx;
    }
    const Font *f = cur_sprite_font();
    if (!f) return 0;
    const Sprite *s = &R->g->sprites[f->sprite];
    int fr = font_frame(f, c);
    if (c == ' ' && f->prop) return s->w / 2 + f->sep;
    if (fr < 0 || fr >= s->nframes || !sprite_frame(R->g, s, fr)) return s->w + f->sep;
    return (f->prop ? sprite_frame(R->g, s, fr)->tw : s->w) + f->sep;
}

static double tsep = -1;          /* draw_text_ext's line separation, -1 the font's */

static double line_height(void)
{
    if (tsep >= 0) return (int)tsep;
    const GameFont *a = cur_asset();
    if (a) return a->line_h * a->sy;
    const Font *f = cur_sprite_font();
    return f ? R->g->sprites[f->sprite].h : DEFFONT_H;
}

void text_size(const char *str, int *w, int *h)
{
    int lines = 1;
    double lw = 0, mw = 0;
    for (const char *p = str; *p; ) {
        if (*p == '#') { lines++; lw = 0; p++; continue; }
        lw += glyph_adv((int)utf8_next(&p));
        if (lw > mw) mw = lw;
    }
    *w = (int)ceil(mw - 1e-9);
    *h = (int)ceil(lines * line_height() - 1e-9);
}

/* draw_text_transformed's scale; the angle is not drawn */
static double txs = 1, tys = 1;

void draw_text_scaled(double x, double y, const char *str, double xs, double ys)
{
    txs = xs; tys = ys;
    draw_text(x, y, str);
    txs = tys = 1;
}

/* In a game scaled down, a font whose letters fit at their own size in the
   height its lines already have on the panel is drawn at that size:
   Pentasma's, 9 pixels high in lines of 14, were 6 at 2/3 and are 9 again,
   crisp, and no line reaches the next. Letters of 7 pixels or more stay as
   scaled, they can be read: Livid Meadow's, 10 at 5/6, would touch the
   buttons drawn beside them. 0: as scaled. */
static double own_size(const GameFont *a, double sc, double *up)
{
    if (!a || !a->tpag || sc >= 1 || txs != 1 || tys != 1 || a->sx != 1 || a->sy != 1) return 0;
    uint16_t h = 0;
    for (int c = 'A'; c <= 'Z' && !h; c++)
        if (a->glyph[c]) memcpy(&h, a->glyph[c] + 8, 2);
    *up = h * (1 / sc - 1) / 2;                     /* centred where it was */
    return h && h * sc < 7 && h <= line_height() * sc ? 1 / sc : 0;
}

/* the same for one line w wide at x, if it was whole on the panel: no wider
   than what the panel leaves beside it, nor, from one side, than up to the
   middle, where the game may have something else (Pentasma's launch pad,
   by "CANNOT CONNECT TO SCOREBOARD SERVER", or its challenges' second
   column); never narrower than scaled */
static double own_width(double x, double w, double sc, double k)
{
    double X = (x + draw_ox) * sc, W = w * sc, T = R->tgt_w, mid = T * 0.46;
    if (R->halign == 2) X = T - X;                  /* mirrored: from the right */
    double l = R->halign == 1 ? X - W / 2 : X;
    if (W <= 0 || l < 0 || l + W > T) return k;
    double room = R->halign == 1 ? 2 * (X < T - X ? X : T - X) : X >= mid ? T - X : mid - X;
    return room >= W * k ? k : room > W ? room / W : 1;
}

void draw_text(double x, double y, const char *str)
{
    const GameFont *a = cur_asset();
    const Font *f = cur_sprite_font();
    double up = 0;
    const double sc = draw_cur_scale(), own = own_size(a, sc, &up);

    int tw, th;
    text_size(str, &tw, &th);
    double cy = R->valign == 1 ? y - th * tys / 2.0 : R->valign == 2 ? y - th * tys : y;
    if (own) cy -= up;
    const char *line = str;
    for (;;) {
        const char *e = line;
        while (*e && *e != '#') e++;
        double w = 0;
        for (const char *p = line; p < e; ) w += glyph_adv((int)utf8_next(&p));
        const double gxs = own ? own_width(x, w, sc, own) : txs, gys = own ? own : tys;
        double cx = R->halign == 1 ? x - w * gxs / 2.0 : R->halign == 2 ? x - w * gxs : x;
        /* the letters' steps are whole pixels: none rounded unlike the rest */
        if (own) cx = floor((cx + draw_ox) * sc + 0.5) / sc - draw_ox + 1e-6;
        for (const char *p = line; p < e; ) {
            int c = (int)utf8_next(&p);
            if (a) {
                /* a space only advances: Sokobrawn's sprite font has a box there */
                const uint8_t *gl = c < 256 && c != ' ' ? a->glyph[c] : NULL;
                if (gl && a->tpag) {
                    uint16_t gx, gy, gw, gh; int16_t off;
                    memcpy(&gx, gl + 2, 2); memcpy(&gy, gl + 4, 2);
                    memcpy(&gw, gl + 6, 2); memcpy(&gh, gl + 8, 2);
                    memcpy(&off, gl + 12, 2);
                    glyph_cover = true;
                    draw_part(a->tpag, gx, gy, gw, gh, cx + off * a->sx * gxs, cy,
                              gxs * a->sx, gys * a->sy, R->draw_color, R->draw_alpha);
                    glyph_cover = false;
                }
            } else if (!f) {                     /* the default font: its rows as spans */
                const uint16_t *rows = deffont_rows[def_glyph(c)];
                for (int y = 0; y < DEFFONT_H; y++)
                    for (int x = 0, bits = rows[y]; bits; ) {
                        if (!(bits & 1)) { bits >>= 1; x++; continue; }
                        int x0 = x;
                        while (bits & 1) { bits >>= 1; x++; }
                        draw_rect(cx + x0 * txs, cy + y * tys, cx + x * txs - 1, cy + (y + 1) * tys - 1,
                                  R->draw_color, R->draw_alpha);
                    }
            } else {
                const Sprite *s = &R->g->sprites[f->sprite];
                int fr = c == ' ' ? -1 : font_frame(f, c);
                if (fr >= 0 && fr < s->nframes && sprite_frame(R->g, s, fr)) {
                    const Tpag *t = sprite_frame(R->g, s, fr);
                    double gx = f->prop ? cx - t->tx * txs : cx;
                    glyph_cover = true;
                    draw_part(t, 0, 0, t->bw, t->bh, gx, cy, txs, tys, R->draw_color, R->draw_alpha);
                    glyph_cover = false;
                }
            }
            cx += glyph_adv(c) * gxs;
        }
        if (!*e) break;
        line = e + 1;
        cy += line_height() * tys;
    }
}

/* draw_text_ext: words wrapped at width w (a space where a line would
   overflow becomes a line break; w < 0 none), lines sep apart (-1 the font's) */
/* a copy of str with '#' where draw_text_ext breaks its lines; the
   caller frees it */
static char *text_wrapped(const char *str, double w, double xs)
{
    size_t n = strlen(str);
    char *b = malloc(n + 1);
    if (!b) return NULL;
    memcpy(b, str, n + 1);
    if (w >= 0) {
        double lw = 0;
        char *last_space = NULL;
        double at_space = 0;
        for (char *p = b; *p; ) {
            if (*p == '#' || *p == '\n') { *p++ = '#'; lw = 0; last_space = NULL; continue; }
            if (*p == ' ') { last_space = p; at_space = lw; }
            const char *q = p;
            lw += glyph_adv((int)utf8_next(&q));
            p = (char *)q;
            if (lw * xs > w && last_space) {
                *last_space = '#';
                lw -= at_space + glyph_adv(' ');
                last_space = NULL;
            }
        }
    }
    return b;
}

COLD void draw_text_wrap(double x, double y, const char *str, double sep, double w,
                    double xs, double ys)
{
    char *b = text_wrapped(str, w, xs);
    if (!b) return;
    tsep = sep;
    txs = xs; tys = ys;
    draw_text(x, y, b);
    txs = tys = 1;
    tsep = -1;
    free(b);
}

/* string_width_ext / string_height_ext: the size draw_text_ext gives it */
void text_size_ext(const char *str, double sep, double w, int *tw, int *th)
{
    char *b = text_wrapped(str, w, 1);
    *tw = *th = 0;
    if (!b) return;
    tsep = sep;
    text_size(b, tw, th);
    tsep = -1;
    free(b);
}

/* a line one pixel wide (Bresenham, ends included), a point, a triangle */
void draw_line(double x1, double y1, double x2, double y2, uint32_t c, double alpha)
{
    if (skipping()) return;
    int xa = (int)floor(x1), ya = (int)floor(y1), xb = (int)floor(x2), yb = (int)floor(y2);
    int dx = abs(xb - xa), dy = -abs(yb - ya), sx = xa < xb ? 1 : -1, sy = ya < yb ? 1 : -1;
    int err = dx + dy;
    for (int n = 0; n < 4096; n++) {
        draw_rect(xa, ya, xa, ya, c, alpha);
        if (xa == xb && ya == yb) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; xa += sx; }
        if (e2 <= dx) { err += dx; ya += sy; }
    }
}

/* room row r's span on the target, as draw_triangle's walk works it out:
   false when the row's centre is outside the triangle or the span empty */
static inline bool tri_span(const double *px, const double *py, const double *em,
                            double ymin, double ymax, int r, double sc, int *a2, int *b2)
{
    double y = r + 0.5;
    if (y < ymin || y >= ymax) return false;
    double lo = 1e30, hi = -1e30;
    for (int k = 0; k < 3; k++) {
        int j = k == 2 ? 0 : k + 1;
        double e0 = py[k], e1 = py[j];
        if ((y < e0) == (y < e1)) continue;
        double x = px[k] + (y - e0) * em[k];
        if (x < lo) lo = x;
        if (x > hi) hi = x;
    }
    if (lo > hi) return false;
    double l = ceil(lo - 0.5), h = ceil(hi - 0.5) - 1;
    if (h < l) return false;
    int a = (int)floor((l + draw_ox) * sc), b = (int)ceil((h + 1 + draw_ox) * sc) - 1;
    if (b < a) b = a;
    if (a < -16384) a = -16384;
    if (b > 16383) b = 16383;
    *a2 = a; *b2 = b;
    return true;
}

/* A triangle drawn smaller (sc < 1): each target row Y is the union of the
   spans of the room rows that land on it -- [ra, rb], found by two pointers
   walking the rows once -- but only the ends of that run, and the rows
   either side of the middle vertex, are worked out: the triangle's left
   edge is convex in y and its right concave, so the leftmost and rightmost
   of the run's spans are among those (and each end's span is monotone in
   its edge). Pac-Man ROM's line-of-sight shadow at 0.34 put ~3 room rows
   on each target row, every one worked out: 42% of its maze on the
   console. A run with an empty row inside it (a sliver) is walked whole. */
static void tri_rows(const double *px, const double *py, const double *em, double ymin,
                     double ymax, int r0, int r1, int Y0, int Y1, double sc, uint32_t c,
                     double alpha)
{
    /* the middle vertex's y: the rows either side of it are candidates */
    double ys[3] = { py[0], py[1], py[2] };
    double ymid = ys[0] + ys[1] + ys[2] - fmin(ys[0], fmin(ys[1], ys[2])) - fmax(ys[0], fmax(ys[1], ys[2]));
    int rm = (int)floor(ymid - 0.5);             /* rm + 0.5 <= ymid < rm + 1.5 */
    /* which room rows land on each target row depends on the scale and the
       view alone, not on the triangle: worked out once into a table for
       all of a frame's triangles (the walk below was a third of Pac-Man
       ROM's draw_triangle on the console -- found in its disassembly by the
       other session), each triangle's run its [r0, r1] part of it */
    static struct { double sc, oy; int h, base; int16_t ra[TRI_TAB], rb[TRI_TAB]; } tt;   /* sc 0: none yet */
    bool tab = R->tgt_h <= TRI_TAB;
    if (tab && (tt.sc != sc || tt.oy != draw_oy || tt.h != R->tgt_h)) {
        tt.sc = sc; tt.oy = draw_oy; tt.h = R->tgt_h;
        int rs = (int)floor(0 / sc - draw_oy) - 2;
        tt.base = rs;
        int a = rs, b = rs - 1;
        for (int Y = 0; Y < tt.h; Y++) {
            for (;;) {
                int yb = (int)ceil((a + 1 + draw_oy) * sc) - 1, ya = (int)floor((a + draw_oy) * sc);
                if (yb < ya) yb = ya;
                if (yb >= Y) break;
                a++;
            }
            while ((int)floor((b + 1 + draw_oy) * sc) <= Y) b++;
            tt.ra[Y] = (int16_t)(a - rs);
            tt.rb[Y] = (int16_t)(b - rs);
        }
    }
    /* rows that end above Y0 never reach it: start a little before it */
    int rs = (int)floor(Y0 / sc - draw_oy) - 2;
    int ra = rs > r0 ? rs : r0, rb = ra - 1;
    for (int Y = Y0; Y <= Y1; Y++) {
        if (tab) {                               /* the run, from the table */
            ra = tt.base + tt.ra[Y]; rb = tt.base + tt.rb[Y];
            if (ra < r0) ra = r0;
            if (rb > r1) rb = r1;
        } else {
            /* ra: the first row whose target rows reach Y; rb: the last that starts at or before it */
            while (ra <= r1) {
                int yb = (int)ceil((ra + 1 + draw_oy) * sc) - 1, ya = (int)floor((ra + draw_oy) * sc);
                if (yb < ya) yb = ya;
                if (yb >= Y) break;
                ra++;
            }
            while (rb + 1 <= r1 && (int)floor((rb + 1 + draw_oy) * sc) <= Y) rb++;
        }
        if (ra > rb) continue;
        int a2, b2, xa = INT32_MAX, xb = INT32_MIN;
        int va = ra, vb = rb;
        while (va <= vb && !tri_span(px, py, em, ymin, ymax, va, sc, &a2, &b2)) va++;
        if (va > vb) continue;
        xa = a2; xb = b2;
        while (vb > va && !tri_span(px, py, em, ymin, ymax, vb, sc, &a2, &b2)) vb--;
        if (vb > va) { if (a2 < xa) xa = a2; if (b2 > xb) xb = b2; }
        bool whole = false;
        for (int r = rm; r <= rm + 1 && !whole; r++) {
            if (r <= va || r >= vb) continue;
            if (tri_span(px, py, em, ymin, ymax, r, sc, &a2, &b2)) {
                if (a2 < xa) xa = a2;
                if (b2 > xb) xb = b2;
            } else whole = true;
        }
        if (whole)                               /* a sliver: every row of the run */
            for (int r = va + 1; r < vb; r++)
                if (tri_span(px, py, em, ymin, ymax, r, sc, &a2, &b2)) {
                    if (a2 < xa) xa = a2;
                    if (b2 > xb) xb = b2;
                }
        rect_px(xa, Y, xb, Y, c, alpha);
    }
}

COLD void draw_triangle(double x1, double y1, double x2, double y2, double x3, double y3,
                   bool outline, uint32_t c, double alpha)
{
    if (outline) {
        draw_line(x1, y1, x2, y2, c, alpha);
        draw_line(x2, y2, x3, y3, c, alpha);
        draw_line(x3, y3, x1, y1, c, alpha);
        return;
    }
    if (skipping()) return;
    /* Each row of the target once, and only those on it: walked in room
       rows, one span a row then scaled, Pac-Man ROM's line-of-sight shadow
       (~290 triangles a step reaching 2000 units past the room) filled
       1,400 rows a triangle, each screen row about three times at its 0.34
       scale -- 83% of its frame. A screen row gets the union of the spans
       of the room rows that drew into it before: the same pixels. */
    double sc = draw_cur_scale();
    double px[3] = { x1, x2, x3 }, py[3] = { y1, y2, y3 };
    double ymin = fmin(y1, fmin(y2, y3)), ymax = fmax(y1, fmax(y2, y3));
    int r0 = (int)floor(ymin), r1 = (int)ceil(ymax - 0.5) - 1;   /* rows whose centre is in */
    while (r1 + 0.5 >= ymax) r1--;
    while (r1 + 1 + 0.5 < ymax) r1++;
    if (r1 < r0) return;
    int Y0 = (int)floor((r0 + draw_oy) * sc), Y1 = (int)ceil((r1 + 1 + draw_oy) * sc) - 1;
    if (Y0 < 0) Y0 = 0;
    if (Y1 > R->tgt_h - 1) Y1 = R->tgt_h - 1;
    if (Y0 > Y1) return;
    /* Each target row once: walked in room rows, each row's span unioned
       into the target rows it covers (floor((r+oy)sc) .. ceil((r+1+oy)sc)-1),
       then each target row filled. Pac-Man ROM's line-of-sight shadow (~290
       triangles a step reaching 2000 units past the room) filled 1,400 rows
       a triangle, each screen row about three times at its 0.34 scale; the
       per-target-row search for its room rows that replaced that was still a
       third of the game's work on the PC. The same pixels. */
    /* each edge's slope once: a division per edge, not per edge and row */
    double em[3];
    for (int k = 0; k < 3; k++) {
        int j = (k + 1) % 3;
        em[k] = py[j] != py[k] ? (px[j] - px[k]) / (py[j] - py[k]) : 0;
    }
    if (sc < 1) {                                /* each target row from its room rows' ends */
        tri_rows(px, py, em, ymin, ymax, r0, r1, Y0, Y1, sc, c, alpha);
        return;
    }
    /* in pieces of TRI_N target rows, the tables' height (a surface can be
       taller than the panel) */
    int16_t *sxa = scr.tri.sxa, *sxb = scr.tri.sxb;
    const int R0 = r0, R1 = r1, YA = Y0, YB = Y1;
    for (int C0 = YA; C0 <= YB; C0 += TRI_N) {
        Y0 = C0;
        Y1 = C0 + TRI_N - 1 < YB ? C0 + TRI_N - 1 : YB;
        r0 = R0; r1 = R1;
        /* the room rows that can reach a target row in Y0..Y1, one more each side */
        if (sc != 1) {
            int ra = (int)floor(Y0 / sc - draw_oy) - 1, rb = (int)ceil((Y1 + 1) / sc - draw_oy) + 1;
            if (ra > r0) r0 = ra;
            if (rb < r1) r1 = rb;
        } else {
            if (Y0 - (int)draw_oy - 1 > r0) r0 = Y0 - (int)draw_oy - 1;
            if (Y1 - (int)draw_oy + 1 < r1) r1 = Y1 - (int)draw_oy + 1;
        }
        int H = Y1 - Y0 + 1;
        for (int k = 0; k < H; k++) { sxa[k] = INT16_MAX; sxb[k] = INT16_MIN; }
        bool any = false;
        for (int r = r0; r <= r1; r++) {
            double y = r + 0.5;
            if (y < ymin || y >= ymax) continue;
            int ya, yb;
            if (sc == 1) ya = yb = r + (int)draw_oy;
            else {
                ya = (int)floor((r + draw_oy) * sc);
                yb = (int)ceil((r + 1 + draw_oy) * sc) - 1;
                if (yb < ya) yb = ya;
            }
            if (yb < Y0 || ya > Y1) continue;
            double lo = 1e30, hi = -1e30;
            for (int k = 0; k < 3; k++) {
                int j = (k + 1) % 3;
                double e0 = py[k], e1 = py[j];
                if ((y < e0) == (y < e1)) continue;
                double x = px[k] + (y - e0) * em[k];
                if (x < lo) lo = x;
                if (x > hi) hi = x;
            }
            if (lo > hi) continue;
            double l = ceil(lo - 0.5), h = ceil(hi - 0.5) - 1;   /* room pixels */
            if (h < l) continue;
            int a2, b2;
            if (sc == 1) { a2 = (int)(l + draw_ox); b2 = (int)(h + draw_ox); }
            else {
                a2 = (int)floor((l + draw_ox) * sc); b2 = (int)ceil((h + 1 + draw_ox) * sc) - 1;
                if (b2 < a2) b2 = a2;
            }
            if (a2 < -16384) a2 = -16384;
            if (b2 > 16383) b2 = 16383;
            if (ya < Y0) ya = Y0;
            if (yb > Y1) yb = Y1;
            for (int Y = ya; Y <= yb; Y++) {
                if (a2 < sxa[Y - Y0]) sxa[Y - Y0] = (int16_t)a2;
                if (b2 > sxb[Y - Y0]) sxb[Y - Y0] = (int16_t)b2;
            }
            any = true;
        }
        if (!any) continue;
        for (int k = 0; k < H; k++)
            if (sxa[k] <= sxb[k]) rect_px(sxa[k], Y0 + k, sxb[k], Y0 + k, c, alpha);
    }
}

#ifndef GMR_CONSOLE
int fb_write_png(const char *path)
{
    if (R->fb16) {                               /* widen to RGBA for the file */
        uint32_t *t = malloc((size_t)R->scr_w * R->scr_h * 4);
        if (!t) return -1;
        for (int y = 0; y < R->scr_h; y++)
            for (int x = 0; x < R->scr_w; x++) {
                int p = R->fb16[y * R->fb16_stride + x];
                int r = (p >> 8 & 0xF8) | p >> 13, g = (p >> 3 & 0xFC) | (p >> 9 & 3);
                int b = (p << 3 & 0xF8) | (p >> 2 & 7);
                t[y * R->scr_w + x] = (uint32_t)r | g << 8 | b << 16 | 0xFF000000u;
            }
        int ok = stbi_write_png(path, R->scr_w, R->scr_h, 4, t, R->scr_w * 4);
        free(t);
        return ok ? 0 : -1;
    }
    return stbi_write_png(path, R->scr_w, R->scr_h, 4, R->fb, R->scr_w * 4) ? 0 : -1;
}
#endif
