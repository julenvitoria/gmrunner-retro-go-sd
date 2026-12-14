/* Built-in variables and functions: the subset the game's FUNC/VARI chunks
 * actually name. Anything else is reported once by unimplemented(). */
#include "gm.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    B_SPRITE_H, B_KBD_STRING, B_WORK_DIR, B_VIEW_CURRENT, B_N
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
    }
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
        if (inst_lkw(i)) i->lk->blend = (int)x;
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

FN(instance_destroy) { UNUSED; inst_destroy(self, true); return v_real(0); }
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

FN(instance_activate_region)
{
    UNUSED;
    double l = N(0), t = N(1), r = l + N(2), b = t + N(3);
    bool inside = v_truthy(A(4));
    for (int k = 0; k < R->ninst; k++) {
        Inst *i = R->inst[k];
        bool in = i->x >= l && i->x < r && i->y >= t && i->y < b;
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
    if (self && a >= 0 && a < NALARM && inst_ext(self)) self->ext->alarm[a] = N(0);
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
FN(io_clear) { UNUSED; memset(R->key, 0, sizeof R->key); memset(R->key_prev, 0, sizeof R->key_prev); return v_real(0); }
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
FN(string_length)
{
    UNUSED;
    Value s = v_tostring(A(0));
    int n = vt(s) == V_STR ? vs(s)->len : 0;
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
    if (idx > len) idx = len;
    if (cnt < 0) cnt = 0;
    if (idx + cnt > len) cnt = len - idx;
    Value r = v_strn(v_cstr(s) + idx, cnt);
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
FN(keyboard_check) { UNUSED; return v_real(R->key[key_of(A(0))]); }
FN(keyboard_check_direct) { UNUSED; return v_real(R->key[key_of(A(0))]); }
FN(keyboard_check_pressed)
{
    UNUSED;
    int k = key_of(A(0));
    if (k == 1) {                       /* vk_anykey */
        for (int q = 2; q < 256; q++) if (R->key[q] && !R->key_prev[q]) return v_real(1);
        return v_real(0);
    }
    return v_real(R->key[k] && !R->key_prev[k]);
}
FN(keyboard_check_released) { UNUSED; int k = key_of(A(0)); return v_real(!R->key[k] && R->key_prev[k]); }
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
FN(display_get_height) { UNUSED; return v_real(R->fb_h); }
FN(window_set_fullscreen) { UNUSED; return v_real(0); }
FN(window_get_fullscreen) { UNUSED; return v_real(0); }
FN(display_set_gui_size) { UNUSED; return v_real(0); }
FN(texture_set_interpolation) { UNUSED; return v_real(0); }
FN(application_surface_draw_enable) { UNUSED; return v_real(0); }

/* drawing */
static uint32_t col(Value v) { return (uint32_t)v_num(v) & 0xFFFFFF; }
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
FN(draw_sprite_tiled)
{
    UNUSED;
    int s = (int)N(0);
    if (s < 0 || s >= R->g->nsprites) return v_real(0);
    const Sprite *sp = &R->g->sprites[s];
    if (sp->w <= 0 || sp->h <= 0) return v_real(0);
    double x0 = fmod(N(2), sp->w) - sp->w, y0 = fmod(N(3), sp->h) - sp->h;
    double vx = -draw_ox, vy = -draw_oy;
    x0 += floor(vx / sp->w) * sp->w;
    y0 += floor(vy / sp->h) * sp->h;
    for (double y = y0; y < vy + R->fb_h + sp->h; y += sp->h)
        for (double x = x0; x < vx + R->fb_w + sp->w; x += sp->w)
            draw_sprite(s, subimg(self, A(1)), x + sp->ox, y + sp->oy, 1, 1, 0, 0xFFFFFF, R->draw_alpha);
    return v_real(0);
}
FN(draw_sprite_tiled_ext) { return f_draw_sprite_tiled(self, other, argc, argv); }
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
FN(font_add_sprite)    /* numbered after the font assets */
{
    UNUSED;
    if (R->nfonts >= 16) return v_real(-1);
    Font *f = &R->fonts[R->nfonts];
    f->sprite = (int)N(0);
    f->first = (int)N(1);
    f->map = NULL;
    f->prop = v_truthy(A(2));
    f->sep = (int)N(3);
    return v_real(R->g->nfonts + R->nfonts++);
}
/* font_add_sprite_ext(spr, string_map, prop, sep): frame k is the k-th
   character of the map (bytes: the maps seen are ASCII) */
FN(font_add_sprite_ext)
{
    UNUSED;
    if (R->nfonts >= 16) return v_real(-1);
    Font *f = &R->fonts[R->nfonts];
    uint8_t *map = malloc(256);
    if (!map) return v_real(-1);
    memset(map, 255, 256);
    const char *s = v_cstr(A(1));
    for (int k = 0; s[k] && k < 255; k++)
        if (map[(uint8_t)s[k]] == 255) map[(uint8_t)s[k]] = (uint8_t)k;
    f->sprite = (int)N(0);
    f->first = 0;
    f->map = map;
    f->prop = v_truthy(A(2));
    f->sep = (int)N(3);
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
static int sprite_from_frames(int base, int first, int n, int fw, int h, int ox, int oy,
                              const char *name)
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
        bool dyn = base == DYN_PAGE;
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
FN(sprite_add)
{
    UNUSED;
    int w, h, n = (int)N(1);
    int kind;
    uint32_t sz;
    const uint8_t *in = game_incl(R->g, files_rel(v_cstr(A(0))), &kind, &sz);
    if (in && kind == INCL_IMG8) {             /* a pack: frames drawn from IMG8 */
        int first = draw_ximg_frames(in, n, v_truthy(A(2)), &w, &h);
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
/* bm_normal 0, bm_add 1, bm_max 2, bm_subtract 3; the _ext factor pairs
   draw as normal */
FN(draw_set_blend_mode) { UNUSED; int m = (int)N(0); R->blend_mode = m == 1 || m == 3 ? m : 0; return v_real(0); }
FN(draw_set_blend_mode_ext) { UNUSED; R->blend_mode = 0; return v_real(0); }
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
    Value r = i >= 0 && i < n ? v_strn(vs(s)->s + i, 1) : v_str("");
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
    if (i < 0 || i >= n || c <= 0) return s;
    if (c > n - i) c = n - i;
    char *b = malloc((size_t)n + 1);
    if (!b) return s;
    memcpy(b, vs(s)->s, (size_t)i);
    memcpy(b + i, vs(s)->s + i + c, (size_t)(n - i - c));
    Value r = v_strn(b, n - c);
    free(b);
    v_dec(s);
    return r;
}
FN(string_insert)
{
    UNUSED;
    Value sub = v_tostring(A(0)), s = v_tostring(A(1));
    int ns = vt(s) == V_STR ? vs(s)->len : 0, nu = vt(sub) == V_STR ? vs(sub)->len : 0;
    int i = (int)N(2) - 1;
    if (i < 0) i = 0;
    if (i > ns) i = ns;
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
FN(action_move_to) { UNUSED; if (self) { self->x = N(0); self->y = N(1); inst_moved(self); } return v_real(0); }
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
    /* path actions with no path, no input devices of these kinds, no TTF fonts */
    { "action_path", f_nothing }, { "action_linear_step", f_nothing },
    { "action_color", f_nothing }, { "mouse_check_button", f_nothing },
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
    { "keyboard_set_map", f_nothing }, { "window_set_cursor", f_nothing },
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

BuiltinFn builtin_fn(const char *name)
{
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++)
        if (!strcmp(table[i].name, name)) return table[i].fn;
    return ds_fn(name);
}
