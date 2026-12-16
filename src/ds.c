/* Data structures, JSON and text files: ds_map, ds_list, ds_stack,
   ds_queue, ds_grid, json_decode/json_encode and file_text_*.

   ds_map keeps its pairs in insertion order (find_first/find_next walk
   that order; GameMaker's own order is its hash table's and no game may
   rely on it) with each key's hash beside it, so a lookup compares hashes
   before strings. Keys and values are Values (reals or strings).

   json_decode gives a ds_map; a nested object is another map and an array
   a ds_list, each stored as its id (a real), as GameMaker does. A JSON
   number is a real, true/false 1/0, null undefined.

   Files. A path is taken relative to working_directory (the data file's
   directory). A read looks in the save directory first (--save DIR; the
   console's own on the SD card), then among a pack's included files (the
   INCL chunk), then at the path itself. Writes -- text files on close, an
   ini file on close when it changed -- go to the save directory, or are
   dropped when there is none. Text files are read whole on open. */
#include "gm.h"
#include <math.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ------------------------------------------------------------------ maps */

typedef struct { Value k, v; uint32_t h; } Pair;
/* share: other owners of a map json_decode handed out again (see there);
   jlen/jhash: the JSON text it was decoded from, while it is unchanged */
typedef struct { bool used; int n, cap; Pair *p; int share, jlen; uint32_t jhash; } Map;
typedef struct { bool used; int n, cap; Value *v; } List;

static Map *maps;
static int nmaps;

static uint32_t key_hash(Value k)
{
    if (vt(k) == V_STR) {
        uint32_t h = 2166136261u;                 /* FNV-1a */
        for (int i = 0; i < vs(k)->len; i++) h = (h ^ (uint8_t)vs(k)->s[i]) * 16777619u;
        return h;
    }
    double d = v_num(k);
    uint32_t w[2];
    memcpy(w, &d, 8);
    return w[0] ^ w[1] ^ 0x9E3779B9u;
}

static bool key_eq(Value a, uint32_t ha, const Pair *p)
{
    if (ha != p->h) return false;
    if (vt(a) == V_STR || vt(p->k) == V_STR)
        return vt(a) == V_STR && vt(p->k) == V_STR && vs(a)->len == vs(p->k)->len &&
               !memcmp(vs(a)->s, vs(p->k)->s, (size_t)vs(a)->len);
    return v_num(a) == v_num(p->k);
}

static Map *map_get(Value id)
{
    int m = (int)v_num(id);
    return m >= 0 && m < nmaps && maps[m].used ? &maps[m] : NULL;
}

static int map_new(void)
{
    int m = 0;
    while (m < nmaps && maps[m].used) m++;
    if (m == nmaps) {
        Map *nm = realloc(maps, sizeof(Map) * (size_t)(nmaps + 8));
        if (!nm) return -1;
        maps = nm;
        memset(maps + nmaps, 0, sizeof(Map) * 8);
        nmaps += 8;
    }
    maps[m] = (Map){ .used = true };
    return m;
}

static int map_find(const Map *m, Value k)
{
    uint32_t h = key_hash(k);
    for (int i = 0; i < m->n; i++)
        if (key_eq(k, h, &m->p[i])) return i;
    return -1;
}

/* set k to v (both new references are taken by the map) */
static void map_set(Map *m, Value k, Value v)
{
    m->jlen = 0;                                  /* changed: no longer its JSON's */
    int i = map_find(m, k);
    if (i >= 0) { v_dec(m->p[i].v); m->p[i].v = v; v_dec(k); return; }
    if (m->n == m->cap) {
        int cap = m->cap ? m->cap * 2 : 16;
        Pair *np = realloc(m->p, sizeof(Pair) * (size_t)cap);
        if (!np) { v_dec(k); v_dec(v); return; }
        m->p = np;
        m->cap = cap;
    }
    m->p[m->n++] = (Pair){ k, v, key_hash(k) };
}

static void map_clear(Map *m)
{
    m->jlen = 0;
    for (int i = 0; i < m->n; i++) { v_dec(m->p[i].k); v_dec(m->p[i].v); }
    m->n = 0;
}

/* lists, stacks and queues are each numbered on their own, from 0, as in
   GameMaker: a stack and a list may both be 0. All three are a List. */
enum { P_LIST, P_STACK, P_QUEUE };
static List *pool[3];
static int npool[3];

static List *pool_get(int kind, Value id)
{
    int l = (int)v_num(id);
    return l >= 0 && l < npool[kind] && pool[kind][l].used ? &pool[kind][l] : NULL;
}

static int pool_new(int kind)
{
    int l = 0;
    while (l < npool[kind] && pool[kind][l].used) l++;
    if (l == npool[kind]) {
        List *nl = realloc(pool[kind], sizeof(List) * (size_t)(npool[kind] + 8));
        if (!nl) return -1;
        pool[kind] = nl;
        memset(nl + npool[kind], 0, sizeof(List) * 8);
        npool[kind] += 8;
    }
    pool[kind][l] = (List){ .used = true };
    return l;
}

static void pool_free(List *l)
{
    if (!l) return;
    for (int i = 0; i < l->n; i++) v_dec(l->v[i]);
    free(l->v);
    *l = (List){0};
}

static List *list_get(Value id) { return pool_get(P_LIST, id); }
static int list_new(void) { return pool_new(P_LIST); }

static void list_add(List *l, Value v)
{
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 8;
        Value *nv = realloc(l->v, sizeof(Value) * (size_t)cap);
        if (!nv) { v_dec(v); return; }
        l->v = nv;
        l->cap = cap;
    }
    l->v[l->n++] = v;
}

/* ------------------------------------------------------------------ JSON */

typedef struct { const char *p, *end; } Json;

static void js_ws(Json *j)
{
    while (j->p < j->end && (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r'))
        j->p++;
}

static void utf8_put(char **o, unsigned c)
{
    char *q = *o;
    if (c < 0x80) *q++ = (char)c;
    else if (c < 0x800) { *q++ = (char)(0xC0 | c >> 6); *q++ = (char)(0x80 | (c & 63)); }
    else {
        *q++ = (char)(0xE0 | c >> 12);
        *q++ = (char)(0x80 | (c >> 6 & 63));
        *q++ = (char)(0x80 | (c & 63));
    }
    *o = q;
}

static Value js_string(Json *j)
{
    j->p++;                                       /* the opening quote */
    char *buf = malloc((size_t)(j->end - j->p) + 1), *o = buf;
    if (!buf) return v_str("");
    while (j->p < j->end && *j->p != '"') {
        char c = *j->p++;
        if (c != '\\' || j->p >= j->end) { *o++ = c; continue; }
        c = *j->p++;
        switch (c) {
        case 'n': *o++ = '\n'; break;
        case 't': *o++ = '\t'; break;
        case 'r': *o++ = '\r'; break;
        case 'b': *o++ = '\b'; break;
        case 'f': *o++ = '\f'; break;
        case 'u': {
            unsigned u = 0;
            for (int k = 0; k < 4 && j->p < j->end; k++) {
                char h = *j->p++;
                u = u * 16 + (unsigned)(h >= 'a' ? h - 'a' + 10 : h >= 'A' ? h - 'A' + 10 : h - '0');
            }
            utf8_put(&o, u);
            break;
        }
        default: *o++ = c;                        /* \" \\ \/ */
        }
    }
    if (j->p < j->end) j->p++;                    /* the closing quote */
    Value v = v_strn(buf, (int)(o - buf));
    free(buf);
    return v;
}

static Value js_value(Json *j, int depth);

static bool js_nested;                           /* the text being decoded holds an object or array */
static int js_last = -1;                         /* the last large flat map decoded (json_decode) */

/* a key the last large flat map has too, its string shared: a game's texts
   in another language have the same keys (Spelunky's are the English text
   itself), mostly in the same order */
static Value js_share_key(Value k, int at)
{
    Map *o = js_last >= 0 && js_last < nmaps && maps[js_last].used ? &maps[js_last] : NULL;
    if (!o || vt(k) != V_STR) return k;
    int i = at < o->n && key_eq(k, key_hash(k), &o->p[at]) ? at : map_find(o, k);
    if (i < 0 || o->p[i].k.u == k.u) return k;
    v_dec(k);
    v_inc(o->p[i].k);
    return o->p[i].k;
}

static Value js_object(Json *j, int depth)
{
    if (depth) js_nested = true;
    int id = map_new();
    j->p++;
    for (;;) {
        js_ws(j);
        if (j->p >= j->end) break;
        if (*j->p == '}') { j->p++; break; }
        if (*j->p == ',') { j->p++; continue; }
        if (*j->p != '"') { j->p++; continue; }   /* malformed: skip */
        Value k = js_string(j);
        if (depth == 0 && id >= 0) k = js_share_key(k, maps[id].n);
        js_ws(j);
        if (j->p < j->end && *j->p == ':') j->p++;
        Value v = js_value(j, depth + 1);
        if (id >= 0) map_set(&maps[id], k, v);   /* maps may move: index again */
        else { v_dec(k); v_dec(v); }
    }
    return v_real(id);
}

static Value js_array(Json *j, int depth)
{
    js_nested = true;
    int id = list_new();
    j->p++;
    for (;;) {
        js_ws(j);
        if (j->p >= j->end) break;
        if (*j->p == ']') { j->p++; break; }
        if (*j->p == ',') { j->p++; continue; }
        Value v = js_value(j, depth + 1);
        if (id >= 0) list_add(&pool[P_LIST][id], v); else v_dec(v);
    }
    return v_real(id);
}

static Value js_value(Json *j, int depth)
{
    js_ws(j);
    if (j->p >= j->end || depth > 32) return v_undef();
    char c = *j->p;
    if (c == '{') return js_object(j, depth);
    if (c == '[') return js_array(j, depth);
    if (c == '"') return js_string(j);
    if (!strncmp(j->p, "true", 4)) { j->p += 4; return v_real(1); }
    if (!strncmp(j->p, "false", 5)) { j->p += 5; return v_real(0); }
    if (!strncmp(j->p, "null", 4)) { j->p += 4; return v_undef(); }
    char num[64];
    int n = 0;
    while (j->p < j->end && n < 63 && strchr("+-0123456789.eE", *j->p)) num[n++] = *j->p++;
    if (!n) { j->p++; return v_undef(); }
    num[n] = 0;
    return v_real(strtod(num, NULL));
}

/* ------------------------------------------------------------------ files */

static const char *rel_path(const char *path);

/* A path as the game names it, relative to working_directory: the prefix
   and any "./" dropped. Included files and saves are both named this way. */
const char *files_rel(const char *path) { return rel_path(path); }

/* Windows' separators too: Reverse Bros opens working_directory + "\" +
   "1_A.lv", and "\1_A.lv" matched no included file -- its levels were
   empty. A backslash is a slash, doubled slashes one, and after the
   working directory a leading one goes. The result lasts until the
   fourth call after it. */
static const char *rel_path(const char *path)
{
    static char buf[4][512];
    static int next;
    size_t n = strlen(R->work_dir);
    bool in_work = n && !strncmp(path, R->work_dir, n);
    if (in_work) path += n;
    if (!strchr(path, '\\') && !strstr(path, "//") && !(in_work && path[0] == '/')) {
        while (path[0] == '.' && path[1] == '/') path += 2;
        return path;
    }
    char *o = buf[next++ & 3];
    size_t k = 0;
    for (const char *p = path; *p && k + 1 < sizeof buf[0]; p++) {
        char c = *p == '\\' ? '/' : *p;
        if (c == '/' && ((k && o[k - 1] == '/') || (!k && in_work))) continue;
        o[k++] = c;
    }
    o[k] = 0;
    while (o[0] == '.' && o[1] == '/') o += 2;
    return o;
}

static bool save_path(const char *path, char *out, size_t cap)
{
    if (!R->save_dir[0]) return false;
    return (size_t)snprintf(out, cap, "%s/%s", R->save_dir, rel_path(path)) < cap;
}

static uint8_t *disk_read(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *buf = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        long n = ftell(f);
        if (n >= 0 && fseek(f, 0, SEEK_SET) == 0 && (buf = malloc((size_t)n + 1))) {
            if (fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
            else { buf[n] = 0; *size = (size_t)n; }
        }
    }
    fclose(f);
    return buf;
}

/* A file the game reads: what it saved first, then the pack's included
   files, then the path itself (a data.win's directory on the PC). The copy
   is the caller's, NUL-ended. */
uint8_t *files_read(const char *path, size_t *size)
{
    char sp[512];
    uint8_t *b;
    if (save_path(path, sp, sizeof sp) && (b = disk_read(sp, size))) return b;
    uint32_t n;
    int kind;
    const uint8_t *in = game_incl(R->g, rel_path(path), &kind, &n);
    if (in && kind == INCL_RAW) {
        if (!(b = malloc((size_t)n + 1))) return NULL;
        memcpy(b, in, n);
        b[n] = 0;
        *size = n;
        return b;
    }
    if (path[0] == '/') return disk_read(path, size);
    char gp[512];                              /* beside the data file */
    if ((size_t)snprintf(gp, sizeof gp, "%s%s", R->work_dir, rel_path(path)) >= sizeof gp)
        return NULL;
    return disk_read(gp, size);
}

bool files_exist(const char *path)
{
    int kind;
    uint32_t n;
    if (game_incl(R->g, rel_path(path), &kind, &n)) return true;
    size_t sz;
    uint8_t *b = files_read(path, &sz);
    free(b);
    return b != NULL;
}

/* into the save directory, its subdirectories made; false when there is
   none (the write is dropped) or it fails */
static bool files_write(const char *path, const void *data, size_t n)
{
    char sp[512];
    if (!save_path(path, sp, sizeof sp)) return false;
    for (char *q = sp + strlen(R->save_dir) + 1; (q = strchr(q, '/')); q++) {
        *q = 0;
        gmr_mkdir(sp);
        *q = '/';
    }
    FILE *f = fopen(sp, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, n, f) == n;
    return fclose(f) == 0 && ok;
}

static void files_delete(const char *path)
{
    char sp[512];
    if (save_path(path, sp, sizeof sp)) remove(sp);
}

/* text files: a reader holds the whole file, a writer collects what is
   written and saves it on close */
#define TFILES 16
static struct { bool used, write; uint8_t *buf; size_t len, pos, cap; char *path; } tf[TFILES];

static int tf_open(const char *path, bool write, bool append)
{
    int k = 0;
    while (k < TFILES && tf[k].used) k++;
    if (k == TFILES) return -1;
    size_t n = 0;
    uint8_t *b = NULL;
    if ((!write || append) && !(b = files_read(path, &n)) && !write) return -1;
    tf[k].used = true; tf[k].write = write; tf[k].buf = b; tf[k].len = n; tf[k].pos = 0;
    tf[k].cap = b ? n : 0;
    tf[k].path = write ? strdup(path) : NULL;
    return k;
}

static void tf_put(int k, const char *s, size_t n)
{
    if (tf[k].len + n > tf[k].cap) {
        size_t cap = (tf[k].len + n) * 2 + 64;
        uint8_t *nb = realloc(tf[k].buf, cap);
        if (!nb) return;
        tf[k].buf = nb;
        tf[k].cap = cap;
    }
    memcpy(tf[k].buf + tf[k].len, s, n);
    tf[k].len += n;
}

static int tf_id(Value v, bool write)
{
    int k = (int)v_num(v);
    return k >= 0 && k < TFILES && tf[k].used && tf[k].write == write ? k : -1;
}

/* -------------------------------------------------------------------- ini */

/* Every ini file opened is kept for the session, read once (save, pack,
   disk) and written back to the save directory when closed changed.
   Values are kept as text: [section] key="value" as GameMaker writes. */
typedef struct { char *sec, *key, *val; } IniKey;
typedef struct { char *name; IniKey *k; int n, cap; bool dirty; } IniFile;
static IniFile *inis, *ini_cur;
static int ninis;

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return s;
}

static void ini_set(IniFile *f, const char *sec, const char *key, const char *val)
{
    for (int i = 0; i < f->n; i++)
        if (!strcmp(f->k[i].sec, sec) && !strcmp(f->k[i].key, key)) {
            free(f->k[i].val);
            f->k[i].val = strdup(val);
            return;
        }
    if (f->n == f->cap) {
        int cap = f->cap ? f->cap * 2 : 16;
        IniKey *nk = realloc(f->k, sizeof(IniKey) * (size_t)cap);
        if (!nk) return;
        f->k = nk;
        f->cap = cap;
    }
    f->k[f->n++] = (IniKey){ strdup(sec), strdup(key), strdup(val) };
}

static const char *ini_get(const char *sec, const char *key)
{
    if (!ini_cur) return NULL;
    for (int i = 0; i < ini_cur->n; i++)
        if (!strcmp(ini_cur->k[i].sec, sec) && !strcmp(ini_cur->k[i].key, key))
            return ini_cur->k[i].val;
    return NULL;
}

static IniFile *ini_load(const char *path)
{
    const char *name = rel_path(path);
    for (int i = 0; i < ninis; i++) if (!strcmp(inis[i].name, name)) return &inis[i];
    IniFile *ni = realloc(inis, sizeof(IniFile) * (size_t)(ninis + 1));
    if (!ni) return NULL;
    inis = ni;
    IniFile *f = &inis[ninis++];
    *f = (IniFile){ .name = strdup(name) };
    size_t n;
    char *b = (char *)files_read(path, &n), sec[128] = "";
    for (char *line = b, *next; line && *line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        char *l = trim(line);
        if (*l == '[') {
            char *e = strchr(l, ']');
            if (e) { *e = 0; snprintf(sec, sizeof sec, "%s", trim(l + 1)); }
            continue;
        }
        char *eq = strchr(l, '=');
        if (!eq || *l == ';' || *l == '#') continue;
        *eq = 0;
        char *v = trim(eq + 1);
        size_t vl = strlen(v);
        if (vl >= 2 && v[0] == '"' && v[vl - 1] == '"') { v[vl - 1] = 0; v++; }
        ini_set(f, sec, trim(l), v);
    }
    free(b);
    f->dirty = false;
    return f;
}

static void ini_save(IniFile *f)
{
    size_t cap = 256, n = 0;
    char *o = malloc(cap);
    if (!o) return;
    for (int pass = 0; pass < f->n; pass++) {          /* sections in first-seen order */
        const char *sec = f->k[pass].sec;
        bool seen = false;
        for (int i = 0; i < pass && !seen; i++) seen = !strcmp(f->k[i].sec, sec);
        if (seen) continue;
        for (int i = -1; i < f->n; i++) {
            if (i >= 0 && strcmp(f->k[i].sec, sec)) continue;
            size_t need = strlen(sec) + (i >= 0 ? strlen(f->k[i].key) + strlen(f->k[i].val) : 0) + 16;
            if (n + need > cap) {
                char *no = realloc(o, cap = (n + need) * 2);
                if (!no) { free(o); return; }
                o = no;
            }
            n += (size_t)(i < 0 ? sprintf(o + n, "[%s]\r\n", sec)
                                : sprintf(o + n, "%s=\"%s\"\r\n", f->k[i].key, f->k[i].val));
        }
    }
    files_write(f->name, o, n);
    free(o);
    f->dirty = false;
}

/* ------------------------------------------------------------- functions */

#define A(k) (k < argc ? argv[k] : v_real(0))
#define N(k) v_num(A(k))
#define FN(name) static Value f_##name(Inst *self, Inst *other, int argc, Value *argv)
#define UNUSED (void)self; (void)other; (void)argc; (void)argv

FN(ds_map_create) { UNUSED; return v_real(map_new()); }
FN(ds_map_destroy)
{
    UNUSED;
    Map *m = map_get(A(0));
    if (m && m->share > 0) { m->share--; return v_real(0); }   /* another owner keeps it */
    if (m) { map_clear(m); free(m->p); *m = (Map){0}; }
    return v_real(0);
}
FN(ds_map_clear) { UNUSED; Map *m = map_get(A(0)); if (m) map_clear(m); return v_real(0); }
FN(ds_map_exists) { UNUSED; Map *m = map_get(A(0)); return v_real(m && map_find(m, A(1)) >= 0); }
FN(ds_map_size) { UNUSED; Map *m = map_get(A(0)); return v_real(m ? m->n : 0); }
FN(ds_map_find_value)
{
    UNUSED;
    Map *m = map_get(A(0));
    int i = m ? map_find(m, A(1)) : -1;
    if (i < 0) return v_undef();
    v_inc(m->p[i].v);
    return m->p[i].v;
}
/* ds_map_add leaves an existing key alone; replace and set overwrite */
FN(ds_map_add)
{
    UNUSED;
    Map *m = map_get(A(0));
    if (!m || argc < 3 || map_find(m, argv[1]) >= 0) return v_real(0);
    v_inc(argv[1]); v_inc(argv[2]);
    map_set(m, argv[1], argv[2]);
    return v_real(1);
}
FN(ds_map_replace)
{
    UNUSED;
    Map *m = map_get(A(0));
    if (!m || argc < 3) return v_real(0);
    v_inc(argv[1]); v_inc(argv[2]);
    map_set(m, argv[1], argv[2]);
    return v_real(1);
}
FN(ds_map_delete)
{
    UNUSED;
    Map *m = map_get(A(0));
    int i = m ? map_find(m, A(1)) : -1;
    if (i < 0) return v_real(0);
    m->jlen = 0;
    v_dec(m->p[i].k); v_dec(m->p[i].v);
    memmove(&m->p[i], &m->p[i + 1], sizeof(Pair) * (size_t)(m->n - i - 1));
    m->n--;
    return v_real(0);
}
static Value pair_key(const Map *m, int i)
{
    if (i < 0 || i >= m->n) return v_undef();
    v_inc(m->p[i].k);
    return m->p[i].k;
}
FN(ds_map_find_first) { UNUSED; Map *m = map_get(A(0)); return m ? pair_key(m, 0) : v_undef(); }
FN(ds_map_find_next)
{
    UNUSED;
    Map *m = map_get(A(0));
    int i = m ? map_find(m, A(1)) : -1;
    return i < 0 ? v_undef() : pair_key(m, i + 1);
}

FN(ds_list_create) { UNUSED; return v_real(list_new()); }
FN(ds_list_destroy) { UNUSED; pool_free(list_get(A(0))); return v_real(0); }
FN(ds_list_size) { UNUSED; List *l = list_get(A(0)); return v_real(l ? l->n : 0); }
FN(ds_list_add)
{
    UNUSED;
    List *l = list_get(A(0));
    for (int k = 1; l && k < argc; k++) { v_inc(argv[k]); list_add(l, argv[k]); }
    return v_real(0);
}
FN(ds_list_find_value)
{
    UNUSED;
    List *l = list_get(A(0));
    int i = (int)N(1);
    if (!l || i < 0 || i >= l->n) return v_undef();
    v_inc(l->v[i]);
    return l->v[i];
}

/* the same value: strings by their bytes, anything else as a number */
static bool same_val(Value a, Value b)
{
    if (vt(a) == V_STR || vt(b) == V_STR)
        return vt(a) == V_STR && vt(b) == V_STR && vs(a)->len == vs(b)->len &&
               !memcmp(vs(a)->s, vs(b)->s, (size_t)vs(a)->len);
    return v_num(a) == v_num(b);
}
FN(ds_list_clear)
{
    UNUSED;
    List *l = list_get(A(0));
    if (l) { for (int i = 0; i < l->n; i++) v_dec(l->v[i]); l->n = 0; }
    return v_real(0);
}
FN(ds_list_empty) { UNUSED; List *l = list_get(A(0)); return v_real(!l || l->n == 0); }
FN(ds_list_find_index)
{
    UNUSED;
    List *l = list_get(A(0));
    for (int i = 0; l && i < l->n; i++) if (same_val(l->v[i], A(1))) return v_real(i);
    return v_real(-1);
}
/* ds_list_replace(id, pos, val) changes an existing entry; ds_list_set
   (the [| ] accessor) grows the list with zeros up to it */
FN(ds_list_replace)
{
    UNUSED;
    List *l = list_get(A(0));
    int i = (int)N(1);
    if (!l || i < 0 || i >= l->n || argc < 3) return v_real(0);
    v_inc(argv[2]);
    v_dec(l->v[i]);
    l->v[i] = argv[2];
    return v_real(0);
}
FN(ds_list_set)
{
    UNUSED;
    List *l = list_get(A(0));
    int i = (int)N(1);
    if (!l || i < 0 || argc < 3) return v_real(0);
    while (l->n <= i) { int n = l->n; list_add(l, v_real(0)); if (l->n == n) return v_real(0); }
    v_inc(argv[2]);
    v_dec(l->v[i]);
    l->v[i] = argv[2];
    return v_real(0);
}
FN(ds_list_delete)
{
    UNUSED;
    List *l = list_get(A(0));
    int i = (int)N(1);
    if (!l || i < 0 || i >= l->n) return v_real(0);
    v_dec(l->v[i]);
    memmove(&l->v[i], &l->v[i + 1], sizeof(Value) * (size_t)(l->n - i - 1));
    l->n--;
    return v_real(0);
}
FN(ds_list_insert)
{
    UNUSED;
    List *l = list_get(A(0));
    int i = (int)N(1);
    if (!l || i < 0 || i > l->n || argc < 3) return v_real(0);
    int n = l->n;
    v_inc(argv[2]);
    list_add(l, argv[2]);
    if (l->n == n) return v_real(0);
    memmove(&l->v[i + 1], &l->v[i], sizeof(Value) * (size_t)(n - i));
    l->v[i] = argv[2];
    return v_real(0);
}
FN(ds_list_shuffle)
{
    UNUSED;
    List *l = list_get(A(0));
    for (int i = l ? l->n - 1 : 0; i > 0; i--) {
        int j = (int)gm_random(i + 1);
        if (j > i) j = i;
        Value t = l->v[i]; l->v[i] = l->v[j]; l->v[j] = t;
    }
    return v_real(0);
}
/* ds_list_write: the save format is the runner's own, not GameMaker's
   hex dump -- nothing reads it back but ds_list_read here, and no game
   tried has needed that */
FN(ds_list_write) { UNUSED; return v_str(""); }

FN(minus_one_ds) { UNUSED; return v_real(-1); }

/* stacks (last in, first out) and queues (first in, first out) */
FN(ds_stack_create) { UNUSED; return v_real(pool_new(P_STACK)); }
FN(ds_queue_create) { UNUSED; return v_real(pool_new(P_QUEUE)); }
FN(ds_stack_destroy) { UNUSED; pool_free(pool_get(P_STACK, A(0))); return v_real(0); }
FN(ds_queue_destroy) { UNUSED; pool_free(pool_get(P_QUEUE, A(0))); return v_real(0); }
static Value pool_clear(int kind, Value id)
{
    List *l = pool_get(kind, id);
    if (l) { for (int i = 0; i < l->n; i++) v_dec(l->v[i]); l->n = 0; }
    return v_real(0);
}
FN(ds_stack_clear) { UNUSED; return pool_clear(P_STACK, A(0)); }
FN(ds_queue_clear) { UNUSED; return pool_clear(P_QUEUE, A(0)); }
FN(ds_stack_size) { UNUSED; List *l = pool_get(P_STACK, A(0)); return v_real(l ? l->n : 0); }
FN(ds_queue_size) { UNUSED; List *l = pool_get(P_QUEUE, A(0)); return v_real(l ? l->n : 0); }
FN(ds_stack_empty) { UNUSED; List *l = pool_get(P_STACK, A(0)); return v_real(!l || l->n == 0); }
FN(ds_queue_empty) { UNUSED; List *l = pool_get(P_QUEUE, A(0)); return v_real(!l || l->n == 0); }
FN(ds_stack_push)
{
    UNUSED;
    List *l = pool_get(P_STACK, A(0));
    for (int k = 1; l && k < argc; k++) { v_inc(argv[k]); list_add(l, argv[k]); }
    return v_real(0);
}
FN(ds_queue_enqueue)
{
    UNUSED;
    List *l = pool_get(P_QUEUE, A(0));
    for (int k = 1; l && k < argc; k++) { v_inc(argv[k]); list_add(l, argv[k]); }
    return v_real(0);
}
FN(ds_stack_pop)
{
    UNUSED;
    List *l = pool_get(P_STACK, A(0));
    if (!l || l->n == 0) return v_undef();
    return l->v[--l->n];                          /* the stack's reference, handed over */
}
FN(ds_stack_top)
{
    UNUSED;
    List *l = pool_get(P_STACK, A(0));
    if (!l || l->n == 0) return v_undef();
    v_inc(l->v[l->n - 1]);
    return l->v[l->n - 1];
}
FN(ds_queue_dequeue)
{
    UNUSED;
    List *l = pool_get(P_QUEUE, A(0));
    if (!l || l->n == 0) return v_undef();
    Value v = l->v[0];
    memmove(&l->v[0], &l->v[1], sizeof(Value) * (size_t)(l->n - 1));
    l->n--;
    return v;
}
FN(ds_queue_head)
{
    UNUSED;
    List *l = pool_get(P_QUEUE, A(0));
    if (!l || l->n == 0) return v_undef();
    v_inc(l->v[0]);
    return l->v[0];
}
FN(ds_queue_tail)
{
    UNUSED;
    List *l = pool_get(P_QUEUE, A(0));
    if (!l || l->n == 0) return v_undef();
    v_inc(l->v[l->n - 1]);
    return l->v[l->n - 1];
}

/* grids: w x h values, column-major as GameMaker indexes them (x, y) */
typedef struct { bool used; int w, h; Value *v; } Grid;
static Grid *grids;
static int ngrids;
static Grid *grid_get(Value id)
{
    int k = (int)v_num(id);
    return k >= 0 && k < ngrids && grids[k].used ? &grids[k] : NULL;
}
static Value *grid_cell(Value id, Value x, Value y)
{
    Grid *g = grid_get(id);
    int i = (int)v_num(x), j = (int)v_num(y);
    return g && i >= 0 && j >= 0 && i < g->w && j < g->h ? &g->v[(size_t)j * g->w + i] : NULL;
}
FN(ds_grid_create)
{
    UNUSED;
    int w = (int)N(0), h = (int)N(1), k = 0;
    if (w < 0 || h < 0 || (long)w * h > 1 << 20) return v_real(-1);
    while (k < ngrids && grids[k].used) k++;
    if (k == ngrids) {
        Grid *ng = realloc(grids, sizeof(Grid) * (size_t)(ngrids + 4));
        if (!ng) return v_real(-1);
        grids = ng;
        memset(grids + ngrids, 0, sizeof(Grid) * 4);
        ngrids += 4;
    }
    Value *v = calloc((size_t)w * h + 1, sizeof(Value));
    if (!v) return v_real(-1);
    for (long n = 0; n < (long)w * h; n++) v[n] = v_real(0);
    grids[k] = (Grid){ true, w, h, v };
    return v_real(k);
}
static void grid_free(Grid *g)
{
    for (long n = 0; n < (long)g->w * g->h; n++) v_dec(g->v[n]);
    free(g->v);
    *g = (Grid){0};
}
FN(ds_grid_destroy) { UNUSED; Grid *g = grid_get(A(0)); if (g) grid_free(g); return v_real(0); }
FN(ds_grid_width) { UNUSED; Grid *g = grid_get(A(0)); return v_real(g ? g->w : 0); }
FN(ds_grid_height) { UNUSED; Grid *g = grid_get(A(0)); return v_real(g ? g->h : 0); }
FN(ds_grid_get)
{
    UNUSED;
    Value *c = grid_cell(A(0), A(1), A(2));
    if (!c) return v_undef();
    v_inc(*c);
    return *c;
}
FN(ds_grid_set)
{
    UNUSED;
    Value *c = grid_cell(A(0), A(1), A(2));
    if (c && argc > 3) { v_inc(argv[3]); v_dec(*c); *c = argv[3]; }
    return v_real(0);
}
FN(ds_grid_add)
{
    UNUSED;
    Value *c = grid_cell(A(0), A(1), A(2));
    if (c && vt(*c) != V_STR) *c = v_real(v_num(*c) + N(3));
    return v_real(0);
}
FN(ds_grid_clear)
{
    UNUSED;
    Grid *g = grid_get(A(0));
    for (long n = 0; g && n < (long)g->w * g->h; n++) { v_inc(A(1)); v_dec(g->v[n]); g->v[n] = A(1); }
    return v_real(0);
}
FN(ds_grid_set_region)
{
    UNUSED;
    Grid *g = grid_get(A(0));
    if (!g) return v_real(0);
    int x1 = (int)fmin(N(1), N(3)), x2 = (int)fmax(N(1), N(3));
    int y1 = (int)fmin(N(2), N(4)), y2 = (int)fmax(N(2), N(4));
    for (int j = y1 < 0 ? 0 : y1; j <= y2 && j < g->h; j++)
        for (int i = x1 < 0 ? 0 : x1; i <= x2 && i < g->w; i++) {
            Value *c = &g->v[(size_t)j * g->w + i];
            v_inc(A(5)); v_dec(*c); *c = A(5);
        }
    return v_real(0);
}
FN(ds_grid_resize)
{
    UNUSED;
    Grid *g = grid_get(A(0));
    int w = (int)N(1), h = (int)N(2);
    if (!g || w < 0 || h < 0 || (long)w * h > 1 << 20) return v_real(0);
    Value *v = calloc((size_t)w * h + 1, sizeof(Value));
    if (!v) return v_real(0);
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            Value *o = i < g->w && j < g->h ? &g->v[(size_t)j * g->w + i] : NULL;
            v[(size_t)j * w + i] = o ? *o : v_real(0);
            if (o) *o = v_real(0);
        }
    for (long n = 0; n < (long)g->w * g->h; n++) v_dec(g->v[n]);
    free(g->v);
    g->v = v; g->w = w; g->h = h;
    return v_real(0);
}

/* A large flat JSON object (a game's texts, read again at every change of
   language: Spelunky never destroys the old ones) decoded again while its
   map is unchanged is that map, not a copy -- 35-45 KB a language on a
   console with a few hundred. Its owners count: ds_map_destroy frees it
   when the last lets go. Smaller or nested ones are decoded anew. */
#define JSON_SHARE_MIN 2048
/* Buffers: bytes with a position, as GameMaker's (little-endian). Kinds:
   fixed 0 (writes past the end are dropped), grow 1 (the buffer grows),
   wrap 2 (positions wrap), fast 3 (as fixed). A value is aligned to the
   buffer's alignment, or to its own size when that is smaller. Types:
   u8 1, s8 2, u16 3, s16 4, u32 5, s32 6, f16 7, f32 8, f64 9, bool 10,
   string 11 (0-terminated), u64 12, text 13 (no terminator). */
typedef struct { bool used; uint8_t *d; int size, pos, kind, align; } Buf;
static Buf *bufs;
static int nbufs;
static Buf *buf_get(Value id)
{
    int k = (int)v_num(id);
    return k >= 0 && k < nbufs && bufs[k].used ? &bufs[k] : NULL;
}
static int buf_tsize(int t)
{
    switch (t) {
    case 1: case 2: case 10: return 1;
    case 3: case 4: case 7: return 2;
    case 5: case 6: case 8: return 4;
    case 9: case 12: return 8;
    default: return 0;
    }
}
static bool buf_room(Buf *b, int end)
{
    if (end <= b->size) return true;
    if (b->kind != 1) return false;
    int ns = b->size ? b->size : 16;
    while (ns < end) ns *= 2;
    uint8_t *nd = realloc(b->d, (size_t)ns);
    if (!nd) return false;
    memset(nd + b->size, 0, (size_t)(ns - b->size));
    b->d = nd;
    b->size = ns;
    return true;
}
static int buf_align(const Buf *b, int pos, int ts)
{
    int a = b->align < ts ? b->align : ts;
    return a > 1 ? (pos + a - 1) / a * a : pos;
}
static void buf_put(Buf *b, int pos, int t, Value v, int *len)
{
    *len = 0;
    if (t == 11 || t == 13) {
        Value s = v_tostring(v);
        int n = (int)strlen(v_cstr(s)) + (t == 11);
        if (b->kind == 2 && b->size > 0) {
            for (int k = 0; k < n; k++) b->d[(pos + k) % b->size] = (uint8_t)v_cstr(s)[k];
            *len = n;
        } else if (buf_room(b, pos + n)) {
            memcpy(b->d + pos, v_cstr(s), (size_t)n);
            *len = n;
        }
        v_dec(s);
        return;
    }
    int ts = buf_tsize(t);
    if (!ts) return;
    double x = v_num(v);
    uint8_t w[8];
    switch (t) {
    case 1: case 2: case 10: w[0] = (uint8_t)(int64_t)x; break;
    case 3: case 4: { uint16_t u = (uint16_t)(int64_t)x; memcpy(w, &u, 2); break; }
    case 5: case 6: { uint32_t u = (uint32_t)(int64_t)x; memcpy(w, &u, 4); break; }
    case 7: { uint16_t u = 0; memcpy(w, &u, 2); break; }      /* f16: not modelled */
    case 8: { float f = (float)x; memcpy(w, &f, 4); break; }
    case 9: memcpy(w, &x, 8); break;
    case 12: { uint64_t u = (uint64_t)(int64_t)x; memcpy(w, &u, 8); break; }
    }
    if (b->kind == 2 && b->size > 0) {
        for (int k = 0; k < ts; k++) b->d[(pos + k) % b->size] = w[k];
        *len = ts;
    } else if (buf_room(b, pos + ts)) {
        memcpy(b->d + pos, w, (size_t)ts);
        *len = ts;
    }
}
static Value buf_get_at(Buf *b, int pos, int t, int *len)
{
    *len = 0;
    if (t == 11 || t == 13) {
        int e = pos;
        while (e < b->size && b->d[e]) e++;
        if (pos > b->size) return v_str("");
        *len = e - pos + (t == 11 && e < b->size);
        return v_strn((const char *)b->d + pos, e - pos);
    }
    int ts = buf_tsize(t);
    if (!ts || pos < 0 || pos + ts > b->size) return v_real(0);
    *len = ts;
    const uint8_t *p = b->d + pos;
    switch (t) {
    case 1: case 10: return v_real(p[0]);
    case 2: return v_real((int8_t)p[0]);
    case 3: { uint16_t u; memcpy(&u, p, 2); return v_real(u); }
    case 4: { int16_t u; memcpy(&u, p, 2); return v_real(u); }
    case 5: { uint32_t u; memcpy(&u, p, 4); return v_real(u); }
    case 6: { int32_t u; memcpy(&u, p, 4); return v_real(u); }
    case 8: { float f; memcpy(&f, p, 4); return v_real(f); }
    case 9: { double d; memcpy(&d, p, 8); return v_real(d); }
    case 12: { uint64_t u; memcpy(&u, p, 8); return v_real((double)u); }
    default: return v_real(0);
    }
}
FN(buffer_create)
{
    UNUSED;
    int size = (int)N(0), k = 0;
    if (size < 0 || size > 1 << 22) return v_real(-1);
    while (k < nbufs && bufs[k].used) k++;
    if (k == nbufs) {
        Buf *nb = realloc(bufs, sizeof(Buf) * (size_t)(nbufs + 4));
        if (!nb) return v_real(-1);
        bufs = nb;
        memset(bufs + nbufs, 0, sizeof(Buf) * 4);
        nbufs += 4;
    }
    uint8_t *d = calloc((size_t)(size ? size : 1), 1);
    if (!d) return v_real(-1);
    int a = (int)N(2);
    bufs[k] = (Buf){ true, d, size, 0, (int)N(1), a < 1 ? 1 : a };
    return v_real(k);
}
FN(buffer_delete) { UNUSED; Buf *b = buf_get(A(0)); if (b) { free(b->d); *b = (Buf){0}; } return v_real(0); }
FN(buffer_exists) { UNUSED; return v_real(buf_get(A(0)) != NULL); }
FN(buffer_get_size) { UNUSED; Buf *b = buf_get(A(0)); return v_real(b ? b->size : 0); }
FN(buffer_get_type) { UNUSED; Buf *b = buf_get(A(0)); return v_real(b ? b->kind : 0); }
FN(buffer_get_alignment) { UNUSED; Buf *b = buf_get(A(0)); return v_real(b ? b->align : 1); }
FN(buffer_tell) { UNUSED; Buf *b = buf_get(A(0)); return v_real(b ? b->pos : 0); }
FN(buffer_sizeof) { UNUSED; return v_real(buf_tsize((int)N(0))); }
/* buffer_seek(id, base, offset): base start 0, relative 1, end 2 */
FN(buffer_seek)
{
    UNUSED;
    Buf *b = buf_get(A(0));
    if (!b) return v_real(0);
    int base = (int)N(1), off = (int)N(2);
    int p = base == 1 ? b->pos + off : base == 2 ? b->size + off : off;
    if (b->kind == 2 && b->size > 0) p = ((p % b->size) + b->size) % b->size;
    b->pos = p < 0 ? 0 : p;
    return v_real(0);
}
FN(buffer_resize)
{
    UNUSED;
    Buf *b = buf_get(A(0));
    int ns = (int)N(1);
    if (!b || ns < 0 || ns > 1 << 22) return v_real(0);
    uint8_t *nd = realloc(b->d, (size_t)(ns ? ns : 1));
    if (!nd) return v_real(0);
    if (ns > b->size) memset(nd + b->size, 0, (size_t)(ns - b->size));
    b->d = nd;
    b->size = ns;
    if (b->pos > ns) b->pos = ns;
    return v_real(0);
}
FN(buffer_write)
{
    UNUSED;
    Buf *b = buf_get(A(0));
    if (!b) return v_real(-1);
    int t = (int)N(1), len, ts = buf_tsize(t);
    int pos = ts ? buf_align(b, b->pos, ts) : b->pos;
    buf_put(b, pos, t, A(2), &len);
    if (!len) return v_real(-1);
    b->pos = pos + len;
    if (b->kind == 2 && b->size > 0) b->pos %= b->size;
    return v_real(0);
}
FN(buffer_read)
{
    UNUSED;
    Buf *b = buf_get(A(0));
    if (!b) return v_real(0);
    int t = (int)N(1), len, ts = buf_tsize(t);
    int pos = ts ? buf_align(b, b->pos, ts) : b->pos;
    Value r = buf_get_at(b, pos, t, &len);
    b->pos = pos + len;
    return r;
}
FN(buffer_peek) { UNUSED; Buf *b = buf_get(A(0)); int len; return b ? buf_get_at(b, (int)N(1), (int)N(2), &len) : v_real(0); }
FN(buffer_poke) { UNUSED; Buf *b = buf_get(A(0)); int len; if (b) buf_put(b, (int)N(1), (int)N(2), A(3), &len); return v_real(0); }
/* buffer_fill(id, offset, type, value, size) */
FN(buffer_fill)
{
    UNUSED;
    Buf *b = buf_get(A(0));
    if (!b) return v_real(0);
    int off = (int)N(1), t = (int)N(2), size = (int)N(4), len = 0;
    for (int p = off; p < off + size && p < b->size; p += len) {
        buf_put(b, p, t, A(3), &len);
        if (!len) break;
    }
    return v_real(0);
}
/* buffer_copy(src, src_offset, size, dest, dest_offset) */
FN(buffer_copy)
{
    UNUSED;
    Buf *a = buf_get(A(0)), *b = buf_get(A(3));
    int so = (int)N(1), n = (int)N(2), d = (int)N(4);
    if (!a || !b || so < 0 || d < 0 || n <= 0) return v_real(0);
    if (so + n > a->size) n = a->size - so;
    if (n <= 0 || !buf_room(b, d + n)) {
        if (b && b->kind != 1 && d < b->size) n = b->size - d; else return v_real(0);
    }
    memmove(b->d + d, a->d + so, (size_t)n);
    return v_real(0);
}
FN(buffer_save) { UNUSED; Buf *b = buf_get(A(0)); if (b) files_write(v_cstr(A(1)), b->d, (size_t)b->size); return v_real(0); }
FN(buffer_load)
{
    UNUSED;
    size_t n;
    uint8_t *d = files_read(v_cstr(A(0)), &n);
    if (!d) return v_real(-1);
    Value args[3] = { v_real((double)n), v_real(1), v_real(1) };
    Value id = f_buffer_create(self, other, 3, args);
    Buf *b = buf_get(id);
    if (b) memcpy(b->d, d, n);
    free(d);
    return id;
}

FN(json_decode)
{
    UNUSED;
    Value s = v_tostring(A(0));
    const char *t = v_cstr(s);
    int len = (int)strlen(t);
    uint32_t h = 2166136261u;
    if (len >= JSON_SHARE_MIN) {
        for (int k = 0; k < len; k++) h = (h ^ (uint8_t)t[k]) * 16777619u;
        for (int m = 0; m < nmaps; m++)
            if (maps[m].used && maps[m].jlen == len && maps[m].jhash == h) {
                maps[m].share++;
                v_dec(s);
                return v_real(m);
            }
    }
    Json j = { t, t + len };
    js_ws(&j);
    Value r;
    js_nested = false;
    if (j.p < j.end && *j.p == '{') r = js_value(&j, 0);
    else r = v_real(-1);
    Map *m = map_get(r);
    if (m && m->n < m->cap) {                     /* no room to grow kept */
        Pair *np = realloc(m->p, sizeof(Pair) * (size_t)(m->n ? m->n : 1));
        if (np) { m->p = np; m->cap = m->n ? m->n : 1; }
    }
    if (m && len >= JSON_SHARE_MIN && !js_nested) {
        m->jlen = len;
        m->jhash = h;
        js_last = (int)v_num(r);
    }
    v_dec(s);
    return r;
}

/* a flat map as a JSON object: strings quoted, everything else a number */
FN(json_encode)
{
    UNUSED;
    Map *m = map_get(A(0));
    if (!m) return v_str("{}");
    size_t cap = 64, n = 0;
    char *o = malloc(cap);
    if (!o) return v_str("{}");
#define PUTC(c) do { if (n + 8 > cap) { char *no = realloc(o, cap *= 2); if (!no) { free(o); return v_str("{}"); } o = no; } o[n++] = (c); } while (0)
    PUTC('{');
    for (int i = 0; i < m->n; i++) {
        for (int w = 0; w < 2; w++) {
            Value v = w ? m->p[i].v : m->p[i].k;
            char num[32];
            const char *s;
            bool q = vt(v) == V_STR || w == 0;
            if (vt(v) == V_STR) s = v_cstr(v);
            else { gm_fmt_g15(num, sizeof num, v_num(v)); s = num; }
            if (q) PUTC('"');
            for (; *s; s++) { if (*s == '"' || *s == '\\') PUTC('\\'); PUTC(*s); }
            if (q) PUTC('"');
            PUTC(w ? ',' : ':');
        }
    }
    if (n > 1) n--;                               /* the last comma */
    PUTC('}');
#undef PUTC
    Value r = v_strn(o, (int)n);
    free(o);
    return r;
}

FN(file_exists) { UNUSED; return v_real(files_exist(v_cstr(A(0)))); }
FN(file_delete) { UNUSED; files_delete(v_cstr(A(0))); return v_real(1); }
FN(file_text_open_read) { UNUSED; return v_real(tf_open(v_cstr(A(0)), false, false)); }
FN(file_text_open_write) { UNUSED; return v_real(tf_open(v_cstr(A(0)), true, false)); }
FN(file_text_open_append) { UNUSED; return v_real(tf_open(v_cstr(A(0)), true, true)); }
FN(file_text_close)
{
    UNUSED;
    int k = (int)N(0);
    if (k < 0 || k >= TFILES || !tf[k].used) return v_real(0);
    if (tf[k].write) files_write(tf[k].path, tf[k].buf, tf[k].len);
    free(tf[k].buf);
    free(tf[k].path);
    tf[k] = (typeof(tf[0])){0};
    return v_real(0);
}
/* end of file; a handle that is not open reads as at its end, so a read
   loop over a missing file stops */
FN(file_text_eof) { UNUSED; int k = tf_id(A(0), false); return v_real(k < 0 || tf[k].pos >= tf[k].len); }
FN(file_text_read_string)
{
    UNUSED;
    int k = tf_id(A(0), false);
    if (k < 0) return v_str("");
    size_t a = tf[k].pos, b = a;
    while (b < tf[k].len && tf[k].buf[b] != '\n' && tf[k].buf[b] != '\r') b++;
    tf[k].pos = b;
    return v_strn((const char *)tf[k].buf + a, (int)(b - a));
}
FN(file_text_read_real)
{
    UNUSED;
    int k = tf_id(A(0), false);
    if (k < 0) return v_real(0);
    const char *p = (const char *)tf[k].buf + tf[k].pos;
    char *e;
    double d = strtod(p, &e);
    tf[k].pos += (size_t)(e - p);
    return v_real(d);
}
FN(file_text_readln)
{
    UNUSED;
    int k = tf_id(A(0), false);
    if (k < 0) return v_str("");
    size_t a = tf[k].pos, b = a;
    while (b < tf[k].len && tf[k].buf[b] != '\n') b++;
    tf[k].pos = b < tf[k].len ? b + 1 : b;
    size_t e = b > a && tf[k].buf[b - 1] == '\r' ? b - 1 : b;
    return v_strn((const char *)tf[k].buf + a, (int)(e - a));
}
FN(file_text_write_string)
{
    UNUSED;
    int k = tf_id(A(0), true);
    if (k >= 0) { Value v = v_tostring(A(1)); tf_put(k, v_cstr(v), strlen(v_cstr(v))); v_dec(v); }
    return v_real(0);
}
FN(file_text_write_real)
{
    UNUSED;
    int k = tf_id(A(0), true);
    char b[40];
    if (k >= 0) { b[0] = ' '; tf_put(k, b, 1 + (size_t)gm_fmt_fixed(b + 1, sizeof b - 1, N(1), 6)); }
    return v_real(0);
}
FN(file_text_writeln) { UNUSED; int k = tf_id(A(0), true); if (k >= 0) tf_put(k, "\r\n", 2); return v_real(0); }

FN(ini_open) { UNUSED; ini_cur = ini_load(v_cstr(A(0))); return v_real(0); }
FN(ini_close)
{
    UNUSED;
    if (ini_cur && ini_cur->dirty) ini_save(ini_cur);
    ini_cur = NULL;
    return v_str("");
}
FN(ini_read_real)
{
    UNUSED;
    const char *v = ini_get(v_cstr(A(0)), v_cstr(A(1)));
    char *e;
    double d = v ? strtod(v, &e) : 0;
    return v_real(v && e != v ? d : N(2));
}
FN(ini_read_string)
{
    UNUSED;
    const char *v = ini_get(v_cstr(A(0)), v_cstr(A(1)));
    if (v) return v_str(v);
    return v_tostring(A(2));
}
FN(ini_write_real)
{
    UNUSED;
    char b[40];
    gm_fmt_fixed(b, sizeof b, N(2), 6);
    if (ini_cur) { ini_set(ini_cur, v_cstr(A(0)), v_cstr(A(1)), b); ini_cur->dirty = true; }
    return v_real(0);
}
FN(ini_write_string)
{
    UNUSED;
    Value v = v_tostring(A(2));
    if (ini_cur) { ini_set(ini_cur, v_cstr(A(0)), v_cstr(A(1)), v_cstr(v)); ini_cur->dirty = true; }
    v_dec(v);
    return v_real(0);
}
FN(ini_key_exists) { UNUSED; return v_real(ini_get(v_cstr(A(0)), v_cstr(A(1))) != NULL); }

static const struct { const char *name; BuiltinFn fn; } table[] = {
#define E(n) { #n, f_##n }
    E(ds_map_create), E(ds_map_destroy), E(ds_map_clear), E(ds_map_exists), E(ds_map_size),
    E(ds_map_find_value), E(ds_map_add), E(ds_map_replace), E(ds_map_delete),
    E(ds_map_find_first), E(ds_map_find_next), { "ds_map_set", f_ds_map_replace },
    E(ds_list_create), E(ds_list_destroy), E(ds_list_size), E(ds_list_add),
    E(ds_list_find_value), E(ds_list_clear), E(ds_list_empty), E(ds_list_find_index),
    E(ds_list_replace), E(ds_list_set), E(ds_list_delete), E(ds_list_insert),
    E(ds_list_shuffle), E(ds_list_write),
    E(ds_stack_create), E(ds_stack_destroy), E(ds_stack_clear), E(ds_stack_size),
    E(ds_stack_empty), E(ds_stack_push), E(ds_stack_pop), E(ds_stack_top),
    E(ds_queue_create), E(ds_queue_destroy), E(ds_queue_clear), E(ds_queue_size),
    E(ds_queue_empty), E(ds_queue_enqueue), E(ds_queue_dequeue), E(ds_queue_head),
    E(ds_queue_tail),
    E(buffer_create), E(buffer_delete), E(buffer_exists), E(buffer_get_size), E(buffer_get_type),
    E(buffer_get_alignment), E(buffer_tell), E(buffer_sizeof), E(buffer_seek), E(buffer_resize),
    E(buffer_write), E(buffer_read), E(buffer_peek), E(buffer_poke), E(buffer_fill),
    E(buffer_copy), E(buffer_save), E(buffer_load),
    E(ds_grid_create), E(ds_grid_destroy), E(ds_grid_width), E(ds_grid_height), E(ds_grid_get),
    E(ds_grid_set), E(ds_grid_add), E(ds_grid_clear), E(ds_grid_set_region), E(ds_grid_resize),
    { "ds_map_secure_save", f_ds_list_write }, { "ds_map_secure_load", f_minus_one_ds },
    E(json_decode), E(json_encode),
    E(file_exists), E(file_text_open_read), E(file_text_open_write), E(file_text_close),
    E(file_text_eof), E(file_text_read_string), E(file_text_read_real), E(file_text_readln),
    E(file_delete), E(file_text_open_append), E(file_text_write_string),
    E(file_text_write_real), E(file_text_writeln),
    E(ini_open), E(ini_close), E(ini_read_real), E(ini_read_string), E(ini_write_real),
    E(ini_write_string), E(ini_key_exists),
#undef E
};

BuiltinFn ds_fn(const char *name)
{
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++)
        if (!strcmp(table[i].name, name)) return table[i].fn;
    return NULL;
}
