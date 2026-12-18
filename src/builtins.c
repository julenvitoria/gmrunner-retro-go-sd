/* Built-in variables and functions: the subset the game's FUNC/VARI chunks
 * actually name. Anything else is reported once by unimplemented(). */
#include "gm.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------- variables */

enum {
    B_X, B_Y, B_XPREV, B_YPREV, B_XSTART, B_YSTART, B_HSPEED, B_VSPEED,
    B_SPEED, B_DIRECTION, B_FRICTION, B_GRAVITY, B_GRAVITY_DIR,
    B_SPRITE, B_IMAGE_INDEX, B_IMAGE_SPEED, B_XSCALE, B_YSCALE, B_ANGLE,
    B_ALPHA, B_BLEND, B_IMAGE_NUMBER, B_IMAGE_SINGLE, B_DEPTH, B_VISIBLE,
    B_SOLID, B_PERSISTENT, B_MASK, B_ALARM, B_OBJECT, B_ID, B_BBOX_L,
    B_BBOX_R, B_BBOX_T, B_BBOX_B, B_PATH_INDEX, B_PATH_POS, B_PATH_SPEED,
    B_PATH_SCALE, B_PATH_ORIENT, B_ROOM, B_ROOM_W, B_ROOM_H, B_ROOM_CAPTION,
    B_SCORE, B_LIVES, B_HEALTH, B_XVIEW, B_YVIEW, B_WVIEW, B_HVIEW, B_XPORT,
    B_YPORT, B_WPORT, B_HPORT, B_VOBJECT, B_HBORDER, B_VBORDER,
    B_BG_INDEX, B_BG_X, B_BG_Y, B_BG_HSPEED, B_BG_VSPEED, B_BG_VISIBLE,
    B_BG_HTILED, B_BG_ALPHA, B_LASTKEY, B_APP_SURFACE, B_SPRITE_W,
    B_SPRITE_H, B_KBD_STRING, B_WORK_DIR, B_VIEW_CURRENT, B_ROOM_PERSISTENT,
    B_TL_INDEX, B_TL_POS, B_TL_SPEED, B_TL_RUNNING, B_TL_LOOP, B_N
};

static const char *bnames[B_N] = {
    "x", "y", "xprevious", "yprevious", "xstart", "ystart", "hspeed", "vspeed",
    "speed", "direction", "friction", "gravity", "gravity_direction",
    "sprite_index", "image_index", "image_speed", "image_xscale",
    "image_yscale", "image_angle", "image_alpha", "image_blend",
    "image_number", "image_single", "depth", "visible", "solid", "persistent",
    "mask_index", "alarm", "object_index", "id", "bbox_left", "bbox_right",
    "bbox_top", "bbox_bottom", "path_index", "path_position", "path_speed",
    "path_scale", "path_orientation", "room", "room_width", "room_height",
    "room_caption", "score", "lives", "health", "view_xview", "view_yview",
    "view_wview", "view_hview", "view_xport", "view_yport", "view_wport",
    "view_hport", "view_object", "view_hborder", "view_vborder",
    "background_index", "background_x", "background_y", "background_hspeed",
    "background_vspeed", "background_visible", "background_htiled",
    "background_alpha", "keyboard_lastkey", "application_surface",
    "sprite_width", "sprite_height", "keyboard_string", "working_directory", "view_current",
    "room_persistent", "timeline_index", "timeline_position", "timeline_speed",
    "timeline_running", "timeline_loop",
};

int builtin_var_id(const char *name)
{
    for (int i = 0; i < B_N; i++)
        if (!strcmp(bnames[i], name)) return i;
    return -1;
}

static int image_number(const Inst *i)
{
    Game *g = R->g;
    return (i->sprite >= 0 && i->sprite < g->nsprites) ? g->sprites[i->sprite].nframes : 0;
}

Value builtin_get(Inst *i, int b, int ix, bool *handled)
{
    *handled = true;
    /* an instance's own (x, image_alpha...), most of the reads: straight to
       the second switch, past the room's cases and their view and
       background look-ups (5% of Pentasma's frame on the console) */
    if (b <= B_PATH_ORIENT) goto instance;
    int vi = ix >= 0 && ix < VIEWS ? ix : 0;
    RoomView *v = &R->view[vi];
    RoomBg *bg = &R->bg[ix >= 0 && ix < BGS ? ix : 0];
    switch (b) {
    case B_ROOM: return v_real(R->room);
    case B_ROOM_W: return v_real(R->room_w);
    case B_ROOM_H: return v_real(R->room_h);
    case B_ROOM_CAPTION: return v_str(R->room_caption);
    case B_SCORE: return v_real(R->score);
    case B_LIVES: return v_real(R->lives);
    case B_HEALTH: return v_real(R->health);
    case B_XVIEW: return v_real(v->xview);
    case B_YVIEW: return v_real(v->yview);
    case B_WVIEW: return v_real(v->wview);
    case B_HVIEW: return v_real(v->hview);
    case B_XPORT: return v_real(v->xport);
    case B_YPORT: return v_real(v->yport);
    case B_WPORT: return v_real(v->wport);
    case B_HPORT: return v_real(v->hport);
    case B_VOBJECT: return v_real(v->object);
    case B_HBORDER: return v_real(v->hborder);
    case B_VBORDER: return v_real(v->vborder);
    case B_BG_INDEX: return v_real(bg->bg);
    case B_BG_X: return v_real(bg->x);
    case B_BG_Y: return v_real(bg->y);
    case B_BG_HSPEED: return v_real(bg->hspeed);
    case B_BG_VSPEED: return v_real(bg->vspeed);
    case B_BG_VISIBLE: return v_real(bg->enabled);
    case B_BG_HTILED: return v_real(bg->htiled);
    case B_BG_ALPHA: return v_real(R->bg_alpha[ix >= 0 && ix < BGS ? ix : 0]);
    case B_LASTKEY: return v_real(R->keyboard_lastkey);
    case B_KBD_STRING: return v_str(R->keyboard_string);
    case B_WORK_DIR: return v_str(R->work_dir);
    case B_VIEW_CURRENT: return v_real(R->view_current);
    case B_APP_SURFACE: return v_real(-1);
    case B_ROOM_PERSISTENT: return v_real(R->room_persistent);
    }
instance:
    if (!i) return v_real(0);
    double l, t, r, bo;
    switch (b) {
    case B_X: return v_real(i->x);
    case B_Y: return v_real(i->y);
    case B_XPREV: return v_real(i->xprev);
    case B_YPREV: return v_real(i->yprev);
    case B_XSTART: return v_real(i->xstart);
    case B_YSTART: return v_real(i->ystart);
    case B_HSPEED: return v_real(inst_mv(i)->hspeed);
    case B_VSPEED: return v_real(inst_mv(i)->vspeed);
    case B_SPEED: return v_real(inst_mv(i)->speed);
    case B_DIRECTION: return v_real(inst_mv(i)->dir);
    case B_FRICTION: return v_real(inst_mv(i)->friction);
    case B_GRAVITY: return v_real(inst_mv(i)->gravity);
    case B_GRAVITY_DIR: return v_real(inst_mv(i)->gravity_dir);
    case B_SPRITE: return v_real(i->sprite);
    case B_IMAGE_INDEX: return v_real(i->image_index);
    case B_IMAGE_SPEED: return v_real(i->image_speed);
    case B_XSCALE: return v_real(inst_lk(i)->xscale);
    case B_YSCALE: return v_real(inst_lk(i)->yscale);
    case B_ANGLE: return v_real(inst_lk(i)->angle);
    case B_ALPHA: return v_real(inst_lk(i)->alpha);
    case B_BLEND: return v_real(inst_lk(i)->blend);
    case B_IMAGE_NUMBER: return v_real(image_number(i));
    case B_IMAGE_SINGLE: return v_real(i->image_speed == 0 ? i->image_index : -1);
    case B_DEPTH: return v_real(i->depth);
    case B_VISIBLE: return v_real(i->visible);
    case B_SOLID: return v_real(i->solid);
    case B_PERSISTENT: return v_real(i->persistent);
    case B_MASK: return v_real(i->mask);
    case B_ALARM: return v_real(ix >= 0 && ix < NALARM && i->ext ? i->ext->alarm[ix] : -1);
    case B_OBJECT: return v_real(i->obj);
    case B_ID: return v_real(i->id);
    case B_BBOX_L: inst_bbox(i, i->x, i->y, &l, &t, &r, &bo); return v_real(floor(l));
    case B_BBOX_R: inst_bbox(i, i->x, i->y, &l, &t, &r, &bo); return v_real(ceil(r) - 1);
    case B_BBOX_T: inst_bbox(i, i->x, i->y, &l, &t, &r, &bo); return v_real(floor(t));
    case B_BBOX_B: inst_bbox(i, i->x, i->y, &l, &t, &r, &bo); return v_real(ceil(bo) - 1);
    case B_PATH_INDEX: return v_real(i->path);
    case B_PATH_POS: return v_real(i->ext ? i->ext->path_pos : 0);
    case B_PATH_SPEED: return v_real(i->ext ? i->ext->path_speed : 0);
    case B_PATH_SCALE: return v_real(i->ext ? i->ext->path_scale : 1);
    case B_PATH_ORIENT: return v_real(i->ext ? i->ext->path_orient : 0);
    case B_TL_INDEX: return v_real(i->ext ? i->ext->tl_index : -1);
    case B_TL_POS: return v_real(i->ext ? i->ext->tl_pos : 0);
    case B_TL_SPEED: return v_real(i->ext ? i->ext->tl_speed : 1);
    case B_TL_RUNNING: return v_real(i->ext ? i->ext->tl_running : 0);
    case B_TL_LOOP: return v_real(i->ext ? i->ext->tl_loop : 0);
    case B_SPRITE_W: {
        Game *g = R->g;
        return v_real(i->sprite >= 0 ? g->sprites[i->sprite].w * inst_lk(i)->xscale : 0);
    }
    case B_SPRITE_H: {
        Game *g = R->g;
        return v_real(i->sprite >= 0 ? g->sprites[i->sprite].h * inst_lk(i)->yscale : 0);
    }
    }
    *handled = false;
    return v_real(0);
}

static void set_speed_dir(Inst *i, double sp, double dir)
{
    InstMove *m = inst_mvw(i);
    if (!m) return;
    double rad = dir * M_PI / 180;
    m->speed = sp;
    m->dir = dir;
    m->hspeed = sp * cos(rad);
    m->vspeed = -sp * sin(rad);
    if (fabs(m->hspeed) < 1e-9) m->hspeed = 0;
    if (fabs(m->vspeed) < 1e-9) m->vspeed = 0;
}

bool builtin_set(Inst *i, int b, int ix, Value val)
{
    double x = v_num(val);
    int vi = ix >= 0 && ix < VIEWS ? ix : 0;
    RoomView *v = &R->view[vi];
    RoomBg *bg = &R->bg[ix >= 0 && ix < BGS ? ix : 0];
    switch (b) {
    case B_ROOM: room_goto((int)x); return true;
    case B_ROOM_CAPTION:
        snprintf(R->room_caption, sizeof R->room_caption, "%s", v_cstr(val));
        return true;
    case B_SCORE: R->score = x; return true;
    case B_LIVES: R->lives = x; return true;
    case B_HEALTH: R->health = x; return true;
    case B_XVIEW: v->xview = (int)x; return true;
    case B_YVIEW: v->yview = (int)x; return true;
    case B_WVIEW: v->wview = (int)x; return true;
    case B_HVIEW: v->hview = (int)x; return true;
    case B_XPORT: v->xport = (int)x; return true;
    case B_YPORT: v->yport = (int)x; return true;
    case B_WPORT: v->wport = (int)x; return true;
    case B_HPORT: v->hport = (int)x; return true;
    case B_VOBJECT: v->object = (int)x; return true;
    case B_HBORDER: v->hborder = (int)x; return true;
    case B_VBORDER: v->vborder = (int)x; return true;
    case B_BG_INDEX: bg->bg = (int)x; return true;
    case B_BG_X: bg->x = (int)x; return true;
    case B_BG_Y: bg->y = (int)x; return true;
    case B_BG_HSPEED: bg->hspeed = (int)x; return true;
    case B_BG_VSPEED: bg->vspeed = (int)x; return true;
    case B_BG_VISIBLE: bg->enabled = (int)x; return true;
    case B_BG_HTILED: bg->htiled = (int)x; return true;
    case B_BG_ALPHA: R->bg_alpha[ix >= 0 && ix < BGS ? ix : 0] = x; return true;
    case B_LASTKEY: R->keyboard_lastkey = (int)x; return true;
    case B_WORK_DIR: case B_VIEW_CURRENT: return true;   /* read-only */
    case B_ROOM_PERSISTENT: R->room_persistent = v_truthy(val); return true;
    case B_KBD_STRING:
        if (vt(val) == V_STR) snprintf(R->keyboard_string, sizeof R->keyboard_string, "%s", v_cstr(val));
        else R->keyboard_string[0] = 0;
        return true;
    case B_ROOM_W: case B_ROOM_H: case B_APP_SURFACE: return true;
    }
    if (!i) return b <= B_SPRITE_H;
    switch (b) {
    case B_X: i->x = x; inst_moved(i); return true;
    case B_Y: i->y = x; inst_moved(i); return true;
    case B_XPREV: i->xprev = x; return true;
    case B_YPREV: i->yprev = x; return true;
    case B_XSTART: i->xstart = x; return true;
    case B_YSTART: i->ystart = x; return true;
    case B_HSPEED: if (inst_mvw(i)) { i->mv->hspeed = x; inst_sync_polar(i); } return true;
    case B_VSPEED: if (inst_mvw(i)) { i->mv->vspeed = x; inst_sync_polar(i); } return true;
    case B_SPEED: set_speed_dir(i, x, inst_mv(i)->dir); return true;
    case B_DIRECTION: set_speed_dir(i, inst_mv(i)->speed, x); return true;
    case B_FRICTION: if (inst_mvw(i)) i->mv->friction = x; return true;
    case B_GRAVITY: if (inst_mvw(i)) i->mv->gravity = x; return true;
    case B_GRAVITY_DIR: if (inst_mvw(i)) i->mv->gravity_dir = x; return true;
    /* image_index stays: GameMaker does not restart the animation on a new
       sprite. Maldita Castilla's player sets spr_player and then, moving,
       spr_player_run every step -- reset on each change, the run never got
       past its first frame and he slid along standing. */
    case B_SPRITE:
        i->sprite = (int)x;
        inst_moved(i);
        return true;
    case B_IMAGE_INDEX: i->image_index = x; return true;
    case B_IMAGE_SPEED: i->image_speed = x; return true;
    /* a default written to an instance with none makes none: Spelunky sets
       image_xscale = 1 on things that never flip */
    case B_XSCALE:
        if (!i->lk && x == 1) return true;
        if (inst_lkw(i)) { i->lk->xscale = x; inst_moved(i); }
        return true;
    case B_YSCALE:
        if (!i->lk && x == 1) return true;
        if (inst_lkw(i)) { i->lk->yscale = x; inst_moved(i); }
        return true;
    case B_ANGLE:
        if (!i->lk && x == 0) return true;
        if (inst_lkw(i)) i->lk->angle = x;
        return true;
    case B_ALPHA:
        if (!i->lk && x == 1) return true;
        if (inst_lkw(i)) i->lk->alpha = x;
        return true;
    case B_BLEND:
        if (!i->lk && (int)x == 0xFFFFFF) return true;
        if (inst_lkw(i)) i->lk->blend = (int)gm_u32(x);
        return true;
    case B_IMAGE_SINGLE:
        if (x >= 0) { i->image_index = x; i->image_speed = 0; }
        else i->image_speed = 1;
        return true;
    case B_DEPTH: i->depth = (int)x; return true;
    case B_VISIBLE: i->visible = v_truthy(val); return true;
    case B_SOLID: i->solid = v_truthy(val); return true;
    case B_PERSISTENT: i->persistent = v_truthy(val); return true;
    case B_MASK: i->mask = (int)x; inst_moved(i); return true;
    case B_ALARM: if (ix >= 0 && ix < NALARM && inst_ext(i)) i->ext->alarm[ix] = x; return true;
    case B_PATH_POS: if (inst_ext(i)) i->ext->path_pos = x; return true;
    case B_PATH_SPEED: if (inst_ext(i)) i->ext->path_speed = x; return true;
    case B_PATH_SCALE: if (inst_ext(i)) i->ext->path_scale = x; return true;
    case B_PATH_ORIENT: if (inst_ext(i)) i->ext->path_orient = x; return true;
    case B_TL_INDEX: if (inst_ext(i)) i->ext->tl_index = (int)x; return true;
    case B_TL_POS: if (inst_ext(i)) i->ext->tl_pos = x; return true;
    case B_TL_SPEED: if (inst_ext(i)) i->ext->tl_speed = x; return true;
    case B_TL_RUNNING: if (inst_ext(i)) i->ext->tl_running = v_truthy(val); return true;
    case B_TL_LOOP: if (inst_ext(i)) i->ext->tl_loop = v_truthy(val); return true;
    case B_IMAGE_NUMBER: case B_OBJECT: case B_ID: case B_BBOX_L: case B_BBOX_R:
    case B_BBOX_T: case B_BBOX_B: case B_PATH_INDEX: case B_SPRITE_W: case B_SPRITE_H:
        return true;
    }
    return false;
}

/* ------------------------------------------------------------- functions */

#define A(k) (k < argc ? argv[k] : v_real(0))
#define N(k) v_num(A(k))
#define FN(name) static Value f_##name(Inst *self, Inst *other, int argc, Value *argv)
#define UNUSED (void)self; (void)other; (void)argc; (void)argv

FN(instance_create)
{
    UNUSED;
    Inst *i = inst_create((int)N(2), N(0), N(1), true);
    return v_real(i ? i->id : -4);
}

/* instance_destroy([id or object or all, [run the Destroy event]]): with no
   argument the running instance. The argument was ignored, so the running
   one was always the one destroyed: Pentasma's interface destroyed itself
   from its own Begin Step, and Neo-Gensokyo's intro skip left only its HUD */
FN(instance_destroy)
{
    UNUSED;
    if (argc < 1) { inst_destroy(self, true); return v_real(0); }
    bool ev = argc < 2 || v_truthy(A(1));
    Inst **l;
    int n = target_list((int)N(0), self, other, &l);
    for (int k = 0; k < n; k++) inst_destroy(l[k], ev);
    free(l);
    return v_real(0);
}
FN(action_kill_object) { UNUSED; inst_destroy(self, true); return v_real(0); }

FN(instance_change)
{
    UNUSED;
    if (!self) return v_real(0);
    int obj = (int)N(0);
    if (obj < 0 || obj >= R->g->nobjects) return v_real(0);
    if (v_truthy(A(1))) event_perform(self, self, EV_DESTROY, 0);
    Object *o = &R->g->objects[obj];
    if (!inst_unshare(self)) return v_real(0);   /* its names were its old object's */
    inst_set_obj(self, obj);
    self->sprite = o->sprite;
    self->mask = o->mask;
    inst_moved(self);
    self->depth = o->depth;
    self->visible = o->visible;
    self->solid = o->solid;
    self->persistent = o->persistent;
    if (v_truthy(A(1))) event_perform(self, self, EV_CREATE, 0);
    return v_real(0);
}

FN(instance_number)
{
    UNUSED;
    Inst **l;
    int n = target_list((int)N(0), self, other, &l);
    free(l);
    return v_real(n);
}

static Inst *nearest(double x, double y, int obj, bool furthest, Inst *self)
{
    Inst **l;
    int n = target_list(obj, self, NULL, &l);
    Inst *best = NULL;
    double bd = furthest ? -1 : 1e300;
    for (int k = 0; k < n; k++) {
        if (l[k] == self && n > 1) continue;
        double d = hypot(l[k]->x - x, l[k]->y - y);
        if (furthest ? d > bd : d < bd) { bd = d; best = l[k]; }
    }
    free(l);
    return best;
}

FN(instance_nearest)
{
    UNUSED;
    Inst *i = nearest(N(0), N(1), (int)N(2), false, NULL);
    return v_real(i ? i->id : -4);
}

FN(instance_furthest)
{
    UNUSED;
    Inst *i = nearest(N(0), N(1), (int)N(2), true, NULL);
    return v_real(i ? i->id : -4);
}


/* The first instance of obj -- in target_list's order, skipping `skip`, and
   only solid ones when solid_only -- that hit() accepts; -4 if none. box is
   a box every accepted instance's bounding box meets: with it the collision
   grid (inst.c) supplies the candidates instead of every instance. */
typedef bool (*HitFn)(Inst *self, Inst *i, const double *a);

static int scan_first(Inst **l, int n, Inst *self, Inst *skip, bool solid_only,
                      HitFn hit, const double *a)
{
    for (int k = 0; k < n; k++) {
        if (l[k] == skip || (solid_only && !l[k]->solid)) continue;
        if (hit(self, l[k], a)) return l[k]->id;
    }
    return -4;
}

static int find_first(Inst *self, Inst *other, int obj, Inst *skip, bool solid_only,
                      HitFn hit, const double *a, const double *box)
{
    Inst **l;
    int n = R->ninst >= 32 ? grid_query(box[0], box[1], box[2], box[3], obj, &l) : -1;
    bool grid = n >= 0;
    if (!grid) n = target_list(obj, self, other, &l);
    int r = scan_first(l, n, self, skip, solid_only, hit, a);
    free(l);
#ifndef GMR_CONSOLE
    static int check = -1;
    if (check < 0) check = getenv("GMR_GRID_CHECK") != NULL;
    if (check && grid) {
        n = target_list(obj, self, other, &l);
        int want = scan_first(l, n, self, skip, solid_only, hit, a);
        free(l);
        if (want != r) {
            fprintf(stderr, "grid check: object %d box %g,%g..%g,%g gave %d, a scan %d\n",
                    obj, box[0], box[1], box[2], box[3], r, want);
            abort();
        }
    }
#endif
    return r;
}

static bool hit_collide(Inst *self, Inst *i, const double *a) { return inst_collide(self, a[0], a[1], i); }

/* self at x, y meets an instance of obj (not itself). obj may be other
   (-2), the instance of the event that is running: Maldita Castilla's
   player is hurt by an enemy only if place_meeting(x, y - 6, other) -- with
   no other passed down, that was never true, and no enemy hurt him. */
static int place_find(Inst *self, Inst *other, double x, double y, int obj, bool solid_only)
{
    if (!self || !inst_mask_sprite(self)) return -4;   /* inst_collide: no mask, no hit */
    double a[2] = { x, y }, box[4];
    inst_bbox(self, x, y, &box[0], &box[1], &box[2], &box[3]);
    return find_first(self, other, obj, self, solid_only, hit_collide, a, box);
}

static bool meeting(Inst *self, double x, double y, int obj, bool solid_only)
{
    return place_find(self, NULL, x, y, obj, solid_only) != -4;
}

static bool hit_point(Inst *self, Inst *i, const double *a) { return inst_point(i, a[0], a[1]); }

FN(instance_position)
{
    UNUSED;
    double a[4] = { N(0), N(1), N(0), N(1) };
    return v_real(find_first(self, other, (int)N(2), NULL, false, hit_point, a, a));
}

FN(place_meeting) { UNUSED; return v_real(place_find(self, other, N(0), N(1), (int)N(2), false) != -4); }
FN(place_free) { UNUSED; return v_real(!meeting(self, N(0), N(1), -3, true)); }

/* move up to max pixels in a direction, stopping before a collision with
   a solid (or with anything, for move_contact_all) */
static void move_contact(Inst *self, double deg, double max, bool solid_only)
{
    if (!self) return;
    double dir = deg * M_PI / 180;
    if (max <= 0) max = 1000;
    double dx = cos(dir), dy = -sin(dir);
    if (meeting(self, self->x, self->y, -3, solid_only)) return;
    for (int k = 0; k < (int)max; k++) {
        if (meeting(self, self->x + dx, self->y + dy, -3, solid_only)) break;
        self->x += dx;
        self->y += dy;
        inst_moved(self);
    }
}
FN(move_contact_solid) { UNUSED; move_contact(self, N(0), N(1), true); return v_real(0); }
/* move_bounce_solid: reverse the speed along each axis whose next step
   would hit a solid; both when only the diagonal step does */
FN(move_bounce_solid)
{
    UNUSED;
    InstMove *m = self ? inst_mvw(self) : NULL;
    if (!m) return v_real(0);
    double x = self->x, y = self->y, hs = m->hspeed, vs = m->vspeed;
    bool hx = meeting(self, x + hs, y, -3, true), hy = meeting(self, x, y + vs, -3, true);
    if (hx) m->hspeed = -hs;
    if (hy) m->vspeed = -vs;
    if (!hx && !hy && meeting(self, x + hs, y + vs, -3, true)) {
        m->hspeed = -hs;
        m->vspeed = -vs;
    }
    inst_sync_polar(self);
    return v_real(0);
}
FN(move_contact_all) { UNUSED; move_contact(self, N(0), N(1), false); return v_real(0); }

FN(move_outside_solid)
{
    UNUSED;
    if (!self) return v_real(0);
    double dir = N(0) * M_PI / 180, max = N(1);
    if (max <= 0) max = 1000;
    double dx = cos(dir), dy = -sin(dir);
    for (int k = 0; k < (int)max && meeting(self, self->x, self->y, -3, true); k++) {
        self->x += dx;
        self->y += dy;
        inst_moved(self);
    }
    return v_real(0);
}

FN(move_towards_point)
{
    UNUSED;
    InstMove *m = self ? inst_mvw(self) : NULL;
    if (!m) return v_real(0);
    double d = atan2(-(N(1) - self->y), N(0) - self->x);
    m->hspeed = N(2) * cos(d);
    m->vspeed = -N(2) * sin(d);
    inst_sync_polar(self);
    return v_real(0);
}

FN(action_reverse_xdir) { UNUSED; if (self && inst_mvw(self)) { self->mv->hspeed = -self->mv->hspeed; inst_sync_polar(self); } return v_real(0); }

FN(action_bounce)
{
    UNUSED;
    InstMove *m = self ? inst_mvw(self) : NULL;
    if (!m) return v_real(0);
    /* bounce against solids: reverse the component that collides */
    if (meeting(self, self->xprev + m->hspeed, self->yprev, -3, true))
        m->hspeed = -m->hspeed;
    if (meeting(self, self->xprev, self->yprev + m->vspeed, -3, true))
        m->vspeed = -m->vspeed;
    inst_sync_polar(self);
    return v_real(0);
}

FN(distance_to_point)
{
    UNUSED;
    if (!self) return v_real(0);
    double l, t, r, b;
    inst_bbox(self, self->x, self->y, &l, &t, &r, &b);
    double dx = N(0) < l ? l - N(0) : N(0) > r ? N(0) - r : 0;
    double dy = N(1) < t ? t - N(1) : N(1) > b ? N(1) - b : 0;
    return v_real(hypot(dx, dy));
}

FN(distance_to_object)
{
    UNUSED;
    if (!self) return v_real(0);
    Inst **l;
    int n = target_list((int)N(0), self, other, &l);
    double best = 1000000;
    double a1, b1, c1, d1;
    inst_bbox(self, self->x, self->y, &a1, &b1, &c1, &d1);
    for (int k = 0; k < n; k++) {
        if (l[k] == self) continue;
        double a2, b2, c2, d2;
        inst_bbox(l[k], l[k]->x, l[k]->y, &a2, &b2, &c2, &d2);
        double dx = a2 > c1 ? a2 - c1 : a1 > c2 ? a1 - c2 : 0;
        double dy = b2 > d1 ? b2 - d1 : b1 > d2 ? b1 - d2 : 0;
        double d = hypot(dx, dy);
        if (d < best) best = d;
    }
    free(l);
    return v_real(best);
}

FN(point_direction)
{
    UNUSED;
    double d = atan2(-(N(3) - N(1)), N(2) - N(0)) * 180 / M_PI;
    return v_real(d < 0 ? d + 360 : d);
}

FN(lengthdir_x) { UNUSED; return v_real(N(0) * cos(N(1) * M_PI / 180)); }
FN(lengthdir_y) { UNUSED; return v_real(-N(0) * sin(N(1) * M_PI / 180)); }

FN(instance_activate_object)
{
    UNUSED;
    int obj = (int)N(0);
    for (int k = 0; k < R->ninst; k++) {
        Inst *i = R->inst[k];
        if (!i->dead && (obj == -3 || (obj >= 100000 ? i->id == obj : object_is(i->obj, obj))))
            inst_set_active(i, true);
    }
    return v_real(0);
}

FN(instance_deactivate_object)
{
    UNUSED;
    int obj = (int)N(0);
    for (int k = 0; k < R->ninst; k++) {
        Inst *i = R->inst[k];
        if (!i->dead && (obj == -3 || (obj >= 100000 ? i->id == obj : object_is(i->obj, obj))))
            inst_set_active(i, false);
    }
    return v_real(0);
}

FN(instance_activate_all)
{
    UNUSED;
    for (int k = 0; k < R->ninst; k++) inst_set_active(R->inst[k], true);
    return v_real(0);
}

FN(instance_deactivate_all)
{
    UNUSED;
    bool notme = v_truthy(A(0));
    for (int k = 0; k < R->ninst; k++)
        if (!(notme && R->inst[k] == self)) inst_set_active(R->inst[k], false);
    return v_real(0);
}

/* inside a region: the instance's box touches it, as GameMaker tests --
   its origin alone left out a large object reaching into the region from
   outside it (Kikai deactivates what is off its camera every step, and
   lost the backdrop over its level) */
static bool in_region(Inst *i, double l, double t, double r, double b)
{
    double bl, bt, br, bb;
    inst_bbox(i, i->x, i->y, &bl, &bt, &br, &bb);
    return br >= l && bl < r && bb >= t && bt < b;
}
FN(instance_activate_region)
{
    UNUSED;
    double l = N(0), t = N(1), r = l + N(2), b = t + N(3);
    bool inside = v_truthy(A(4));
    for (int k = 0; k < R->ninst; k++) {
        Inst *i = R->inst[k];
        bool in = in_region(i, l, t, r, b);
        if (in == inside) inst_set_active(i, true);
    }
    return v_real(0);
}

FN(event_user) { UNUSED; event_perform(self, other, EV_OTHER, 10 + (int)N(0)); return v_real(0); }
FN(event_perform) { UNUSED; event_perform(self, other, (int)N(0), (int)N(1)); return v_real(0); }
FN(event_inherited) { UNUSED; event_inherited(self, other); return v_real(0); }
FN(action_inherited) { UNUSED; event_inherited(self, other); return v_real(0); }

FN(script_execute)
{
    UNUSED;
    int s = (int)N(0);
    if (s < 0 || s >= R->g->nscripts) return v_real(0);
    return vm_run(R->g->script_code[s], self, other, argc - 1, argv + 1);
}

FN(action_if) { UNUSED; return v_real(v_truthy(A(0))); }

FN(action_if_variable)
{
    UNUSED;
    double a = N(0), b = N(1);
    int op = (int)N(2);
    bool eq = fabs(a - b) < 1e-5;
    bool r = op == 0 ? eq : op == 1 ? (a < b && !eq) : op == 2 ? (a > b && !eq)
           : op == 3 ? (a < b || eq) : op == 4 ? (a > b || eq) : !eq;
    return v_real(r);
}

FN(action_set_alarm)
{
    UNUSED;
    int a = (int)N(1);
    if (self && a >= 0 && a < NALARM && inst_ext(self))   /* relative: added to it */
        self->ext->alarm[a] = (R->action_relative ? self->ext->alarm[a] : 0) + N(0);
    return v_real(0);
}

FN(path_start)
{
    UNUSED;
    InstExt *e = self ? inst_ext(self) : NULL;
    if (!e) return v_real(0);
    self->path = (int)N(0);
    e->path_speed = N(1);
    e->path_end = (int)N(2);
    e->path_pos = 0;
    if (self->path >= 0 && self->path < R->g->npaths && v_truthy(A(3))) {
        PathPt p0;
        memcpy(&p0, &R->g->paths[self->path].pt[0], sizeof p0);
        e->path_x0 = p0.x;
        e->path_y0 = p0.y;
    } else {
        e->path_x0 = self->x;
        e->path_y0 = self->y;
    }
    return v_real(0);
}

FN(path_end) { UNUSED; if (self) self->path = -1; return v_real(0); }

FN(room_goto) { UNUSED; room_goto((int)N(0)); return v_real(0); }
FN(room_goto_next) { UNUSED; room_goto(R->room + 1); return v_real(0); }
FN(room_goto_previous) { UNUSED; if (R->room > 0) room_goto(R->room - 1); return v_real(0); }
/* Steam: never there (Pentasma and Rolling Bird ask; -1 a score request) */
FN(steam_initialised) { UNUSED; return v_real(0); }
FN(steam_get_achievement) { UNUSED; return v_real(0); }
FN(steam_set_achievement) { UNUSED; return v_real(0); }
FN(steam_is_screenshot_requested) { UNUSED; return v_real(0); }
FN(steam_send_screenshot) { UNUSED; return v_real(0); }
FN(steam_upload_score) { UNUSED; return v_real(-1); }
FN(steam_download_scores) { UNUSED; return v_real(-1); }
FN(room_next) { UNUSED; int r = (int)N(0) + 1; return v_real(r < R->g->nrooms ? r : -1); }
FN(room_previous) { UNUSED; return v_real(N(0) > 0 ? N(0) - 1 : -1); }
FN(game_end) { UNUSED; R->quit = true; return v_real(0); }
FN(game_restart) { UNUSED; R->restart = true; return v_real(0); }

/* math */
FN(choose)
{
    UNUSED;
    if (argc <= 0) return v_real(0);
    int k = (int)gm_random(argc);
    if (k >= argc) k = argc - 1;
    v_inc(argv[k]);
    return argv[k];
}
FN(sin) { UNUSED; return v_real(sin(N(0))); }
FN(cos) { UNUSED; return v_real(cos(N(0))); }
FN(instance_exists) { UNUSED; return v_real(target_any((int)N(0), self, other)); }
/* asset_get_index: the first asset of any kind with that name */
FN(asset_get_index)
{
    UNUSED;
    const char *s = v_cstr(A(0));
    Game *g = R->g;
    for (int i = 0; i < g->nobjects; i++) if (!strcmp(g->objects[i].name, s)) return v_real(i);
    for (int i = 0; i < g->nsprites; i++) if (!strcmp(g->sprites[i].name, s)) return v_real(i);
    for (int i = 0; i < g->nsounds; i++) if (!strcmp(g->sounds[i].name, s)) return v_real(i);
    for (int i = 0; i < g->nrooms; i++) if (!strcmp(g->rooms[i].name, s)) return v_real(i);
    for (int i = 0; i < g->nbgs; i++) if (!strcmp(g->bgs[i].name, s)) return v_real(i);
    for (int i = 0; i < g->npaths; i++) if (!strcmp(g->paths[i].name, s)) return v_real(i);
    for (int i = 0; i < g->nscripts; i++) if (!strcmp(g->script_names[i], s)) return v_real(i);
    for (int i = 0; i < g->nfonts; i++) if (!strcmp(g->fonts[i].name, s)) return v_real(i);
    return v_real(-1);
}
FN(room_restart) { UNUSED; room_goto(R->room); return v_real(0); }
FN(motion_add)
{
    UNUSED;
    InstMove *m = self ? inst_mvw(self) : NULL;
    if (!m) return v_real(0);
    double d = N(0) * M_PI / 180;
    m->hspeed += N(1) * cos(d);
    m->vspeed -= N(1) * sin(d);
    inst_sync_polar(self);
    return v_real(0);
}
/* action_wrap(0 horizontal, 1 vertical, 2 both): back in from the other side */
FN(action_wrap)
{
    UNUSED;
    if (!self) return v_real(0);
    int d = (int)N(0);
    inst_moved(self);
    if (d != 1) {
        if (self->x < 0) self->x += R->room_w;
        else if (self->x >= R->room_w) self->x -= R->room_w;
    }
    if (d != 0) {
        if (self->y < 0) self->y += R->room_h;
        else if (self->y >= R->room_h) self->y -= R->room_h;
    }
    return v_real(0);
}
FN(string_lettersdigits)
{
    UNUSED;
    const char *s = v_cstr(A(0));
    char *o = malloc(strlen(s) + 1);
    int n = 0;
    for (; *s; s++)
        if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9'))
            o[n++] = *s;
    Value r = v_strn(o, n);
    free(o);
    return r;
}
FN(sound_loop) { UNUSED; return v_real(audio_play((int)N(0), true)); }
FN(sound_stop) { UNUSED; audio_stop((int)N(0)); return v_real(0); }
FN(sound_stop_all) { UNUSED; audio_stop(-1); return v_real(0); }
FN(sound_volume) { UNUSED; audio_set_volume((int)N(0), N(1)); return v_real(0); }
FN(io_clear)
{
    UNUSED;
    memset(R->kdown, 0, sizeof R->kdown);
    memset(R->kpressed, 0, sizeof R->kpressed);
    memset(R->kreleased, 0, sizeof R->kreleased);
    return v_real(0);
}
FN(show_error) { UNUSED; fprintf(stderr, "show_error: %s\n", v_cstr(A(0))); return v_real(0); }
FN(window_get_width) { UNUSED; return v_real(R->fb_w); }
FN(window_get_height) { UNUSED; return v_real(R->fb_h); }
/* nothing on the console: no files, network, joysticks, Steam or DLLs */
FN(nothing) { UNUSED; return v_real(0); }
FN(minus_one) { UNUSED; return v_real(-1); }
FN(empty_string) { UNUSED; return v_str(""); }

FN(random) { UNUSED; return v_real(gm_random(N(0))); }
FN(floor) { UNUSED; return v_real(floor(N(0))); }
FN(ceil) { UNUSED; return v_real(ceil(N(0))); }
FN(round) { UNUSED; return v_real(nearbyint(N(0))); }
FN(abs) { UNUSED; return v_real(fabs(N(0))); }
FN(sign) { UNUSED; double x = N(0); return v_real(x > 0 ? 1 : x < 0 ? -1 : 0); }
FN(frac) { UNUSED; double x = N(0); return v_real(x - trunc(x)); }

/* strings */
FN(string) { UNUSED; return v_tostring(A(0)); }

/* GML strings are UTF-8 and their positions count characters: the byte
   offset of character i (0-based) of s, n bytes, clamped to n */
static int u8_off(const char *s, int n, int i)
{
    int b = 0;
    while (i-- > 0 && b < n) {
        const char *p = s + b;
        utf8_next(&p);
        b = (int)(p - s);
    }
    return b > n ? n : b;
}
static int u8_count(const char *s, int n)
{
    int c = 0;
    for (int b = 0; b < n; b++) c += ((unsigned char)s[b] & 0xC0) != 0x80;
    return c;
}
FN(string_length)
{
    UNUSED;
    Value s = v_tostring(A(0));
    int n = vt(s) == V_STR ? u8_count(vs(s)->s, vs(s)->len) : 0;
    v_dec(s);
    return v_real(n);
}
FN(string_copy)
{
    UNUSED;
    Value s = v_tostring(A(0));
    int len = vt(s) == V_STR ? vs(s)->len : 0;
    int idx = (int)N(1) - 1, cnt = (int)N(2);
    if (idx < 0) idx = 0;
    if (cnt < 0) cnt = 0;
    const char *t = v_cstr(s);
    int b0 = u8_off(t, len, idx), b1 = b0 + u8_off(t + b0, len - b0, cnt);
    Value r = v_strn(t + b0, b1 - b0);
    v_dec(s);
    return r;
}
FN(array_length_1d)
{
    UNUSED;
    Value a = A(0);
    if (vt(a) != V_ARR || va(a)->nrows == 0) return v_real(0);
    return v_real(va(a)->rows[0].n);
}

/* input */
static int key_of(Value v) { int k = (int)v_num(v); return k & 0xFF; }
/* vk_anykey (1) is any key, vk_nokey (0) none */
static bool key_state(int k, int which)        /* 0 held, 1 pressed, 2 released */
{
    if (k <= 1) {
        bool any = false;
        for (int q = 2; q < 256 && !any; q++) any = key_state(q, which);
        return k == 1 ? any : !any;
    }
    return which == 0 ? R->kdown[k] : which == 1 ? R->kpressed[k] : R->kreleased[k];
}
FN(keyboard_check) { UNUSED; return v_real(key_state(key_of(A(0)), 0)); }
FN(keyboard_check_direct) { UNUSED; return v_real(key_state(key_of(A(0)), 0)); }
FN(keyboard_check_pressed) { UNUSED; return v_real(key_state(key_of(A(0)), 1)); }
FN(keyboard_check_released) { UNUSED; return v_real(key_state(key_of(A(0)), 2)); }
FN(gamepad_button_check) { UNUSED; return v_real(0); }
FN(gamepad_button_check_pressed) { UNUSED; return v_real(0); }
FN(gamepad_button_check_released) { UNUSED; return v_real(0); }
FN(gamepad_axis_value) { UNUSED; return v_real(0); }
FN(gamepad_get_device_count) { UNUSED; return v_real(0); }
FN(gamepad_is_connected) { UNUSED; return v_real(0); }

/* sound: audio.c mixes it; audio_is_playing() is the voice still sounding */
FN(audio_play_sound) { UNUSED; return v_real(audio_play((int)N(0), v_truthy(A(2)))); }
FN(sound_play) { UNUSED; return v_real(audio_play((int)N(0), false)); }
FN(audio_stop_sound) { UNUSED; audio_stop((int)N(0)); return v_real(0); }
FN(audio_stop_all) { UNUSED; audio_stop(-1); return v_real(0); }
FN(audio_is_playing) { UNUSED; return v_real(audio_playing((int)N(0))); }
FN(audio_pause_all) { UNUSED; audio_pause_all(true); return v_real(0); }
FN(audio_resume_all) { UNUSED; audio_pause_all(false); return v_real(0); }

/* window / display */
FN(display_get_width) { UNUSED; return v_real(R->fb_w); }

/* the mouse on the display: where display_mouse_set put it, the centre at
   first. Choky Suppression and Dark Spasm turn by how far it is from the
   centre and put it back each step: read as 0 it was always half a screen
   off, and they turned for ever. */
static double dmouse_x = -1, dmouse_y = -1;
FN(display_mouse_get_x) { UNUSED; return v_real(dmouse_x < 0 ? R->fb_w / 2.0 : dmouse_x); }
FN(display_mouse_get_y) { UNUSED; return v_real(dmouse_y < 0 ? R->fb_h / 2.0 : dmouse_y); }
FN(display_mouse_set) { UNUSED; dmouse_x = N(0); dmouse_y = N(1); return v_real(0); }
FN(display_get_height) { UNUSED; return v_real(R->fb_h); }
FN(window_set_fullscreen) { UNUSED; return v_real(0); }
FN(window_get_fullscreen) { UNUSED; return v_real(0); }
FN(display_set_gui_size) { UNUSED; return v_real(0); }
FN(texture_set_interpolation) { UNUSED; return v_real(0); }
FN(application_surface_draw_enable) { UNUSED; return v_real(0); }

/* drawing */
static uint32_t col(Value v) { return gm_u32(v_num(v)) & 0xFFFFFF; }
static int subimg(Inst *self, Value v)
{
    double s = v_num(v);
    if (s < 0 && self) s = self->image_index;
    return (int)floor(s);
}
FN(draw_sprite)
{
    UNUSED;
    draw_sprite((int)N(0), subimg(self, A(1)), N(2), N(3), 1, 1, 0, 0xFFFFFF, R->draw_alpha);
    return v_real(0);
}
FN(draw_sprite_ext)
{
    UNUSED;
    draw_sprite((int)N(0), subimg(self, A(1)), N(2), N(3), N(4), N(5), N(6), col(A(7)), N(8));
    return v_real(0);
}
FN(draw_sprite_stretched)
{
    UNUSED;
    int s = (int)N(0);
    if (s < 0 || s >= R->g->nsprites) return v_real(0);
    const Sprite *sp = &R->g->sprites[s];
    double xs = sp->w ? N(4) / sp->w : 1, ys = sp->h ? N(5) / sp->h : 1;
    draw_sprite(s, subimg(self, A(1)), N(2) + sp->ox * xs, N(3) + sp->oy * ys, xs, ys, 0,
                0xFFFFFF, R->draw_alpha);
    return v_real(0);
}
/* the sprite repeated over the target, one copy's corner at (x, y); _ext
   with its scale, colour and alpha (Gaurodan lays a noise texture over the
   screen at alpha 0.04) */
static void sprite_tiled(Inst *self, Value sub, double x, double y, double xs, double ys,
                         uint32_t c, double alpha, int s)
{
    if (s < 0 || s >= R->g->nsprites || xs == 0 || ys == 0) return;
    const Sprite *sp = &R->g->sprites[s];
    double w = sp->w * fabs(xs), h = sp->h * fabs(ys);
    if (w < 1 || h < 1) return;
    double x0 = fmod(x, w) - w, y0 = fmod(y, h) - h;
    double vx = -draw_ox, vy = -draw_oy;
    x0 += floor(vx / w) * w;
    y0 += floor(vy / h) * h;
    double sc = draw_cur_scale();                /* the target's extent in room units */
    for (double yy = y0; yy < vy + R->tgt_h / sc + h; yy += h)
        for (double xx = x0; xx < vx + R->tgt_w / sc + w; xx += w)
            draw_sprite(s, subimg(self, sub), xx + sp->ox * fabs(xs), yy + sp->oy * fabs(ys),
                        fabs(xs), fabs(ys), 0, c, alpha);
}
FN(draw_sprite_tiled)
{
    UNUSED;
    sprite_tiled(self, A(1), N(2), N(3), 1, 1, 0xFFFFFF, 1, (int)N(0));
    return v_real(0);
}
FN(draw_sprite_tiled_ext)
{
    UNUSED;
    sprite_tiled(self, A(1), N(2), N(3), N(4), N(5), col(A(6)), N(7), (int)N(0));
    return v_real(0);
}
FN(draw_self)
{
    UNUSED;
    if (self && self->sprite >= 0)
        draw_sprite(self->sprite, (int)floor(self->image_index), self->x, self->y,
                    inst_lk(self)->xscale, inst_lk(self)->yscale, inst_lk(self)->angle,
                    (uint32_t)inst_lk(self)->blend, inst_lk(self)->alpha);
    return v_real(0);
}
FN(draw_background) { UNUSED; draw_background((int)N(0), N(1), N(2), false, false, 1); return v_real(0); }
FN(draw_background_tiled) { UNUSED; draw_background((int)N(0), N(1), N(2), true, true, 1); return v_real(0); }
FN(draw_background_tiled_ext) { UNUSED; draw_background((int)N(0), N(1), N(2), true, true, N(6)); return v_real(0); }
FN(draw_set_color) { UNUSED; R->draw_color = col(A(0)); return v_real(0); }
FN(draw_set_halign) { UNUSED; R->halign = (int)N(0); return v_real(0); }
FN(draw_set_font) { UNUSED; R->font = (int)N(0); return v_real(0); }
FN(draw_text)
{
    UNUSED;
    Value s = v_tostring(A(2));
    draw_text(N(0), N(1), v_cstr(s));
    v_dec(s);
    return v_real(0);
}
FN(make_color_rgb) { UNUSED; return v_real((double)(((int)N(0) & 255) | (((int)N(1) & 255) << 8) | (((int)N(2) & 255) << 16))); }
/* numbered after the font assets. The same font asked for again is the
   one already made: Jimmy's Lost Fruits makes its HUD's font in every Draw,
   and from the 17th frame on drew its HUD in the default font, overlapped */
FN(font_add_sprite)
{
    UNUSED;
    int spr = (int)N(0), first = (int)N(1), sep = (int)N(3);
    bool prop = v_truthy(A(2));
    for (int k = 0; k < R->nfonts; k++) {
        const Font *o = &R->fonts[k];
        if (!o->map && o->sprite == spr && o->first == first && o->prop == prop && o->sep == sep)
            return v_real(R->g->nfonts + k);
    }
    if (R->nfonts >= 16) return v_real(-1);
    Font *f = &R->fonts[R->nfonts];
    f->sprite = (int)N(0);
    f->first = (int)N(1);
    f->map = NULL; f->xcp = NULL; f->xfr = NULL; f->nx = 0;
    f->prop = v_truthy(A(2));
    f->sep = (int)N(3);
    return v_real(R->g->nfonts + R->nfonts++);
}
/* font_add_sprite_ext(spr, string_map, prop, sep): frame k is the k-th
   character -- code point, the map is UTF-8 -- of the map. The same font
   asked for again (Spelunky makes its two fonts again at every change of
   language) is the one already made. */
FN(font_add_sprite_ext)
{
    UNUSED;
    const char *s = v_cstr(A(1));
    int spr = (int)N(0), sep = (int)N(3);
    bool prop = v_truthy(A(2));
    for (int k = 0; k < R->nfonts; k++) {
        Font *o = &R->fonts[k];
        if (o->map && o->sprite == spr && o->prop == prop && o->sep == sep) {
            int f = 0;                           /* the same map: every code point the same frame */
            const char *p = s;
            bool same = true;
            while (*p && same) {
                uint32_t c = utf8_next(&p);
                int fr = -1;
                if (c < 256) fr = o->map[c] == 0xFFFF ? -1 : o->map[c];
                else for (int x = 0; x < o->nx; x++) if (o->xcp[x] == c) { fr = o->xfr[x]; break; }
                same = fr == f++;
            }
            if (same) return v_real(R->g->nfonts + k);
        }
    }
    if (R->nfonts >= 16) return v_real(-1);
    Font *f = &R->fonts[R->nfonts];
    int nx = 0;
    for (const char *p = s; *p; ) if (utf8_next(&p) >= 256) nx++;
    uint16_t *map = malloc(256 * sizeof *map);
    uint32_t *xcp = nx ? malloc(sizeof *xcp * (size_t)nx) : NULL;
    uint16_t *xfr = nx ? malloc(sizeof *xfr * (size_t)nx) : NULL;
    if (!map || (nx && (!xcp || !xfr))) { free(map); free(xcp); free(xfr); return v_real(-1); }
    for (int k = 0; k < 256; k++) map[k] = 0xFFFF;
    int k = 0, n = 0;
    for (const char *p = s; *p && k < 0xFFFF; k++) {
        uint32_t c = utf8_next(&p);
        if (c < 256) { if (map[c] == 0xFFFF) map[c] = (uint16_t)k; continue; }
        int j = n;                               /* insertion, sorted by code point */
        while (j > 0 && xcp[j - 1] > c) { xcp[j] = xcp[j - 1]; xfr[j] = xfr[j - 1]; j--; }
        if (j > 0 && xcp[j - 1] == c) {          /* a repeat keeps its first frame */
            for (; j < n; j++) { xcp[j] = xcp[j + 1]; xfr[j] = xfr[j + 1]; }
            continue;
        }
        xcp[j] = c; xfr[j] = (uint16_t)k; n++;
    }
    f->sprite = spr;
    f->first = 0;
    f->map = map; f->xcp = xcp; f->xfr = xfr; f->nx = n;
    f->prop = prop;
    f->sep = sep;
    return v_real(R->g->nfonts + R->nfonts++);
}
FN(os_language) { UNUSED; return v_str("en"); }

/* surfaces: dynamic pages; drawn through a texture entry made on the spot */
static bool surf_ok(int s) { return s >= 0 && s < R->ndyn && R->dyn[s].used && R->dyn[s].surface; }
static Tpag surf_tpag(int s)
{
    Tpag t = {0};
    t.sw = t.tw = t.bw = (uint16_t)R->dyn[s].w;
    t.sh = t.th = t.bh = (uint16_t)R->dyn[s].h;
    t.page = (uint16_t)(DYN_PAGE | s);
    return t;
}
static void surf_draw(int s, double x, double y, double xs, double ys, double rot,
                      uint32_t c, double a)
{
    if (!surf_ok(s)) return;
    if (R->tgt_surface == s) return;              /* onto itself */
    Tpag t = surf_tpag(s);
    draw_part_rot(&t, 0, 0, t.bw, t.bh, 0, 0, x, y, xs, ys, rot, c, a);
}
FN(surface_create) { UNUSED; return v_real(dyn_new((int)N(0), (int)N(1), true)); }
FN(surface_exists) { UNUSED; return v_real(surf_ok((int)N(0))); }
FN(surface_free)
{
    UNUSED;
    int s = (int)N(0);
    if (surf_ok(s) && R->tgt_surface != s) dyn_free(s);
    return v_real(0);
}
FN(surface_get_width) { UNUSED; int s = (int)N(0); return v_real(surf_ok(s) ? R->dyn[s].w : -1); }
FN(surface_get_height) { UNUSED; int s = (int)N(0); return v_real(surf_ok(s) ? R->dyn[s].h : -1); }
FN(surface_set_target)
{
    UNUSED;
    int s = (int)N(0);
    /* a surface without pixels (nopix) is not a target: what is drawn goes
       where it would have, as when the surface was lost -- Tempus Locus
       draws its scene for a surface it cannot have, and it shows */
    if (!surf_ok(s) || !dyn_pixels(s)) return v_real(0);
    if (R->tgt_surface < 0) { R->tgt_ox = draw_ox; R->tgt_oy = draw_oy; }
    R->tgt = R->dyn[s].px; R->tgt16 = NULL; R->tgt_w = R->dyn[s].w; R->tgt_h = R->dyn[s].h;
    R->tgt_surface = s;
    draw_ox = draw_oy = 0;                        /* surface coordinates */
    return v_real(1);
}
FN(surface_reset_target)
{
    UNUSED;
    if (R->tgt_surface < 0) return v_real(0);
    draw_target_fb();
    draw_ox = R->tgt_ox; draw_oy = R->tgt_oy;
    return v_real(0);
}
FN(draw_surface) { UNUSED; surf_draw((int)N(0), N(1), N(2), 1, 1, 0, 0xFFFFFF, R->draw_alpha); return v_real(0); }
FN(draw_surface_ext)
{
    UNUSED;
    surf_draw((int)N(0), N(1), N(2), N(3), N(4), N(5), col(A(6)), N(7));
    return v_real(0);
}
static void surf_stretch(int s, double x, double y, double w, double h, uint32_t c, double a)
{
    if (!surf_ok(s)) return;
    surf_draw(s, x, y, w / R->dyn[s].w, h / R->dyn[s].h, 0, c, a);
}
FN(draw_surface_stretched) { UNUSED; surf_stretch((int)N(0), N(1), N(2), N(3), N(4), 0xFFFFFF, R->draw_alpha); return v_real(0); }
FN(draw_surface_stretched_ext) { UNUSED; surf_stretch((int)N(0), N(1), N(2), N(3), N(4), col(A(5)), N(6)); return v_real(0); }

/* A new sprite of n frames fw x h, each a whole page: for a strip on a
   dynamic page (base DYN_PAGE) frame k is at x = k * fw of page `first`;
   for images of their own (base XIMG_PAGE) frame k is page first + k. Its
   mask is its bounding box. -1 when out of memory. */
static int sprite_from_frames_s(int base, int first, int n, int fw, int h, int ox, int oy,
                                const char *name, bool strip);
static int sprite_from_frames(int base, int first, int n, int fw, int h, int ox, int oy,
                              const char *name)
{
    return sprite_from_frames_s(base, first, n, fw, h, ox, oy, name, false);
}
/* strip: every frame on the one image `first` of base, frame k at x = k * fw */
static int sprite_from_frames_s(int base, int first, int n, int fw, int h, int ox, int oy,
                                const char *name, bool strip)
{
    Game *g = R->g;
    if (fw < 0 || h < 0 || fw > INT16_MAX || h > INT16_MAX || n > 0xFFFF || ox < INT16_MIN ||
        ox > INT16_MAX || oy < INT16_MIN || oy > INT16_MAX) return -1;   /* Sprite's 16 bits */
    Tpag *t = calloc((size_t)n, sizeof(Tpag));
    const Tpag **frames = calloc((size_t)n, sizeof(Tpag *));
    Sprite *ns = realloc(g->sprites, sizeof(Sprite) * (size_t)(g->nsprites + 1));
    if (!t || !frames || !ns) { free(t); free(frames); return -1; }
    g->sprites = ns;
    for (int k = 0; k < n; k++) {
        bool dyn = base == DYN_PAGE || strip;
        t[k].sx = (uint16_t)(dyn ? k * fw : 0);
        t[k].sw = t[k].tw = t[k].bw = (uint16_t)fw;
        t[k].sh = t[k].th = t[k].bh = (uint16_t)h;
        t[k].page = (uint16_t)(base | (dyn ? first : first + k));
        frames[k] = &t[k];
    }
    Sprite *sp = &g->sprites[g->nsprites];
    memset(sp, 0, sizeof *sp);
    sp->name = name;
    sp->w = (int16_t)fw; sp->h = (int16_t)h;
    sp->bl = 0; sp->br = (int16_t)(fw - 1); sp->bt = 0; sp->bb = (int16_t)(h - 1);
    sp->ox = (int16_t)ox; sp->oy = (int16_t)oy;
    sp->nframes = (uint16_t)n;
    sp->frames = frames;
    return g->nsprites++;
}

/* a strip on dynamic page d, n frames; removeback makes the bottom-left
   pixel's colour transparent */
static int sprite_from_page(int d, int n, bool removeback, int ox, int oy, const char *name)
{
    int w = R->dyn[d].w, h = R->dyn[d].h;
    uint32_t *px = R->dyn[d].px;
    if (removeback) {
        uint32_t back = px[(h - 1) * w] & 0xFFFFFF;
        for (int k = 0; k < w * h; k++)
            if ((px[k] & 0xFFFFFF) == back) px[k] = 0;
    }
    return sprite_from_frames(DYN_PAGE, d, n, w / n, h, ox, oy, name);
}

/* sprite_create_from_surface(surf, x, y, w, h, removeback, smooth, xorig,
   yorig): a new one-frame sprite with its own copy of the pixels;
   removeback makes the bottom-left pixel's colour transparent. Its mask is
   its bounding box. */
FN(sprite_create_from_surface)
{
    UNUSED;
    int s = (int)N(0), x = (int)N(1), y = (int)N(2), w = (int)N(3), h = (int)N(4);
    if (!surf_ok(s) || w <= 0 || h <= 0) return v_real(-1);
    int d = dyn_new(w, h, false);
    if (d < 0) return v_real(-1);
    const struct DynPage *sp = &R->dyn[s];
    uint32_t *px = R->dyn[d].px;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            int sx = x + i, sy = y + j;
            px[j * w + i] = (sp->px && sx >= 0 && sy >= 0 && sx < sp->w && sy < sp->h)
                          ? sp->px[sy * sp->w + sx] : 0;
        }
    return v_real(sprite_from_page(d, 1, v_truthy(A(5)), (int)N(7), (int)N(8), "(surface)"));
}

/* sprite_add(fname, imgnumb, removeback, smooth, xorig, yorig): a strip of
   imgnumb frames side by side in an image file (PNG and the like; a build
   without an image decoder gets -1) */
/* sprite_add of the same file with the same arguments gives the sprite it
   made before instead of a copy (no game tried changes one): Spelunky loads
   its fonts and signs again at every change of language, and each copy
   took RAM the console does not have to spare */
static struct SprAdd { char *path; int n, rb, ox, oy, sprite; } *spr_added;
static int nspr_added;

static Value sprite_add_new(Inst *self, Inst *other, int argc, Value *argv);
FN(sprite_add)
{
    const char *path = v_cstr(A(0));
    int n = (int)N(1), rb = v_truthy(A(2)), ox = (int)N(4), oy = (int)N(5);
    for (int k = 0; k < nspr_added; k++) {
        struct SprAdd *a = &spr_added[k];
        if (a->n == n && a->rb == rb && a->ox == ox && a->oy == oy && !strcmp(a->path, path))
            return v_real(a->sprite);
    }
    Value r = sprite_add_new(self, other, argc, argv);
    int spr = (int)v_num(r);
    struct SprAdd *na = spr >= 0 ? realloc(spr_added, sizeof *na * (size_t)(nspr_added + 1)) : NULL;
    char *cp = na ? malloc(strlen(path) + 1) : NULL;
    if (na) spr_added = na;
    if (cp) {
        strcpy(cp, path);
        spr_added[nspr_added++] = (struct SprAdd){ cp, n, rb, ox, oy, spr };
    }
    return r;
}
static Value sprite_add_new(Inst *self, Inst *other, int argc, Value *argv)
{
    UNUSED;
    int w, h, n = (int)N(1);
    int kind;
    uint32_t sz;
    const uint8_t *in = game_incl(R->g, files_rel(v_cstr(A(0))), &kind, &sz);
    if (in && kind == INCL_IMG8 && !v_truthy(A(2))) {
        /* a pack: the frames drawn from the IMG8 where it lies, no copy */
        gmr_heap_soft++;                          /* no room: sprite -1, not drawn */
        int k = draw_ximg_strip(in, n, &w, &h);
        gmr_heap_soft--;
        if (k < 0) return v_real(-1);
        if (n < 1) n = 1;
        return v_real(sprite_from_frames_s(XIMG_PAGE, k, n, w, h, (int)N(4), (int)N(5),
                                           "(included)", true));
    }
    if (in && kind == INCL_IMG8) {             /* removeback: frames copied, the back cleared */
        gmr_heap_soft++;
        int first = draw_ximg_frames(in, n, v_truthy(A(2)), &w, &h);
        gmr_heap_soft--;
        if (first < 0) return v_real(-1);
        if (n < 1) n = 1;
        return v_real(sprite_from_frames(XIMG_PAGE, first, n, w, h, (int)N(4), (int)N(5), "(included)"));
    }
    uint32_t *img = draw_load_image(v_cstr(A(0)), &w, &h);
    if (!img) return v_real(-1);
    if (n < 1 || n > w) n = 1;
    int d = dyn_new(w, h, false);
    if (d < 0 || !dyn_pixels(d)) { free(img); return v_real(-1); }
    memcpy(R->dyn[d].px, img, sizeof(uint32_t) * (size_t)w * (size_t)h);
    free(img);
    return v_real(sprite_from_page(d, n, v_truthy(A(2)), (int)N(4), (int)N(5), "(file)"));
}

FN(draw_set_alpha) { UNUSED; R->draw_alpha = N(0); return v_real(0); }
FN(draw_set_valign) { UNUSED; R->valign = (int)N(0); return v_real(0); }
/* bm_normal 0, bm_add 1 (src_alpha, one), bm_max 2 (src_alpha,
   inv_src_colour), bm_subtract 3 (zero, inv_src_colour); anything but
   normal and add is blend mode 5, its factors in bm_src/bm_dst */
static void set_factors(int fs, int fd)
{
    if (fs == 5 && fd == 6) { R->blend_mode = 0; return; }
    if (fs == 5 && fd == 2) { R->blend_mode = 1; return; }
    R->blend_mode = 5;
    R->bm_src = (uint8_t)fs;
    R->bm_dst = (uint8_t)fd;
}
FN(draw_set_blend_mode)
{
    UNUSED;
    int m = (int)N(0);
    if (m == 2) set_factors(5, 4);
    else if (m == 3) set_factors(1, 4);
    else R->blend_mode = m == 1 ? 1 : 0;
    return v_real(0);
}
FN(draw_set_blend_mode_ext) { UNUSED; set_factors((int)N(0), (int)N(1)); return v_real(0); }
FN(draw_clear) { UNUSED; draw_clear(col(A(0))); return v_real(0); }
FN(draw_rectangle)
{
    UNUSED;
    double x1 = fmin(N(0), N(2)), x2 = fmax(N(0), N(2));
    double y1 = fmin(N(1), N(3)), y2 = fmax(N(1), N(3));
    uint32_t c = R->draw_color;
    if (!v_truthy(A(4))) { draw_rect(x1, y1, x2, y2, c, R->draw_alpha); return v_real(0); }
    draw_rect(x1, y1, x2, y1, c, R->draw_alpha);
    draw_rect(x1, y2, x2, y2, c, R->draw_alpha);
    if (y2 - y1 >= 2) {
        draw_rect(x1, y1 + 1, x1, y2 - 1, c, R->draw_alpha);
        draw_rect(x2, y1 + 1, x2, y2 - 1, c, R->draw_alpha);
    }
    return v_real(0);
}
FN(string_width) { UNUSED; Value s = v_tostring(A(0)); int w, h; text_size(v_cstr(s), &w, &h); v_dec(s); return v_real(w); }
FN(string_height) { UNUSED; Value s = v_tostring(A(0)); int w, h; text_size(v_cstr(s), &w, &h); v_dec(s); return v_real(h); }
FN(string_width_ext) { UNUSED; Value s = v_tostring(A(0)); int w, h; text_size_ext(v_cstr(s), N(1), N(2), &w, &h); v_dec(s); return v_real(w); }
FN(string_height_ext) { UNUSED; Value s = v_tostring(A(0)); int w, h; text_size_ext(v_cstr(s), N(1), N(2), &w, &h); v_dec(s); return v_real(h); }
FN(string_byte_length) { UNUSED; Value s = v_tostring(A(0)); double n = (double)strlen(v_cstr(s)); v_dec(s); return v_real(n); }
FN(is_undefined) { UNUSED; return v_real(argc > 0 && vt(A(0)) == V_UNDEF); }
FN(script_exists) { UNUSED; int s = (int)N(0); return v_real(s >= 0 && s < R->g->nscripts && R->g->script_code[s] >= 0); }
/* textures are not handed out: -1, and a size of 1 for it */
FN(sprite_get_texture) { UNUSED; return v_real(-1); }
FN(texture_get_width) { UNUSED; return v_real(1); }
FN(texture_get_height) { UNUSED; return v_real(1); }

/* tiles */
FN(tile_layer_delete)
{
    UNUSED;
    int d = (int)N(0), n = 0;
    for (int k = 0; k < R->ntiles; k++)
        if (R->tiles[k].depth != d) R->tiles[n++] = R->tiles[k];
    R->ntiles = n;
    return v_real(0);
}
FN(tile_layer_depth)
{
    UNUSED;
    int d = (int)N(0), nd = (int)N(1);
    for (int k = 0; k < R->ntiles; k++) if (R->tiles[k].depth == d) R->tiles[k].depth = nd;
    return v_real(0);
}
FN(tile_layer_shift)
{
    UNUSED;
    int d = (int)N(0);
    for (int k = 0; k < R->ntiles; k++)
        if (R->tiles[k].depth == d) { R->tiles[k].x += (int)N(1); R->tiles[k].y += (int)N(2); }
    return v_real(0);
}
FN(tile_layer_delete_at)
{
    UNUSED;
    int d = (int)N(0), n = 0;
    double x = N(1), y = N(2);
    for (int k = 0; k < R->ntiles; k++) {
        RoomTile *t = &R->tiles[k];
        bool hit = t->depth == d && x >= t->x && x < t->x + t->w * t->scx &&
                   y >= t->y && y < t->y + t->h * t->scy;
        if (!hit) R->tiles[n++] = *t;
    }
    R->ntiles = n;
    return v_real(0);
}

/* ---- math, types and strings ------------------------------------------ */
FN(sqrt) { UNUSED; return v_real(sqrt(N(0))); }
FN(sqr) { UNUSED; double x = N(0); return v_real(x * x); }
FN(arctan) { UNUSED; return v_real(atan(N(0))); }
FN(degtorad) { UNUSED; return v_real(N(0) * M_PI / 180); }
FN(radtodeg) { UNUSED; return v_real(N(0) * 180 / M_PI); }
FN(point_distance) { UNUSED; return v_real(hypot(N(2) - N(0), N(3) - N(1))); }
FN(max)
{
    UNUSED;
    double m = N(0);
    for (int k = 1; k < argc; k++) if (v_num(argv[k]) > m) m = v_num(argv[k]);
    return v_real(m);
}
FN(min)
{
    UNUSED;
    double m = N(0);
    for (int k = 1; k < argc; k++) if (v_num(argv[k]) < m) m = v_num(argv[k]);
    return v_real(m);
}
FN(random_range) { UNUSED; double a = N(0), b = N(1); return v_real(a + gm_random(b - a)); }
/* randomize: the runs stay reproducible (frames compared run to run) */
FN(randomize) { UNUSED; return v_real(0); }
FN(real)
{
    UNUSED;
    if (vt(A(0)) != V_STR) return v_real(N(0));
    return v_real(strtod(v_cstr(A(0)), NULL));
}
FN(to_number) { UNUSED; return v_real(vt(A(0)) == V_STR ? strtod(v_cstr(A(0)), NULL) : N(0)); }
FN(to_bool) { UNUSED; return v_real(v_truthy(A(0))); }
FN(is_real) { UNUSED; return v_real(vt(A(0)) == V_REAL); }
FN(is_string) { UNUSED; return v_real(vt(A(0)) == V_STR); }
FN(is_array) { UNUSED; return v_real(vt(A(0)) == V_ARR); }

static Value str_map(Value v, int (*f)(int))
{
    Value s = v_tostring(v);
    int n = vt(s) == V_STR ? vs(s)->len : 0;
    char *b = malloc((size_t)n + 1);
    if (!b) { v_dec(s); return v_str(""); }
    for (int k = 0; k < n; k++) b[k] = (char)f((unsigned char)vs(s)->s[k]);
    Value r = v_strn(b, n);
    free(b);
    v_dec(s);
    return r;
}
FN(string_upper) { UNUSED; return str_map(A(0), toupper); }
FN(string_lower) { UNUSED; return str_map(A(0), tolower); }
FN(string_char_at)
{
    UNUSED;
    Value s = v_tostring(A(0));
    int i = (int)N(1) - 1, n = vt(s) == V_STR ? vs(s)->len : 0;
    Value r = v_str("");
    if (i >= 0) {
        const char *t = v_cstr(s);
        int b0 = u8_off(t, n, i), b1 = b0 + u8_off(t + b0, n - b0, 1);
        if (b1 > b0) { v_dec(r); r = v_strn(t + b0, b1 - b0); }
    }
    v_dec(s);
    return r;
}
/* string_delete(str, index, count), string_insert(substr, str, index);
   positions from 1, clamped as GameMaker does */
FN(string_delete)
{
    UNUSED;
    Value s = v_tostring(A(0));
    int n = vt(s) == V_STR ? vs(s)->len : 0, i = (int)N(1) - 1, c = (int)N(2);
    if (i < 0 || c <= 0) return s;
    const char *t = v_cstr(s);
    int b0 = u8_off(t, n, i), b1 = b0 + u8_off(t + b0, n - b0, c);
    if (b0 >= n) return s;
    char *b = malloc((size_t)n + 1);
    if (!b) return s;
    memcpy(b, t, (size_t)b0);
    memcpy(b + b0, t + b1, (size_t)(n - b1));
    Value r = v_strn(b, n - (b1 - b0));
    free(b);
    v_dec(s);
    return r;
}
FN(string_insert)
{
    UNUSED;
    Value sub = v_tostring(A(0)), s = v_tostring(A(1));
    int ns = vt(s) == V_STR ? vs(s)->len : 0, nu = vt(sub) == V_STR ? vs(sub)->len : 0;
    int ci = (int)N(2) - 1;
    int i = ci < 0 ? 0 : u8_off(v_cstr(s), ns, ci);
    char *b = malloc((size_t)(ns + nu) + 1);
    Value r = v_str("");
    if (b) {
        memcpy(b, v_cstr(s), (size_t)i);
        memcpy(b + i, v_cstr(sub), (size_t)nu);
        memcpy(b + i + nu, v_cstr(s) + i, (size_t)(ns - i));
        v_dec(r);
        r = v_strn(b, ns + nu);
        free(b);
    }
    v_dec(sub); v_dec(s);
    return r;
}
FN(show_debug_message)
{
    UNUSED;
    if (R->verbose) { Value s = v_tostring(A(0)); printf("debug: %s\n", v_cstr(s)); v_dec(s); }
    return v_real(0);
}

/* ---- instances and collisions ------------------------------------------ */
FN(instance_find)
{
    UNUSED;
    Inst **l;
    int n = target_list((int)N(0), self, other, &l), k = (int)N(1);
    int r = k >= 0 && k < n ? l[k]->id : -4;
    free(l);
    return v_real(r);
}
FN(instance_place)
{
    UNUSED;
    return v_real(place_find(self, other, N(0), N(1), (int)N(2), false));
}
/* a: left, top, right, bottom, already ordered */
static bool hit_rect(Inst *self, Inst *i, const double *a)
{
    double l, t, r, b;
    inst_bbox(i, i->x, i->y, &l, &t, &r, &b);
    return l <= a[2] && r > a[0] && t <= a[3] && b > a[1];
}
/* segment against the bounding box (Liang-Barsky) */
static bool hit_line(Inst *self, Inst *i, const double *a)
{
    double l, t, r, b;
    inst_bbox(i, i->x, i->y, &l, &t, &r, &b);
    double x0 = a[0], y0 = a[1], dx = a[2] - a[0], dy = a[3] - a[1], u0 = 0, u1 = 1;
    double p[4] = { -dx, dx, -dy, dy }, q[4] = { x0 - l, r - x0, y0 - t, b - y0 };
    for (int k = 0; k < 4; k++) {
        if (p[k] == 0) { if (q[k] < 0) return false; continue; }
        double u = q[k] / p[k];
        if (p[k] < 0) { if (u > u1) return false; if (u > u0) u0 = u; }
        else { if (u < u0) return false; if (u < u1) u1 = u; }
    }
    return true;
}
FN(collision_point)
{
    UNUSED;
    double a[4] = { N(0), N(1), N(0), N(1) };
    return v_real(find_first(self, other, (int)N(2), v_truthy(A(4)) ? self : NULL, false,
                             hit_point, a, a));
}
FN(collision_rectangle)
{
    UNUSED;
    double x1 = N(0), y1 = N(1), x2 = N(2), y2 = N(3);
    double a[4] = { x1 < x2 ? x1 : x2, y1 < y2 ? y1 : y2, x1 < x2 ? x2 : x1, y1 < y2 ? y2 : y1 };
    return v_real(find_first(self, other, (int)N(4), v_truthy(A(6)) ? self : NULL, false,
                             hit_rect, a, a));
}
FN(collision_line)
{
    UNUSED;
    double a[4] = { N(0), N(1), N(2), N(3) };
    double box[4] = { fmin(a[0], a[2]), fmin(a[1], a[3]), fmax(a[0], a[2]), fmax(a[1], a[3]) };
    return v_real(find_first(self, other, (int)N(4), v_truthy(A(6)) ? self : NULL, false,
                             hit_line, a, box));
}
FN(move_snap)
{
    UNUSED;
    double h = N(0), v = N(1);
    if (self) inst_moved(self);
    if (self && h > 0) self->x = nearbyint(self->x / h) * h;
    if (self && v > 0) self->y = nearbyint(self->y / v) * v;
    return v_real(0);
}
/* move_random(hsnap, vsnap): a place in the room, on the grid, its bounding
   box inside the room, and free of solids -- or where it is, after 100
   tries. Choky Suppression moves its drones on until place_free: as a
   no-op it looped for ever. */
FN(move_random)
{
    UNUSED;
    if (!self) return v_real(0);
    double hs = N(0), vs = N(1);
    double l = self->x, t = self->y, r = self->x, b = self->y;
    inst_bbox(self, self->x, self->y, &l, &t, &r, &b);
    double xmin = self->x - l, ymin = self->y - t;      /* the box at the room's edges */
    double xmax = R->room_w - (r - self->x), ymax = R->room_h - (b - self->y);
    for (int k = 0; k < 100; k++) {
        double x = xmin + gm_random(xmax - xmin), y = ymin + gm_random(ymax - ymin);
        if (hs > 0) x = floor(x / hs) * hs;
        if (vs > 0) y = floor(y / vs) * vs;
        if (!meeting(self, x, y, -3, true)) {
            inst_moved(self);
            self->x = x; self->y = y;
            break;
        }
    }
    return v_real(0);
}
/* relative to where it is when action_set_relative: Rolling Bird's hit
   moves its bird by (0, -1 - vspeed), and went to (8, -24) off the screen */
FN(action_move_to)
{
    UNUSED;
    if (self) {
        self->x = (R->action_relative ? self->x : 0) + N(0);
        self->y = (R->action_relative ? self->y : 0) + N(1);
        inst_moved(self);
    }
    return v_real(0);
}
FN(object_get_parent)
{
    UNUSED;
    int o = (int)N(0);
    return v_real(o >= 0 && o < R->g->nobjects ? R->g->objects[o].parent : -1);
}

/* ---- rooms, views, surfaces, drawing -------------------------------------- */
FN(room_get_name)
{
    UNUSED;
    int r = (int)N(0);
    return v_str(r >= 0 && r < R->g->nrooms ? R->g->rooms[r].name : "");
}
/* room_set_view(room, view, visible, xview, yview, wview, hview, xport,
   yport, wport, hport, hborder, vborder, hspeed, vspeed, object): the
   room's own definition, used the next time it is entered */
FN(room_set_view)
{
    UNUSED;
    int r = (int)N(0), k = (int)N(1);
    if (r < 0 || r >= R->g->nrooms || k < 0 || k >= VIEWS) return v_real(0);
    Room *rm = &R->g->rooms[r];
    int j = 0;
    while (j < rm->nvset && rm->vset[j].k != k) j++;
    if (j == rm->nvset) {                        /* the room's own copy of view k, to edit */
        struct RoomViewSet *ns = realloc(rm->vset, sizeof *ns * (size_t)(j + 1));
        if (!ns) return v_real(0);
        rm->vset = ns;
        rm->nvset++;
        ns[j].k = k;
    }
    RoomView *v = &rm->vset[j].v;
    v->enabled = v_truthy(A(2));
    v->xview = (int)N(3); v->yview = (int)N(4); v->wview = (int)N(5); v->hview = (int)N(6);
    v->xport = (int)N(7); v->yport = (int)N(8); v->wport = (int)N(9); v->hport = (int)N(10);
    v->hborder = (int)N(11); v->vborder = (int)N(12);
    v->hspeed = (int)N(13); v->vspeed = (int)N(14); v->object = (int)N(15);
    return v_real(0);
}
FN(surface_resize)
{
    UNUSED;
    int s = (int)N(0), w = (int)N(1), h = (int)N(2);
    if (!surf_ok(s) || w <= 0 || h <= 0 || R->tgt_surface == s) return v_real(0);
    free(R->dyn[s].px);
    R->dyn[s].px = NULL;                          /* allocated when drawn into */
    R->dyn[s].w = w; R->dyn[s].h = h;
    return v_real(0);
}
FN(draw_circle) { UNUSED; draw_circle(N(0), N(1), N(2), v_truthy(A(3)), R->draw_color, R->draw_alpha); return v_real(0); }

/* ---- tiles added and removed at run time ---------------------------------- */
static int next_tile_id = 10000000;
FN(tile_add)
{
    UNUSED;
    RoomTile *nt = realloc(R->tiles, sizeof(RoomTile) * (size_t)(R->ntiles + 1));
    if (!nt) return v_real(-1);
    R->tiles = nt;
    RoomTile *t = &R->tiles[R->ntiles++];
    t->bg = (int)N(0); t->sx = (int)N(1); t->sy = (int)N(2); t->w = (int)N(3); t->h = (int)N(4);
    t->x = (int)N(5); t->y = (int)N(6); t->depth = (int)N(7);
    t->scx = t->scy = 1;
    t->color = 0xFFFFFFFFu;
    t->id = next_tile_id++;
    return v_real(t->id);
}
FN(tile_delete)
{
    UNUSED;
    int id = (int)N(0), n = 0;
    for (int k = 0; k < R->ntiles; k++) if (R->tiles[k].id != id) R->tiles[n++] = R->tiles[k];
    R->ntiles = n;
    return v_real(0);
}
FN(tile_layer_find)
{
    UNUSED;
    int d = (int)N(0);
    double x = N(1), y = N(2);
    for (int k = R->ntiles - 1; k >= 0; k--) {
        RoomTile *t = &R->tiles[k];
        if (t->depth == d && x >= t->x && x < t->x + t->w * t->scx &&
            y >= t->y && y < t->y + t->h * t->scy) return v_real(t->id);
    }
    return v_real(-1);
}

/* ---- the functions the second round of games called --------------------- */

/* Called a few times a frame at most, unlike the variables, collisions and
   sprite draws above: compiled for size on the console, whose code shares
   the RAM the game's heap gets (at -O2 this part took ~40 KB more). */
#ifdef GMR_CONSOLE
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

/* math */
FN(clamp) { UNUSED; double x = N(0), lo = N(1), hi = N(2); return v_real(x < lo ? lo : x > hi ? hi : x); }
FN(lerp) { UNUSED; return v_real(N(0) + (N(1) - N(0)) * N(2)); }
FN(irandom) { UNUSED; double n = floor(N(0)); return v_real(floor(gm_random(n + 1))); }
FN(irandom_range)
{
    UNUSED;
    double a = floor(N(0)), b = floor(N(1));
    if (b < a) { double t = a; a = b; b = t; }
    return v_real(a + floor(gm_random(b - a + 1)));
}
FN(random_set_seed)
{
    UNUSED;
    uint64_t s = (uint64_t)(int64_t)N(0);
    R->rng = s * 0x9E3779B97F4A7C15ull + 0x2545F4914F6CDD1Dull;
    if (!R->rng) R->rng = 1;
    return v_real(0);
}
FN(random_get_seed) { UNUSED; return v_real((double)(R->rng & 0xFFFFFFFF)); }
FN(arcsin) { UNUSED; return v_real(asin(N(0))); }
FN(arccos) { UNUSED; return v_real(acos(N(0))); }
FN(arctan2) { UNUSED; return v_real(atan2(N(0), N(1))); }
FN(tan) { UNUSED; return v_real(tan(N(0))); }
FN(dsin) { UNUSED; return v_real(sin(N(0) * M_PI / 180)); }
FN(dcos) { UNUSED; return v_real(cos(N(0) * M_PI / 180)); }
FN(power) { UNUSED; return v_real(pow(N(0), N(1))); }
FN(exp) { UNUSED; return v_real(exp(N(0))); }
FN(ln) { UNUSED; return v_real(log(N(0))); }
FN(log2) { UNUSED; return v_real(log2(N(0))); }
FN(log10) { UNUSED; return v_real(log10(N(0))); }
FN(angle_difference)
{
    UNUSED;
    double d = fmod(N(0) - N(1), 360);
    if (d > 180) d -= 360;
    if (d < -180) d += 360;
    return v_real(d);
}
FN(point_in_rectangle)
{
    UNUSED;
    double x = N(0), y = N(1);
    return v_real(x >= N(2) && x <= N(4) && y >= N(3) && y <= N(5));
}
/* microseconds since the game started, in game time: frames at the room's
   speed (a run is the same on the PC and the console) */
FN(get_timer)
{
    UNUSED;
    int sp = R->room >= 0 && R->room < R->g->nrooms ? R->g->rooms[R->room].speed : 30;
    return v_real(floor((double)R->frame * 1e6 / (sp > 0 ? sp : 30)));
}

/* strings */
FN(ord) { UNUSED; const char *s = v_cstr(A(0)); return v_real(*s ? utf8_next(&s) : 0); }
FN(chr)
{
    UNUSED;
    uint32_t c = gm_u32(N(0));
    char b[4];
    int n;
    if (c < 0x80) { b[0] = (char)c; n = 1; }
    else if (c < 0x800) { b[0] = (char)(0xC0 | c >> 6); b[1] = (char)(0x80 | (c & 63)); n = 2; }
    else if (c < 0x10000) { b[0] = (char)(0xE0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 63)); b[2] = (char)(0x80 | (c & 63)); n = 3; }
    else { b[0] = (char)(0xF0 | c >> 18); b[1] = (char)(0x80 | (c >> 12 & 63)); b[2] = (char)(0x80 | (c >> 6 & 63)); b[3] = (char)(0x80 | (c & 63)); n = 4; }
    return v_strn(b, n);
}
FN(string_pos)
{
    UNUSED;
    Value sub = v_tostring(A(0)), s = v_tostring(A(1));
    const char *p = *v_cstr(sub) ? strstr(v_cstr(s), v_cstr(sub)) : NULL;
    double r = p ? (double)(u8_count(v_cstr(s), (int)(p - v_cstr(s))) + 1) : 0;
    v_dec(sub); v_dec(s);
    return v_real(r);
}
FN(string_count)
{
    UNUSED;
    Value sub = v_tostring(A(0)), s = v_tostring(A(1));
    int n = 0, l = (int)strlen(v_cstr(sub));
    if (l) for (const char *p = v_cstr(s); (p = strstr(p, v_cstr(sub))); p += l) n++;
    v_dec(sub); v_dec(s);
    return v_real(n);
}
static Value str_replace(Value str, Value from, Value to, bool all)
{
    Value s = v_tostring(str), f = v_tostring(from), t = v_tostring(to);
    const char *ps = v_cstr(s), *pf = v_cstr(f), *pt = v_cstr(t);
    size_t lf = strlen(pf), lt = strlen(pt), ls = strlen(ps), n = 0;
    if (lf) for (const char *p = ps; (p = strstr(p, pf)); p += lf) { n++; if (!all) break; }
    Value r;
    if (!n) { v_inc(s); r = s; }
    else {
        char *o = malloc(ls + n * lt + 1), *q = o;
        if (!o) { v_inc(s); r = s; }
        else {
            const char *p = ps, *h;
            size_t k = 0;
            while (k < n && (h = strstr(p, pf))) {
                memcpy(q, p, (size_t)(h - p)); q += h - p;
                memcpy(q, pt, lt); q += lt;
                p = h + lf; k++;
            }
            size_t rest = strlen(p);
            memcpy(q, p, rest); q += rest;
            r = v_strn(o, (int)(q - o));
            free(o);
        }
    }
    v_dec(s); v_dec(f); v_dec(t);
    return r;
}
FN(string_replace) { UNUSED; return str_replace(A(0), A(1), A(2), false); }
FN(string_replace_all) { UNUSED; return str_replace(A(0), A(1), A(2), true); }
FN(string_repeat)
{
    UNUSED;
    Value s = v_tostring(A(0));
    int n = (int)N(1), l = (int)strlen(v_cstr(s));
    if (n <= 0 || !l) { v_dec(s); return v_str(""); }
    char *o = malloc((size_t)n * (size_t)l + 1);
    if (!o) { v_dec(s); return v_str(""); }
    for (int k = 0; k < n; k++) memcpy(o + (size_t)k * l, v_cstr(s), (size_t)l);
    Value r = v_strn(o, n * l);
    free(o); v_dec(s);
    return r;
}
FN(string_digits)
{
    UNUSED;
    Value s = v_tostring(A(0));
    const char *p = v_cstr(s);
    char *o = malloc(strlen(p) + 1);
    int n = 0;
    for (; o && *p; p++) if (*p >= '0' && *p <= '9') o[n++] = *p;
    Value r = o ? v_strn(o, n) : v_str("");
    free(o); v_dec(s);
    return r;
}
/* string_format(val, total, dec): right-aligned in total characters with
   dec decimals, as GameMaker pads with spaces */
FN(string_format)
{
    UNUSED;
    char b[96], o[160];
    int tot = (int)N(1), dec = (int)N(2);
    if (dec < 0) dec = 0;
    if (dec > 15) dec = 15;
    gm_fmt_fixed(b, sizeof b, N(0), dec);
    int l = (int)strlen(b), pad = tot > l ? tot - l : 0;
    if (pad > 64) pad = 64;
    memset(o, ' ', (size_t)pad);
    memcpy(o + pad, b, (size_t)l + 1);
    return v_str(o);
}

/* arrays: array_create(size, value = 0) */
FN(array_create)
{
    UNUSED;
    int n = (int)N(0);
    GmArr *a = calloc(1, sizeof(GmArr));
    if (!a) return v_real(0);
    a->rc = 1;
    if (n > 0 && n <= 32000) {
        a->rows = calloc(1, sizeof(*a->rows));
        Value *v = calloc((size_t)n, sizeof(Value));
        if (a->rows && v) {
            Value init = argc > 1 ? argv[1] : v_real(0);
            for (int k = 0; k < n; k++) { v_inc(init); v[k] = init; }
            a->nrows = 1;
            a->rows[0].n = n;
            a->rows[0].v = v;
        } else { free(a->rows); free(v); a->rows = NULL; }
    }
    return v_mka(a);
}
FN(array_height_2d) { UNUSED; return v_real(vt(A(0)) == V_ARR ? va(A(0))->nrows : 0); }
FN(array_length_2d)
{
    UNUSED;
    int r = (int)N(1);
    if (vt(A(0)) != V_ARR || r < 0 || r >= va(A(0))->nrows) return v_real(0);
    return v_real(va(A(0))->rows[r].n);
}

/* assets */
static const Sprite *spr_of(Value v)
{
    int s = (int)v_num(v);
    return s >= 0 && s < R->g->nsprites ? &R->g->sprites[s] : NULL;
}
FN(sprite_exists) { UNUSED; return v_real(spr_of(A(0)) != NULL); }
FN(sprite_get_number) { UNUSED; const Sprite *s = spr_of(A(0)); return v_real(s ? s->nframes : 0); }
FN(sprite_get_width) { UNUSED; const Sprite *s = spr_of(A(0)); return v_real(s ? s->w : 0); }
FN(sprite_get_height) { UNUSED; const Sprite *s = spr_of(A(0)); return v_real(s ? s->h : 0); }
FN(sprite_get_xoffset) { UNUSED; const Sprite *s = spr_of(A(0)); return v_real(s ? s->ox : 0); }
FN(sprite_get_yoffset) { UNUSED; const Sprite *s = spr_of(A(0)); return v_real(s ? s->oy : 0); }
FN(sound_exists) { UNUSED; int s = (int)N(0); return v_real(s >= 0 && s < R->g->nsounds); }
FN(room_exists) { UNUSED; int r = (int)N(0); return v_real(r >= 0 && r < R->g->nrooms); }
FN(object_exists) { UNUSED; int o = (int)N(0); return v_real(o >= 0 && o < R->g->nobjects); }
FN(object_get_persistent)
{
    UNUSED;
    int o = (int)N(0);
    return v_real(o >= 0 && o < R->g->nobjects && R->g->objects[o].persistent);
}
FN(object_get_name)
{
    UNUSED;
    int o = (int)N(0);
    return v_str(o >= 0 && o < R->g->nobjects ? R->g->objects[o].name : "");
}
FN(sprite_get_name) { UNUSED; const Sprite *s = spr_of(A(0)); return v_str(s ? s->name : ""); }

/* colours: make_colour_hsv(h, s, v), each 0-255 */
FN(make_color_hsv)
{
    UNUSED;
    double h = fmod(N(0), 256) / 256 * 6, s = N(1) / 255, v = N(2) / 255;
    if (h < 0) h += 6;
    int i = (int)h;
    double f = h - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    double r, g, b;
    switch (i % 6) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
    }
    return v_real((int)(r * 255 + 0.5) | (int)(g * 255 + 0.5) << 8 | (int)(b * 255 + 0.5) << 16);
}
FN(color_get_red) { UNUSED; return v_real((int)N(0) & 255); }
FN(color_get_green) { UNUSED; return v_real(((int)N(0) >> 8) & 255); }
FN(color_get_blue) { UNUSED; return v_real(((int)N(0) >> 16) & 255); }
FN(merge_color)
{
    UNUSED;
    int a = (int)N(0), b = (int)N(1);
    double t = N(2);
    int r = 0;
    for (int sh = 0; sh < 24; sh += 8) {
        double ca = (a >> sh) & 255, cb = (b >> sh) & 255;
        r |= (int)(ca + (cb - ca) * t + 0.5) << sh;
    }
    return v_real(r);
}

/* drawing */
FN(draw_sprite_part)
{
    UNUSED;
    const Sprite *sp = spr_of(A(0));
    if (!sp || sp->nframes <= 0) return v_real(0);
    int fr = ((subimg(self, A(1)) % sp->nframes) + sp->nframes) % sp->nframes;
    draw_part(sprite_frame(R->g, sp, fr), (int)N(2), (int)N(3), (int)N(4), (int)N(5), N(6), N(7),
              1, 1, 0xFFFFFF, R->draw_alpha);
    return v_real(0);
}
FN(draw_sprite_part_ext)
{
    UNUSED;
    const Sprite *sp = spr_of(A(0));
    if (!sp || sp->nframes <= 0) return v_real(0);
    int fr = ((subimg(self, A(1)) % sp->nframes) + sp->nframes) % sp->nframes;
    draw_part(sprite_frame(R->g, sp, fr), (int)N(2), (int)N(3), (int)N(4), (int)N(5), N(6), N(7),
              N(8), N(9), col(A(10)), N(11));
    return v_real(0);
}
FN(draw_background_ext)
{
    UNUSED;
    int b = (int)N(0);
    if (b < 0 || b >= R->g->nbgs || !R->g->bgs[b].tpag) return v_real(0);
    const Tpag *t = R->g->bgs[b].tpag;
    draw_part_rot(t, 0, 0, t->bw, t->bh, 0, 0, N(1), N(2), N(3), N(4), N(5), col(A(6)), N(7));
    return v_real(0);
}
FN(draw_background_part)
{
    UNUSED;
    int b = (int)N(0);
    if (b < 0 || b >= R->g->nbgs || !R->g->bgs[b].tpag) return v_real(0);
    draw_part(R->g->bgs[b].tpag, (int)N(1), (int)N(2), (int)N(3), (int)N(4), N(5), N(6),
              1, 1, 0xFFFFFF, R->draw_alpha);
    return v_real(0);
}
FN(draw_surface_part)
{
    UNUSED;
    int s = (int)N(0);
    if (!surf_ok(s) || R->tgt_surface == s) return v_real(0);
    Tpag t = surf_tpag(s);
    draw_part(&t, (int)N(1), (int)N(2), (int)N(3), (int)N(4), N(5), N(6), 1, 1, 0xFFFFFF, R->draw_alpha);
    return v_real(0);
}
FN(draw_surface_part_ext)
{
    UNUSED;
    int s = (int)N(0);
    if (!surf_ok(s) || R->tgt_surface == s) return v_real(0);
    Tpag t = surf_tpag(s);
    draw_part(&t, (int)N(1), (int)N(2), (int)N(3), (int)N(4), N(5), N(6), N(7), N(8), col(A(9)), N(10));
    return v_real(0);
}
/* gradients are drawn in their first colour */
FN(draw_text_color)
{
    UNUSED;
    uint32_t c = R->draw_color;
    double a = R->draw_alpha;
    R->draw_color = col(A(3));
    if (argc > 7) R->draw_alpha = N(7);
    Value s = v_tostring(A(2));
    draw_text(N(0), N(1), v_cstr(s));
    v_dec(s);
    R->draw_color = c; R->draw_alpha = a;
    return v_real(0);
}
FN(draw_text_transformed)
{
    UNUSED;
    Value s = v_tostring(A(2));
    draw_text_scaled(N(0), N(1), v_cstr(s), N(3), N(4));
    v_dec(s);
    return v_real(0);
}
FN(draw_text_transformed_color)
{
    UNUSED;
    uint32_t c = R->draw_color;
    double a = R->draw_alpha;
    R->draw_color = col(A(6));
    R->draw_alpha = N(10);
    Value s = v_tostring(A(2));
    draw_text_scaled(N(0), N(1), v_cstr(s), N(3), N(4));
    v_dec(s);
    R->draw_color = c; R->draw_alpha = a;
    return v_real(0);
}
FN(draw_rectangle_color)
{
    UNUSED;
    uint32_t c = R->draw_color;
    R->draw_color = col(A(4));
    Value a[5] = { A(0), A(1), A(2), A(3), A(8) };
    f_draw_rectangle(self, other, 5, a);
    R->draw_color = c;
    return v_real(0);
}
FN(draw_circle_color)
{
    UNUSED;
    draw_circle(N(0), N(1), N(2), v_truthy(A(5)), col(A(3)), R->draw_alpha);
    return v_real(0);
}
FN(draw_line) { UNUSED; draw_line(N(0), N(1), N(2), N(3), R->draw_color, R->draw_alpha); return v_real(0); }
FN(draw_line_color) { UNUSED; draw_line(N(0), N(1), N(2), N(3), col(A(4)), R->draw_alpha); return v_real(0); }
FN(draw_line_width)
{
    UNUSED;
    double w = N(4), h = w / 2;
    if (w <= 1) { draw_line(N(0), N(1), N(2), N(3), R->draw_color, R->draw_alpha); return v_real(0); }
    double dx = N(2) - N(0), dy = N(3) - N(1), l = hypot(dx, dy);
    if (l == 0) return v_real(0);
    double nx = -dy / l * h, ny = dx / l * h;
    draw_triangle(N(0) + nx, N(1) + ny, N(2) + nx, N(3) + ny, N(2) - nx, N(3) - ny, false,
                  R->draw_color, R->draw_alpha);
    draw_triangle(N(0) + nx, N(1) + ny, N(2) - nx, N(3) - ny, N(0) - nx, N(1) - ny, false,
                  R->draw_color, R->draw_alpha);
    return v_real(0);
}
FN(draw_point) { UNUSED; draw_rect(N(0), N(1), N(0), N(1), R->draw_color, R->draw_alpha); return v_real(0); }
FN(draw_point_color) { UNUSED; draw_rect(N(0), N(1), N(0), N(1), col(A(2)), R->draw_alpha); return v_real(0); }
FN(draw_triangle)
{
    UNUSED;
    draw_triangle(N(0), N(1), N(2), N(3), N(4), N(5), v_truthy(A(6)), R->draw_color, R->draw_alpha);
    return v_real(0);
}
FN(draw_triangle_color)
{
    UNUSED;
    draw_triangle(N(0), N(1), N(2), N(3), N(4), N(5), v_truthy(A(9)), col(A(6)), R->draw_alpha);
    return v_real(0);
}
/* draw_clear_alpha on a surface clears it to that alpha; the screen has none */
FN(draw_clear_alpha)
{
    UNUSED;
    if (R->tgt_surface >= 0 && R->tgt && !R->tgt16) {
        uint32_t a = (uint32_t)(fmin(fmax(N(1), 0), 1) * 255 + 0.5);
        uint32_t c = a ? (col(A(0)) | a << 24) : 0;
        for (int k = 0, n = R->tgt_w * R->tgt_h; k < n; k++) R->tgt[k] = c;
        return v_real(0);
    }
    draw_clear(col(A(0)));
    return v_real(0);
}
FN(draw_get_color) { UNUSED; return v_real(R->draw_color); }
FN(draw_get_alpha) { UNUSED; return v_real(R->draw_alpha); }

/* tiles */
FN(tile_layer_hide)
{
    UNUSED;
    int d = (int)N(0);
    if (!tile_depth_hidden(d) && R->ntile_hidden < 8) R->tile_hidden[R->ntile_hidden++] = d;
    return v_real(0);
}
FN(tile_layer_show)
{
    UNUSED;
    int d = (int)N(0), n = 0;
    for (int k = 0; k < R->ntile_hidden; k++)
        if (R->tile_hidden[k] != d) R->tile_hidden[n++] = R->tile_hidden[k];
    R->ntile_hidden = n;
    return v_real(0);
}
static RoomTile *tile_by_id(int id)
{
    for (int k = 0; k < R->ntiles; k++) if (R->tiles[k].id == id) return &R->tiles[k];
    return NULL;
}
FN(tile_exists) { UNUSED; return v_real(tile_by_id((int)N(0)) != NULL); }
FN(tile_get_left) { UNUSED; RoomTile *t = tile_by_id((int)N(0)); return v_real(t ? t->sx : 0); }
FN(tile_get_top) { UNUSED; RoomTile *t = tile_by_id((int)N(0)); return v_real(t ? t->sy : 0); }
FN(tile_get_x) { UNUSED; RoomTile *t = tile_by_id((int)N(0)); return v_real(t ? t->x : 0); }
FN(tile_get_y) { UNUSED; RoomTile *t = tile_by_id((int)N(0)); return v_real(t ? t->y : 0); }
FN(tile_get_width) { UNUSED; RoomTile *t = tile_by_id((int)N(0)); return v_real(t ? t->w : 0); }
FN(tile_get_height) { UNUSED; RoomTile *t = tile_by_id((int)N(0)); return v_real(t ? t->h : 0); }
FN(tile_set_position)
{
    UNUSED;
    RoomTile *t = tile_by_id((int)N(0));
    if (t) { t->x = (int)N(1); t->y = (int)N(2); }
    return v_real(0);
}

/* instances and collisions */
FN(position_meeting)
{
    UNUSED;
    double a[4] = { N(0), N(1), N(0), N(1) };
    return v_real(find_first(self, other, (int)N(2), NULL, false, hit_point, a, a) != -4);
}
/* the circle against the bounding box */
static bool hit_circle(Inst *self, Inst *i, const double *a)
{
    double l, t, r, b;
    inst_bbox(i, i->x, i->y, &l, &t, &r, &b);
    double cx = a[0] < l ? l : a[0] > r ? r : a[0], cy = a[1] < t ? t : a[1] > b ? b : a[1];
    return hypot(cx - a[0], cy - a[1]) <= a[2];
}
FN(collision_circle)
{
    UNUSED;
    double a[3] = { N(0), N(1), fabs(N(2)) };
    double box[4] = { a[0] - a[2], a[1] - a[2], a[0] + a[2], a[1] + a[2] };
    return v_real(find_first(self, other, (int)N(3), v_truthy(A(5)) ? self : NULL, false,
                             hit_circle, a, box));
}

/* sound: one gain a sound (sound_volume's), no pitch, no groups or emitters */
FN(audio_sound_gain) { UNUSED; audio_set_volume((int)N(0), N(1)); return v_real(0); }
FN(audio_play_sound_on) { UNUSED; return v_real(audio_play((int)N(1), v_truthy(A(2)))); }
FN(sound_isplaying) { UNUSED; return v_real(audio_playing((int)N(0))); }
FN(one) { UNUSED; return v_real(1); }

/* input that the console has not */
FN(keyboard_key_press)
{
    UNUSED;
    int k = key_of(A(0));
    if (!R->kdown[k]) R->kpressed[k] = 1;
    R->kdown[k] = 1;
    return v_real(0);
}
/* A key still held down is not released: on Windows the keyboard's own
   repeat sets it down again at once. Chip 'n Dale, made for a gamepad,
   releases player 1's keys every step its stick is still -- with the
   keyboard alone its heroes never moved. */
FN(keyboard_key_release)
{
    UNUSED;
    int k = key_of(A(0));
    if (R->key[k]) return v_real(0);
    if (R->kdown[k]) R->kreleased[k] = 1;
    R->kdown[k] = 0;
    return v_real(0);
}

/* drag-and-drop actions */
FN(action_next_room) { UNUSED; room_goto(R->room + 1); return v_real(0); }
FN(action_previous_room) { UNUSED; room_goto(R->room - 1); return v_real(0); }
FN(action_font) { UNUSED; R->font = (int)N(0); R->halign = (int)N(1); return v_real(0); }
FN(action_set_relative) { UNUSED; R->action_relative = v_truthy(A(0)); return v_real(0); }
FN(action_draw_sprite)
{
    UNUSED;
    double x = N(1), y = N(2);
    if (R->action_relative && self) { x += self->x; y += self->y; }
    draw_sprite((int)N(0), subimg(self, A(3)), x, y, 1, 1, 0, 0xFFFFFF, R->draw_alpha);
    return v_real(0);
}
FN(display_get_gui_width) { UNUSED; return v_real(R->fb_w); }
FN(display_get_gui_height) { UNUSED; return v_real(R->fb_h); }

/* d3d_set_projection_ortho(x, y, w, h, angle): the rectangle x,y,w,h fills
   what this view (or the GUI) shows, until the next view or the GUI starts.
   Choky Suppression draws its HUD in a 480x270 one on a 960x540 GUI: it was
   drawn in the top-left quarter. The angle is left out. */
FN(d3d_set_projection_ortho)
{
    UNUSED;
    double w = N(2), h = N(3);
    if (R->tgt_surface >= 0 || w <= 0 || h <= 0 || R->sc_pass <= 0) return v_real(0);
    double ew = (R->vp_on ? R->vp_w : R->scr_w) / R->sc_pass;   /* the extent, in its units */
    double eh = (R->vp_on ? R->vp_h : R->scr_h) / R->sc_pass;
    R->sc = R->sc_pass * fmin(ew / w, eh / h);
    draw_ox = -N(0);
    draw_oy = -N(1);
    return v_real(0);
}

/* text with wrapping: draw_text_ext(x, y, str, sep, w) and its variants */
FN(draw_text_ext)
{
    UNUSED;
    Value s = v_tostring(A(2));
    draw_text_wrap(N(0), N(1), v_cstr(s), N(3), N(4), 1, 1);
    v_dec(s);
    return v_real(0);
}
FN(draw_text_ext_color)
{
    UNUSED;
    uint32_t c = R->draw_color;
    double a = R->draw_alpha;
    R->draw_color = col(A(5));
    R->draw_alpha = N(9);
    Value s = v_tostring(A(2));
    draw_text_wrap(N(0), N(1), v_cstr(s), N(3), N(4), 1, 1);
    v_dec(s);
    R->draw_color = c; R->draw_alpha = a;
    return v_real(0);
}
FN(draw_text_ext_transformed)
{
    UNUSED;
    Value s = v_tostring(A(2));
    draw_text_wrap(N(0), N(1), v_cstr(s), N(3), N(4), N(5), N(6));
    v_dec(s);
    return v_real(0);
}
/* draw_healthbar(x1, y1, x2, y2, amount, backcol, mincol, maxcol,
   direction, showback, showborder): direction 0 left-to-right, 1 right-
   to-left, 2 top-to-bottom, 3 bottom-to-top */
FN(draw_healthbar)
{
    UNUSED;
    double x1 = fmin(N(0), N(2)), x2 = fmax(N(0), N(2)), y1 = fmin(N(1), N(3)), y2 = fmax(N(1), N(3));
    double amt = fmin(fmax(N(4), 0), 100) / 100;
    int dir = (int)N(8);
    if (v_truthy(A(9))) draw_rect(x1, y1, x2, y2, col(A(5)), R->draw_alpha);
    Value mix[3] = { A(6), A(7), v_real(amt) };
    uint32_t c = gm_u32(v_num(f_merge_color(self, other, 3, mix)));
    double bx1 = x1, by1 = y1, bx2 = x2, by2 = y2;
    if (dir == 0) bx2 = x1 + (x2 - x1) * amt;
    else if (dir == 1) bx1 = x2 - (x2 - x1) * amt;
    else if (dir == 2) by2 = y1 + (y2 - y1) * amt;
    else by1 = y2 - (y2 - y1) * amt;
    if (amt > 0) draw_rect(bx1, by1, bx2, by2, c, R->draw_alpha);
    if (v_truthy(A(10))) {
        Value r[5] = { v_real(x1), v_real(y1), v_real(x2), v_real(y2), v_real(1) };
        uint32_t dc = R->draw_color;
        R->draw_color = 0;
        f_draw_rectangle(self, other, 5, r);
        R->draw_color = dc;
    }
    return v_real(0);
}
FN(background_get_width)
{
    UNUSED;
    int b = (int)N(0);
    return v_real(b >= 0 && b < R->g->nbgs && R->g->bgs[b].tpag ? R->g->bgs[b].tpag->bw : 0);
}
FN(background_get_height)
{
    UNUSED;
    int b = (int)N(0);
    return v_real(b >= 0 && b < R->g->nbgs && R->g->bgs[b].tpag ? R->g->bgs[b].tpag->bh : 0);
}
FN(background_exists) { UNUSED; int b = (int)N(0); return v_real(b >= 0 && b < R->g->nbgs); }

/* sprite_assign(index, source) / background_assign: the asset takes the
   other's images (Chip 'n Dale turns its player sprites into Chip's or
   Dale's, and its talk backgrounds into the level's). A copy of the entry:
   the frames are shared, and neither is deleted while the game runs. */
FN(sprite_assign)
{
    UNUSED;
    int d = (int)N(0), s = (int)N(1);
    Game *g = R->g;
    if (d < 0 || d >= g->nsprites || s < 0 || s >= g->nsprites) return v_real(0);
    if (d != s) g->sprites[d] = g->sprites[s];
    return v_real(1);
}
FN(background_assign)
{
    UNUSED;
    int d = (int)N(0), s = (int)N(1);
    Game *g = R->g;
    if (d < 0 || d >= g->nbgs || s < 0 || s >= g->nbgs) return v_real(0);
    g->bgs[d].tpag = g->bgs[s].tpag;
    return v_real(1);
}
/* background_replace(index, file, removeback, smooth): the background's
   image from an included one, made as sprite_add makes a sprite (Chip 'n
   Dale's boss rooms load files/zone_N_boss.png) */
FN(background_replace)
{
    UNUSED;
    int b = (int)N(0);
    if (b < 0 || b >= R->g->nbgs) return v_real(0);
    Value av[6] = { A(1), v_real(1), A(2), A(3), v_real(0), v_real(0) };
    Value r = sprite_add_new(self, other, 6, av);
    int s = (int)v_num(r);
    if (s < 0 || s >= R->g->nsprites) return v_real(0);
    const Tpag *t = sprite_frame(R->g, &R->g->sprites[s], 0);
    if (t) R->g->bgs[b].tpag = t;
    return v_real(t != NULL);
}

FN(font_exists)
{
    UNUSED;
    int f = (int)N(0);
    return v_real(f >= 0 && f < R->g->nfonts + R->nfonts);
}
FN(font_delete) { UNUSED; return v_real(0); }  /* an added font's few bytes stay */
/* alarm_set(index, count) / alarm_get(index), on self */
FN(alarm_set)
{
    UNUSED;
    int a = (int)N(0);
    if (self && a >= 0 && a < NALARM && inst_ext(self)) self->ext->alarm[a] = N(1);
    return v_real(0);
}
FN(alarm_get)
{
    UNUSED;
    int a = (int)N(0);
    return v_real(self && self->ext && a >= 0 && a < NALARM ? self->ext->alarm[a] : -1);
}

/* ---- paths made at run time, motion-planning grids ----------------------- */
static void path_measure(Path *pa)
{
    double len = 0;
    for (int k = 1; pa->n > 0 && k < pa->n + (pa->closed ? 1 : 0); k++) {
        PathPt a, b;                             /* a file's points may be unaligned */
        memcpy(&a, &pa->pt[(k - 1) % pa->n], sizeof a);
        memcpy(&b, &pa->pt[k % pa->n], sizeof b);
        len += hypot(b.x - a.x, b.y - a.y);
    }
    pa->length = len;
}
static Path *path_of(Value v)
{
    int k = (int)v_num(v);
    return k >= 0 && k < R->g->npaths ? &R->g->paths[k] : NULL;
}
FN(path_add)
{
    UNUSED;
    Game *g = R->g;
    Path *np = realloc(g->paths, sizeof(Path) * (size_t)(g->npaths + 1));
    if (!np) return v_real(-1);
    g->paths = np;
    Path *pa = &g->paths[g->npaths];
    memset(pa, 0, sizeof *pa);
    pa->name = "(path_add)";
    pa->closed = 1;
    pa->precision = 4;
    return v_real(g->npaths++);
}
FN(path_add_point)
{
    UNUSED;
    Path *pa = path_of(A(0));
    if (!pa) return v_real(0);
    if (!pa->cap) {                              /* a file's path: its points copied first */
        PathPt *c = malloc(sizeof(PathPt) * (size_t)(pa->n + 8));
        if (!c) return v_real(0);
        if (pa->n) memcpy(c, pa->pt, sizeof(PathPt) * (size_t)pa->n);
        pa->pt = c;
        pa->cap = pa->n + 8;
    }
    if (pa->n == pa->cap) {
        PathPt *c = realloc(pa->pt, sizeof(PathPt) * (size_t)(pa->cap * 2));
        if (!c) return v_real(0);
        pa->pt = c;
        pa->cap *= 2;
    }
    pa->pt[pa->n++] = (PathPt){ (float)N(1), (float)N(2), (float)N(3) };
    path_measure(pa);
    return v_real(0);
}
FN(path_clear_points) { UNUSED; Path *pa = path_of(A(0)); if (pa) { pa->n = 0; pa->length = 0; } return v_real(0); }
FN(path_delete) { UNUSED; Path *pa = path_of(A(0)); if (pa) { pa->n = 0; pa->length = 0; } return v_real(0); }
FN(path_set_closed) { UNUSED; Path *pa = path_of(A(0)); if (pa) { pa->closed = v_truthy(A(1)); path_measure(pa); } return v_real(0); }
FN(path_set_kind) { UNUSED; Path *pa = path_of(A(0)); if (pa) pa->smooth = (int)N(1); return v_real(0); }
FN(path_set_precision) { UNUSED; Path *pa = path_of(A(0)); if (pa) pa->precision = (int)N(1); return v_real(0); }
FN(path_exists) { UNUSED; return v_real(path_of(A(0)) != NULL); }
FN(path_get_number) { UNUSED; Path *pa = path_of(A(0)); return v_real(pa ? pa->n : 0); }
FN(path_get_length) { UNUSED; Path *pa = path_of(A(0)); return v_real(pa ? pa->length : 0); }
static PathPt path_point(Value id, Value k)
{
    Path *pa = path_of(id);
    int i = (int)v_num(k);
    PathPt p = { 0, 0, 0 };
    if (pa && i >= 0 && i < pa->n) memcpy(&p, &pa->pt[i], sizeof p);
    return p;
}
FN(path_get_point_x) { UNUSED; return v_real(path_point(A(0), A(1)).x); }
FN(path_get_point_y) { UNUSED; return v_real(path_point(A(0), A(1)).y); }

typedef struct { bool used; double left, top, cw, ch; int w, h; uint8_t *cell; } MpGrid;
static MpGrid *mpg;
static int nmpg;
static MpGrid *mpg_of(Value v)
{
    int k = (int)v_num(v);
    return k >= 0 && k < nmpg && mpg[k].used ? &mpg[k] : NULL;
}
FN(mp_grid_create)
{
    UNUSED;
    int w = (int)N(2), h = (int)N(3), k = 0;
    if (w <= 0 || h <= 0 || (long)w * h > 1 << 20 || N(4) <= 0 || N(5) <= 0) return v_real(-1);
    while (k < nmpg && mpg[k].used) k++;
    if (k == nmpg) {
        MpGrid *ng = realloc(mpg, sizeof(MpGrid) * (size_t)(nmpg + 1));
        if (!ng) return v_real(-1);
        mpg = ng;
        nmpg++;
    }
    uint8_t *c = calloc((size_t)w * h, 1);
    if (!c) return v_real(-1);
    mpg[k] = (MpGrid){ true, N(0), N(1), N(4), N(5), w, h, c };
    return v_real(k);
}
FN(mp_grid_destroy) { UNUSED; MpGrid *m = mpg_of(A(0)); if (m) { free(m->cell); *m = (MpGrid){0}; } return v_real(0); }
FN(mp_grid_clear_all) { UNUSED; MpGrid *m = mpg_of(A(0)); if (m) memset(m->cell, 0, (size_t)m->w * m->h); return v_real(0); }
static void mpg_set(MpGrid *m, int i, int j, uint8_t v)
{
    if (i >= 0 && j >= 0 && i < m->w && j < m->h) m->cell[(size_t)j * m->w + i] = v;
}
FN(mp_grid_add_cell) { UNUSED; MpGrid *m = mpg_of(A(0)); if (m) mpg_set(m, (int)N(1), (int)N(2), 1); return v_real(0); }
FN(mp_grid_clear_cell) { UNUSED; MpGrid *m = mpg_of(A(0)); if (m) mpg_set(m, (int)N(1), (int)N(2), 0); return v_real(0); }
/* -1 a forbidden cell (or one outside the grid), 0 a free one */
FN(mp_grid_get_cell)
{
    UNUSED;
    MpGrid *m = mpg_of(A(0));
    int i = (int)N(1), j = (int)N(2);
    if (!m || i < 0 || j < 0 || i >= m->w || j >= m->h) return v_real(-1);
    return v_real(m->cell[(size_t)j * m->w + i] ? -1 : 0);
}
/* the cells a room rectangle meets */
static void mpg_rect(MpGrid *m, double l, double t, double r, double b, uint8_t v)
{
    int i0 = (int)floor((l - m->left) / m->cw), i1 = (int)ceil((r - m->left) / m->cw) - 1;
    int j0 = (int)floor((t - m->top) / m->ch), j1 = (int)ceil((b - m->top) / m->ch) - 1;
    for (int j = j0 < 0 ? 0 : j0; j <= j1 && j < m->h; j++)
        for (int i = i0 < 0 ? 0 : i0; i <= i1 && i < m->w; i++) m->cell[(size_t)j * m->w + i] = v;
}
FN(mp_grid_add_rectangle)
{
    UNUSED;
    MpGrid *m = mpg_of(A(0));
    if (m) mpg_rect(m, fmin(N(1), N(3)), fmin(N(2), N(4)), fmax(N(1), N(3)) + 1, fmax(N(2), N(4)) + 1, 1);
    return v_real(0);
}
FN(mp_grid_clear_rectangle)
{
    UNUSED;
    MpGrid *m = mpg_of(A(0));
    if (m) mpg_rect(m, fmin(N(1), N(3)), fmin(N(2), N(4)), fmax(N(1), N(3)) + 1, fmax(N(2), N(4)) + 1, 0);
    return v_real(0);
}
/* every cell an instance's bounding box meets */
FN(mp_grid_add_instances)
{
    UNUSED;
    MpGrid *m = mpg_of(A(0));
    if (!m) return v_real(0);
    Inst **l;
    int n = target_list((int)N(1), self, other, &l);
    for (int k = 0; k < n; k++) {
        if (!inst_mask_sprite(l[k])) continue;
        double bl, bt, br, bb;
        inst_bbox(l[k], l[k]->x, l[k]->y, &bl, &bt, &br, &bb);
        mpg_rect(m, bl, bt, br, bb, 1);
    }
    free(l);
    return v_real(0);
}
/* mp_grid_path(grid, path, xs, ys, xg, yg, diag): the shortest way through
   free cells, centre to centre (breadth first; a diagonal step only past
   two free neighbours), into the path from (xs, ys) to (xg, yg) */
FN(mp_grid_path)
{
    UNUSED;
    MpGrid *m = mpg_of(A(0));
    Path *pa = path_of(A(1));
    if (!m || !pa) return v_real(0);
    int si = (int)floor((N(2) - m->left) / m->cw), sj = (int)floor((N(3) - m->top) / m->ch);
    int gi = (int)floor((N(4) - m->left) / m->cw), gj = (int)floor((N(5) - m->top) / m->ch);
    bool diag = v_truthy(A(6));
    int W = m->w, H = m->h;
    if (si < 0 || sj < 0 || si >= W || sj >= H || gi < 0 || gj < 0 || gi >= W || gj >= H ||
        m->cell[(size_t)sj * W + si] || m->cell[(size_t)gj * W + gi]) return v_real(0);
    int *from = malloc(sizeof(int) * (size_t)W * H), *queue = malloc(sizeof(int) * (size_t)W * H);
    if (!from || !queue) { free(from); free(queue); return v_real(0); }
    for (long k = 0; k < (long)W * H; k++) from[k] = -1;
    int qh = 0, qt = 0, start = sj * W + si, goal = gj * W + gi;
    from[start] = start;
    queue[qt++] = start;
    static const int dx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, dy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    while (qh < qt && from[goal] < 0) {
        int c = queue[qh++], ci = c % W, cj = c / W;
        for (int d = 0; d < (diag ? 8 : 4); d++) {
            int ni = ci + dx[d], nj = cj + dy[d];
            if (ni < 0 || nj < 0 || ni >= W || nj >= H) continue;
            int nc = nj * W + ni;
            if (from[nc] >= 0 || m->cell[nc]) continue;
            if (d >= 4 && (m->cell[cj * W + ni] || m->cell[nj * W + ci])) continue;
            from[nc] = c;
            queue[qt++] = nc;
        }
    }
    bool found = from[goal] >= 0;
    if (found) {
        int n = 0;
        for (int c = goal; c != start; c = from[c]) n++;
        int *cells = malloc(sizeof(int) * (size_t)(n + 1));
        if (cells) {
            int k = n;
            for (int c = goal; ; c = from[c]) { cells[k--] = c; if (c == start) break; }
            Value clr[1] = { A(1) };
            f_path_clear_points(self, other, 1, clr);
            for (int q = 0; q <= n; q++) {
                double x = q == 0 ? N(2) : q == n ? N(4) : m->left + (cells[q] % W + 0.5) * m->cw;
                double y = q == 0 ? N(3) : q == n ? N(5) : m->top + (cells[q] / W + 0.5) * m->ch;
                Value pt[4] = { A(1), v_real(x), v_real(y), v_real(100) };
                f_path_add_point(self, other, 4, pt);
            }
            free(cells);
        } else found = false;
    }
    free(from); free(queue);
    return v_real(found);
}

/* drag-and-drop actions the second round's games use: each as the GML it
   stands for; x and y relative to the instance when action_set_relative */
static double rel_x(Inst *self, double x) { return R->action_relative && self ? self->x + x : x; }
static double rel_y(Inst *self, double y) { return R->action_relative && self ? self->y + y : y; }
FN(action_sound) { UNUSED; audio_play((int)N(0), v_truthy(A(1))); return v_real(0); }
FN(action_end_sound) { UNUSED; audio_stop((int)N(0)); return v_real(0); }
FN(action_if_sound) { UNUSED; return v_real(audio_playing((int)N(0))); }
FN(action_create_object)
{
    UNUSED;
    Inst *i = inst_create((int)N(0), rel_x(self, N(1)), rel_y(self, N(2)), true);
    return v_real(i ? i->id : -4);
}
/* action_if_object(obj, x, y): self placed there would meet one */
FN(action_if_object)
{
    UNUSED;
    return v_real(place_find(self, other, rel_x(self, N(1)), rel_y(self, N(2)), (int)N(0), false) != -4);
}
/* place_empty(x, y): no instance at all where the instance would be */
FN(place_empty) { UNUSED; return v_real(place_find(self, other, N(0), N(1), -3, false) == -4); }

/* action_if_number(object, number, operation): 0 equal, 1 fewer, 2 more */
FN(action_if_number)
{
    UNUSED;
    Inst **l;
    int n = target_list((int)N(0), self, other, &l);
    free(l);
    int want = (int)N(1), op = (int)N(2);
    return v_real(op == 1 ? n < want : op == 2 ? n > want : n == want);
}
FN(action_set_hspeed)
{
    UNUSED;
    if (self && inst_mvw(self)) {
        self->mv->hspeed = (R->action_relative ? self->mv->hspeed : 0) + N(0);
        inst_sync_polar(self);
    }
    return v_real(0);
}
FN(action_set_vspeed)
{
    UNUSED;
    if (self && inst_mvw(self)) {
        self->mv->vspeed = (R->action_relative ? self->mv->vspeed : 0) + N(0);
        inst_sync_polar(self);
    }
    return v_real(0);
}

FN(action_if_empty)
{
    UNUSED;
    return v_real(place_find(self, other, rel_x(self, N(0)), rel_y(self, N(1)), -3,
                             (int)N(2) == 0) == -4);
}
/* action_sprite_set(sprite, subimage, speed): subimage -1 keeps the frame */
FN(action_sprite_set)
{
    UNUSED;
    if (!self) return v_real(0);
    builtin_set(self, B_SPRITE, -1, v_real(N(0)));
    if (N(1) >= 0) builtin_set(self, B_IMAGE_INDEX, -1, v_real(N(1)));
    builtin_set(self, B_IMAGE_SPEED, -1, v_real(N(2)));
    return v_real(0);
}
/* action_sprite_transform(xscale, yscale, angle, mirror): mirror 1
   horizontal, 2 vertical, 3 both */
FN(action_sprite_transform)
{
    UNUSED;
    if (!self) return v_real(0);
    int m = (int)N(3);
    builtin_set(self, B_XSCALE, -1, v_real(m & 1 ? -N(0) : N(0)));
    builtin_set(self, B_YSCALE, -1, v_real(m & 2 ? -N(1) : N(1)));
    builtin_set(self, B_ANGLE, -1, v_real(N(2)));
    return v_real(0);
}
FN(action_sprite_color)
{
    UNUSED;
    if (!self) return v_real(0);
    builtin_set(self, B_BLEND, -1, v_real(N(0)));
    builtin_set(self, B_ALPHA, -1, v_real(N(1)));
    return v_real(0);
}
/* action_draw_rectangle(x1, y1, x2, y2, outline) in the draw colour */
FN(action_draw_rectangle)
{
    UNUSED;
    Value a[5] = { v_real(rel_x(self, N(0))), v_real(rel_y(self, N(1))), v_real(rel_x(self, N(2))),
                   v_real(rel_y(self, N(3))), A(4) };
    return f_draw_rectangle(self, other, 5, a);
}
FN(action_move_point)
{
    UNUSED;
    Value a[3] = { v_real(rel_x(self, N(0))), v_real(rel_y(self, N(1))), A(2) };
    return f_move_towards_point(self, other, 3, a);
}

/* network_send_raw(socket, buffer, size): all of it "sent", to nowhere.
   With 0 the GameMaker Server extension (Pentasma, Choky Suppression,
   Rolling Bird) retried for ever; with an error it took the connection
   for lost and queued a ds_map for that every step, never read: 1,000
   maps in 1,000 frames, the console out of memory. The game stays
   offline either way: network_connect fails. */
FN(network_send) { UNUSED; return v_real(N(2) > 0 ? N(2) : 0); }

/* ---- the second test round's missing functions ---- */

/* rooms and the game, as Drag and Drop actions */
FN(action_another_room) { UNUSED; room_goto((int)N(0)); return v_real(0); }
FN(action_current_room) { UNUSED; room_goto(R->room); return v_real(0); }
FN(action_end_game) { UNUSED; R->quit = true; return v_real(0); }
FN(action_restart_game) { UNUSED; R->restart = true; return v_real(0); }
FN(room_set_view_enabled)
{
    UNUSED;
    int r = (int)N(0);
    if (r < 0 || r >= R->g->nrooms) return v_real(0);
    if (v_truthy(A(1))) R->g->rooms[r].flags |= 1; else R->g->rooms[r].flags &= ~1;
    if (r == R->room) R->views_enabled = v_truthy(A(1));
    return v_real(0);
}
/* action_if_dice(sides): true one time in `sides` */
FN(action_if_dice) { UNUSED; double s = N(0); return v_real(s <= 1 || gm_random(s) < 1); }

/* motion */
static void motion_to(Inst *self, double dir, double speed, bool add)
{
    InstMove *m = self ? inst_mvw(self) : NULL;
    if (!m) return;
    double d = dir * M_PI / 180;
    if (!add) { m->hspeed = 0; m->vspeed = 0; }
    m->hspeed += speed * cos(d);
    m->vspeed -= speed * sin(d);
    inst_sync_polar(self);
}
FN(motion_set) { UNUSED; motion_to(self, N(0), N(1), false); return v_real(0); }
FN(action_set_motion) { UNUSED; motion_to(self, N(0), N(1), R->action_relative); return v_real(0); }
FN(action_set_gravity)
{
    UNUSED;
    InstMove *m = self ? inst_mvw(self) : NULL;
    if (!m) return v_real(0);
    m->gravity_dir = (R->action_relative ? m->gravity_dir : 0) + N(0);
    m->gravity = (R->action_relative ? m->gravity : 0) + N(1);
    return v_real(0);
}
/* action_move(directions, speed): the nine of "000010000" set to 1 are the
   directions to pick from, the centre one to stop */
FN(action_move)
{
    UNUSED;
    static const double dirs[9] = { 135, 90, 45, 180, -1, 0, 225, 270, 315 };
    Value s = v_tostring(A(0));
    const char *t = v_cstr(s);
    int pick[9], n = 0;
    for (int k = 0; k < 9 && t[k]; k++) if (t[k] == '1') pick[n++] = k;
    v_dec(s);
    if (!n || !self) return v_real(0);
    int k = pick[(int)gm_random(n) % n];
    double sp = N(1);
    if (dirs[k] < 0) motion_to(self, 0, 0, false);
    else motion_to(self, dirs[k], sp, false);
    return v_real(0);
}
FN(action_create_object_motion)
{
    UNUSED;
    Inst *i = inst_create((int)N(0), rel_x(self, N(1)), rel_y(self, N(2)), true);
    if (i && !i->dead) motion_to(i, N(4), N(3), false);
    return v_real(i ? i->id : -4);
}
FN(action_move_contact) { UNUSED; move_contact(self, N(0), N(1), (int)N(2) == 0); return v_real(0); }

/* mp_linear_step(x, y, step, all) and _object(x, y, step, obj): a step
   straight towards the point, none when it would meet something (a solid,
   or any instance with all; the object for _object). True once there. */
static double mp_step(Inst *self, double tx, double ty, double step, int obj, bool solid, bool around)
{
    if (!self) return 1;
    double dx = tx - self->x, dy = ty - self->y, l = hypot(dx, dy);
    if (l <= step) {
        if (!meeting(self, tx, ty, obj, solid)) { self->x = tx; self->y = ty; inst_moved(self); return 1; }
        return 0;
    }
    double a0 = atan2(-dy, dx);
    /* mp_potential_step: straight on, else turned a little more each try
       to either side, up to a right angle -- not GameMaker's potential
       field, but around the obstacles a step meets */
    for (int k = 0; k <= (around ? 18 : 0); k++) {
        double a = a0 + (k & 1 ? 1 : -1) * ((k + 1) / 2) * (M_PI / 36);
        double nx = self->x + step * cos(a), ny = self->y - step * sin(a);
        if (!meeting(self, nx, ny, obj, solid)) {
            self->x = nx; self->y = ny; inst_moved(self);
            return 0;
        }
    }
    return 0;
}
FN(mp_linear_step) { UNUSED; bool all = v_truthy(A(3)); return v_real(mp_step(self, N(0), N(1), N(2), -3, !all, false)); }
FN(mp_linear_step_object) { UNUSED; return v_real(mp_step(self, N(0), N(1), N(2), (int)N(3), false, false)); }
FN(mp_potential_step) { UNUSED; bool all = v_truthy(A(3)); return v_real(mp_step(self, N(0), N(1), N(2), -3, !all, true)); }
FN(mp_potential_step_object) { UNUSED; return v_real(mp_step(self, N(0), N(1), N(2), (int)N(3), false, true)); }

/* instances */
FN(instance_deactivate_region)
{
    UNUSED;
    double l = N(0), t = N(1), r = l + N(2), b = t + N(3);
    bool inside = v_truthy(A(4)), notme = v_truthy(A(5));
    for (int k = 0; k < R->ninst; k++) {
        Inst *i = R->inst[k];
        if (i->dead || (notme && i == self)) continue;
        bool in = in_region(i, l, t, r, b);
        if (in == inside) inst_set_active(i, false);
    }
    return v_real(0);
}
FN(object_is_ancestor)
{
    UNUSED;
    int o = (int)N(0), p = (int)N(1);
    Game *g = R->g;
    if (o < 0 || o >= g->nobjects) return v_real(0);
    for (int d = 0, q = g->objects[o].parent; q >= 0 && q < g->nobjects && d < 64; q = g->objects[q].parent, d++)
        if (q == p) return v_real(1);
    return v_real(0);
}
/* collision_ellipse(x1, y1, x2, y2, obj, prec, notme): an instance whose
   box comes into the ellipse in the rectangle */
static bool hit_ellipse(Inst *self, Inst *i, const double *a)
{
    (void)self;
    double l, t, r, b;
    inst_bbox(i, i->x, i->y, &l, &t, &r, &b);
    double cx = a[0], cy = a[1], rx = a[2], ry = a[3];
    double px = cx < l ? l : cx > r ? r : cx, py = cy < t ? t : cy > b ? b : cy;
    double ex = rx > 0 ? (px - cx) / rx : 0, ey = ry > 0 ? (py - cy) / ry : 0;
    return ex * ex + ey * ey <= 1;
}
FN(collision_ellipse)
{
    UNUSED;
    double x1 = fmin(N(0), N(2)), x2 = fmax(N(0), N(2)), y1 = fmin(N(1), N(3)), y2 = fmax(N(1), N(3));
    double a[4] = { (x1 + x2) / 2, (y1 + y2) / 2, (x2 - x1) / 2, (y2 - y1) / 2 };
    double box[4] = { x1, y1, x2, y2 };
    return v_real(find_first(self, other, (int)N(4), v_truthy(A(6)) ? self : NULL, false,
                             hit_ellipse, a, box));
}

/* sprites: an origin moved; a delete that keeps the images (no sprite of
   the file is freed, and an added one may be cached for sprite_add) */
FN(sprite_set_offset)
{
    UNUSED;
    int s = (int)N(0);
    if (s < 0 || s >= R->g->nsprites) return v_real(0);
    R->g->sprites[s].ox = (int16_t)N(1);
    R->g->sprites[s].oy = (int16_t)N(2);
    return v_real(0);
}
FN(sprite_delete) { UNUSED; return v_real(0); }

/* drawing */
static void ellipse(double x1, double y1, double x2, double y2, uint32_t c, double a, bool outline)
{
    double cx = (x1 + x2) / 2, cy = (y1 + y2) / 2, rx = fabs(x2 - x1) / 2, ry = fabs(y2 - y1) / 2;
    const int N_ = 24;
    double px = cx + rx, py = cy;
    for (int k = 1; k <= N_; k++) {
        double t = 2 * M_PI * k / N_, qx = cx + rx * cos(t), qy = cy + ry * sin(t);
        if (outline) draw_line(px, py, qx, qy, c, a);
        else draw_triangle(cx, cy, px, py, qx, qy, false, c, a);
        px = qx; py = qy;
    }
}
FN(draw_ellipse) { UNUSED; ellipse(N(0), N(1), N(2), N(3), R->draw_color, R->draw_alpha, v_truthy(A(4))); return v_real(0); }
FN(draw_ellipse_color) { UNUSED; ellipse(N(0), N(1), N(2), N(3), col(A(4)), R->draw_alpha, v_truthy(A(6))); return v_real(0); }
FN(draw_roundrect_ext)
{
    UNUSED;
    Value a[5] = { A(0), A(1), A(2), A(3), A(6) };
    return f_draw_rectangle(self, other, 5, a);
}
FN(draw_line_width_colour)
{
    UNUSED;
    uint32_t c = R->draw_color;
    R->draw_color = col(A(5));
    Value a[5] = { A(0), A(1), A(2), A(3), A(4) };
    f_draw_line_width(self, other, 5, a);
    R->draw_color = c;
    return v_real(0);
}
/* action_draw_text(text, x, y) / action_draw_variable(value, x, y) */
FN(action_draw_text)
{
    UNUSED;
    Value s = v_tostring(A(0));
    draw_text(rel_x(self, N(1)), rel_y(self, N(2)), v_cstr(s));
    v_dec(s);
    return v_real(0);
}

/* the third test round's: action_color was a no-op, every text drawn
   after it black (Rolling Bird's START and OPTION, its Game Over menu) */
FN(action_color) { UNUSED; R->draw_color = col(A(0)); return v_real(0); }
FN(action_draw_variable)
{
    UNUSED;
    Value s = v_tostring(A(0));
    draw_text(rel_x(self, N(1)), rel_y(self, N(2)), v_cstr(s));
    v_dec(s);
    return v_real(0);
}
FN(action_fullscreen) { UNUSED; return v_real(0); }
FN(action_path) { UNUSED; return f_path_start(self, other, argc < 4 ? argc : 4, argv); }
FN(action_linear_step)
{
    UNUSED;
    return v_real(mp_step(self, rel_x(self, N(0)), rel_y(self, N(1)), N(2), -3, !v_truthy(A(3)), false));
}
FN(http_post_string) { UNUSED; return v_real(-1); }     /* no network */
FN(ds_list_read) { UNUSED; return v_real(0); }          /* ds_list_write writes nothing */
FN(audio_sound_get_gain)
{
    UNUSED;
    int s = (int)N(0);
    return v_real(s >= 0 && s < R->g->nsounds ? R->g->sounds[s].volume : 1);
}
FN(draw_roundrect)
{
    UNUSED;
    Value a[5] = { A(0), A(1), A(2), A(3), A(4) };
    return f_draw_rectangle(self, other, 5, a);
}
/* draw_arrow(x1, y1, x2, y2, size): a line and a head of two strokes */
FN(draw_arrow)
{
    UNUSED;
    double x1 = N(0), y1 = N(1), x2 = N(2), y2 = N(3), s = N(4);
    double l = hypot(x2 - x1, y2 - y1);
    draw_line(x1, y1, x2, y2, R->draw_color, R->draw_alpha);
    if (l <= 0) return v_real(0);
    double ux = (x2 - x1) / l, uy = (y2 - y1) / l;
    draw_line(x2, y2, x2 - s * (ux + uy * 0.5), y2 - s * (uy - ux * 0.5), R->draw_color, R->draw_alpha);
    draw_line(x2, y2, x2 - s * (ux - uy * 0.5), y2 - s * (uy + ux * 0.5), R->draw_color, R->draw_alpha);
    return v_real(0);
}
FN(draw_sprite_stretched_ext)
{
    UNUSED;
    int s = (int)N(0);
    if (s < 0 || s >= R->g->nsprites) return v_real(0);
    const Sprite *sp = &R->g->sprites[s];
    double xs = sp->w ? N(4) / sp->w : 1, ys = sp->h ? N(5) / sp->h : 1;
    draw_sprite(s, subimg(self, A(1)), N(2) + sp->ox * xs, N(3) + sp->oy * ys, xs, ys, 0,
                col(A(6)), N(7));
    return v_real(0);
}
FN(draw_text_ext_transformed_colour)
{
    UNUSED;
    uint32_t c = R->draw_color;
    double a = R->draw_alpha;
    R->draw_color = col(A(8));
    R->draw_alpha = N(12);
    Value s = v_tostring(A(2));
    draw_text_wrap(N(0), N(1), v_cstr(s), N(3), N(4), N(5), N(6));
    v_dec(s);
    R->draw_color = c; R->draw_alpha = a;
    return v_real(0);
}
/* keyboard_set_map(key1, key2): key1 held is key2 held too */
FN(keyboard_set_map)
{
    UNUSED;
    int a = key_of(A(0)), b = key_of(A(1));
    R->keymap[a] = (uint8_t)b;
    return v_real(0);
}
FN(keyboard_unset_map) { UNUSED; memset(R->keymap, 0, sizeof R->keymap); return v_real(0); }

/* dates: GameMaker's datetime is days since 30 December 1899 */
FN(date_current_datetime) { UNUSED; return v_real((double)time(NULL) / 86400.0 + 25569.0); }
FN(date_datetime_string)
{
    UNUSED;
    /* by hand: the console's C library has no gmtime_r (days to a civil
       date, Howard Hinnant's algorithm) */
    long long secs = (long long)floor((N(0) - 25569.0) * 86400.0 + 0.5);
    long long z = secs >= 0 ? secs / 86400 : (secs - 86399) / 86400;
    int sod = (int)(secs - z * 86400);
    z += 719468;
    long long era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long long y = (long long)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    unsigned d = doy - (153 * mp + 2) / 5 + 1;
    unsigned m = mp < 10 ? mp + 3 : mp - 9;
    if (m <= 2) y++;
    char b[80];
    snprintf(b, sizeof b, "%02u/%02u/%04lld %02d:%02d:%02d", d, m, y, sod / 3600, sod / 60 % 60, sod % 60);
    return v_str(b);
}

/* sha1_string_utf8: the SHA-1 of the string's bytes, in hex */
static void sha1(const uint8_t *m, size_t n, uint8_t out[20])
{
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    size_t total = ((n + 8) / 64 + 1) * 64;
    for (size_t off = 0; off < total; off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) {
            uint32_t v = 0;
            for (int j = 0; j < 4; j++) {
                size_t p = off + 4 * i + j;
                uint8_t c = p < n ? m[p] : p == n ? 0x80 : 0;
                if (p >= total - 8) c = (uint8_t)(((uint64_t)n * 8) >> (8 * (total - 1 - p)));
                v = v << 8 | c;
            }
            w[i] = v;
        }
        for (int i = 16; i < 80; i++) {
            uint32_t x = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
            w[i] = x << 1 | x >> 31;
        }
        uint32_t a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) { f = (bb & c) | (~bb & d); k = 0x5A827999; }
            else if (i < 40) { f = bb ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (bb & c) | (bb & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = bb ^ c ^ d; k = 0xCA62C1D6; }
            uint32_t t = (a << 5 | a >> 27) + f + e + k + w[i];
            e = d; d = c; c = bb << 30 | bb >> 2; bb = a; a = t;
        }
        h[0] += a; h[1] += bb; h[2] += c; h[3] += d; h[4] += e;
    }
    for (int i = 0; i < 20; i++) out[i] = (uint8_t)(h[i / 4] >> (24 - 8 * (i % 4)));
}
FN(sha1_string_utf8)
{
    UNUSED;
    Value s = v_tostring(A(0));
    const char *t = v_cstr(s);
    uint8_t d[20];
    char hex[41];
    sha1((const uint8_t *)t, strlen(t), d);
    for (int i = 0; i < 20; i++) snprintf(hex + 2 * i, 3, "%02x", d[i]);
    v_dec(s);
    return v_str(hex);
}

/* sound */
FN(audio_pause_sound) { UNUSED; audio_pause_one((int)N(0), true); return v_real(0); }
FN(audio_resume_sound) { UNUSED; audio_pause_one((int)N(0), false); return v_real(0); }
FN(audio_sound_length)
{
    UNUSED;
    int s = (int)N(0);
    return v_real(s >= 0 && s < R->g->nsounds ? R->g->sounds[s].seconds : 0);
}

/* saving the whole game into a buffer: not kept (Kikai asks) */
FN(game_save_buffer) { UNUSED; return v_real(0); }
FN(game_load_buffer) { UNUSED; return v_real(0); }

/* primitives: draw_primitive_begin(kind), draw_vertex(x, y) /
   draw_vertex_colour(x, y, col, alpha), draw_primitive_end(). Kinds:
   pr_pointlist 1, pr_linelist 2, pr_linestrip 3, pr_trianglelist 4,
   pr_trianglestrip 5, pr_trianglefan 6. A primitive is drawn in its first
   vertex's colour. */
static struct { int kind, n; double x[64], y[64]; uint32_t c[64]; double a[64]; } prim;
FN(draw_primitive_begin) { UNUSED; prim.kind = (int)N(0); prim.n = 0; return v_real(0); }
/* textured primitives are not drawn: their vertices are taken and dropped
   (a flat colour where a texture was meant would be worse than nothing) */
FN(draw_primitive_begin_texture) { UNUSED; prim.kind = 0; prim.n = 0; return v_real(0); }
FN(draw_vertex_texture) { UNUSED; return v_real(0); }
FN(draw_vertex_texture_color) { UNUSED; return v_real(0); }
static void prim_add(double x, double y, uint32_t c, double a)
{
    if (prim.n >= 64) return;
    prim.x[prim.n] = x; prim.y[prim.n] = y; prim.c[prim.n] = c; prim.a[prim.n] = a;
    prim.n++;
}
FN(draw_vertex) { UNUSED; prim_add(N(0), N(1), R->draw_color, R->draw_alpha); return v_real(0); }
FN(draw_vertex_color) { UNUSED; prim_add(N(0), N(1), col(A(2)), N(3)); return v_real(0); }
FN(draw_primitive_end)
{
    UNUSED;
    int n = prim.n, k = prim.kind;
    for (int i = 0; i < n; i++) {
        if (k == 1) draw_rect(prim.x[i], prim.y[i], prim.x[i], prim.y[i], prim.c[i], prim.a[i]);
        else if ((k == 2 && i % 2 == 1) || (k == 3 && i > 0))
            draw_line(prim.x[i - 1], prim.y[i - 1], prim.x[i], prim.y[i], prim.c[i - 1], prim.a[i - 1]);
        else if ((k == 4 && i % 3 == 2) || (k == 5 && i >= 2))
            draw_triangle(prim.x[i - 2], prim.y[i - 2], prim.x[i - 1], prim.y[i - 1], prim.x[i], prim.y[i],
                          false, prim.c[i - 2], prim.a[i - 2]);
        else if (k == 6 && i >= 2)
            draw_triangle(prim.x[0], prim.y[0], prim.x[i - 1], prim.y[i - 1], prim.x[i], prim.y[i],
                          false, prim.c[0], prim.a[0]);
    }
    prim.n = 0;
    return v_real(0);
}

#ifdef GMR_CONSOLE
#pragma GCC pop_options
#endif

static const struct { const char *name; BuiltinFn fn; } table[] = {
#define E(n) { #n, f_##n }
    E(instance_create), E(instance_destroy), E(action_kill_object), E(instance_change),
    E(instance_number), E(instance_nearest), E(instance_furthest), E(instance_position),
    E(place_meeting), E(place_free), E(move_contact_solid), E(move_outside_solid),
    E(move_towards_point), E(action_reverse_xdir), E(action_bounce), E(distance_to_point),
    E(distance_to_object), E(point_direction), E(lengthdir_x), E(lengthdir_y),
    E(instance_activate_object), E(instance_deactivate_object), E(instance_activate_all),
    E(instance_deactivate_all), E(instance_activate_region), E(event_user), E(event_perform),
    E(event_inherited), E(action_inherited), E(script_execute), E(action_if),
    E(action_if_variable), E(action_set_alarm), E(path_start), E(path_end), E(room_goto),
    E(room_goto_next), E(room_next), E(room_previous), E(game_end), E(game_restart),
    E(room_goto_previous), E(action_another_room), E(action_current_room), E(action_end_game),
    E(action_restart_game), E(room_set_view_enabled), E(action_if_dice), E(motion_set),
    E(action_set_motion), E(action_set_gravity), E(action_move), E(action_create_object_motion),
    E(action_move_contact), E(mp_linear_step), E(mp_linear_step_object), E(mp_potential_step),
    E(mp_potential_step_object), E(instance_deactivate_region), E(object_is_ancestor),
    E(collision_ellipse), E(sprite_set_offset), E(sprite_delete), E(draw_ellipse),
    E(draw_ellipse_color), E(draw_roundrect_ext), E(draw_line_width_colour), E(action_draw_text),
    E(audio_pause_sound), E(audio_resume_sound), E(audio_sound_length), E(game_save_buffer),
    E(game_load_buffer), E(draw_primitive_begin_texture), E(draw_vertex_texture),
    E(draw_vertex_texture_color), E(steam_initialised), E(action_color), E(action_draw_variable),
    E(action_fullscreen), E(action_path), E(action_linear_step), E(http_post_string),
    E(ds_list_read), E(audio_sound_get_gain), E(draw_roundrect), E(draw_arrow),
    E(draw_sprite_stretched_ext), E(draw_text_ext_transformed_colour), E(keyboard_set_map),
    E(keyboard_unset_map), E(date_current_datetime), E(string_width_ext), E(string_height_ext),
    E(string_byte_length), E(is_undefined), E(script_exists), E(sprite_get_texture),
    E(texture_get_width), E(texture_get_height), E(date_datetime_string), E(sha1_string_utf8), E(steam_get_achievement),
    E(steam_set_achievement), E(steam_is_screenshot_requested), E(steam_send_screenshot),
    E(steam_upload_score), E(steam_download_scores),
    E(random), E(floor), E(ceil), E(round), E(abs), E(sign), E(frac), E(string),
    E(string_length), E(string_copy), E(array_length_1d), E(keyboard_check),
    E(keyboard_check_direct), E(keyboard_check_pressed), E(keyboard_check_released),
    E(gamepad_button_check), E(gamepad_button_check_pressed), E(gamepad_button_check_released),
    E(gamepad_axis_value), E(gamepad_get_device_count), E(gamepad_is_connected),
    E(audio_play_sound), E(sound_play), E(audio_stop_sound), E(audio_stop_all),
    E(audio_is_playing), E(audio_pause_all), E(audio_resume_all),
    E(display_get_width), E(display_get_height),
    E(window_set_fullscreen), E(window_get_fullscreen), E(display_set_gui_size),
    E(texture_set_interpolation), E(application_surface_draw_enable), E(draw_sprite),
    E(draw_sprite_ext), E(draw_sprite_stretched), E(draw_sprite_tiled), E(draw_sprite_tiled_ext),
    E(draw_self), E(draw_background), E(draw_background_tiled), E(draw_background_tiled_ext),
    E(draw_set_color), E(draw_set_halign), E(draw_set_font), E(draw_text), E(make_color_rgb),
    E(font_add_sprite), E(font_add_sprite_ext), E(sprite_add), E(draw_surface_stretched), E(draw_surface_stretched_ext),
    E(tile_layer_delete), E(tile_layer_depth), E(tile_layer_shift), E(tile_layer_delete_at),
    E(choose), E(move_contact_all), E(move_bounce_solid), E(sin), E(cos), E(instance_exists), E(asset_get_index), E(room_restart),
    E(motion_add), E(action_wrap), E(string_lettersdigits), E(sound_loop), E(sound_stop),
    E(sound_stop_all), E(sound_volume), E(io_clear), E(show_error), E(window_get_width),
    E(window_get_height), E(surface_create), E(surface_exists), E(surface_free),
    E(surface_get_width), E(surface_get_height), E(surface_set_target),
    E(surface_reset_target), E(draw_surface), E(draw_surface_ext),
    E(sprite_create_from_surface), E(draw_set_alpha), E(draw_set_valign),
    E(draw_set_blend_mode), E(draw_set_blend_mode_ext), E(draw_clear), E(draw_rectangle),
    E(string_width), E(string_height),
    E(sqrt), E(sqr), E(arctan), E(degtorad), E(radtodeg), E(point_distance), E(max), E(min),
    E(random_range), E(randomize), E(real), E(is_real), E(is_string), E(is_array),
    { "int64", f_to_number }, { "bool", f_to_bool },
    E(string_upper), E(string_lower), E(string_char_at), E(string_delete), E(string_insert),
    E(show_debug_message), E(instance_find), E(instance_place), E(collision_point),
    E(collision_rectangle), E(collision_line), E(move_snap), E(action_move_to),
    E(object_get_parent), E(room_get_name), E(room_set_view), E(surface_resize),
    E(draw_circle), E(tile_add), E(tile_delete), E(tile_layer_find),
    E(clamp), E(lerp), E(irandom), E(irandom_range), E(random_set_seed), E(random_get_seed),
    E(arcsin), E(arccos), E(arctan2), E(tan), E(dsin), E(dcos), E(power), E(exp), E(ln),
    E(log2), E(log10), E(angle_difference), E(point_in_rectangle), E(get_timer),
    E(ord), E(chr), E(string_pos), E(string_count), E(string_replace), E(string_replace_all),
    E(string_repeat), E(string_digits), E(string_format),
    E(array_create), E(array_height_2d), E(array_length_2d),
    E(sprite_exists), E(sprite_get_number), E(sprite_get_width), E(sprite_get_height),
    E(sprite_get_xoffset), E(sprite_get_yoffset), E(sound_exists), E(room_exists),
    E(object_exists), E(object_get_persistent), E(object_get_name), E(sprite_get_name),
    E(make_color_hsv), E(color_get_red), E(color_get_green), E(color_get_blue), E(merge_color),
    E(draw_sprite_part), E(draw_sprite_part_ext), E(draw_background_ext), E(draw_background_part),
    E(draw_surface_part), E(draw_surface_part_ext), E(draw_text_color), E(draw_text_transformed),
    E(draw_text_transformed_color), E(draw_rectangle_color), E(draw_circle_color),
    E(draw_line), E(draw_line_color), E(draw_line_width), E(draw_point), E(draw_point_color),
    E(draw_triangle), E(draw_triangle_color), E(draw_clear_alpha), E(draw_get_color),
    E(draw_get_alpha),
    E(tile_layer_hide), E(tile_layer_show), E(tile_exists), E(tile_get_left), E(tile_get_top),
    E(tile_get_x), E(tile_get_y), E(tile_get_width), E(tile_get_height), E(tile_set_position),
    E(position_meeting), E(collision_circle),
    E(audio_sound_gain), E(audio_play_sound_on), E(sound_isplaying),
    E(keyboard_key_press), E(keyboard_key_release),
    E(action_next_room), E(action_previous_room), E(action_font), E(action_set_relative),
    E(action_draw_sprite), E(display_get_gui_width), E(display_get_gui_height),
    E(d3d_set_projection_ortho), E(move_random),
    E(display_mouse_get_x), E(display_mouse_get_y), E(display_mouse_set),
    E(action_sound), E(action_end_sound), E(action_if_sound), E(action_create_object),
    E(action_if_object), E(action_if_empty), E(place_empty), E(action_if_number),
    E(action_set_hspeed), E(action_set_vspeed), E(sprite_assign), E(background_assign),
    E(background_replace), E(font_exists), E(font_delete), E(action_sprite_set), E(action_sprite_transform),
    E(action_sprite_color), E(action_move_point), E(action_draw_rectangle),
    E(draw_primitive_begin), E(draw_vertex), E(draw_vertex_color), E(draw_primitive_end),
    E(draw_text_ext), E(draw_text_ext_color), E(draw_text_ext_transformed), E(draw_healthbar),
    E(background_get_width), E(background_get_height), E(background_exists),
    E(alarm_set), E(alarm_get),
    E(path_add), E(path_add_point), E(path_clear_points), E(path_delete), E(path_set_closed),
    E(path_set_kind), E(path_set_precision), E(path_exists), E(path_get_number),
    E(path_get_length), E(path_get_point_x), E(path_get_point_y),
    E(mp_grid_create), E(mp_grid_destroy), E(mp_grid_clear_all), E(mp_grid_add_cell),
    E(mp_grid_clear_cell), E(mp_grid_get_cell), E(mp_grid_add_rectangle),
    E(mp_grid_clear_rectangle), E(mp_grid_add_instances), E(mp_grid_path),
    /* the old high-score table: empty */
    { "highscore_value", f_nothing }, { "highscore_name", f_empty_string },
    { "highscore_add", f_nothing }, { "highscore_clear", f_nothing },
    { "highscore_show", f_nothing },
    /* shaders: "compiled", and drawing goes on without them */
    { "shader_is_compiled", f_one }, { "shaders_are_supported", f_one },
    { "shader_get_uniform", f_minus_one }, { "shader_get_sampler_index", f_minus_one },
    { "shader_set_uniform_f", f_nothing }, { "shader_set_uniform_i", f_nothing },
    { "shader_set_uniform_f_array", f_nothing }, { "shader_set", f_nothing },
    { "shader_reset", f_nothing }, { "texture_set_stage", f_nothing },
    /* audio groups are always loaded; no pitch, emitters, listener or master gain */
    { "audio_group_load", f_one }, { "audio_group_is_loaded", f_one },
    { "audio_group_set_gain", f_nothing }, { "audio_group_unload", f_nothing },
    { "audio_sound_pitch", f_nothing }, { "audio_master_gain", f_nothing },
    { "audio_emitter_create", f_nothing }, { "audio_emitter_gain", f_nothing },
    { "audio_emitter_pitch", f_nothing }, { "audio_emitter_position", f_nothing },
    { "audio_emitter_free", f_nothing }, { "audio_listener_orientation", f_nothing },
    { "audio_listener_position", f_nothing }, { "audio_sound_get_track_position", f_nothing },
    { "audio_sound_set_track_position", f_nothing }, { "audio_channel_num", f_nothing },
    { "audio_falloff_set_model", f_nothing },
    /* no mouse, network, vibration or window on the console */
    { "mouse_check_button_pressed", f_nothing }, { "mouse_check_button_released", f_nothing },
    { "device_mouse_check_button", f_nothing }, { "device_mouse_check_button_pressed", f_nothing },
    { "device_mouse_check_button_released", f_nothing }, 
    { "joystick_buttons", f_nothing }, { "joystick_axes", f_nothing },
    { "gamepad_set_axis_deadzone", f_nothing }, { "gamepad_set_vibration", f_nothing },
    { "network_create_socket", f_minus_one }, { "network_connect", f_minus_one },
    { "network_connect_raw", f_minus_one }, { "network_resolve", f_empty_string },
    { "network_send_raw", f_network_send }, { "network_send_packet", f_network_send },
    { "network_destroy", f_nothing },
    { "window_set_caption", f_nothing }, { "window_set_position", f_nothing },
    { "window_set_colour", f_nothing }, { "window_set_color", f_nothing },
    { "window_set_min_width", f_nothing }, { "window_set_min_height", f_nothing },
    { "display_reset", f_nothing }, { "display_set_gui_maximise", f_nothing },
    { "display_set_gui_maximize", f_nothing }, { "scheduler_resolution_set", f_nothing },
    { "action_set_cursor", f_nothing }, 
    { "surface_save", f_nothing }, { "draw_set_alpha_test", f_nothing },
    { "draw_set_alpha_test_ref_value", f_nothing }, { "draw_enable_drawevent", f_nothing },
    { "draw_set_circle_precision", f_nothing }, { "draw_texture_flush", f_nothing },
    /* 3D: the games seen set up an orthographic 2D projection; nothing drawn in 3D */
    { "d3d_start", f_nothing }, { "d3d_end", f_nothing }, { "d3d_set_lighting", f_nothing },
    { "d3d_set_hidden", f_nothing }, { "d3d_set_fog", f_nothing }, { "d3d_set_culling", f_nothing },
    { "d3d_set_projection_ext", f_nothing },
    { "d3d_draw_wall", f_nothing }, { "d3d_draw_floor", f_nothing }, { "d3d_draw_block", f_nothing },
    { "d3d_transform_set_identity", f_nothing }, { "d3d_transform_add_translation", f_nothing },
    { "d3d_transform_add_rotation_z", f_nothing }, { "d3d_transform_add_scaling", f_nothing },

    /* path actions with no path, no input devices of these kinds, no TTF fonts */
    { "mouse_check_button", f_nothing },
    { "gamepad_button_value", f_nothing }, { "gamepad_get_description", f_empty_string },
    { "gamepad_set_button_threshold", f_nothing }, { "virtual_key_add", f_nothing },
    { "font_add", f_minus_one },
    { "sound_global_volume", f_nothing },
    { "window_center", f_nothing }, { "window_set_size", f_nothing },
    { "file_rename", f_nothing },
    { "file_find_first", f_empty_string }, { "file_find_next", f_empty_string },
    { "file_find_close", f_nothing },
    /* extensions: none is present, every function of one answers 0 or "" */
    { "extension_stubfunc_real", f_nothing }, { "extension_stubfunc_string", f_empty_string },
    { "window_set_cursor", f_nothing },
    { "os_get_language", f_os_language },
    { "game_save", f_nothing }, { "game_load", f_nothing }, { "screen_save", f_nothing },
    { "http_get_file", f_minus_one }, { "joystick_exists", f_nothing },
    { "joystick_check_button", f_nothing }, { "joystick_xpos", f_nothing },
    { "joystick_ypos", f_nothing }, { "joystick_pov", f_minus_one },
    { "steam_is_screenshot_requested", f_nothing }, { "steam_send_screenshot", f_nothing },
    { "external_define", f_minus_one }, { "external_call", f_nothing },
    { "external_free", f_nothing },
#undef E
};

static BuiltinFn find_fn(const char *name)
{
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++)
        if (!strcmp(table[i].name, name)) return table[i].fn;
    BuiltinFn f = ds_fn(name);
    return f ? f : part_fn(name);
}

/* GML spells colour both ways (draw_set_colour, make_colour_rgb...): the
   table has the American one */
BuiltinFn builtin_fn(const char *name)
{
    BuiltinFn f = find_fn(name);
    const char *c = f ? NULL : strstr(name, "colour");
    if (!c) return f;
    char b[64];
    size_t n = (size_t)(c - name);
    if (strlen(name) >= sizeof b) return NULL;
    memcpy(b, name, n);
    strcpy(b + n, "color");
    strcpy(b + n + 5, c + 6);
    return find_fn(b);
}
