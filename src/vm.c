/* Values and the bytecode-14 interpreter.
 *
 * Encoding (checked on a real data.win with tools/disasm.py): one
 * 32-bit word per instruction, opcode in bits 31-24, operand types in bits
 * 19-16 (type1) and 23-20 (type2), a 16-bit value in bits 15-0. Push of a
 * double/int32/string/variable and every Pop and Call carry one more word
 * (two for a double). Stack order of the compound forms, from the game:
 *   x[i] = v      push v; push inst; push i; pop.v [array]
 *   x[i] op= v    push inst; push i; dup 1; push.v [array]; ...; pop.i [array]
 *                 (value on TOP for the pop.i form)
 *   x[i]          push inst; push i; push.v [array]
 *   e.x           push e; push.v [stacktop]
 *   e.x = v       push v; push e; pop.v [stacktop]
 *   e.x op= v     push e; dup 0; push.v [stacktop]; ...; pop.i [stacktop]
 *   f(a, b)       push b; push a; call f(argc=2)      (arg0 on top)
 *   with (t) {}   push t; pushenv ->popenv; body; popenv ->body
 */
#include "gm.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- values */

Value v_undef(void) { Value v; v.u = V_TAGBITS(V_UNDEF); return v; }

/* a run-time string of n bytes, its text after the header, unfilled */
static GmStr *str_new(int n)
{
    GmStr *g = malloc(sizeof(GmStr) + (size_t)n + 1);
    g->rc = 1;
    g->len = n;
    g->key = -1;
    g->s = (char *)(g + 1);
    g->s[n] = 0;
    return g;
}

Value v_strn(const char *s, int n)
{
    GmStr *g = str_new(n);
    memcpy(g->s, s, n);
    return v_mks(g);
}

/* The string constants made so far, by index: open addressing, linear
   probing, at most half full; an entry stays (see v_dec). */
static GmStr **itab;
static uint32_t icap, icount;

static uint32_t ihash(uint32_t k) { return (k * 2654435761u) & (icap - 1); }

Value v_strconst(uint32_t k)
{
    Game *g = R->g;
    if (k >= (uint32_t)g->nstrings) return v_str("");
    if (icap) {
        for (uint32_t h = ihash(k); itab[h]; h = (h + 1) & (icap - 1))
            if (itab[h]->key == (int)k) { itab[h]->rc++; return v_mks(itab[h]); }
    }
    if (2 * (icount + 1) > icap) {              /* grow: re-place every entry */
        uint32_t ncap = icap ? icap * 2 : 256;
        GmStr **nt = calloc(ncap, sizeof(GmStr *));
        if (!nt) return v_str(game_string(g, k));
        GmStr **old = itab;
        uint32_t ocap = icap;
        itab = nt;
        icap = ncap;
        for (uint32_t j = 0; j < ocap; j++)
            if (old[j]) {
                uint32_t q = ihash((uint32_t)old[j]->key);
                while (itab[q]) q = (q + 1) & (icap - 1);
                itab[q] = old[j];
            }
        free(old);
    }
    GmStr *s = malloc(sizeof(GmStr));
    if (!s) return v_str("");
    const char *t = game_string(g, k);
    s->rc = 1;
    s->len = game_string_len(g, k);
    s->key = (int)k;
    s->s = (char *)t;                            /* never written: strings are immutable */
    uint32_t q = ihash(k);
    while (itab[q]) q = (q + 1) & (icap - 1);
    itab[q] = s;
    icount++;
    return v_mks(s);
}

Value v_str(const char *s)
{
    int n = 0;
    while (s[n]) n++;               /* not strlen: on the console a call through the firmware */
    return v_strn(s, n);
}

void v_inc(Value v)
{
    if (vt(v) == V_STR) vs(v)->rc++;
    else if (vt(v) == V_ARR) va(v)->rc++;
}

void v_dec(Value v)
{
    if (vt(v) == V_STR) {
        /* a string constant stays interned at no reference: games make
           the same ones every frame ('PRESSED', 'RIGHT'...), and on the
           console each was a malloc, a hash insert and a strlen over the
           external flash, then a free -- 5% of Maldita Castilla's level.
           There are at most nstrings of them. */
        if (--vs(v)->rc == 0 && vs(v)->key < 0) free(vs(v));
    } else if (vt(v) == V_ARR) {
        if (--va(v)->rc == 0) {
            for (int r = 0; r < va(v)->nrows; r++) {
                for (int c = 0; c < va(v)->rows[r].n; c++) v_dec(va(v)->rows[r].v[c]);
                free(va(v)->rows[r].v);
            }
            free(va(v)->rows);
            free(va(v));
        }
    }
}

double v_num(Value v)
{
    if (vt(v) == V_REAL) return v.r;
    if (vt(v) == V_STR) return atof(vs(v)->s);
    return 0;
}

const char *v_cstr(Value v) { return vt(v) == V_STR ? vs(v)->s : ""; }

bool v_truthy(Value v)
{
    if (vt(v) == V_REAL) return v.r > 0.5;
    if (vt(v) == V_STR) return vs(v)->len > 0;
    return false;
}

Value v_tostring(Value v)
{
    char b[64];
    if (vt(v) == V_STR) { v_inc(v); return v; }
    if (vt(v) != V_REAL) return v_str(vt(v) == V_UNDEF ? "undefined" : "");
    double r = v.r;
    if (r == floor(r) && fabs(r) < 1e15) gm_fmt_fixed(b, sizeof b, r, 0);
    else gm_fmt_fixed(b, sizeof b, r, 2);   /* GMS1 string(): 2 decimals */
    return v_str(b);
}

static Value *arr_slot(Value *var, int index, bool grow)
{
    if (vt(*var) != V_ARR) {
        if (!grow) return NULL;
        v_dec(*var);
        GmArr *a = calloc(1, sizeof(GmArr));
        a->rc = 1;
        *var = v_mka(a);
    }
    GmArr *a = va(*var);
    int row = index / 32000, col = index % 32000;
    if (index < 0) return NULL;
    if (row >= a->nrows) {
        if (!grow) return NULL;
        a->rows = realloc(a->rows, (row + 1) * sizeof(*a->rows));
        for (int r = a->nrows; r <= row; r++) { a->rows[r].n = 0; a->rows[r].v = NULL; }
        a->nrows = row + 1;
    }
    if (col >= a->rows[row].n) {
        if (!grow) return NULL;
        a->rows[row].v = realloc(a->rows[row].v, (col + 1) * sizeof(Value));
        for (int c = a->rows[row].n; c <= col; c++) a->rows[row].v[c] = v_real(0);
        a->rows[row].n = col + 1;
    }
    return &a->rows[row].v[col];
}

/* -------------------------------------------------------------- warnings */

/* what is a name from the game file or a literal: kept as a pointer */
static const char *seen[128];
static int nseen;
COLD void unimplemented(const char *what)
{
    for (int i = 0; i < nseen; i++)
        if (!strcmp(seen[i], what)) return;
    if (nseen < 128) seen[nseen++] = what;
    fprintf(stderr, "gmrunner: not implemented: %s\n", what);
}

/* ------------------------------------------------------------ variables */

/* One value stack for all nested calls (a script calling a script, a
   builtin running an event): each vm_run takes the part above its caller's
   live values. Not on the C stack, which on the console is a few KB. */
#define VSTACK 256                   /* measured peak: 10 (both games) */
static Value *vstack;                /* made by vars_make: the console's fast memory */
static int vtop;
static const void **vjump;           /* vm_run's: opcode byte -> its handler */

/* VARI index -> builtin id (>= 0), or VB_NONE, or one of the argument
   names: decided once from the name, not by comparing it on every read */
enum { VB_NONE = -1, VB_ARGC = -2, VB_ARGV = -3, VB_ARG0 = -100 };   /* VB_ARG0 - k: argumentk */
static int16_t *var_builtin;
/* VARI index -> one of the built-ins read most (VF_*), read inline by push
   for self: x, y, room_width, image_index and the look -- 57% of
   Pentasma's variable reads went through get_var and builtin_get's
   switches. builtin_get's own values. */
enum { VF_NONE, VF_X, VF_Y, VF_IMAGE_INDEX, VF_SPRITE, VF_ROOM_W, VF_ROOM_H,
       VF_XSCALE, VF_YSCALE, VF_ANGLE, VF_ALPHA, VF_BLEND };
static uint8_t *var_fast;
static BuiltinFn *func_fn;          /* FUNC index -> engine function or NULL,
                                       looked up by name once, not per call */

COLD static void vars_make(void)
{
    vstack = malloc(VSTACK * sizeof(Value));
    Game *g = R->g;
    var_builtin = malloc((g->nvars ? (size_t)g->nvars : 1) * sizeof(int16_t));
    for (int i = 0; i < g->nvars; i++) {
        const char *nm = game_var_name(g, i);
        int b;
        if (strncmp(nm, "argument", 8)) b = builtin_var_id(nm);
        else if (!nm[8]) b = VB_ARGV;
        else if (!strcmp(nm + 8, "_count")) b = VB_ARGC;
        else {
            int k = atoi(nm + 8);                /* past any argc: reads 0 */
            b = VB_ARG0 - (k < 0 || k > 999 ? 999 : k);
        }
        var_builtin[i] = (int16_t)b;
    }
    static const char *const fast[] = { NULL, "x", "y", "image_index", "sprite_index",
        "room_width", "room_height", "image_xscale", "image_yscale", "image_angle",
        "image_alpha", "image_blend" };
    var_fast = calloc(g->nvars ? (size_t)g->nvars : 1, 1);
    for (int i = 0; i < g->nvars; i++)
        for (int k = 1; k < (int)(sizeof fast / sizeof *fast); k++)
            if (var_builtin[i] >= 0 && var_builtin[i] == builtin_var_id(fast[k])) var_fast[i] = (uint8_t)k;
    func_fn = calloc((size_t)(g->nfuncs ? g->nfuncs : 1), sizeof(BuiltinFn));
    for (int i = 0; i < g->nfuncs; i++)
        if (g->func_script[i] < 0) func_fn[i] = builtin_fn(game_func_name(g, i));
}

static inline void vars_init(void) { if (!var_builtin) vars_make(); }

/* a code entry's local variables (`var`), by VARI index: a small map made
   on the first write -- most entries have none */
typedef struct Local { int var; Value v; } Local;

typedef struct Frame {
    Inst *self, *other;
    int argc;
    Value *argv;
    Local *loc;
    int nloc, cap;
} Frame;

static Value *local_slot(Frame *f, int var, bool create)
{
    for (int k = 0; k < f->nloc; k++)
        if (f->loc[k].var == var) return &f->loc[k].v;
    if (!create) return NULL;
    if (f->nloc == f->cap) {
        f->cap = f->cap ? f->cap * 2 : 4;
        f->loc = realloc(f->loc, sizeof(Local) * (size_t)f->cap);
    }
    f->loc[f->nloc].var = var;
    f->loc[f->nloc].v = v_real(0);
    return &f->loc[f->nloc++].v;
}

/* the instance a variable reference names: self, other, an object's first
   instance, or an instance id taken from the stack */
static Inst *resolve_inst(Frame *f, int it)
{
    if (it == -1) return f->self;
    if (it == -2) return f->other;
    if (it >= 100000) return inst_by_id(it);
    if (it >= 0) {
        /* obj.var names the object's first instance: a scan of every
           instance with object_is each, for obj_player.y read by every
           platform in a with (5% of a Maldita Castilla level frame). The
           answer stands until the list loses an entry or one changes its
           object (inst_epoch) or it dies; none is ever inserted before it. */
        static struct { int obj; uint32_t epoch; Inst *i; } memo[32];
        unsigned m = (unsigned)it & 31;
        if (memo[m].obj == it && memo[m].epoch == inst_epoch && memo[m].i && !memo[m].i->dead)
            return memo[m].i;
        for (int k = 0; k < R->ninst; k++) {
            Inst *i = R->inst[k];
            if (!i->dead && object_is(i->obj, it)) {
                memo[m].obj = it;
                memo[m].epoch = inst_epoch;
                memo[m].i = i;
                return i;
            }
        }
    }
    return NULL;
}

/* global var's Value; NULL when it was never written and create is false
   (or out of memory). A pointer is good until the next create. */
static Value *global_slot(int var, bool create)
{
    if (var < 0 || var >= R->g->nvars) return NULL;
    int k = R->gslot[var];
    if (k) return &R->globals[k - 1];
    if (!create || R->nglobals >= 0xFFFF) return NULL;
    if (R->nglobals == R->capglobals) {
        int cap = R->capglobals ? R->capglobals * 2 : 64;
        Value *ng = realloc(R->globals, sizeof(Value) * (size_t)cap);
        if (!ng) return NULL;
        R->globals = ng;
        R->capglobals = cap;
    }
    Value *v = &R->globals[R->nglobals++];
    *v = v_real(0);
    R->gslot[var] = (uint16_t)R->nglobals;
    return v;
}

static Value get_var(Frame *f, int var, int it, bool arr, int index)
{
    int vb = var_builtin[var];
    if (it == -7) {                              /* local */
        Value *v = local_slot(f, var, false);
        if (!v) return v_real(0);
        if (arr) { v = arr_slot(v, index, false); if (!v) return v_real(0); }
        v_inc(*v);
        return *v;
    }
    if (vb <= VB_ARGC) {                         /* argument, argument_count, argumentk */
        if (vb == VB_ARGC) return v_real(f->argc);
        int k = vb == VB_ARGV ? (arr ? index : 0) : VB_ARG0 - vb;
        if (k >= 0 && k < f->argc) { v_inc(f->argv[k]); return f->argv[k]; }
        return v_real(0);
    }
    if (it == -5) {                              /* global */
        if (var_builtin[var] >= 0) {
            bool h;
            Value v = builtin_get(f->self, var_builtin[var], arr ? index : 0, &h);
            if (h) return v;
        }
        Value *v = global_slot(var, false);
        if (!v) return v_real(0);
        if (arr) { v = arr_slot(v, index, false); if (!v) return v_real(0); }
        v_inc(*v);
        return *v;
    }
    Inst *i = it == -1 ? f->self : resolve_inst(f, it);   /* self, the usual: no call */
    if (var_builtin[var] >= 0) {
        bool h;
        Value v = builtin_get(i, var_builtin[var], arr ? index : 0, &h);
        if (h) return v;
    }
    if (!i) return v_real(0);
    Value *v = inst_var(i, var, false);
    if (!v) return v_real(0);
    if (arr) { v = arr_slot(v, index, false); if (!v) return v_real(0); }
    v_inc(*v);
    return *v;
}

/* takes ownership of val */
static void set_var(Frame *f, int var, int it, bool arr, int index, Value val)
{
    Value *slot;
    int vb = var_builtin[var];
    if (it != -7 && vb <= VB_ARGC && vb != VB_ARGC) {
        /* argumentk written: the frame's own argument, as get_var reads it
           (Biomass's approach() does argument0 += argument2 and returns it;
           kept in the instance, the script returned the value it was given
           and nothing in the game moved). The caller frees argv after. */
        int k = vb == VB_ARGV ? (arr ? index : 0) : VB_ARG0 - vb;
        if (k >= 0 && k < f->argc) { v_dec(f->argv[k]); f->argv[k] = val; }
        else v_dec(val);
        return;
    }
    if (it == -7) {
        slot = local_slot(f, var, true);
    } else if (it == -5 && var_builtin[var] < 0) {
        slot = global_slot(var, true);
        if (!slot) { v_dec(val); return; }
    } else {
        Inst *i = it == -5 || it == -1 ? f->self : resolve_inst(f, it);
        if (var_builtin[var] >= 0 &&
            builtin_set(i, var_builtin[var], arr ? index : 0, val)) {
            v_dec(val);
            return;
        }
        if (it == -5) {
            slot = global_slot(var, true);
            if (!slot) { v_dec(val); return; }
        }
        else {
            if (!i) { v_dec(val); return; }
            slot = inst_var(i, var, true);
            if (!slot) { v_dec(val); return; }   /* out of memory */
        }
    }
    if (arr) {
        slot = arr_slot(slot, index, true);
        if (!slot) { v_dec(val); return; }
    }
    v_dec(*slot);
    *slot = val;
}

/* ----------------------------------------------------------- interpreter */

int vm_stack_peak;                   /* high-water mark, in values */

typedef struct Env {
    Inst *self, *other;
    Inst **list;
    int n, idx;
} Env;

/* The value helpers' common case inline in the interpreter: a real needs
   no reference count, reads as itself, is true above 0.5. vm_run called
   v_dec, v_num, v_truthy and v_real out of line for every operand of every
   instruction; the string and array cases still go to them. */
static inline void vdec(Value v) { int t = vt(v); if (t == V_STR || t == V_ARR) v_dec(v); }
static inline double vnum(Value v) { return vt(v) == V_REAL ? v.r : v_num(v); }
static inline bool vtruthy(Value v) { return vt(v) == V_REAL ? v.r > 0.5 : v_truthy(v); }
static inline Value vreal(double r) { Value v; v_setr(&v, r); return v; }
static inline void vinc(Value v) { int t = vt(v); if (t == V_STR || t == V_ARR) v_inc(v); }
/* an int as a real: never a NaN, so no canonicalising test */
static inline Value vint(int32_t i) { Value v; v.r = (double)i; return v; }

static int cmp_vals(Value a, Value b, int *eq)
{
    if (vt(a) == V_STR && vt(b) == V_STR) {
        /* the same string (a constant compared with itself, now that
           constants stay interned) needs no look; else a byte loop here --
           on the console strcmp is a call through the firmware's table, 2%
           of Maldita Castilla's level for 'RIGHT' == 'RIGHT' and the like */
        if (vs(a) == vs(b)) { *eq = 1; return 0; }
        const unsigned char *p = (const unsigned char *)vs(a)->s, *q = (const unsigned char *)vs(b)->s;
        while (*p && *p == *q) { p++; q++; }
        int c = (int)*p - (int)*q;
        *eq = c == 0;
        return c;
    }
    double x = vnum(a), y = vnum(b);       /* reals read in line: v_num was a call per operand */
    if (fabs(x - y) < 1e-5) { *eq = 1; return 0; }
    *eq = 0;
    return x < y ? -1 : 1;
}

/* is o (0 less, 1 equal, 2 greater) what compare op asks for? 0x11 to 0x16
   are lt, le, eq, ne, ge, gt: three bits each. cmp_real is cmp_vals for two
   reals (a NaN is greater, as there). */
static inline bool cmp_is(int op, int o)
{
    return (1u | 3u << 3 | 2u << 6 | 5u << 9 | 6u << 12 | 4u << 15) >> ((op - 0x11) * 3 + o) & 1;
}
static inline bool cmp_real(int op, double x, double y)
{
    return cmp_is(op, fabs(x - y) < 1e-5 ? 1 : x < y ? 0 : 2);
}

static int64_t to_int(Value v) { return (int64_t)vnum(v); }

/* game_ref's common case inline: a pack's references are in the bytecode
   (refs_inline), two words read; the chained form still goes to data.c.
   Out of line it was ~4% of the interpreter's time on the console. The
   caller knows whether it is a call (game_ref looks at the opcode for it)
   and keeps refs_inline in a local: 3% of Pentasma's frame was this. */
static inline int vm_ref(const Game *g, bool inl, const uint32_t *ins, bool call)
{
    if (inl) {
        int idx = (int)(ld32(ins + 1) & 0x00FFFFFF);
        return call ? (int)(idx | 0x40000000) : idx;
    }
    return game_ref(g, ins);
}

/* --------------------------------------------------- draw-only code */

/* Whether a code entry only draws: run on a frame the console does not
   show, it changes nothing a later frame sees. Read once from its
   bytecode: every variable it writes is a local (var), and every function
   it calls draws, reads or computes -- no random number, no surface
   target, no instance made or destroyed, no event_inherited -- or is one
   the runner does not implement (which does nothing), or a script of the
   game's that is itself such code: Pentasma's interface, 25,000 of the
   42,000 instructions of a frame not shown, was run for one call to a
   script that returns a global. Its draws
   are dropped anyway on such a frame (draw_skip). Pentasma's mountains,
   stars and interface are such entries: 70% of its bytecode, run every
   frame for one drawn in four. The draw state (draw_set_*) is the one
   thing such code may set: a frame repeats the last one's settings. */
static bool draw_only_fn(int fi)
{
    if (!func_fn[fi]) return true;               /* not implemented: does nothing */
    const char *n = game_func_name(R->g, fi);
    static const char *const pre[] = {
        "draw_", "string", "real", "floor", "ceil", "round", "abs", "sign", "min", "max",
        "clamp", "sqr", "power", "sin", "cos", "tan", "arcsin", "arccos", "arctan",
        "degtorad", "radtodeg", "lengthdir_", "point_direction", "point_distance",
        "make_color", "make_colour", "color_get", "colour_get", "merge_color", "merge_colour",
        "sprite_get_", "font_get", "lerp", "frac", "mean", "median", "dsin", "dcos", "dtan",
        "ord", "chr", "is_", "ds_list_size", "ds_list_find_value", "ds_map_find_value",
        "ds_map_exists", "ds_grid_get", "ds_grid_width", "ds_grid_height", "instance_exists",
        "instance_number", "keyboard_check", "surface_exists", NULL };
    for (int k = 0; pre[k]; k++)
        if (!strncmp(n, pre[k], strlen(pre[k]))) return true;
    return false;
}

COLD static bool draw_only_code(int code, int depth)
{
    static uint8_t *memo;                        /* per code: 0 not known, 1 yes, 2 no */
    Game *g = R->g;
    if (code < 0 || code >= g->ncodes) return false;
    if (!memo && !(memo = calloc((size_t)g->ncodes, 1))) return false;
    if (memo[code]) return memo[code] == 1;
    memo[code] = 2;                              /* a script that calls itself: no */
    vars_init();
    const Code cc = game_code(g, code);
    const uint32_t *ip = cc.ins, *end = cc.ins + cc.nwords;
    const uint8_t *op14 = g->op14;
    bool ok = true;
    while (ok && ip < end) {
        uint32_t w = ld32(ip);
        int op = op14[w >> 24], t = (int)((w >> 16) & 0xF);
        if (op == 0xC4 && t == 0xF) { ip++; continue; }
        switch (op) {
        case 0xC4: case 0xC0:                    /* push: its operand's words */
            if (t == 0 || t == 3) ip += 3;
            else if (t == 1 || t == 2 || t == 4 || t == 5 || t == 6) ip += 2;
            else if (t == 0xF) ip++;
            else ok = false;
            break;
        case 0x41: {                             /* pop: to a local named in the instruction */
            int kind = ip + 1 < end ? (int)(ld32(ip + 1) >> 24) : 0;
            if (kind == 0x00 || kind == 0x80 || (int16_t)(w & 0xFFFF) != -7) ok = false;
            ip += 2;
            break;
        }
        case 0xDA: {                             /* call */
            int ref = vm_ref(g, g->refs_inline, ip, true);
            int fi = ref & 0x3FFFFFFF;
            if (ref < 0 || fi >= g->nfuncs) ok = false;
            else if (g->func_script[fi] < 0) ok = draw_only_fn(fi);
            else ok = depth < 8 && draw_only_code(g->script_code[g->func_script[fi]], depth + 1);
            ip += 2;
            break;
        }
        case 0x03: case 0x04: case 0x05: case 0x06: case 0x07: case 0x08: case 0x09: case 0x0A:
        case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F: case 0x10: case 0x11: case 0x12:
        case 0x13: case 0x14: case 0x15: case 0x16: case 0xFD: case 0x82: case 0x9D: case 0x9E:
        case 0x9F: case 0xB7: case 0xB8: case 0xB9: case 0xBB: case 0xBC: case 0xFF:
            ip++;
            break;
        default:
            ok = false;
        }
    }
    memo[code] = ok ? 1 : 2;
    return ok;
}

bool vm_code_draw_only(int code) { return draw_only_code(code, 0); }

/* The code entries that run most, copied from the file into RAM. On the
   console the file is external flash: a line of the data cache missed there
   costs ten times one missed in RAM, and the cache loses them all to a walk
   over the instances. An entry is copied at its HOT_RUNS'th run in a room,
   while there is room for it; a new room starts again. Only for a pack
   whose references are in the instructions: the other form is looked up by
   an instruction's address. */
#define HOT_MAX 120
#define HOT_RUNS 64
#define HOT_POOL (12 * 1024)
static struct { const uint32_t *ins; int nwords; } hot[HOT_MAX];
static uint8_t *hot_of;              /* per code: its runs so far, or 128 + its place in hot[] */
static uint32_t *hot_pool;
static int nhot, hot_words;
static bool hot_off;

void vm_new_room(void)
{
    if (!hot_of) return;                         /* no event is running: load_room */
    memset(hot_of, 0, (size_t)R->g->ncodes);
    nhot = hot_words = 0;
}

static void hot_run(int code, const uint32_t *ins, int nwords)
{
    if (hot_off) return;
    if (!hot_of) {
        if (!R->g->refs_inline || !(hot_pool = gmr_fast_malloc(HOT_POOL)) ||
            !(hot_of = calloc((size_t)R->g->ncodes, 1))) { hot_off = true; return; }
    }
    if (hot_of[code] < HOT_RUNS) { hot_of[code]++; return; }
    if (nhot == HOT_MAX || nwords <= 0 || hot_words + nwords > HOT_POOL / 4) return;
    uint32_t *to = hot_pool + hot_words;
    for (int k = 0; k < nwords; k++) to[k] = ld32(ins + k);
    hot[nhot].ins = to;
    hot[nhot].nwords = nwords;
    hot_words += nwords;
    hot_of[code] = (uint8_t)(128 + nhot++);
}

Value vm_run(int code, Inst *self, Inst *other, int argc, Value *argv)
{
    Game *g = R->g;
    vars_init();
    if (code < 0 || code >= g->ncodes) return vreal(0);
    const uint32_t *ins;
    int n;
    if (hot_of && hot_of[code] >= 128) {
        ins = hot[hot_of[code] - 128].ins;
        n = hot[hot_of[code] - 128].nwords;
    } else {
        const Code c = game_code(g, code);
        ins = c.ins;
        n = c.nwords;
        hot_run(code, ins, n);
    }
    const uint8_t *const op14 = g->op14;        /* in a register, not reloaded each op */
    const bool refs_inline = g->refs_inline;

    Frame f = { self, other, argc, argv, NULL, 0, 0 };
    const int base = vtop;
    /* tp: past the top value. In a register, and the values found from it */
    Value *const st = &vstack[base], *const lim = vstack + VSTACK, *tp = st;
    int hw = 0;
    Env env[32];
    int nenv = 0;
    /* a local's address, not __builtin_frame_address: that one takes a
       register from the whole loop */
    if (__builtin_expect((uintptr_t)env < gmr_stack_mark, 0))
        gmr_stack_deep((uintptr_t)env, game_code(g, code).name);
    Value ret = vreal(0);

#ifdef GMR_CONSOLE                        /* the peak is the PC's --stats only */
#define PUSH(v) do { if (tp >= lim) goto overflow; *tp++ = (v); } while (0)
#else
#define PUSH(v) do { if (tp >= lim) goto overflow; *tp++ = (v); \
                     if (tp - st > hw) hw = (int)(tp - st); } while (0)
#endif
#define POP() (tp > st ? *--tp : vreal(0))

    /* Threaded dispatch: every handler ends by decoding the next
       instruction and jumping straight to its handler (GCC's labels as
       values), instead of returning to one switch: no bounds check and no
       jump back, and each handler's jump is predicted on its own. A
       handler takes only the fields it uses: T1 the type, LOW the low 16
       bits, BOFF a branch's signed word offset in 23 bits (bytecode 15
       leaves bit 23 clear on popenv's backward jump; 14 never needs it).
       jump is jt by the file's own opcode byte, op14 already applied: one
       table read a dispatch. A handler of several kinds works out its op;
       a compare's is 0x10 + kind (bytecode 15's cmp has it in its bits). */
#define T1 ((int)((w >> 16) & 0xF))
#define LOW ((int16_t)(w & 0xFFFF))
#define BOFF ((int32_t)(w << 9) >> 9)
#ifdef GMR_CONSOLE
#define COUNT_OP() ((void)0)
#else
#define COUNT_OP() (R->st_ops++)
#endif
#define NEXT do {                                                    \
        if (ip >= end) goto done;                                      \
        w = ld32(ip);                                                \
        COUNT_OP();                                                  \
        goto *jump[w >> 24];                                         \
    } while (0)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Woverride-init"
    static const void *const jt[0x100] = {
        [0 ... 0xFF] = &&op_bad,
        [0x03] = &&op_03,
        [0x04] = &&op_mul,
        [0x05] = &&op_div,
        [0x06] = &&op_arith,
        [0x07] = &&op_arith,
        [0x08] = &&op_add,
        [0x09] = &&op_sub,
        [0x0A] = &&op_arith,
        [0x0B] = &&op_arith,
        [0x0C] = &&op_arith,
        [0x0F] = &&op_arith,
        [0x10] = &&op_arith,
        [0x0D] = &&op_0d,
        [0x0E] = &&op_0e,
        [0x11] = &&op_11,
        [0x12] = &&op_11,
        [0x13] = &&op_11,
        [0x14] = &&op_11,
        [0x15] = &&op_11,
        [0x16] = &&op_11,
        [0x41] = &&op_41,
        [0x82] = &&op_82,
        [0x9D] = &&op_9d,
        [0x9E] = &&op_9e,
        [0x9F] = &&op_9f,
        [0xB7] = &&op_b7,
        [0xB8] = &&op_b8,
        [0xB9] = &&op_b8,
        [0xBB] = &&op_bb,
        [0xBC] = &&op_bc,
        [0xC0] = &&op_c0,
        [0xC4] = &&op_c4,
        [0xDA] = &&op_da,
        [0xFF] = &&op_ff,
        [0xFD] = &&op_cmp15,
    };
#pragma GCC diagnostic pop
    /* the next instruction by pointer, not ins[pc]: one register, no
       index scaled and added on every dispatch */
    const uint32_t *ip = ins, *const end = ins + n;
    int op;
    uint32_t w;
    if (!vjump) {
        vjump = malloc(256 * sizeof *vjump);
        for (int k = 0; k < 256; k++) vjump[k] = jt[op14[k]];
    }
    const void *const *const jump = vjump;
    NEXT;
    /* two reals, by far the usual, without op_arith's switch */
#define ARITH(label, expr) label:                                    \
        if (tp > st + 1 && vt(tp[-1]) == V_REAL && vt(tp[-2]) == V_REAL) { \
            const double y = tp[-1].r, x = tp[-2].r;         \
            tp--;                                                    \
            v_setr(&tp[-1], expr);                               \
            ip++;                                                    \
            NEXT;                                                    \
        }                                                            \
        goto op_arith;
    ARITH(op_add, x + y)
    ARITH(op_sub, x - y)
    ARITH(op_mul, x * y)
    ARITH(op_div, y != 0 ? x / y : 0)
#undef ARITH
    op_cmp15:                             /* bytecode 15's cmp: its kind as 14's op */
        op = 0x10 + (int)((w >> 8) & 0xFF);
        if (op < 0x11 || op > 0x16) goto op_bad;
        goto compare;
    op_03: {                              /* conv t1 -> t2 */
        int t2 = (int)((w >> 20) & 0xF);
        if (tp > st && (t2 == 2 || t2 == 3) && vt(tp[-1]) == V_REAL)
            tp[-1].r = (double)(int64_t)tp[-1].r;
        else if (tp > st && t2 == 4) {
            Value v = tp[-1];
            tp[-1] = vreal(vtruthy(v));
            vdec(v);
        }
        ip++;
        NEXT;
    }
    op_arith: {                           /* mul div rem mod add sub and or xor shl shr */
        Value b = POP(), a = POP(), r;
        op = op14[w >> 24];
        if (op == 0x08 && vt(a) == V_STR && vt(b) == V_STR) {
            int la = vs(a)->len, lb = vs(b)->len;
            GmStr *s = str_new(la + lb);
            memcpy(s->s, vs(a)->s, la);
            memcpy(s->s + la, vs(b)->s, lb);
            r = v_mks(s);
        } else {
            double x = vnum(a), y = vnum(b);
            switch (op) {
            case 0x04: r = vreal(x * y); break;
            case 0x05: r = vreal(y != 0 ? x / y : 0); break;
            case 0x06: r = vreal(y != 0 ? trunc(x / y) : 0); break;
            case 0x07: r = vreal(y != 0 ? fmod(x, y) : 0); break;
            case 0x08: r = vreal(x + y); break;
            case 0x09: r = vreal(x - y); break;
            case 0x0A: r = vreal((double)(to_int(a) & to_int(b))); break;
            case 0x0B: r = vreal((double)(to_int(a) | to_int(b))); break;
            case 0x0C: r = vreal((double)(to_int(a) ^ to_int(b))); break;
            case 0x0F: r = vreal((double)(to_int(a) << to_int(b))); break;
            default:   r = vreal((double)(to_int(a) >> to_int(b))); break;
            }
        }
        vdec(a); vdec(b);
        PUSH(r);
        ip++;
        NEXT;
    }
    op_0d: {                              /* neg */
        Value a = POP();
        PUSH(vreal(-vnum(a)));
        vdec(a);
        ip++;
        NEXT;
    }
    op_0e: {                              /* not: logical on bool */
        Value a = POP();
        if (T1 == 4) PUSH(vreal(!vtruthy(a)));
        else PUSH(vreal((double)(~to_int(a))));
        vdec(a);
        ip++;
        NEXT;
    }
    op_11:
        op = op14[w >> 24];
    compare: {
        Value b = POP(), a = POP();
        bool r;
        if (vt(a) == V_REAL && vt(b) == V_REAL) r = cmp_real(op, a.r, b.r);
        else {
            int eq, c2 = cmp_vals(a, b, &eq);
            r = cmp_is(op, eq ? 1 : c2 < 0 ? 0 : 2);
        }
        vdec(a); vdec(b);
        if (ip + 1 < end) {
            /* a compare is nearly always followed by bt/bf: take the branch
               here, without pushing the bool for it to pop and test (a
               quarter of Pentasma's compares and branches were this pair) */
            uint32_t w2 = ld32((ip + 1));
            int op2 = op14[w2 >> 24];
            if (op2 == 0xB8 || op2 == 0xB9) {
                COUNT_OP();                   /* the branch, as if dispatched */
                if ((op2 == 0xB8) == r) ip += 1 + ((int32_t)(w2 << 9) >> 9);
                else ip += 2;
                NEXT;
            }
        }
        PUSH(vint(r));
        ip++;
        NEXT;
    }
    op_c4: {                              /* bytecode 15's pushi: push.e */
        if (T1 != 0xF) goto op_c0;
        /* What nearly always follows a pushi is taken here: the conv to a
           variable, which changes nothing in a real, and then the sum,
           product or compare (with its branch) of a real by it, or the
           branch on it that ends an && or || -- no constant pushed for the
           next handler to pop, none dispatched. A third of Pentasma's
           instructions. */
        const double k = LOW;
        ip++;
        uint32_t w2 = ip < end ? ld32(ip) : 0;
        int op2 = ip < end ? op14[w2 >> 24] : 0;
        if (op2 == 0x03 && ((w2 >> 20) & 0xF) != 4) {
            COUNT_OP();
            ip++;
            w2 = ip < end ? ld32(ip) : 0;
            op2 = ip < end ? op14[w2 >> 24] : 0;
        }
        if (tp > st && vt(tp[-1]) == V_REAL) {
            double x = tp[-1].r;
            if (op2 == 0xFD) op2 = 0x10 + (int)((w2 >> 8) & 0xFF);
            if (op2 >= 0x11 && op2 <= 0x16) {
                const bool r = cmp_real(op2, x, k);
                COUNT_OP();
                ip++;
                if (ip < end) {
                    w2 = ld32(ip);
                    op2 = op14[w2 >> 24];
                    if (op2 == 0xB8 || op2 == 0xB9) {
                        COUNT_OP();
                        tp--;
                        if ((op2 == 0xB8) == r) ip += (int32_t)(w2 << 9) >> 9;
                        else ip++;
                        NEXT;
                    }
                }
                tp[-1] = vint(r);
                NEXT;
            }
            if (op2 == 0x08) x += k;
            else if (op2 == 0x09) x -= k;
            else if (op2 == 0x04) x *= k;
            else if (op2 == 0x05) x = k != 0 ? x / k : 0;
            else goto pushk;
            COUNT_OP();
            v_setr(&tp[-1], x);
            ip++;
            NEXT;
        }
    pushk:
        if (op2 == 0xB8 || op2 == 0xB9) {
            COUNT_OP();
            if ((op2 == 0xB8) == (k > 0.5)) ip += (int32_t)(w2 << 9) >> 9;
            else ip++;
            NEXT;
        }
        PUSH(vint((int32_t)k));
        NEXT;
    }
    op_41: {                              /* pop.v */
        int ref = vm_ref(g, refs_inline, ip, false);
        uint32_t opw = ld32((ip + 1));
        int kind = (int)(opw >> 24);
        int it = LOW, index = 0;
        bool arr = false;
        if (kind != 0x00 && kind != 0x80 && tp > st && ref >= 0 && var_builtin[ref] == VB_NONE &&
            (it == -7 || (it == -1 && f.self))) {   /* set_var's answer, no call */
            Value *v = it == -7 ? local_slot(&f, ref, true) : inst_var(f.self, ref, true);
            Value val = *--tp;
            if (v) { vdec(*v); *v = val; } else vdec(val);
            ip += 2;
            NEXT;
        }
        /* A compound assignment (x.v += 1, a[i] *= 2) is emitted as pop.i.*
           and leaves the VALUE on top, the instance/index under it; a plain
           one (pop.v.*) pushes the value first. Read in the wrong order the
           instance id lands in the variable: Maldita Castilla's
           `nnn.hspeed *= -1.5` sent the player off at 103,440 px a frame. */
        bool value_on_top = T1 == 2 && (kind == 0x00 || kind == 0x80);
        Value val = value_on_top ? POP() : vreal(0);
        if (kind == 0x00) {
            index = (int)to_int(tp[-1]); vdec(POP());
            Value iv = POP(); it = (int)to_int(iv); vdec(iv);
            arr = true;
        } else if (kind == 0x80) {
            Value iv = POP(); it = (int)to_int(iv); vdec(iv);
        }
        if (!value_on_top) val = POP();
        if (ref >= 0) set_var(&f, ref, it, arr, index, val);
        else vdec(val);
        ip += 2;
        NEXT;
    }
    op_82: {                              /* dup */
        int k = (w & 0xFF) + 1;
        for (int j = 0; j < k; j++) {
            Value v = tp[-k];                    /* tp goes up with each */
            v_inc(v);
            PUSH(v);
        }
        ip++;
        NEXT;
    }
    op_9d: ret = POP(); goto done;        /* ret */
    op_9e: goto done;                     /* exit */
    op_9f: vdec(POP()); ip++; NEXT;      /* popz */
    op_b7: ip += BOFF; NEXT;
    op_b8: {
        Value v = POP();
        bool t = vtruthy(v);
        vdec(v);
        if ((op14[w >> 24] == 0xB8) == t) ip += BOFF; else ip++;
        NEXT;
    }
    op_bb: {                              /* pushenv */
        Value tv = POP();
        int target = (int)to_int(tv);
        vdec(tv);
        if (nenv >= 32) { fprintf(stderr, "with nested too deep\n"); goto done; }
        Env *e = &env[nenv++];
        e->self = f.self; e->other = f.other;
        Inst **lst = NULL;
        e->n = target_list(target, f.self, f.other, &lst);
        e->list = lst;
        e->idx = 0;
        if (e->n == 0) { ip += BOFF; NEXT; }
        f.other = e->self;
        f.self = lst[0];
        ip++;
        NEXT;
    }
    op_bc: {                              /* popenv */
        if (nenv == 0) { ip++; NEXT; }
        Env *e = &env[nenv - 1];
        if ((w & 0x00FFFFFF) == 0xF00000) {    /* break/exit inside the with: */
            e->idx = e->n;                     /* drop the environment, no loop */
            f.self = e->self; f.other = e->other;
            free(e->list);
            nenv--;
            ip++;
            NEXT;
        }
        e->idx++;
        while (e->idx < e->n && e->list[e->idx]->dead) e->idx++;
        if (e->idx < e->n) {
            f.self = e->list[e->idx];
            ip += BOFF;
        } else {
            f.self = e->self; f.other = e->other;
            free(e->list);
            nenv--;
            ip++;
        }
        NEXT;
    }
    op_c0: {                              /* push */
        if (T1 == 5) goto push_var;
        switch (T1) {
        case 0: { double d; uint64_t u = ld64w((ip + 1)); memcpy(&d, &u, 8); PUSH(vreal(d)); ip += 3; break; }
        case 1: { float fl; uint32_t u = ld32((ip + 1)); memcpy(&fl, &u, 4); PUSH(vreal(fl)); ip += 2; break; }
        case 2: case 4: { int32_t v = (int32_t)ld32((ip + 1)); PUSH(vint(v)); ip += 2; break; }
        case 3: { int64_t v = (int64_t)ld64w((ip + 1)); PUSH(vreal((double)v)); ip += 3; break; }
        case 6: {
            uint32_t si = ld32((ip + 1));
            PUSH(v_strconst(si));
            ip += 2;
            break;
        }
        case 0xF: PUSH(vint(LOW)); ip++; break;
        case 5: push_var: {
            int ref = vm_ref(g, refs_inline, ip, false);
            uint32_t opw = ld32((ip + 1));
            int kind = (int)(opw >> 24);
            int it = LOW, index = 0;
            bool arr = false;
            if (kind != 0x00 && kind != 0x80 && ref >= 0) {
                /* a plain read of a local, a global, or a variable of self
                   or of obj.var (the object's first instance, resolve_inst's
                   memo) -- most of a game's reads -- without get_var's call
                   and tests; the same answers as get_var gives */
                Value r = vint(0);
                const Inst *i;
                if (it == -1) i = f.self;
                else if (it >= 0 && it < 100000) i = resolve_inst(&f, it);
                else if (it == -7) {
                    for (int k = 0; k < f.nloc; k++)
                        if (f.loc[k].var == ref) { r = f.loc[k].v; vinc(r); break; }
                    goto pushed;
                } else if (it == -5 && var_builtin[ref] == VB_NONE) {
                    const Value *v = global_slot(ref, false);
                    if (v) { r = *v; vinc(r); }
                    goto pushed;
                } else goto slow;
                switch (var_fast[ref]) {
                case VF_ROOM_W: r = v_real(R->room_w); goto pushed;
                case VF_ROOM_H: r = v_real(R->room_h); goto pushed;
                case VF_NONE: {
                    if (var_builtin[ref] != VB_NONE) goto slow;
                    const Value *v = i ? inst_var((Inst *)i, ref, false) : NULL;
                    if (v) { r = *v; vinc(r); }
                    goto pushed;
                }
                default:
                    if (!i) goto pushed;
                }
                switch (var_fast[ref]) {
                case VF_X: r = v_real(i->x); break;
                case VF_Y: r = v_real(i->y); break;
                case VF_IMAGE_INDEX: r = v_real(i->image_index); break;
                case VF_SPRITE: r = v_real(i->sprite); break;
                case VF_XSCALE: r = v_real(inst_lk(i)->xscale); break;
                case VF_YSCALE: r = v_real(inst_lk(i)->yscale); break;
                case VF_ANGLE: r = v_real(inst_lk(i)->angle); break;
                case VF_ALPHA: r = v_real(inst_lk(i)->alpha); break;
                default: r = v_real(inst_lk(i)->blend); break;
                }
            pushed:
                PUSH(r);
                ip += 2;
                NEXT;
            }
        slow:
            if (kind == 0x00) {
                Value ix = POP(); index = (int)to_int(ix); vdec(ix);
                Value iv = POP(); it = (int)to_int(iv); vdec(iv);
                arr = true;
            } else if (kind == 0x80) {
                Value iv = POP(); it = (int)to_int(iv); vdec(iv);
            }
            PUSH(ref >= 0 ? get_var(&f, ref, it, arr, index) : vreal(0));
            ip += 2;
            break;
        }
        default:
            fprintf(stderr, "push of type %d in %s\n", T1, game_code(g, code).name);
            goto done;
        }
        NEXT;
    }
    op_da: {                              /* call */
        int ref = vm_ref(g, refs_inline, ip, true);
        if ((++R->st_calls & 255) == 0) gmr_poll();
        int argn = (uint16_t)LOW;
        Value args[16];
        for (int k = 0; k < argn; k++) {
            Value a = POP();
            if (k < 16) args[k] = a; else vdec(a);
        }
        if (argn > 16) argn = 16;
        Value r = vreal(0);
        vtop = (int)(tp - vstack);                     /* a nested vm_run starts above */
        if (ref >= 0) {
            int fi = ref & 0x3FFFFFFF;
            BuiltinFn b;
            if (g->func_script[fi] >= 0)        /* one of the game's scripts */
                r = vm_run(g->script_code[g->func_script[fi]], f.self, f.other, argn, args);
            else if ((b = func_fn[fi]))
                r = b(f.self, f.other, argn, args);
            else unimplemented(game_func_name(g, fi));
        }
        for (int k = 0; k < argn; k++) vdec(args[k]);
        PUSH(r);
        ip += 2;
        NEXT;
    }
    op_ff: ip++; NEXT;                    /* break: debugger trap */
    op_bad:
        fprintf(stderr, "opcode %02x in %s at %d\n", (unsigned)(w >> 24), game_code(g, code).name, (int)(ip - ins));
        goto done;
#undef NEXT
#undef T1
#undef LOW
#undef BOFF
#undef COUNT_OP
    goto done;
overflow:
    fprintf(stderr, "stack overflow in %s\n", game_code(g, code).name);
done:
    while (tp > st) vdec(*--tp);
    while (nenv > 0) free(env[--nenv].list);
    for (int k = 0; k < f.nloc; k++) vdec(f.loc[k].v);
    free(f.loc);
    if (base + hw > vm_stack_peak) vm_stack_peak = base + hw;
    vtop = base;
    return ret;
}

COLD void vm_rebase(const Rebase *r)
{
    for (uint32_t h = 0; h < icap; h++)
        if (itab[h]) REBASE(r, itab[h]->s);
    for (int i = 0; i < nseen; i++) REBASE(r, seen[i]);
}
