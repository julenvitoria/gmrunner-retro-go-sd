/* Instances, events, motion, collisions, rooms and the frame loop.
 *
 * Frame order follows GameMaker Studio 1.x: Begin Step, alarms, Step, motion
 * (friction, gravity, speed, paths), outside/boundary events, collisions, End
 * Step, animation, Draw, Draw GUI, then a pending room change.
 */
#include "gm.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Runtime *R;

/* --------------------------------------------------------------- objects */

static bool object_is_walk(int obj, int ancestor)
{
    Game *g = R->g;
    for (int depth = 0; obj >= 0 && obj < g->nobjects && depth < 64; depth++) {
        if (obj == ancestor) return true;
        obj = g->objects[obj].parent;
    }
    return false;
}

/* The hierarchy never changes, and a with or a collision test asks the
   same question of every instance: so the answer for every object is kept
   as a bit set per ancestor, in IS_SLOTS slots (Spelunky: 461 objects, 58
   bytes a set), IS_WAYS for each ancestor % (IS_SLOTS / IS_WAYS), replaced
   in turn. An object no other has as parent needs no set: only itself is
   one of it (LEAF). With one slot an ancestor, those that shared one
   rebuilt each other's set ~70 times a Spelunky level frame. */
#define IS_SLOTS 64
#define IS_WAYS 4
static const uint8_t LEAF[1];
static const uint8_t *object_set(int ancestor)    /* NULL: out of memory */
{
    static uint8_t *sets, *kids;                 /* kids: a bit per object that is a parent */
    static int tag[IS_SLOTS], nbytes, nobj;
    static uint8_t next[IS_SLOTS / IS_WAYS];
    /* the last answer: a with or a collision test asks for one ancestor
       over and over (2% of a Maldita Castilla level frame was the lookup) */
    static int last_anc = -1, last_k = -1;
    static const uint8_t *last_set;
    Game *g = R->g;
    if (ancestor == last_anc && nobj == g->nobjects) return last_set;
    if (nobj != g->nobjects) {
        free(sets);
        nbytes = (g->nobjects + 7) / 8;
        sets = malloc((size_t)nbytes * (IS_SLOTS + 1));
        nobj = sets ? g->nobjects : 0;
        for (int k = 0; k < IS_SLOTS; k++) tag[k] = -1;
        last_anc = -1;
        if (!sets) return NULL;
        kids = sets + (size_t)nbytes * IS_SLOTS;
        memset(kids, 0, (size_t)nbytes);
        for (int o = 0; o < nobj; o++) {
            int p = g->objects[o].parent;
            if (p >= 0 && p < nobj) kids[p >> 3] |= (uint8_t)(1 << (p & 7));
        }
    }
    if (ancestor >= 0 && ancestor < nobj && !(kids[ancestor >> 3] >> (ancestor & 7) & 1))
        return LEAF;
    int w = ancestor % (IS_SLOTS / IS_WAYS), k = -1;
    for (int j = 0; j < IS_WAYS; j++)
        if (tag[w * IS_WAYS + j] == ancestor) { k = w * IS_WAYS + j; break; }
    uint8_t *set;
    if (k < 0) {
        k = w * IS_WAYS + next[w];
        next[w] = (uint8_t)((next[w] + 1) % IS_WAYS);
        if (k == last_k) last_anc = -1;            /* its set is about to change */
        set = sets + (size_t)k * nbytes;
        memset(set, 0, (size_t)nbytes);
        for (int o = 0; o < nobj; o++)
            if (object_is_walk(o, ancestor)) set[o >> 3] |= (uint8_t)(1 << (o & 7));
        tag[k] = ancestor;
    } else set = sets + (size_t)k * nbytes;
    last_anc = ancestor;
    last_k = k;
    last_set = set;
    return set;
}

static inline bool in_set(const uint8_t *set, int obj, int ancestor)
{
    if (set == LEAF) return obj == ancestor;
    return set ? set[obj >> 3] >> (obj & 7) & 1 : object_is_walk(obj, ancestor);
}

bool object_is(int obj, int ancestor)
{
    if (obj < 0 || obj >= R->g->nobjects || ancestor < 0) return false;
    return in_set(object_set(ancestor), obj, ancestor);
}

/* the code of an event, inherited from the nearest ancestor that has it */
static int find_event(int obj, int type, int sub, int *owner)
{
    Game *g = R->g;
    for (int depth = 0; obj >= 0 && obj < g->nobjects && depth < 64; depth++) {
        Object *o = &g->objects[obj];
        const Event *ev = obj_ev(o, type);
        for (int k = 0, n = obj_nev(o, type); k < n; k++)
            if (ev[k].sub == sub) {
                if (owner) *owner = obj;
                return ev[k].code;
            }
        obj = o->parent;
    }
    return -1;
}

/* the event being run, for event_inherited() */
static struct { int obj, type, sub; } evstack[64];
static int nevstack;

static void run_event_code(Inst *self, Inst *other, int owner, int type, int sub, int code)
{
    if (code < 0 || nevstack >= 64) return;
    evstack[nevstack].obj = owner;
    evstack[nevstack].type = type;
    evstack[nevstack].sub = sub;
    nevstack++;
    Value r = vm_run(code, self, other, 0, NULL);
    v_dec(r);
    nevstack--;
}

/* Whether an object (with its ancestors) has the events every instance is
   asked about every frame -- the steps, the bounds, animation end, the
   draws, any collision -- one bit each, worked out on the first ask:
   find_event walked the parents' event lists ~10 times an instance a
   frame. Events never change at run time. */
enum { ES_STEP0, ES_STEP1, ES_STEP2, ES_OUT, ES_BOUND, ES_VOUT, ES_VBOUND, ES_ANIM,
       ES_DRAW, ES_GUI, ES_COLL, ES_N, ES_KNOWN = 15 };
static uint16_t *evbits;

static int ev_slot(int type, int sub)
{
    switch (type) {
    case EV_STEP: return sub >= 0 && sub <= 2 ? ES_STEP0 + sub : -1;
    case EV_OTHER:
        switch (sub) {
        case 0: return ES_OUT; case 1: return ES_BOUND; case 40: return ES_VOUT;
        case 50: return ES_VBOUND; case 7: return ES_ANIM; default: return -1;
        }
    case EV_DRAW: return sub == 0 ? ES_DRAW : sub == 64 ? ES_GUI : -1;
    default: return -1;
    }
}

static uint16_t obj_evbits_make(int obj)
{
    Game *g = R->g;
    if (obj < 0 || obj >= g->nobjects) return 1u << ES_KNOWN;
    if (!evbits) {
        evbits = calloc((size_t)g->nobjects, sizeof(uint16_t));
        if (!evbits) return 0;                   /* not known: ask find_event */
    }
    uint16_t b = evbits[obj];
    if (b) return b;
    static const struct { int type, sub; } q[ES_N] = {
        [ES_STEP0] = { EV_STEP, 0 }, [ES_STEP1] = { EV_STEP, 1 }, [ES_STEP2] = { EV_STEP, 2 },
        [ES_OUT] = { EV_OTHER, 0 }, [ES_BOUND] = { EV_OTHER, 1 }, [ES_VOUT] = { EV_OTHER, 40 },
        [ES_VBOUND] = { EV_OTHER, 50 }, [ES_ANIM] = { EV_OTHER, 7 },
        [ES_DRAW] = { EV_DRAW, 0 }, [ES_GUI] = { EV_DRAW, 64 },
    };
    b = 1u << ES_KNOWN;
    for (int k = 0; k < ES_N; k++)
        if (k != ES_COLL && find_event(obj, q[k].type, q[k].sub, NULL) >= 0) b |= 1u << k;
    for (int o = obj, d = 0; o >= 0 && o < g->nobjects && d < 64; o = g->objects[o].parent, d++)
        if (obj_nev(&g->objects[o], EV_COLLISION)) { b |= 1u << ES_COLL; break; }
    return evbits[obj] = b;
}

static inline uint16_t obj_evbits(int obj)
{
    uint16_t b;
    if (evbits && obj >= 0 && obj < R->g->nobjects && (b = evbits[obj])) return b;
    return obj_evbits_make(obj);
}

/* false only when the object surely has no such event */
static inline bool may_have(int obj, int type, int sub)
{
    int k = ev_slot(type, sub);
    if (k < 0) return true;
    uint16_t b = obj_evbits(obj);
    return !(b >> ES_KNOWN & 1) || (b >> k & 1);
}

void event_perform(Inst *self, Inst *other, int type, int sub)
{
    if (!self || self->dead) return;
    if (!may_have(self->obj, type, sub)) return;
    /* where it was found the last time: an object's events never change */
    static struct { int obj, type, sub, owner, code; } memo[64];
    unsigned h = ((unsigned)self->obj * 5u + (unsigned)type * 3u + (unsigned)sub) & 63;
    if (memo[h].obj != self->obj + 1 || memo[h].type != type || memo[h].sub != sub) {
        memo[h].owner = -1;
        memo[h].code = find_event(self->obj, type, sub, &memo[h].owner);
        memo[h].obj = self->obj + 1;             /* 0: none yet */
        memo[h].type = type;
        memo[h].sub = sub;
    }
    run_event_code(self, other, memo[h].owner, type, sub, memo[h].code);
}

/* event_inherited(): the same event, starting from the running owner's parent */
void event_inherited(Inst *self, Inst *other)
{
    if (!nevstack) return;
    int obj = evstack[nevstack - 1].obj;
    int type = evstack[nevstack - 1].type, sub = evstack[nevstack - 1].sub;
    if (obj < 0) return;
    int parent = R->g->objects[obj].parent;
    int owner = -1;
    int code = find_event(parent, type, sub, &owner);
    run_event_code(self, other, owner, type, sub, code);
}

/* whether obj's Draw event (its own or inherited) only draws: vm_code_draw_only, per object */
static bool draw_only(int obj)
{
    static uint8_t *memo;                        /* 0 not known, 1 yes, 2 no */
    if (obj < 0 || obj >= R->g->nobjects) return false;
    if (!memo && !(memo = calloc((size_t)R->g->nobjects, 1))) return false;
    if (!memo[obj]) {
        int owner = -1, code = find_event(obj, EV_DRAW, 0, &owner);
        memo[obj] = code >= 0 && vm_code_draw_only(code) ? 1 : 2;
    }
    return memo[obj] == 1;
}

static bool has_event(int obj, int type, int sub)
{
    int k = ev_slot(type, sub);
    uint16_t b = k >= 0 ? obj_evbits(obj) : 0;
    if (b >> ES_KNOWN & 1) return b >> k & 1;
    return find_event(obj, type, sub, NULL) >= 0;
}

/* -------------------------------------------------------------- instances */

/* An instance by its id: what the last look-up of an id found, while the
   list has lost no entry since (inst_epoch: an instance is freed only when
   compact() drops it or a kept room is let go, and both raise it) and it is
   not dead; else the scan. Frantic Dimension looks its instances up by id
   thousands of times a frame: the scan alone was 15% of its work. */
Inst *inst_by_id(int id)
{
    static struct { int id; uint32_t epoch; Inst *i; } memo[64];
    unsigned h = (unsigned)id & 63u;
    if (memo[h].i && memo[h].id == id && memo[h].epoch == inst_epoch && !memo[h].i->dead)
        return memo[h].i;
    for (int k = 0; k < R->ninst; k++)
        if (R->inst[k]->id == id && !R->inst[k]->dead) {
            memo[h].id = id; memo[h].epoch = inst_epoch; memo[h].i = R->inst[k];
            return R->inst[k];
        }
    return NULL;
}

static uint32_t next_seq;

static Inst *inst_new(int obj, double x, double y, int id)
{
    Game *g = R->g;
    if ((R->ninst & 63) == 0) gmr_poll();      /* a room's creation makes hundreds */
    Inst *i = calloc(1, sizeof(Inst));
    i->id = id > 0 ? id : R->next_id++;
    if (i->id >= R->next_id) R->next_id = i->id + 1;
    i->obj = obj;
    i->active = true;
    if (R->live) R->live[obj]++;
    i->x = i->xprev = i->xstart = x;
    i->y = i->yprev = i->ystart = y;
    Object *o = &g->objects[obj];
    i->sprite = o->sprite;
    i->mask = o->mask;
    i->depth = o->depth;
    i->visible = o->visible;
    i->solid = o->solid;
    i->persistent = o->persistent;
    i->image_speed = 1;
    i->path = -1;
    if (R->ninst == R->cap) {
        R->cap = R->cap ? R->cap * 2 : 256;
        R->inst = realloc(R->inst, R->cap * sizeof(Inst *));
    }
    R->inst[R->ninst++] = i;
    i->seq = next_seq++;
    inst_moved(i);
    return i;
}

Inst *inst_create(int obj, double x, double y, bool run_create)
{
    if (obj < 0 || obj >= R->g->nobjects) return NULL;
    Inst *i = inst_new(obj, x, y, 0);
    if (run_create) event_perform(i, i, EV_CREATE, 0);
    i->created = true;
    return i;
}

/* An object's shapes: the orders in which its instances made their
   variables, up to VSHAPES of them. An instance that makes its k-th
   variable under the name one of them has k-th after the same k names (or
   appends it to one that ends there, or starts a new one) keeps its names
   in that shape, and is sized to the shape's count at once: Spelunky's
   bricks, in two orders, then hold 14 or 15 Values and no names (120
   bytes, not 16 x 10 grown 4 at a time). One that fits none copies its
   names into its own block and goes on as before. */
#define VSHAPES 4
typedef struct VarShape {
    uint16_t n, cap;
    /* from VS_HASHED names on: open addressing over the names, slot + 1
       (0 empty), icap a power of two at least 1.5 n (Spelunky's player
       has ~150 variables and asks for them ~570 times a frame) */
    uint16_t *idx, icap;
    uint16_t key[];
} VarShape;
#define VS_HASHED 16

static inline uint32_t vs_hash(int var, uint16_t icap)
{
    return ((uint32_t)var * 2654435761u >> 16) & (icap - 1u);
}

static void vs_index_add(VarShape *s, int slot)
{
    uint32_t h = vs_hash(s->key[slot], s->icap);
    while (s->idx[h]) h = (h + 1) & (s->icap - 1u);
    s->idx[h] = (uint16_t)(slot + 1);
}

/* after a name is appended: index it, the index made or grown as need be
   (out of memory: no index, the names are searched) */
static void vs_index(VarShape *s)
{
    if (s->n < VS_HASHED) return;
    if (s->idx && 2u * s->icap >= 3u * s->n) { vs_index_add(s, s->n - 1); return; }
    unsigned cap = 32;
    while (2u * cap < 3u * s->n) cap *= 2;
    if (cap > 0x8000) { free(s->idx); s->idx = NULL; return; }
    uint16_t *ni = calloc(cap, sizeof(uint16_t));
    free(s->idx);
    s->idx = ni;
    if (!ni) return;
    s->icap = (uint16_t)cap;
    for (int k = 0; k < s->n; k++) vs_index_add(s, k);
}
typedef struct ObjShapes { VarShape *v[VSHAPES]; } ObjShapes;

static inline uint16_t *var_keys(const Inst *i) { return (uint16_t *)(void *)(i->vs + i->cap); }

static inline const uint16_t *inst_keys(const Inst *i)
{
    return i->vshape ? R->shapes[i->obj]->v[i->vshape - 1]->key : var_keys(i);
}

/* a shape (its number + 1) whose first n names are the instance's and
   whose next is var, appended or begun if need be; 0 if none can be */
static int shape_take(Inst *i, int var)
{
    Game *g = R->g;
    int n = i->nvs;
    if (i->obj < 0 || i->obj >= g->nobjects || n >= 0xFFFF) return 0;
    if (!R->shapes) {
        R->shapes = calloc((size_t)g->nobjects, sizeof(ObjShapes *));
        if (!R->shapes) return 0;
    }
    ObjShapes *os = R->shapes[i->obj];
    if (!os) {
        os = R->shapes[i->obj] = calloc(1, sizeof *os);
        if (!os) return 0;
    }
    const uint16_t *cur = inst_keys(i);
    int j, room = -1;
    for (j = 0; j < VSHAPES; j++) {
        VarShape *s = os->v[j];
        if (!s) { if (room < 0) room = j; continue; }
        if (s->n < n || (j != i->vshape - 1 && memcmp(s->key, cur, sizeof(uint16_t) * n))) continue;
        if (s->n > n) { if (s->key[n] == var) return j + 1; continue; }
        break;                                   /* it ends where the instance does */
    }
    VarShape *s;
    if (j < VSHAPES) s = os->v[j];
    else if (room >= 0) { j = room; s = NULL; }
    else return 0;
    if (!s || s->n == s->cap) {
        int cap = s ? s->cap * 2 : (n + 1 > 8 ? n + 8 : 8);
        VarShape *ns = realloc(s, sizeof(VarShape) + sizeof(uint16_t) * (size_t)cap);
        if (!ns) return 0;
        if (!s) {                                /* begun from the instance's names */
            memcpy(ns->key, cur, sizeof(uint16_t) * n);
            ns->n = (uint16_t)n;
            ns->idx = NULL;
            ns->icap = 0;
        }
        ns->cap = (uint16_t)cap;
        os->v[j] = s = ns;
    }
    s->key[s->n++] = (uint16_t)var;
    vs_index(s);
    return j + 1;
}

/* its names into its own block, with room for cap variables */
static bool vars_own(Inst *i, int cap)
{
    const uint16_t *key = inst_keys(i);
    int n = i->nvs;
    Value *nb = malloc((sizeof(Value) + sizeof(uint16_t)) * (size_t)cap);
    if (!nb) return false;
    if (n) {
        memcpy(nb, i->vs, sizeof(Value) * n);
        memcpy(nb + cap, key, sizeof(uint16_t) * n);
    }
    free(i->vs);
    i->vs = nb;
    i->cap = (uint16_t)cap;
    i->vshape = 0;
    return true;
}

bool inst_unshare(Inst *i)
{
    return !i->vshape || vars_own(i, i->cap);
}

static Value *inst_var_find(Inst *i, int var, bool create);

Value *inst_var(Inst *i, int var, bool create)
{
    /* where this instance's var was last found: right while the name at
       that slot is still var (a slot never changes name once given one),
       so a check of one key instead of a hash probe or a scan of an
       instance's own names -- 90 instructions a look-up in Pac-Man ROM's
       noise loop, 16% of its start-up pause on the PC */
    static struct { const Inst *i; uint16_t var, k; } memo[256];   /* names are 16 bits (keys) */
    unsigned mh = ((unsigned)(uintptr_t)i >> 4 ^ (unsigned)var * 2654435761u) >> 24;
    if (memo[mh].i == i && memo[mh].var == (uint16_t)var) {
        unsigned k = memo[mh].k;
        if (k < i->nvs && inst_keys(i)[k] == var) return &i->vs[k];
    }
    Value *found = inst_var_find(i, var, create);
    if (found) { memo[mh].i = i; memo[mh].var = (uint16_t)var; memo[mh].k = (uint16_t)(found - i->vs); }
    return found;
}

static Value *inst_var_find(Inst *i, int var, bool create)
{
    const VarShape *sh = i->vshape ? R->shapes[i->obj]->v[i->vshape - 1] : NULL;
    if (sh && sh->idx) {                         /* its names are the shape's first nvs */
        for (uint32_t h = vs_hash(var, sh->icap); sh->idx[h]; h = (h + 1) & (sh->icap - 1u)) {
            int k = sh->idx[h] - 1;
            if (sh->key[k] == var) {
                if (k < i->nvs) return &i->vs[k];
                break;
            }
        }
    } else {
        const uint16_t *key = sh ? sh->key : var_keys(i);
        for (int k = 0; k < i->nvs; k++)
            if (key[k] == var) return &i->vs[k];
    }
    if (!create) return NULL;
    int n = i->nvs;
    if (n == 0 || i->vshape) {
        int sh = shape_take(i, var);
        if (sh) {
            const VarShape *s = R->shapes[i->obj]->v[sh - 1];
            if (n == i->cap) {                   /* to the shape's count, 4 more at its end */
                int cap = s->n > n + 1 ? s->n : n + 4;
                Value *nv = realloc(i->vs, sizeof(Value) * (size_t)cap);
                if (!nv) return NULL;
                i->vs = nv;
                i->cap = (uint16_t)cap;
            }
            i->vshape = (uint8_t)sh;
            i->vs[n] = v_real(0);
            return &i->vs[i->nvs++];
        }
    }
    if ((i->vshape || n == i->cap) &&           /* names of its own from here */
        !vars_own(i, n + 4 > i->cap ? n + 4 : i->cap)) return NULL;
    var_keys(i)[n] = (uint16_t)var;
    i->vs[n] = v_real(0);
    return &i->vs[i->nvs++];
}

const InstMove inst_mv0 = { .gravity_dir = 270 };

InstMove *inst_mvw(Inst *i)
{
    if (i->mv) return i->mv;
    InstMove *m = malloc(sizeof *m);
    if (!m) return NULL;
    *m = inst_mv0;
    return i->mv = m;
}

const InstLook inst_lk0 = { .xscale = 1, .yscale = 1, .alpha = 1, .blend = 0xFFFFFF };

InstLook *inst_lkw(Inst *i)
{
    if (i->lk) return i->lk;
    InstLook *l = malloc(sizeof *l);
    if (!l) return NULL;
    *l = inst_lk0;
    return i->lk = l;
}

InstExt *inst_ext(Inst *i)
{
    if (i->ext) return i->ext;
    InstExt *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    for (int k = 0; k < NALARM; k++) e->alarm[k] = -1;
    e->path_scale = 1;
    e->tl_index = -1;
    e->tl_speed = 1;
    return i->ext = e;
}

static void inst_free(Inst *i)
{
    free(i->ext);
    free(i->mv);
    free(i->lk);
    for (int k = 0; k < i->nvs; k++) v_dec(i->vs[k]);
    free(i->vs);
    free(i);
}

/* a room's creation code runs as an instance that is not in R->inst
   (id -1): it is in no count */
static inline bool counted(const Inst *i) { return i->id >= 0; }

static void inst_kill(Inst *i)
{
    if (i->dead) return;
    if (i->active && counted(i)) R->live[i->obj]--;
    i->dead = true;
}

void inst_destroy(Inst *i, bool run_event)
{
    if (!i || i->dead || i->dying) return;
    /* instance_destroy() in its own Destroy event is nothing more: Plague's
       hit particles do it, and the event ran 64 times one inside another --
       69 KB of stack where the console has 24 */
    i->dying = true;
    if (run_event) event_perform(i, i, EV_DESTROY, 0);
    inst_kill(i);
}

void inst_set_active(Inst *i, bool on)
{
    if (i->active == on) return;
    if (!i->dead && counted(i)) R->live[i->obj] += on ? 1 : -1;
    i->active = on;
}

void inst_set_obj(Inst *i, int obj)
{
    inst_epoch++;
    if (!i->dead && i->active && counted(i)) { R->live[i->obj]--; R->live[obj]++; }
    i->obj = obj;
}

static void grid_flush(void);
static void grid_remove(Inst *i);

/* raised whenever the instance list loses an entry or one changes its
   object: the first instance of an object can change only then (new ones
   go at the end), so vm.c's resolve_inst keeps what it found until it does */
uint32_t inst_epoch;

static void compact(void)
{
    int n = 0;
    grid_flush();                              /* no dead instance left queued */
    for (int k = 0; k < R->ninst; k++)
        if (R->inst[k]->dead) grid_remove(R->inst[k]);
    for (int k = 0; k < R->ninst; k++) {
        if (R->inst[k]->dead) inst_free(R->inst[k]);
        else R->inst[n++] = R->inst[k];
    }
    if (n != R->ninst) inst_epoch++;
    R->ninst = n;
}

/* whether target_list would find anything, without building the list */
bool target_any(int target, Inst *self, Inst *other)
{
    if (target == -1) return self != NULL;
    if (target == -2) return other != NULL;
    if (target >= 100000) { Inst *i = inst_by_id(target); return i && i->active; }
    if (target != -3 && target < 0) return false;
    const uint8_t *set = target >= 0 && target < R->g->nobjects ? object_set(target) : NULL;
    if (target >= R->g->nobjects) return false;
    if (set) {
        bool any = false;
        if (set == LEAF) any = R->live[target] > 0;
        else {                                   /* any object of the set with one live */
            int nb = (R->g->nobjects + 7) / 8;
            for (int j = 0; j < nb && !any; j++)
                for (unsigned m = set[j]; m && !any; m &= m - 1)
                    any = R->live[8 * j + __builtin_ctz(m)] > 0;
        }
#ifndef GMR_CONSOLE
        static int check = -1;
        if (check < 0) check = getenv("GMR_GRID_CHECK") != NULL;
        if (check) {
            bool scan = false;
            for (int k = 0; k < R->ninst && !scan; k++)
                scan = !R->inst[k]->dead && R->inst[k]->active && in_set(set, R->inst[k]->obj, target);
            if (scan != any) fprintf(stderr, "live count: target %d says %d, scan %d\n", target, any, scan);
        }
#endif
        return any;
    }
    for (int k = 0; k < R->ninst; k++) {
        Inst *i = R->inst[k];
        if (i->dead || !i->active) continue;
        if (target == -3 || in_set(set, i->obj, target)) return true;
    }
    return false;
}

int target_list(int target, Inst *self, Inst *other, Inst ***out)
{
    Inst **l = malloc((R->ninst + 1) * sizeof(Inst *));
    int n = 0;
    if (target == -1) { if (self) l[n++] = self; }
    else if (target == -2) { if (other) l[n++] = other; }
    else if (target >= 100000) {
        Inst *i = inst_by_id(target);
        if (i && i->active) l[n++] = i;
    } else if (target == -3 || (target >= 0 && target < R->g->nobjects)) {
        const uint8_t *set = target >= 0 ? object_set(target) : NULL;
        /* none of the object's (or its children's) alive: no scan --
           Pentasma's with() blocks name objects that are mostly not there */
        if (target >= 0 && !target_any(target, self, other)) { *out = l; return 0; }
        for (int k = 0; k < R->ninst; k++) {
            Inst *i = R->inst[k];
            if (i->dead || !i->active) continue;
            if (target == -3 || in_set(set, i->obj, target)) l[n++] = i;
        }
    }
    *out = l;
    return n;
}

/* --------------------------------------------------------- collision grid */

/* Collision queries (collision_point/line/rectangle, place_meeting,
   instance_place, instance_position) used to test every instance of the
   target: in a Spelunky level 686, nearly all solid blocks, for each of
   hundreds of queries a frame. The grid holds every instance in the cells
   of a uniform grid over the room that its bounding box covers, so a query
   tests only the instances in the cells its box covers.

   It is exact, not approximate: an instance whose box meets the query's box
   is always among the candidates (cells are found with the same floor on
   both, ends included), and the candidates are returned in creation order,
   target_list's order, so "the first that hits" is the same instance.
   Staleness is the one risk: every write that can move a box calls
   inst_moved, which queues the instance; a query first re-files the queue.
   GMR_GRID_CHECK=1 (PC build) compares every grid answer, and every
   target_any() answered from the live counts, with a full scan. */

typedef struct { Inst **v; int n, cap; } Cell;
static struct {
    bool built;
    int w, h, cs;                        /* cells across, down, cell size */
    Cell *c, big;                        /* big: too large or not finite */
    Inst **dirty;
    int ndirty, capdirty;
    uint32_t stamp;
} G;

#define GRID_CELLS_MAX 2048
#define GRID_SPAN_MAX 64                 /* more cells than this: the big list */

static void cell_add(Cell *c, Inst *i)
{
    if (c->n == c->cap) {
        int cap = c->cap ? c->cap * 2 : 4;
        Inst **v = realloc(c->v, sizeof(Inst *) * (size_t)cap);
        if (!v) return;                    /* out of memory: G.built is cleared below */
        c->v = v;
        c->cap = cap;
    }
    c->v[c->n++] = i;
}

static void cell_del(Cell *c, Inst *i)
{
    for (int k = 0; k < c->n; k++)
        if (c->v[k] == i) { c->v[k] = c->v[--c->n]; return; }
}

static int cell_of(double v, int n)
{
    double c = floor(v / G.cs);
    return c < 0 ? 0 : c >= n ? n - 1 : (int)c;
}

static void grid_remove(Inst *i)
{
    /* the grid went with the room before: a persistent instance that dies
       before the first query of the new one is in no cell (Frantic Dimension's
       second game, read through a NULL grid) */
    if (!G.built) { i->gstate = 0; return; }
    if (i->gstate == 1)
        for (int y = i->gc[1]; y <= i->gc[3]; y++)
            for (int x = i->gc[0]; x <= i->gc[2]; x++) cell_del(&G.c[y * G.w + x], i);
    else if (i->gstate == 2) cell_del(&G.big, i);
    i->gstate = 0;
}

static void grid_insert(Inst *i)
{
    double l, t, r, b;
    inst_bbox(i, i->x, i->y, &l, &t, &r, &b);
    if (!(l > -1e9 && r < 1e9 && t > -1e9 && b < 1e9)) {   /* NaN too */
        cell_add(&G.big, i);
        i->gstate = 2;
        return;
    }
    int x0 = cell_of(l, G.w), x1 = cell_of(r, G.w), y0 = cell_of(t, G.h), y1 = cell_of(b, G.h);
    if ((x1 - x0 + 1) * (y1 - y0 + 1) > GRID_SPAN_MAX) {
        cell_add(&G.big, i);
        i->gstate = 2;
        return;
    }
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) cell_add(&G.c[y * G.w + x], i);
    i->gc[0] = (int16_t)x0; i->gc[1] = (int16_t)y0;
    i->gc[2] = (int16_t)x1; i->gc[3] = (int16_t)y1;
    i->gstate = 1;
}

void inst_moved(Inst *i)
{
    if (!G.built || i->gdirty) return;   /* unbuilt: the build files everyone */
    if (G.ndirty == G.capdirty) {
        int cap = G.capdirty ? G.capdirty * 2 : 64;
        Inst **d = realloc(G.dirty, sizeof(Inst *) * (size_t)cap);
        if (!d) { G.built = false; return; }   /* rebuilt at the next query */
        G.dirty = d;
        G.capdirty = cap;
    }
    i->gdirty = true;
    G.dirty[G.ndirty++] = i;
}

static void grid_flush(void)
{
    for (int k = 0; k < G.ndirty; k++) {
        Inst *i = G.dirty[k];
        i->gdirty = false;
        grid_remove(i);
        if (!i->dead) grid_insert(i);
    }
    G.ndirty = 0;
}

/* the room changed: everything is filed again at the next query */
static void grid_drop(void)
{
    if (G.c) for (int k = 0; k < G.w * G.h; k++) free(G.c[k].v);
    free(G.c);
    free(G.big.v);
    G.c = NULL;
    G.big = (Cell){ 0 };
    G.ndirty = 0;
    G.built = false;
}

static bool grid_build(void)
{
    grid_drop();
    int rw = R->room_w > 0 ? R->room_w : 1, rh = R->room_h > 0 ? R->room_h : 1;
    G.cs = 32;
    while (((rw + G.cs - 1) / G.cs) * ((rh + G.cs - 1) / G.cs) > GRID_CELLS_MAX) G.cs *= 2;
    G.w = (rw + G.cs - 1) / G.cs;
    G.h = (rh + G.cs - 1) / G.cs;
    G.c = calloc((size_t)(G.w * G.h), sizeof(Cell));
    if (!G.c) return false;
    G.built = true;
    for (int k = 0; k < R->ninst; k++) {
        Inst *i = R->inst[k];
        i->gdirty = false;
        i->gstate = 0;
        if (!i->dead) grid_insert(i);
    }
    return true;
}

static void cands_add(Inst ***l, int *n, int *cap, Cell *c, int target, const uint8_t *set)
{
    for (int k = 0; k < c->n; k++) {
        Inst *i = c->v[k];
        if (i->gstamp == G.stamp) continue;
        i->gstamp = G.stamp;
        if (i->dead || !i->active) continue;
        if (target != -3 && !in_set(set, i->obj, target)) continue;
        if (*n == *cap) {
            *cap = *cap * 2;
            Inst **nl = realloc(*l, sizeof(Inst *) * (size_t)*cap);
            if (!nl) return;
            *l = nl;
        }
        (*l)[(*n)++] = i;
    }
}

int grid_query(double l, double t, double r, double b, int target, Inst ***out)
{
    if (target != -3 && (target < 0 || target >= R->g->nobjects)) return -1;
    if (!(l > -1e9 && r < 1e9 && t > -1e9 && b < 1e9)) return -1;
    if (!G.built && !grid_build()) return -1;
    grid_flush();
    if (!G.built) return -1;
    const uint8_t *set = target >= 0 ? object_set(target) : NULL;
    int cap = 16, n = 0;
    Inst **lst = malloc(sizeof(Inst *) * (size_t)cap);
    if (!lst) return -1;
    if (++G.stamp == 0) {                  /* wrapped: no instance may keep an old one */
        for (int k = 0; k < R->ninst; k++) R->inst[k]->gstamp = 0;
        G.stamp = 1;
    }
    int x0 = cell_of(l, G.w), x1 = cell_of(r, G.w), y0 = cell_of(t, G.h), y1 = cell_of(b, G.h);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) cands_add(&lst, &n, &cap, &G.c[y * G.w + x], target, set);
    cands_add(&lst, &n, &cap, &G.big, target, set);
    for (int k = 1; k < n; k++) {          /* creation order; few candidates */
        Inst *v = lst[k];
        int j = k;
        for (; j > 0 && lst[j - 1]->seq > v->seq; j--) lst[j] = lst[j - 1];
        lst[j] = v;
    }
    *out = lst;
    return n;
}

/* ------------------------------------------------------------ collisions */

const Sprite *inst_mask_sprite(const Inst *i)
{
    Game *g = R->g;
    int s = i->mask >= 0 ? i->mask : i->sprite;
    return (s >= 0 && s < g->nsprites) ? &g->sprites[s] : NULL;
}

void inst_bbox(const Inst *i, double x, double y,
               double *l, double *t, double *r, double *b)
{
    const Sprite *s = inst_mask_sprite(i);
    if (!s) { *l = *r = x; *t = *b = y; return; }
    const InstLook *k = inst_lk(i);
    double x1 = x + (s->bl - s->ox) * k->xscale;
    double x2 = x + (s->br + 1 - s->ox) * k->xscale;
    double y1 = y + (s->bt - s->oy) * k->yscale;
    double y2 = y + (s->bb + 1 - s->oy) * k->yscale;
    /* plain compares: fmin/fmax are library calls (they handle NaN) */
    if (x1 <= x2) { *l = x1; *r = x2; } else { *l = x2; *r = x1; }
    if (y1 <= y2) { *t = y1; *b = y2; } else { *t = y2; *b = y1; }
}

static bool mask_bit(const Inst *i, double x, double y, double wx, double wy)
{
    const Sprite *s = inst_mask_sprite(i);
    if (!s || !s->nmasks) return true;
    int m = 0;
    if (s->nmasks > 1) {
        int n = s->nmasks;
        m = ((int)floor(i->image_index) % n + n) % n;
    }
    const InstLook *k = inst_lk(i);
    double lx = (wx - x) / (k->xscale ? k->xscale : 1) + s->ox;
    double ly = (wy - y) / (k->yscale ? k->yscale : 1) + s->oy;
    int px = (int)floor(lx), py = (int)floor(ly);
    if (px < 0 || py < 0 || px >= s->w || py >= s->h) return false;
    int stride = (s->w + 7) / 8;
    return (sprite_mask(s, m)[py * stride + px / 8] >> (7 - (px & 7))) & 1;
}

/* every mask of s has every bit of the bbox set (or s has none): within the
   bbox, mask_bit is true -- worked out once a sprite */
static bool mask_full(Sprite *s)
{
    if (!s->mask_full) {
        bool full = true;
        int stride = (s->w + 7) / 8;
        for (int m = 0; m < s->nmasks && full; m++) {
            const uint8_t *mk = sprite_mask(s, m);
            for (int y = s->bt; y <= s->bb && full; y++)
                for (int x = s->bl; x <= s->br; x++)
                    if (x < 0 || y < 0 || x >= s->w || y >= s->h ||
                        !(mk[y * stride + x / 8] >> (7 - (x & 7)) & 1)) { full = false; break; }
        }
        s->mask_full = full ? 1 : 2;
    }
    return s->mask_full == 1;
}

/* an instance whose collision is its box: a full mask, not rotated (mask_bit
   does not turn with image_angle, and a turned box is a different shape) */
static bool collides_as_box(const Inst *i)
{
    return inst_lk(i)->angle == 0 && mask_full((Sprite *)inst_mask_sprite(i));
}

bool inst_collide(const Inst *a, double ax, double ay, const Inst *b)
{
    if (!inst_mask_sprite(a) || !inst_mask_sprite(b)) return false;
    double al, at, ar, ab, bl, bt, br, bb;
    inst_bbox(a, ax, ay, &al, &at, &ar, &ab);
    inst_bbox(b, b->x, b->y, &bl, &bt, &br, &bb);
    double l = fmax(al, bl), r = fmin(ar, br), t = fmax(at, bt), bo = fmin(ab, bb);
    if (l >= r || t >= bo) return false;
    /* two boxes: they meet if a pixel centre is in both -- the loop below
       would stop at the first one. Maldita Castilla: 5% of a level frame
       was that loop's mask_bit pairs, for boxes. */
    if (collides_as_box(a) && collides_as_box(b)) {
        bool hit = ceil(l - 0.5) + 0.5 < r && ceil(t - 0.5) + 0.5 < bo;
#ifndef GMR_CONSOLE
        static int check = -1;
        if (check < 0) check = getenv("GMR_MASK_CHECK") != NULL;
        if (!check) return hit;
        bool want = false;
        for (int py = (int)floor(t); py < (int)ceil(bo) && !want; py++)
            for (int px = (int)floor(l); px < (int)ceil(r); px++) {
                double cx = px + 0.5, cy = py + 0.5;
                if (cx < l || cx >= r || cy < t || cy >= bo) continue;
                if (mask_bit(a, ax, ay, cx, cy) && mask_bit(b, b->x, b->y, cx, cy)) { want = true; break; }
            }
        if (want != hit) { fprintf(stderr, "mask check: box says %d, the masks %d\n", hit, want); abort(); }
#endif
        return hit;
    }
    for (int py = (int)floor(t); py < (int)ceil(bo); py++)
        for (int px = (int)floor(l); px < (int)ceil(r); px++) {
            double cx = px + 0.5, cy = py + 0.5;
            if (cx < l || cx >= r || cy < t || cy >= bo) continue;
            if (mask_bit(a, ax, ay, cx, cy) && mask_bit(b, b->x, b->y, cx, cy))
                return true;
        }
    return false;
}

bool inst_point(const Inst *i, double px, double py)
{
    double l, t, r, b;
    if (!inst_mask_sprite(i)) return false;
    inst_bbox(i, i->x, i->y, &l, &t, &r, &b);
    if (px < l || px >= r || py < t || py >= b) return false;
    return mask_bit(i, i->x, i->y, px, py);
}

/* ----------------------------------------------------------------- rooms */

/* a persistent room left: its instances out of the list, alive and as they
   are (out of every count), with its tiles, backgrounds and views */
static void room_keep(int room)
{
    if (!R->keep) R->keep = calloc((size_t)R->g->nrooms, sizeof *R->keep);
    if (!R->keep) return;
    struct RoomKeep *k = &R->keep[room];
    int n = 0;
    for (int q = 0; q < R->ninst; q++)
        if (!R->inst[q]->dead && !R->inst[q]->persistent) n++;
    k->inst = malloc(sizeof(Inst *) * (size_t)(n ? n : 1));
    if (!k->inst) return;
    k->ninst = 0;
    int m = 0;
    grid_flush();
    for (int q = 0; q < R->ninst; q++) {
        Inst *i = R->inst[q];
        if (!i->dead && !i->persistent) {
            grid_remove(i);
            if (i->active && counted(i)) R->live[i->obj]--;
            k->inst[k->ninst++] = i;
        } else R->inst[m++] = i;
    }
    R->ninst = m;
    inst_epoch++;
    k->tiles = R->tiles; k->ntiles = R->ntiles;
    R->tiles = NULL; R->ntiles = 0;
    memcpy(k->bg, R->bg, sizeof k->bg);
    memcpy(k->bg_alpha, R->bg_alpha, sizeof k->bg_alpha);
    memcpy(k->view, R->view, sizeof k->view);
    k->views_enabled = R->views_enabled;
    k->kept = true;
}

/* a kept room dropped: its instances freed (room_restart of a room made
   not persistent, game_restart) */
static void room_unkeep(struct RoomKeep *k)
{
    for (int q = 0; q < k->ninst; q++) inst_free(k->inst[q]);
    free(k->inst);
    free(k->tiles);
    memset(k, 0, sizeof *k);
}

COLD static void load_room(int room, bool first)
{
    Game *g = R->g;
    grid_drop();
    vm_new_room();
    Room *rm = &g->rooms[room];
    R->room = room;
    R->cur = rm;
    R->room_w = rm->w;
    R->room_h = rm->h;
    R->room_persistent = rm->persistent != 0;
    snprintf(R->room_caption, sizeof R->room_caption, "%s", rm->caption);
    struct RoomKeep *kp = R->keep && R->keep[room].kept ? &R->keep[room] : NULL;
    if (kp) {
        /* as it was left: no instance placed or created again, no creation
           code; Room Start runs for all */
        free(R->tiles);
        R->tiles = kp->tiles; R->ntiles = kp->ntiles;
        memcpy(R->bg, kp->bg, sizeof R->bg);
        memcpy(R->bg_alpha, kp->bg_alpha, sizeof R->bg_alpha);
        memcpy(R->view, kp->view, sizeof R->view);
        R->views_enabled = kp->views_enabled;
        R->ntile_hidden = 0;
        for (int q = 0; q < kp->ninst; q++) {
            Inst *i = kp->inst[q];
            if (R->ninst == R->cap) {
                R->cap = R->cap ? R->cap * 2 : 256;
                R->inst = realloc(R->inst, R->cap * sizeof(Inst *));
            }
            R->inst[R->ninst++] = i;
            if (i->active && counted(i)) R->live[i->obj]++;
            inst_moved(i);
        }
        free(kp->inst);
        memset(kp, 0, sizeof *kp);
        int n = R->ninst;
        for (int k = 0; k < n; k++) event_perform(R->inst[k], R->inst[k], EV_OTHER, 4);
        if (R->verbose)
            fprintf(stderr, "room %s (%dx%d): %d instances, kept\n", rm->name, rm->w, rm->h, R->ninst);
        return;
    }
    R->views_enabled = (rm->flags & 1) != 0;
    room_views(g, rm, R->view);
    room_bgs(g, rm, R->bg);
    for (int k = 0; k < BGS; k++) R->bg_alpha[k] = 1;
    free(R->tiles);
    R->ntiles = rm->ntiles;
    R->tiles = malloc((rm->ntiles ? rm->ntiles : 1) * sizeof(RoomTile));
    for (int k = 0; k < rm->ntiles; k++) room_tile(g, rm, k, &R->tiles[k]);
    R->ntile_hidden = 0;

    /* placed instances: all created first, then each Create in list order,
       then the instance's own creation code */
    int start = R->ninst;
    int *placed = malloc(sizeof(int) * (size_t)(rm->ninst ? rm->ninst : 1));
    for (int k = 0; k < rm->ninst; k++) {
        RoomInst rinst, *ri = &rinst;
        room_inst(g, rm, k, ri);
        if (ri->obj < 0 || ri->obj >= g->nobjects) continue;
        /* a persistent instance already alive is not placed again */
        Inst *dup = inst_by_id(ri->id);
        if (dup) continue;
        Inst *i = inst_new(ri->obj, ri->x, ri->y, (int)ri->id);
        InstLook l = { ri->sx, ri->sy, ri->rot, ((ri->color >> 24) & 0xFF) / 255.0,
                       (int)(ri->color & 0xFFFFFF) };
        if (l.xscale != 1 || l.yscale != 1 || l.angle != 0 || l.alpha != 1 || l.blend != 0xFFFFFF) {
            InstLook *w = inst_lkw(i);
            if (w) *w = l;
        }
        placed[R->ninst - 1 - start] = k;        /* which list entry it came from */
    }
    int end = R->ninst;
    for (int k = start; k < end; k++) {
        Inst *i = R->inst[k];
        event_perform(i, i, EV_CREATE, 0);
        RoomInst ri;
        room_inst(g, rm, placed[k - start], &ri);
        if (ri.code >= 0 && !i->dead) {
            Value r = vm_run(ri.code, i, i, 0, NULL);
            v_dec(r);
        }
        i->created = true;
    }
    free(placed);
    if (rm->code >= 0) {
        /* a room's creation code runs as an instance of its own, outside
           the room (not in any with or count), whose variables last: a
           script it calls may set self.x and read it back */
        static Inst room_self = { .id = -1, .obj = 0, .active = true };
        Value r = vm_run(rm->code, &room_self, &room_self, 0, NULL);
        v_dec(r);
    }
    int n = R->ninst;
    if (first)
        for (int k = 0; k < n; k++) event_perform(R->inst[k], R->inst[k], EV_OTHER, 2);
    n = R->ninst;
    for (int k = 0; k < n; k++) event_perform(R->inst[k], R->inst[k], EV_OTHER, 4);
    if (R->verbose)
        fprintf(stderr, "room %s (%dx%d): %d instances\n", rm->name, rm->w, rm->h, R->ninst);
}

void room_goto(int room)
{
    if (room >= 0 && room < R->g->nrooms) R->pending_room = room;
}

static void change_room(void)
{
    gmr_long();
    int n = R->ninst;
    for (int k = 0; k < n; k++) event_perform(R->inst[k], R->inst[k], EV_OTHER, 5);
    if (R->room_persistent) room_keep(R->room);
    for (int k = 0; k < R->ninst; k++)
        if (!R->inst[k]->persistent) inst_kill(R->inst[k]);
    compact();
    grid_drop();
    int room = R->pending_room;
    R->pending_room = -1;
    load_room(room, false);
}

/* ---------------------------------------------------------------- motion */

void inst_sync_polar(Inst *i)
{
    InstMove *m = i->mv;
    if (!m) return;                              /* no speed: nothing to keep */
    m->speed = hypot(m->hspeed, m->vspeed);
    if (m->speed > 0) {
        double d = atan2(-m->vspeed, m->hspeed) * 180 / M_PI;
        m->dir = d < 0 ? d + 360 : d;
    }
}

static void motion(Inst *i)
{
    i->xprev = i->x;
    i->yprev = i->y;
    InstMove *m = i->mv;
    if (m && m->friction != 0) {
        double sp = hypot(m->hspeed, m->vspeed);
        if (sp > 0) {
            double ns = sp - m->friction;
            if (ns < 0) ns = 0;
            m->hspeed *= ns / sp;
            m->vspeed *= ns / sp;
        }
    }
    if (m && m->gravity != 0) {
        double rad = m->gravity_dir * M_PI / 180;
        m->hspeed += m->gravity * cos(rad);
        m->vspeed -= m->gravity * sin(rad);
    }
    if (i->path >= 0 && i->path < R->g->npaths && i->ext) {
        Path *p = &R->g->paths[i->path];
        InstExt *pe = i->ext;
        if (p->length > 0) {
            pe->path_pos += pe->path_speed / (p->length * pe->path_scale);
            bool ended = false;
            if (pe->path_pos >= 1 || pe->path_pos < 0) {
                switch (pe->path_end) {
                case 1: pe->path_pos = fmod(pe->path_pos + 1, 1); break;
                case 2: pe->path_pos = fmod(pe->path_pos + 1, 1);
                        pe->path_x0 = i->x; pe->path_y0 = i->y; break;
                case 3: pe->path_speed = -pe->path_speed;
                        pe->path_pos = pe->path_pos < 0 ? 0 : 1; break;
                default: pe->path_pos = pe->path_pos < 0 ? 0 : 1; ended = true; break;
                }
                event_perform(i, i, EV_OTHER, 8);
            }
            /* position along the polyline */
            double want = pe->path_pos * p->length, acc = 0;
            int segs = p->n - 1 + (p->closed ? 1 : 0);
            PathPt a, b;
            memcpy(&a, &p->pt[0], sizeof a);
            double px = a.x, py = a.y;
            for (int k = 1; k <= segs; k++) {
                memcpy(&a, &p->pt[(k - 1) % p->n], sizeof a);
                memcpy(&b, &p->pt[k % p->n], sizeof b);
                double sl = hypot(b.x - a.x, b.y - a.y);
                if (acc + sl >= want || k == segs) {
                    double t = sl > 0 ? (want - acc) / sl : 0;
                    if (t > 1) t = 1;
                    px = a.x + (b.x - a.x) * t;
                    py = a.y + (b.y - a.y) * t;
                    break;
                }
                acc += sl;
            }
            PathPt p0; memcpy(&p0, &p->pt[0], sizeof p0);
            i->x = pe->path_x0 + (px - p0.x) * pe->path_scale;
            i->y = pe->path_y0 + (py - p0.y) * pe->path_scale;
            inst_moved(i);
            if (ended) i->path = -1;
        } else if (pe->path_speed != 0) {
            /* a path of one point (length 0) ends at once, as in GameMaker:
               Jester's Helper starts one when no move is possible, and takes
               the next only once path_index is -1 -- its hero stood still */
            if (p->n > 0) {                      /* the path's one point: where it started */
                i->x = pe->path_x0; i->y = pe->path_y0;
                inst_moved(i);
            }
            pe->path_pos = pe->path_speed < 0 ? 0 : 1;
            if (pe->path_end == 0) i->path = -1;
            event_perform(i, i, EV_OTHER, 8);
        }
    }
    if (!m) return;                              /* never had a speed */
    if (m->friction != 0 || m->gravity != 0) inst_sync_polar(i);
    if (m->hspeed != 0 || m->vspeed != 0) inst_moved(i);
    i->x += m->hspeed;
    i->y += m->vspeed;
}

static void bounds_events(Inst *i)
{
    double l, t, r, b;
    if (has_event(i->obj, EV_OTHER, 0) || has_event(i->obj, EV_OTHER, 1)) {
        inst_bbox(i, i->x, i->y, &l, &t, &r, &b);
        if (!inst_mask_sprite(i)) { l = r = i->x; t = b = i->y; }
        if (r < 0 || l > R->room_w || b < 0 || t > R->room_h)
            event_perform(i, i, EV_OTHER, 0);
        else if (l < 0 || r > R->room_w || t < 0 || b > R->room_h)
            event_perform(i, i, EV_OTHER, 1);
    }
    if (i->dead) return;
    if (has_event(i->obj, EV_OTHER, 40) || has_event(i->obj, EV_OTHER, 50)) {
        RoomView *v = &R->view[0];
        inst_bbox(i, i->x, i->y, &l, &t, &r, &b);
        if (!inst_mask_sprite(i)) { l = r = i->x; t = b = i->y; }
        double vl = v->xview, vt = v->yview, vr = vl + v->wview, vb = vt + v->hview;
        if (r < vl || l > vr || b < vt || t > vb)
            event_perform(i, i, EV_OTHER, 40);
        else if (l < vl || r > vr || t < vt || b > vb)
            event_perform(i, i, EV_OTHER, 50);
    }
}

/* whether obj (or an ancestor) has a collision event with target */
static bool has_collision(int obj, int target)
{
    Game *g = R->g;
    for (int d = 0; obj >= 0 && obj < g->nobjects && d < 64; obj = g->objects[obj].parent, d++) {
        const Event *ev = obj_ev(&g->objects[obj], EV_COLLISION);
        for (int k = 0, n = obj_nev(&g->objects[obj], EV_COLLISION); k < n; k++)
            if (ev[k].sub == target) return true;
    }
    return false;
}

/* Of a's collision events, the one an instance of other_obj runs: the
   event for its own object, else for its parent, and so on -- the nearest.
   An event with a parent covers the children that have none of their own:
   Maldita Castilla's player has one with obj_wall (stop, land) and one with
   obj_platform, a child of obj_wall, that acts as the wall's only while
   the platform is solid (below the player's feet). Running both, as this
   did, stopped every jump that passed through a platform from below. */
static int collision_target(int aobj, int other_obj)
{
    Game *g = R->g;
    for (int o = other_obj, d = 0; o >= 0 && o < g->nobjects && d < 64; o = g->objects[o].parent, d++)
        if (has_collision(aobj, o)) return o;
    return -1;
}

/* One collision event of a against target, through the grid: the same
   instances, in the same order, as testing the first n of R->inst. Between
   two events nothing moves, so the candidates of a's box at the time are
   all that can hit; after an event (which may move, make or destroy
   anything) the query is made again and goes on past the last instance
   tested, in creation order, never past the n that were there. false when
   the grid cannot answer: the caller scans. */
static bool collide_grid(Inst *a, int target, int owner, int code, int n)
{
    if (n <= 0) return true;
    uint32_t last = R->inst[n - 1]->seq, done = 0;
    bool first = true;
    while (!a->dead) {
        double l, t, r, b;
        inst_bbox(a, a->x, a->y, &l, &t, &r, &b);
        Inst **c;
        int nc = grid_query(l, t, r, b, target, &c);
        if (nc < 0) {
            if (first) return false;
            /* the grid failed half way (out of memory): finish by scanning */
            const uint8_t *set = object_set(target);
            for (int q = 0; q < n && !a->dead; q++) {
                Inst *o = R->inst[q];
                if ((!first && o->seq <= done) || o == a || o->dead || !o->active ||
                    !in_set(set, o->obj, target) || !inst_collide(a, a->x, a->y, o) ||
                    collision_target(a->obj, o->obj) != target) continue;
                if (a->solid || o->solid) { a->x = a->xprev; a->y = a->yprev; inst_moved(a); }
                run_event_code(a, o, owner, EV_COLLISION, target, code);
            }
            return true;
        }
        Inst *hit = NULL;
        for (int k = 0; k < nc; k++) {
            Inst *o = c[k];
            if ((!first && o->seq <= done) || o->seq > last) continue;
            if (o == a || !inst_collide(a, a->x, a->y, o)) continue;
            if (o->obj != target && collision_target(a->obj, o->obj) != target) continue;
            hit = o;
            break;
        }
        free(c);
        if (!hit) return true;
        if (a->solid || hit->solid) {
            a->x = a->xprev; a->y = a->yprev;
            inst_moved(a);
        }
        run_event_code(a, hit, owner, EV_COLLISION, target, code);
        done = hit->seq;
        first = false;
    }
    return true;
}

static void collisions(Inst *a)
{
    uint16_t eb = obj_evbits(a->obj);
    if ((eb >> ES_KNOWN & 1) && !(eb >> ES_COLL & 1)) return;
    Object *o = &R->g->objects[a->obj];
    (void)o;
    /* every collision event the object (or an ancestor) has */
    int obj = a->obj;
    for (int depth = 0; obj >= 0 && depth < 64; depth++) {
        Object *ob = &R->g->objects[obj];
        const Event *cev = obj_ev(ob, EV_COLLISION);
        for (int k = 0, nk = obj_nev(ob, EV_COLLISION); k < nk; k++) {
            int target = cev[k].sub;
            /* only the nearest definition of this target runs */
            int owner = -1;
            find_event(a->obj, EV_COLLISION, target, &owner);
            if (owner != obj) continue;
            int n = R->ninst;
            if (target < 0 || target >= R->g->nobjects) continue;
            if (collide_grid(a, target, owner, cev[k].code, n)) continue;
            const uint8_t *set = object_set(target);
            for (int q = 0; q < n && !a->dead; q++) {
                Inst *b = R->inst[q];
                if (b == a || b->dead || !b->active || !in_set(set, b->obj, target)) continue;
                if (!inst_collide(a, a->x, a->y, b)) continue;
                if (b->obj != target && collision_target(a->obj, b->obj) != target) continue;
                if (a->solid || b->solid) {
                    a->x = a->xprev; a->y = a->yprev;
                    inst_moved(a);
                }
                run_event_code(a, b, owner, EV_COLLISION, target,
                               cev[k].code);
            }
        }
        obj = ob->parent;
    }
}

static void animate(Inst *i)
{
    Game *g = R->g;
    if (i->sprite < 0 || i->sprite >= g->nsprites) return;
    int n = g->sprites[i->sprite].nframes;
    if (n <= 0) return;
    i->image_index += i->image_speed;
    if (i->image_index >= n) {
        i->image_index -= n;
        event_perform(i, i, EV_OTHER, 7);
    } else if (i->image_index < 0) {
        i->image_index += n;
        event_perform(i, i, EV_OTHER, 7);
    }
}

/* a view following an instance, as GameMaker's camera does (the HTML5
   runner's CCamera.Update): a border of half the view or more centres it on
   the instance; otherwise it moves only as far as keeps the instance that
   far inside, one side or the other; then it stays in the room, and moves
   no faster than its speed (-1 any). Neo-Gensokyo's borders are 999 in a
   640-wide view: worked out one side after the other they put its camera,
   and its heroine, off the screen. */
static void follow_view(void)
{
    for (int k = 0; k < VIEWS; k++) {
        RoomView *v = &R->view[k];
        if (!v->enabled || v->object < 0) continue;
        Inst *t = NULL;
        if (v->object >= 100000) t = inst_by_id(v->object);
        else for (int q = 0; q < R->ninst && !t; q++)
            if (!R->inst[q]->dead && object_is(R->inst[q]->obj, v->object)) t = R->inst[q];
        if (!t || !t->active) continue;
        double l = v->xview, top = v->yview;
        double ix = floor(t->x), iy = floor(t->y);
        if (2 * v->hborder >= v->wview) l = ix - v->wview * 0.5;
        else if (ix - v->hborder < v->xview) l = ix - v->hborder;
        else if (ix + v->hborder > v->xview + v->wview) l = ix + v->hborder - v->wview;
        if (2 * v->vborder >= v->hview) top = iy - v->hview * 0.5;
        else if (iy - v->vborder < v->yview) top = iy - v->vborder;
        else if (iy + v->vborder > v->yview + v->hview) top = iy + v->vborder - v->hview;
        if (l < 0) l = 0;
        if (l + v->wview > R->room_w) l = R->room_w - v->wview;
        if (top < 0) top = 0;
        if (top + v->hview > R->room_h) top = R->room_h - v->hview;
        if (v->hspeed >= 0) {
            if (l < v->xview && v->xview - l > v->hspeed) l = v->xview - v->hspeed;
            if (l > v->xview && l - v->xview > v->hspeed) l = v->xview + v->hspeed;
        }
        if (v->vspeed >= 0) {
            if (top < v->yview && v->yview - top > v->vspeed) top = v->yview - v->vspeed;
            if (top > v->yview && top - v->yview > v->vspeed) top = v->yview + v->vspeed;
        }
        v->xview = (int)l;
        v->yview = (int)top;
    }
}

/* --------------------------------------------------------------- drawing */

static int depth_cmp(const void *a, const void *b)
{
    const Inst *x = *(Inst *const *)a, *y = *(Inst *const *)b;
    if (x->depth != y->depth) return y->depth - x->depth;
    return x->id - y->id;
}

/* which of Draw's other kinds any object has: bit 0 Draw Begin (72), 1 Draw
   End (73), 2 Draw GUI Begin (74), 3 Draw GUI End (75). They were never run:
   Jester's Helper draws its lives bar in Draw End, Pull Chain its fade,
   Smoothie Galaxy its characters' talk. */
static int draw_kinds = -1;
static int draw_kinds_get(void)
{
    if (draw_kinds >= 0) return draw_kinds;
    Game *g = R->g;
    draw_kinds = 0;
    for (int o = 0; o < g->nobjects; o++) {
        const Event *ev = obj_ev(&g->objects[o], EV_DRAW);
        for (int k = 0, n = obj_nev(&g->objects[o], EV_DRAW); k < n; k++)
            if (ev[k].sub >= 72 && ev[k].sub <= 75) draw_kinds |= 1 << (ev[k].sub - 72);
    }
    return draw_kinds;
}
static void draw_pass(Inst **l, int m, int sub)
{
    for (int k = 0; k < m; k++)
        if (!l[k]->dead && has_event(l[k]->obj, EV_DRAW, sub)) event_perform(l[k], l[k], EV_DRAW, sub);
}

/* a Draw event was seen to end with its surface still the target: what comes
   after it draws there, so a frame not shown must draw it all */
static bool leaves_target;

static void draw_instances(void)
{
    int n = R->ninst;
    Inst **l = malloc((n ? n : 1) * sizeof(Inst *));
    int m = 0;
    /* a frame not shown: those whose drawing would be dropped are not even
       listed (and sorted: Pentasma's 396) */
    const bool drop = draw_skipping() && !leaves_target && !draw_kinds_get();
    for (int k = 0; k < n; k++) {
        Inst *i = R->inst[k];
        if (i->dead || !i->active || !i->visible) continue;
        if (drop && (!has_event(i->obj, EV_DRAW, 0) || draw_only(i->obj))) continue;
        l[m++] = i;
    }
    qsort(l, m, sizeof(Inst *), depth_cmp);
    /* tiles interleave by depth: draw each tile before the first instance
       that is nearer than it */
    int nt = R->ntiles;
    RoomTile **tl = malloc((nt ? nt : 1) * sizeof(RoomTile *));
    for (int k = 0; k < nt; k++) tl[k] = &R->tiles[k];
    for (int a = 1; a < nt; a++)          /* stable insertion sort by depth desc */
        for (int b = a; b > 0 && tl[b]->depth > tl[b - 1]->depth; b--) {
            RoomTile *t = tl[b]; tl[b] = tl[b - 1]; tl[b - 1] = t;
        }
    int kinds = draw_kinds_get();
    if (kinds & 1) draw_pass(l, m, 72);
    int ti = 0;
    part_draw_begin();
    for (int k = 0; k <= m; k++) {
        int d = k < m ? l[k]->depth : -0x7FFFFFFF;
        part_draw_until(d);
        while (ti < nt && tl[ti]->depth >= d) {
            RoomTile *t = tl[ti++];
            if (t->bg < 0 || t->bg >= R->g->nbgs || !R->g->bgs[t->bg].tpag) continue;
            if (R->ntile_hidden && tile_depth_hidden(t->depth)) continue;
            draw_part(R->g->bgs[t->bg].tpag, t->sx, t->sy, t->w, t->h, t->x, t->y,
                      t->scx, t->scy, t->color & 0xFFFFFF,
                      ((t->color >> 24) & 0xFF) / 255.0);
        }
        if (k == m) break;
        Inst *i = l[k];
        if (i->dead) continue;
        if (has_event(i->obj, EV_DRAW, 0)) {
            /* a frame not shown: a Draw event that only draws (writes only
               locals, calls only draws and pure reads) would change
               nothing, and its draws are dropped -- not run */
            if (draw_skipping() && draw_only(i->obj)) continue;
            event_perform(i, i, EV_DRAW, 0);
            if (R->tgt_surface >= 0) leaves_target = true;
        }
        else if (i->sprite >= 0) {
            const InstLook *lk = inst_lk(i);
            draw_sprite(i->sprite, (int)floor(i->image_index), i->x, i->y,
                        lk->xscale, lk->yscale, lk->angle, (uint32_t)lk->blend, lk->alpha);
        }
    }
    if (kinds & 2) draw_pass(l, m, 73);
    free(tl);
    free(l);
}

/* what a view (or a room without one) shows: its colour, backgrounds,
   instances, foregrounds */
static void draw_room_body(Room *rm)
{
    draw_clear(rm && rm->draw_bgcolor ? rm->bgcolor : 0);
    for (int k = 0; k < BGS; k++) {
        RoomBg *b = &R->bg[k];
        if (b->enabled && !b->foreground && b->bg >= 0)
            draw_background(b->bg, b->x, b->y, b->htiled, b->vtiled, R->bg_alpha[k]);
    }
    TRACE("draw: instances");
    draw_instances();
    TRACE("draw: foregrounds, gui");
    for (int k = 0; k < BGS; k++) {
        RoomBg *b = &R->bg[k];
        if (b->enabled && b->foreground && b->bg >= 0)
            draw_background(b->bg, b->x, b->y, b->htiled, b->vtiled, R->bg_alpha[k]);
    }
}

/* A room showing more than one view: each drawn into its port, as
   GameMaker does, view_current set for its Draw events. Only view 0 was
   drawn: Frantic Dimension's play area is view 1 (540x540 at x 210),
   view 0 its scores, and its game ran on a black screen. The window is
   what the ports cover, fitted into the framebuffer. RGB565 only. */
static bool draw_views(Room *rm)
{
    if (!R->views_enabled || !R->fb16) return false;
    int nv = 0;
    double ww = 0, wh = 0;
    for (int k = 0; k < VIEWS; k++) {
        RoomView *v = &R->view[k];
        if (!v->enabled) continue;
        nv++;
        if (v->xport + v->wport > ww) ww = v->xport + v->wport;
        if (v->yport + v->hport > wh) wh = v->yport + v->hport;
    }
    if (nv < 2 || ww <= 0 || wh <= 0) return false;
    double ws = fmin(R->scr_w / ww, R->scr_h / wh);
    draw_target_fb();
    draw_clear(0);
    for (int k = 0; k < VIEWS; k++) {
        RoomView *v = &R->view[k];
        if (!v->enabled || v->wview <= 0 || v->hview <= 0) continue;
        int x0 = (int)floor(v->xport * ws), y0 = (int)floor(v->yport * ws);
        int x1 = (int)ceil((v->xport + v->wport) * ws), y1 = (int)ceil((v->yport + v->hport) * ws);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > R->scr_w) x1 = R->scr_w;
        if (y1 > R->scr_h) y1 = R->scr_h;
        if (x1 <= x0 || y1 <= y0) continue;
        R->vp_on = true;
        R->vp_x = x0; R->vp_y = y0; R->vp_w = x1 - x0; R->vp_h = y1 - y0;
        draw_target_fb();
        R->view_current = k;
        R->sc = R->sc_pass = fmin((double)R->vp_w / v->wview, (double)R->vp_h / v->hview);
        draw_ox = -v->xview;
        draw_oy = -v->yview;
        draw_room_body(rm);
    }
    R->vp_on = false;
    draw_target_fb();
    R->sc = R->sc_pass = ws > 1 ? 1 : ws;      /* the GUI: the window's */
    return true;
}

static void draw_frame(void)
{
    Room *rm = R->cur;
    RoomView *v = &R->view[0];
    bool use_view = R->views_enabled && v->enabled;
    /* a surface target left set by the game ends with the frame */
    R->vp_on = false;
    draw_target_fb();
    R->view_current = 0;
    draw_ox = use_view ? -v->xview : 0;
    draw_oy = use_view ? -v->yview : 0;
    /* what this frame shows -- the view, or a room without one, as
       GameMaker sizes its window to each room -- fills the framebuffer,
       scaled down when it is larger: in a game drawn scaled (Sokobrawn's
       and Pull Chain's menus are 3x their levels), and in one whose first
       view fits but another room does not (Biomass plays in 160x144 views;
       its title is a 256x144 room without one, and was cut off) */
    {
        int lw = use_view ? v->wview : R->room_w, lh = use_view ? v->hview : R->room_h;
        double sc = R->sc_base;
        if (lw > 0 && lh > 0) {
            double a = (double)R->scr_w / lw, b = (double)R->scr_h / lh;
            sc = a < b ? a : b;
            if (sc > 1) sc = 1;
        }
        R->sc = R->sc_pass = sc;
    }
    if (!draw_views(rm)) draw_room_body(rm);
    /* Draw GUI: screen coordinates; view_current is left at the last of
       the 8 views GMS 1.4 walks, and games test for it */
    draw_ox = draw_oy = 0;
    R->sc = R->sc_pass;                         /* a Draw event's projection ends */
    R->view_current = VIEWS - 1;
    /* in depth order, as the Draw event: Neo-Gensokyo writes its story over
       the transition's cover, which is deeper -- in instance order the cover
       came last and hid it */
    int n = R->ninst, m = 0;
    Inst **l = malloc((n ? n : 1) * sizeof(Inst *));
    if (!l) return;
    for (int k = 0; k < n; k++) {
        Inst *i = R->inst[k];
        if (!i->dead && i->active && i->visible &&
            (has_event(i->obj, EV_DRAW, 64) || (draw_kinds_get() & 12 &&
             (has_event(i->obj, EV_DRAW, 74) || has_event(i->obj, EV_DRAW, 75))))) l[m++] = i;
    }
    qsort(l, m, sizeof(Inst *), depth_cmp);
    int kinds = draw_kinds_get();
    if (kinds & 4) draw_pass(l, m, 74);
    for (int k = 0; k < m; k++)
        if (!l[k]->dead && has_event(l[k]->obj, EV_DRAW, 64)) event_perform(l[k], l[k], EV_DRAW, 64);
    if (kinds & 8) draw_pass(l, m, 75);
    free(l);
}

/* ------------------------------------------------------------ frame loop */

typedef void (*PerInst)(Inst *);

static void each(PerInst fn)
{
    int n = R->ninst;
    for (int k = 0; k < n; k++) {
        Inst *i = R->inst[k];
        if (!i->dead && i->active) fn(i);
    }
}

/* a step event, of those that have it: asked here, a bit a look, not
   through event_perform for each of the instances */
static void each_step(int sub)
{
    int n = R->ninst;
    for (int k = 0; k < n; k++) {
        Inst *i = R->inst[k];
        if (i->dead || !i->active) continue;
        uint16_t b = obj_evbits(i->obj);
        if ((b >> ES_KNOWN & 1) && !(b >> (ES_STEP0 + sub) & 1)) continue;
        event_perform(i, i, EV_STEP, sub);
    }
}
static void ev_alarms(Inst *i)
{
    if (!i->ext) return;
    for (int a = 0; a < NALARM && !i->dead; a++) {
        /* GameMaker 1.x: an alarm fires as it counts down to 0 and reads 0
           for the rest of that frame (NVPW's logo waits for alarm[0] == 0
           in its Step); a step later it is -1. One set to 0 by hand never
           fires. */
        double *al = i->ext->alarm;
        if (al[a] < 0) continue;
        if (al[a] == 0) { al[a] = -1; continue; }
        al[a] -= 1;
        if (al[a] <= 0) {
            al[a] = 0;
            event_perform(i, i, EV_ALARM, a);
        }
    }
}

/* Timelines, as the HTML5 runner's HandleTimeLine: the moments passed by
   moving timeline_position on by timeline_speed run, in order; a looping
   one past its last moment starts again at 0. Neo-Gensokyo tells its story
   with them, and its intro never went on to the first level. */
static int tl_larger(const struct Timeline *t, double ts)
{
    if (!t->n || ts > t->step[t->n - 1]) return t->n;
    for (int k = 0; k < t->n; k++) if (t->step[k] >= ts) return k;
    return t->n;
}
static int tl_smaller(const struct Timeline *t, double ts)
{
    if (!t->n || ts < t->step[0]) return -1;
    for (int k = t->n - 1; k >= 0; k--) if (t->step[k] <= ts) return k;
    return -1;
}
static void tl_moment(Inst *i, int k)
{
    InstExt *e = i->ext;
    if (e->tl_index < 0 || e->tl_index >= R->g->ntimelines) return;
    const struct Timeline *t = &R->g->timelines[e->tl_index];
    if (k < 0 || k >= t->n || t->code[k] < 0) return;
    Value r = vm_run(t->code[k], i, i, 0, NULL);
    v_dec(r);
}
static void ev_timeline(Inst *i)
{
    InstExt *e = i->ext;
    if (!e || !e->tl_running || e->tl_index < 0 || e->tl_index >= R->g->ntimelines) return;
    const struct Timeline *t = &R->g->timelines[e->tl_index];
    if (e->tl_speed > 0) {
        int a = tl_larger(t, e->tl_pos);
        e->tl_pos += e->tl_speed;
        int b = tl_larger(t, e->tl_pos);
        for (int k = a; k < b && !i->dead; k++) tl_moment(i, k);
        if (e->tl_loop && t->n && e->tl_pos > t->step[t->n - 1]) e->tl_pos = 0;
    } else {
        int a = tl_smaller(t, e->tl_pos);
        e->tl_pos += e->tl_speed;
        int b = tl_smaller(t, e->tl_pos);
        for (int k = a; k > b && !i->dead; k--) tl_moment(i, k);
        if (e->tl_loop && t->n && e->tl_pos < 0) e->tl_pos = t->step[t->n - 1];
    }
}

/* Keyboard events, as the HTML5 runner's HandleKeyboard: Keyboard for each
   key held, then Key Press for each pressed, then Key Release for each
   released, each kind closing with vk_anykey (1) when there was one or
   vk_nokey (0) when not, for every instance whose object (or an ancestor)
   has it. They were never sent: Kikai's title waits for a Key Press Z, Hyper
   Princess Pitch's menu for Enter. kev: which kinds any object has. */
static int kev = -1;
static bool obj_has_type(int obj, int type)
{
    Game *g = R->g;
    for (int o = obj, d = 0; o >= 0 && o < g->nobjects && d < 64; o = g->objects[o].parent, d++)
        if (obj_nev(&g->objects[o], type)) return true;
    return false;
}
/* in object order, then instance order: GameMaker 1.x sends an event
   object by object. Kikai's title animates on Z only once obj_press (an
   object before it, made after it) has turned to its frame 3 */
static int obj_order(const void *a, const void *b)
{
    const Inst *x = *(Inst *const *)a, *y = *(Inst *const *)b;
    if (x->obj != y->obj) return x->obj - y->obj;
    return x->seq < y->seq ? -1 : x->seq > y->seq;
}
static void key_events(int type, const uint8_t *keys)
{
    int n = R->ninst, m = 0, any = 0;
    Inst **l = malloc((n ? n : 1) * sizeof(Inst *));
    if (!l) return;
    for (int q = 0; q < n; q++) {
        Inst *i = R->inst[q];
        if (!i->dead && i->active && obj_has_type(i->obj, type)) l[m++] = i;
    }
    if (m) {
        qsort(l, m, sizeof *l, obj_order);
        for (int k = 2; k < 256; k++) {
            if (!keys[k]) continue;
            any = 1;
            for (int q = 0; q < m; q++)
                if (!l[q]->dead && l[q]->active) event_perform(l[q], l[q], type, k);
        }
        for (int q = 0; q < m; q++)
            if (!l[q]->dead && l[q]->active) event_perform(l[q], l[q], type, any);
    }
    free(l);
}

static void keyboard_events(void)
{
    Game *g = R->g;
    if (kev < 0) {
        kev = 0;
        for (int o = 0; o < g->nobjects; o++) {
            if (obj_nev(&g->objects[o], EV_KEYBOARD)) kev |= 1;
            if (obj_nev(&g->objects[o], EV_KEYPRESS)) kev |= 2;
            if (obj_nev(&g->objects[o], EV_KEYRELEASE)) kev |= 4;
        }
    }
    if (kev & 1) key_events(EV_KEYBOARD, R->kdown);
    if (kev & 2) key_events(EV_KEYPRESS, R->kpressed);
    if (kev & 4) key_events(EV_KEYRELEASE, R->kreleased);
}

/* the keys' physical changes since the last step, into what the game sees */
static void input_step(void)
{
    for (int k = 0; k < 256; k++)                /* keyboard_set_map */
        if (R->keymap[k] && R->key[k]) R->key[R->keymap[k]] = 1;
    for (int k = 0; k < 256; k++) {
        R->kpressed[k] = R->kreleased[k] = 0;
        if (R->key[k] != R->key_prev[k]) {
            R->kdown[k] = R->key[k];
            if (R->key[k]) R->kpressed[k] = 1;
            else R->kreleased[k] = 1;
        }
    }
    memcpy(R->key_prev, R->key, sizeof R->key);
}

/* keyboard_string: what a key press types (lower case; backspace deletes) */
static void type_keys(void)
{
    char *s = R->keyboard_string;
    for (int k = 0; k < 256; k++) {
        if (!R->kpressed[k]) continue;
        size_t n = strlen(s);
        char c = k >= 'A' && k <= 'Z' ? (char)(k - 'A' + 'a')
               : (k >= '0' && k <= '9') || k == ' ' ? (char)k : 0;
        if (k == 8 && n) s[n - 1] = 0;
        else if (c && n + 1 < sizeof R->keyboard_string) { s[n] = c; s[n + 1] = 0; }
    }
}

/* GameMaker runs Game End when the game closes -- game_end(), or the window
   shut (the HTML5 runner's confirmExit) -- and nothing else after it */
void runtime_game_end(void)
{
    if (!R || R->ended) return;
    R->ended = true;
    int n = R->ninst;
    for (int k = 0; k < n; k++)
        if (!R->inst[k]->dead) event_perform(R->inst[k], R->inst[k], EV_OTHER, 3);
}

void runtime_frame(void)
{
    /* GameMaker advances every instance's animation (and fires Animation
       End) at the very start of a step, before Begin Step: what Step or
       End Step sets image_index to is the frame drawn. After End Step, as
       here before, it was one on: Maldita Castilla's old-TV overlay, which
       its Step sets to frame 0 (the vignette) or 1 (a plain dimming) from
       the menu's option, showed the other one. */
    TRACE("frame: animate");
    each(animate);
    TRACE("begin step");
    input_step();
    type_keys();
    each_step(1);
    TRACE("timelines");
    if (R->g->ntimelines) each(ev_timeline);
    TRACE("alarms");
    each(ev_alarms);
    TRACE("keyboard");
    keyboard_events();
    TRACE("step");
    each_step(0);
    TRACE("motion");
    each(motion);
    each(bounds_events);
    TRACE("collisions");
    each(collisions);
    TRACE("end step");
    each_step(2);
    part_update_all();
    for (int k = 0; k < BGS; k++) {
        R->bg[k].x += R->bg[k].hspeed;
        R->bg[k].y += R->bg[k].vspeed;
    }
    follow_view();
    TRACE("before draw");
    gmr_before_draw();                         /* the platform: the frame's target ready */
    TRACE("draw");
    draw_frame();
    TRACE("compact");
    compact();
    R->frame++;
    if (R->restart) {
        R->restart = false;
        for (int k = 0; k < R->ninst; k++) inst_kill(R->inst[k]);
        if (R->keep)
            for (int r = 0; r < R->g->nrooms; r++) if (R->keep[r].kept) room_unkeep(&R->keep[r]);
        compact();
        load_room(0, true);
    } else if (R->pending_room >= 0) {
        change_room();
    }
}

void game_fb_size(const Game *g, int *w, int *h)
{
    *w = g->win_w;
    *h = g->win_h;
    for (int i = 0; i < g->nrooms; i++) {
        const Room *rm = &g->rooms[i];
        RoomView v[8];
        room_views(g, rm, v);
        if ((rm->flags & 1) && v[0].enabled) {
            /* the view, not the port: the game's own resolution (Super
               Crate Box draws 240x160 into a 960x640 port) */
            *w = v[0].wview;
            *h = v[0].hview;
            return;
        }
    }
}

COLD int runtime_init(Game *g, const char *work_dir, const char *save_dir)
{
    R = calloc(1, sizeof(Runtime));
    if (!R) return 1;
    R->g = g;
    snprintf(R->work_dir, sizeof R->work_dir, "%s", work_dir);
    snprintf(R->save_dir, sizeof R->save_dir, "%s", save_dir);
    R->next_id = 100000;
    R->pending_room = -1;
    R->gslot = calloc(g->nvars > 0 ? (size_t)g->nvars : 1, sizeof(uint16_t));
    R->live = calloc(g->nobjects > 0 ? (size_t)g->nobjects : 1, sizeof(int));
    if (!R->gslot || !R->live) return 1;
    R->lives = 3;
    R->health = 100;
    R->draw_color = 0xFFFFFF;
    R->draw_alpha = 1;
    R->font = -1;
    R->rng = 0x9E3779B97F4A7C15ull;
    game_fb_size(g, &R->fb_w, &R->fb_h);
    draw_init();
    audio_init();
    /* the first room's instances keep their ids above the placed ones */
    if (g->max_inst_id >= R->next_id) R->next_id = g->max_inst_id + 1;
    load_room(0, true);
    return 0;
}

bool tile_depth_hidden(int depth)
{
    for (int k = 0; k < R->ntile_hidden; k++) if (R->tile_hidden[k] == depth) return true;
    return false;
}

double gm_random(double n)
{
    R->rng ^= R->rng << 13;
    R->rng ^= R->rng >> 7;
    R->rng ^= R->rng << 17;
    return (double)(R->rng >> 11) / 9007199254740992.0 * n;
}
