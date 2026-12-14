/* Particle systems: part_system_*, part_type_*, part_emitter_* and
 * part_particles_*, as GameMaker Studio 1.x has them.
 *
 * A system holds particles and emitters, has a depth and a position (added
 * to where its particles are drawn), and by default updates once a step
 * (after End Step, part_update_all) and draws among the instances and
 * tiles at its depth (part_draw_until, from the draw loop). A type says how
 * a particle starts and changes: shape or sprite, size, scale, orientation,
 * colour and alpha over its life, blending, life, speed, direction and
 * gravity. Emitters create particles in a region, as a stream every step
 * (n a step; -n: one with chance 1/n) or as a burst.
 *
 * GameMaker draws the built-in shapes from 64x64 textures; there are none
 * here, so a shape is drawn as what it is roughly: pt_shape_pixel a pixel,
 * square a square, circle and ring an outline, everything else a disc, 64
 * pixels across at size 1. Wiggle, step and death particles are not
 * modelled: no game tried used them.
 */
#include "gm.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    bool used;
    int8_t shape, nalpha, ncol;
    bool additive, spr_anim, spr_stretch, spr_random, ang_rel, col_mix, col_rgb, col_hsv;
    int sprite;
    float size_min, size_max, size_incr, xs, ys;
    float ang_min, ang_max, ang_incr;
    uint32_t col[3];
    uint8_t rgb[6];                       /* colour_rgb / colour_hsv ranges: min, max pairs */
    float alpha[3];
    int life_min, life_max;
    float spd_min, spd_max, spd_incr, dir_min, dir_max, dir_incr, grav, grav_dir;
} PType;

typedef struct {
    float x, y, speed, dir, ang, size;
    uint32_t col;                         /* fixed at creation for mix/rgb/hsv, else unused */
    int16_t type, frame;
    int life, age;
} Particle;

typedef struct {
    bool used;
    float x1, x2, y1, y2;
    int8_t shape, dist;
    int stream_type, stream_n;
} Emitter;

typedef struct {
    bool used, auto_update, auto_draw;
    int depth;
    float x, y;
    Particle *p;
    int n, cap;
    Emitter *em;
    int nem;
} PSys;

#define MAX_PART 2000                     /* particles a system: a few KB of RAM each hundred */

static PType *types;
static int ntypes;
static PSys *systems;
static int nsystems;

static PType *type_get(double id)
{
    int k = (int)id;
    return k >= 0 && k < ntypes && types[k].used ? &types[k] : NULL;
}
static PSys *sys_get(double id)
{
    int k = (int)id;
    return k >= 0 && k < nsystems && systems[k].used ? &systems[k] : NULL;
}

static float frand(float a, float b) { return a + (float)gm_random(1) * (b - a); }

/* ---- types ------------------------------------------------------------- */

static void type_defaults(PType *t)
{
    memset(t, 0, sizeof *t);
    t->used = true;
    t->shape = 0;
    t->sprite = -1;
    t->size_min = t->size_max = 1;
    t->xs = t->ys = 1;
    t->col[0] = t->col[1] = t->col[2] = 0xFFFFFF;
    t->ncol = 1;
    t->alpha[0] = t->alpha[1] = t->alpha[2] = 1;
    t->nalpha = 1;
    t->life_min = t->life_max = 100;
}

int part_type_create(void)
{
    int k = 0;
    while (k < ntypes && types[k].used) k++;
    if (k == ntypes) {
        PType *nt = realloc(types, sizeof(PType) * (size_t)(ntypes + 8));
        if (!nt) return -1;
        types = nt;
        memset(types + ntypes, 0, sizeof(PType) * 8);
        ntypes += 8;
    }
    type_defaults(&types[k]);
    return k;
}

/* ---- systems ------------------------------------------------------------ */

int part_system_create(void)
{
    int k = 0;
    while (k < nsystems && systems[k].used) k++;
    if (k == nsystems) {
        PSys *ns = realloc(systems, sizeof(PSys) * (size_t)(nsystems + 4));
        if (!ns) return -1;
        systems = ns;
        memset(systems + nsystems, 0, sizeof(PSys) * 4);
        nsystems += 4;
    }
    systems[k] = (PSys){ .used = true, .auto_update = true, .auto_draw = true };
    return k;
}

static void sys_free(PSys *s)
{
    free(s->p);
    free(s->em);
    *s = (PSys){0};
}

/* one particle of type t at (x, y); col overrides the type's colour when
   has_col (part_particles_create_colour) */
static void spawn(PSys *s, int ti, float x, float y, bool has_col, uint32_t col)
{
    PType *t = type_get(ti);
    if (!t || s->n >= MAX_PART) return;
    if (s->n == s->cap) {
        int cap = s->cap ? s->cap * 2 : 32;
        if (cap > MAX_PART) cap = MAX_PART;
        Particle *np = realloc(s->p, sizeof(Particle) * (size_t)cap);
        if (!np) return;
        s->p = np;
        s->cap = cap;
    }
    Particle *p = &s->p[s->n++];
    p->x = x; p->y = y;
    p->speed = frand(t->spd_min, t->spd_max);
    p->dir = frand(t->dir_min, t->dir_max);
    p->ang = frand(t->ang_min, t->ang_max);
    p->size = frand(t->size_min, t->size_max);
    p->life = t->life_min + (int)gm_random(t->life_max - t->life_min + 1);
    if (p->life > t->life_max && t->life_max >= t->life_min) p->life = t->life_max;
    if (p->life < 1) p->life = 1;
    p->age = 0;
    p->type = (int16_t)ti;
    p->frame = 0;
    if (t->sprite >= 0 && t->spr_random && t->sprite < R->g->nsprites)
        p->frame = (int16_t)gm_random(R->g->sprites[t->sprite].nframes);
    if (has_col) p->col = col;
    else if (t->col_mix) {
        float f = frand(0, 1);
        uint32_t a = t->col[0], b = t->col[1], c = 0;
        for (int sh = 0; sh < 24; sh += 8) {
            float ca = (float)((a >> sh) & 255), cb = (float)((b >> sh) & 255);
            c |= (uint32_t)(ca + (cb - ca) * f + 0.5f) << sh;
        }
        p->col = c;
    } else if (t->col_rgb) {
        p->col = (uint32_t)frand(t->rgb[0], t->rgb[1]) | (uint32_t)frand(t->rgb[2], t->rgb[3]) << 8 |
                 (uint32_t)frand(t->rgb[4], t->rgb[5]) << 16;
    } else if (t->col_hsv) {
        float h = frand(t->rgb[0], t->rgb[1]) / 256 * 6, sat = frand(t->rgb[2], t->rgb[3]) / 255,
              v = frand(t->rgb[4], t->rgb[5]) / 255;
        int i = (int)h % 6;
        float f = h - (int)h, pp = v * (1 - sat), q = v * (1 - sat * f), tt = v * (1 - sat * (1 - f));
        float r = i == 0 || i == 5 ? v : i == 1 ? q : i == 4 ? tt : pp;
        float g = i == 1 || i == 2 ? v : i == 0 ? tt : i == 3 ? q : pp;
        float b = i == 3 || i == 4 ? v : i == 2 ? tt : i == 5 ? q : pp;
        p->col = (uint32_t)(r * 255) | (uint32_t)(g * 255) << 8 | (uint32_t)(b * 255) << 16;
    } else p->col = 0xFF000000u;          /* follow the type's colour 1-3 */
}

/* a point of an emitter's region */
static void region_point(const Emitter *e, float *x, float *y)
{
    for (int k = 0; k < 8; k++) {
        float u = frand(0, 1), v = frand(0, 1);
        if (e->shape == 3) v = u;                     /* line: corner to corner */
        float dx = u * 2 - 1, dy = v * 2 - 1;
        bool in = e->shape == 1 ? dx * dx + dy * dy <= 1          /* ellipse */
                : e->shape == 2 ? fabsf(dx) + fabsf(dy) <= 1      /* diamond */
                : true;
        if (in || k == 7) {
            *x = e->x1 + u * (e->x2 - e->x1);
            *y = e->y1 + v * (e->y2 - e->y1);
            return;
        }
    }
}

static void emit(PSys *s, Emitter *e, int type, int n)
{
    if (n < 0) {                                      /* one with chance 1/-n */
        if (gm_random(-n) >= 1) return;
        n = 1;
    }
    for (int k = 0; k < n; k++) {
        float x, y;
        region_point(e, &x, &y);
        spawn(s, type, x, y, false, 0);
    }
}

static void sys_update(PSys *s)
{
    for (int k = 0; k < s->nem; k++)
        if (s->em[k].used && s->em[k].stream_n) emit(s, &s->em[k], s->em[k].stream_type, s->em[k].stream_n);
    int m = 0;
    for (int k = 0; k < s->n; k++) {
        Particle *p = &s->p[k];
        PType *t = type_get(p->type);
        if (!t || ++p->age >= p->life) continue;
        p->speed += t->spd_incr;
        if (p->speed < 0) p->speed = 0;
        p->dir += t->dir_incr;
        p->ang += t->ang_incr;
        p->size += t->size_incr;
        if (p->size < 0) p->size = 0;
        float d = p->dir * (float)M_PI / 180;
        float vx = p->speed * cosf(d), vy = -p->speed * sinf(d);
        if (t->grav != 0) {                           /* gravity bends the motion */
            float g = t->grav_dir * (float)M_PI / 180;
            vx += t->grav * cosf(g);
            vy -= t->grav * sinf(g);
            p->speed = sqrtf(vx * vx + vy * vy);
            p->dir = atan2f(-vy, vx) * 180 / (float)M_PI;
        }
        p->x += vx;
        p->y += vy;
        if (t->sprite >= 0 && t->spr_anim && !t->spr_stretch) p->frame++;
        s->p[m++] = *p;
    }
    s->n = m;
}

void part_update_all(void)
{
    for (int k = 0; k < nsystems; k++)
        if (systems[k].used && systems[k].auto_update) sys_update(&systems[k]);
}

/* a value of 1, 2 or 3 stages over the particle's life */
static float stage(const float *v, int n, float f)
{
    if (n <= 1) return v[0];
    if (n == 2) return v[0] + (v[1] - v[0]) * f;
    return f < 0.5f ? v[0] + (v[1] - v[0]) * f * 2 : v[1] + (v[2] - v[1]) * (f - 0.5f) * 2;
}
static uint32_t stage_col(const uint32_t *c, int n, float f)
{
    if (n <= 1) return c[0];
    uint32_t a = c[0], b = c[1];
    if (n == 3) {
        if (f < 0.5f) f *= 2;
        else { a = c[1]; b = c[2]; f = (f - 0.5f) * 2; }
    }
    uint32_t r = 0;
    for (int sh = 0; sh < 24; sh += 8) {
        float ca = (float)((a >> sh) & 255), cb = (float)((b >> sh) & 255);
        r |= (uint32_t)(ca + (cb - ca) * f + 0.5f) << sh;
    }
    return r;
}

static void sys_draw(PSys *s)
{
    int bm = R->blend_mode;
    for (int k = 0; k < s->n; k++) {
        Particle *p = &s->p[k];
        PType *t = type_get(p->type);
        if (!t) continue;
        float f = (float)p->age / (float)p->life;
        float a = stage(t->alpha, t->nalpha, f) * (float)R->draw_alpha;
        if (a <= 0) continue;
        uint32_t c = p->col & 0xFF000000u ? stage_col(t->col, t->ncol, f) : p->col;
        R->blend_mode = t->additive ? 1 : 0;
        float x = p->x + s->x, y = p->y + s->y;
        float ang = t->ang_rel ? p->ang + p->dir : p->ang;
        if (t->sprite >= 0 && t->sprite < R->g->nsprites) {
            int nf = R->g->sprites[t->sprite].nframes, fr = p->frame;
            if (t->spr_stretch && nf > 0) fr = (int)(f * nf);
            draw_sprite(t->sprite, fr, x, y, p->size * t->xs, p->size * t->ys, ang, c, a);
            continue;
        }
        float r = 32 * p->size * t->xs;
        switch (t->shape) {
        case 0: draw_rect(x, y, x, y, c, a); break;                     /* pixel */
        case 2: draw_rect(x - r, y - r, x + r, y + r, c, a); break;     /* square */
        case 3: draw_rect(x - r, y, x + r, y, c, a); break;             /* line */
        case 5: case 6: draw_circle(x, y, r, true, c, a); break;        /* circle, ring */
        default:
            if (r < 1) draw_rect(x, y, x, y, c, a);
            else draw_circle(x, y, r, false, c, a);
        }
    }
    R->blend_mode = bm;
}

/* the draw loop's systems, nearest last: part_draw_begin() each frame,
   then part_draw_until(depth) draws every system at that depth or
   further away that is not drawn yet (INT_MIN at the end: all of them) */
static int draw_order[64], ndraw, draw_next;
void part_draw_begin(void)
{
    ndraw = draw_next = 0;
    for (int k = 0; k < nsystems && ndraw < 64; k++)
        if (systems[k].used && systems[k].auto_draw && systems[k].n) draw_order[ndraw++] = k;
    for (int a = 1; a < ndraw; a++)                   /* by depth, furthest first */
        for (int b = a; b > 0 && systems[draw_order[b]].depth > systems[draw_order[b - 1]].depth; b--) {
            int t = draw_order[b]; draw_order[b] = draw_order[b - 1]; draw_order[b - 1] = t;
        }
}
void part_draw_until(int depth)
{
    while (draw_next < ndraw && systems[draw_order[draw_next]].depth >= depth)
        sys_draw(&systems[draw_order[draw_next++]]);
}

/* ---- the GML functions ---------------------------------------------------- */

#define A(k) (k < argc ? argv[k] : v_real(0))
#define N(k) v_num(A(k))
#define FN(name) static Value f_##name(Inst *self, Inst *other, int argc, Value *argv)
#define UNUSED (void)self; (void)other; (void)argc; (void)argv
#define TYPE PType *t = type_get(N(0)); if (!t) return v_real(0)
#define SYS PSys *s = sys_get(N(0)); if (!s) return v_real(0)

FN(part_system_create) { UNUSED; return v_real(part_system_create()); }
FN(part_system_destroy) { UNUSED; SYS; sys_free(s); return v_real(0); }
FN(part_system_exists) { UNUSED; return v_real(sys_get(N(0)) != NULL); }
FN(part_system_clear) { UNUSED; SYS; s->n = 0; s->nem = 0; return v_real(0); }
FN(part_system_depth) { UNUSED; SYS; s->depth = (int)N(1); return v_real(0); }
FN(part_system_position) { UNUSED; SYS; s->x = (float)N(1); s->y = (float)N(2); return v_real(0); }
FN(part_system_automatic_update) { UNUSED; SYS; s->auto_update = v_truthy(A(1)); return v_real(0); }
FN(part_system_automatic_draw) { UNUSED; SYS; s->auto_draw = v_truthy(A(1)); return v_real(0); }
FN(part_system_update) { UNUSED; SYS; sys_update(s); return v_real(0); }
FN(part_system_drawit) { UNUSED; SYS; sys_draw(s); return v_real(0); }
FN(part_particles_create) { UNUSED; SYS; for (int k = 0; k < (int)N(4); k++) spawn(s, (int)N(3), (float)N(1), (float)N(2), false, 0); return v_real(0); }
FN(part_particles_create_color)
{
    UNUSED; SYS;
    for (int k = 0; k < (int)N(5); k++)
        spawn(s, (int)N(3), (float)N(1), (float)N(2), true, (uint32_t)N(4) & 0xFFFFFF);
    return v_real(0);
}
FN(part_particles_clear) { UNUSED; SYS; s->n = 0; return v_real(0); }
FN(part_particles_count) { UNUSED; PSys *s = sys_get(N(0)); return v_real(s ? s->n : 0); }

FN(part_type_create) { UNUSED; return v_real(part_type_create()); }
FN(part_type_destroy) { UNUSED; TYPE; t->used = false; return v_real(0); }
FN(part_type_exists) { UNUSED; return v_real(type_get(N(0)) != NULL); }
FN(part_type_clear) { UNUSED; TYPE; type_defaults(t); return v_real(0); }
FN(part_type_shape) { UNUSED; TYPE; t->shape = (int8_t)N(1); t->sprite = -1; return v_real(0); }
FN(part_type_sprite)
{
    UNUSED; TYPE;
    t->sprite = (int)N(1);
    t->spr_anim = v_truthy(A(2)); t->spr_stretch = v_truthy(A(3)); t->spr_random = v_truthy(A(4));
    return v_real(0);
}
FN(part_type_size)
{
    UNUSED; TYPE;
    t->size_min = (float)N(1); t->size_max = (float)N(2); t->size_incr = (float)N(3);
    return v_real(0);
}
FN(part_type_scale) { UNUSED; TYPE; t->xs = (float)N(1); t->ys = (float)N(2); return v_real(0); }
FN(part_type_orientation)
{
    UNUSED; TYPE;
    t->ang_min = (float)N(1); t->ang_max = (float)N(2); t->ang_incr = (float)N(3);
    t->ang_rel = v_truthy(A(5));
    return v_real(0);
}
static Value colours(PType *t, int argc, Value *argv, int n)
{
    t->col_mix = t->col_rgb = t->col_hsv = false;
    for (int k = 0; k < n; k++) t->col[k] = (uint32_t)N(1 + k) & 0xFFFFFF;
    t->ncol = (int8_t)n;
    return v_real(0);
}
FN(part_type_color1) { UNUSED; TYPE; return colours(t, argc, argv, 1); }
FN(part_type_color2) { UNUSED; TYPE; return colours(t, argc, argv, 2); }
FN(part_type_color3) { UNUSED; TYPE; return colours(t, argc, argv, 3); }
FN(part_type_color_mix) { UNUSED; TYPE; colours(t, argc, argv, 2); t->col_mix = true; return v_real(0); }
static Value ranges(PType *t, int argc, Value *argv)
{
    for (int k = 0; k < 6; k++) {
        double v = N(1 + k);
        t->rgb[k] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
    return v_real(0);
}
FN(part_type_color_rgb) { UNUSED; TYPE; ranges(t, argc, argv); t->col_mix = t->col_hsv = false; t->col_rgb = true; return v_real(0); }
FN(part_type_color_hsv) { UNUSED; TYPE; ranges(t, argc, argv); t->col_mix = t->col_rgb = false; t->col_hsv = true; return v_real(0); }
static Value alphas(PType *t, int argc, Value *argv, int n)
{
    for (int k = 0; k < n; k++) t->alpha[k] = (float)N(1 + k);
    t->nalpha = (int8_t)n;
    return v_real(0);
}
FN(part_type_alpha1) { UNUSED; TYPE; return alphas(t, argc, argv, 1); }
FN(part_type_alpha2) { UNUSED; TYPE; return alphas(t, argc, argv, 2); }
FN(part_type_alpha3) { UNUSED; TYPE; return alphas(t, argc, argv, 3); }
FN(part_type_blend) { UNUSED; TYPE; t->additive = v_truthy(A(1)); return v_real(0); }
FN(part_type_life) { UNUSED; TYPE; t->life_min = (int)N(1); t->life_max = (int)N(2); return v_real(0); }
FN(part_type_speed)
{
    UNUSED; TYPE;
    t->spd_min = (float)N(1); t->spd_max = (float)N(2); t->spd_incr = (float)N(3);
    return v_real(0);
}
FN(part_type_direction)
{
    UNUSED; TYPE;
    t->dir_min = (float)N(1); t->dir_max = (float)N(2); t->dir_incr = (float)N(3);
    return v_real(0);
}
FN(part_type_gravity) { UNUSED; TYPE; t->grav = (float)N(1); t->grav_dir = (float)N(2); return v_real(0); }

static Emitter *em_get(PSys *s, double id)
{
    int k = (int)id;
    return k >= 0 && k < s->nem && s->em[k].used ? &s->em[k] : NULL;
}
FN(part_emitter_create)
{
    UNUSED; PSys *s = sys_get(N(0));
    if (!s) return v_real(-1);
    int k = 0;
    while (k < s->nem && s->em[k].used) k++;
    if (k == s->nem) {
        Emitter *ne = realloc(s->em, sizeof(Emitter) * (size_t)(s->nem + 1));
        if (!ne) return v_real(-1);
        s->em = ne;
        s->nem++;
    }
    s->em[k] = (Emitter){ .used = true };
    return v_real(k);
}
FN(part_emitter_destroy) { UNUSED; SYS; Emitter *e = em_get(s, N(1)); if (e) e->used = false; return v_real(0); }
FN(part_emitter_destroy_all) { UNUSED; SYS; s->nem = 0; return v_real(0); }
FN(part_emitter_exists) { UNUSED; PSys *s = sys_get(N(0)); return v_real(s && em_get(s, N(1))); }
FN(part_emitter_clear)
{
    UNUSED; SYS;
    Emitter *e = em_get(s, N(1));
    if (e) *e = (Emitter){ .used = true };
    return v_real(0);
}
FN(part_emitter_region)
{
    UNUSED; SYS;
    Emitter *e = em_get(s, N(1));
    if (!e) return v_real(0);
    e->x1 = (float)N(2); e->x2 = (float)N(3); e->y1 = (float)N(4); e->y2 = (float)N(5);
    e->shape = (int8_t)N(6); e->dist = (int8_t)N(7);
    return v_real(0);
}
FN(part_emitter_burst)
{
    UNUSED; SYS;
    Emitter *e = em_get(s, N(1));
    if (e) emit(s, e, (int)N(2), (int)N(3));
    return v_real(0);
}
FN(part_emitter_stream)
{
    UNUSED; SYS;
    Emitter *e = em_get(s, N(1));
    if (e) { e->stream_type = (int)N(2); e->stream_n = (int)N(3); }
    return v_real(0);
}

static const struct { const char *name; BuiltinFn fn; } table[] = {
#define E(n) { #n, f_##n }
    E(part_system_create), E(part_system_destroy), E(part_system_exists), E(part_system_clear),
    E(part_system_depth), E(part_system_position), E(part_system_automatic_update),
    E(part_system_automatic_draw), E(part_system_update), E(part_system_drawit),
    E(part_particles_create), E(part_particles_create_color), E(part_particles_clear),
    E(part_particles_count),
    E(part_type_create), E(part_type_destroy), E(part_type_exists), E(part_type_clear),
    E(part_type_shape), E(part_type_sprite), E(part_type_size), E(part_type_scale),
    E(part_type_orientation), E(part_type_color1), E(part_type_color2), E(part_type_color3),
    E(part_type_color_mix), E(part_type_color_rgb), E(part_type_color_hsv),
    E(part_type_alpha1), E(part_type_alpha2), E(part_type_alpha3), E(part_type_blend),
    E(part_type_life), E(part_type_speed), E(part_type_direction), E(part_type_gravity),
    E(part_emitter_create), E(part_emitter_destroy), E(part_emitter_destroy_all),
    E(part_emitter_exists), E(part_emitter_clear), E(part_emitter_region),
    E(part_emitter_burst), E(part_emitter_stream),
#undef E
};

BuiltinFn part_fn(const char *name)
{
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++)
        if (!strcmp(table[i].name, name)) return table[i].fn;
    return NULL;
}
