/* Data structures, JSON and text files: ds_map, a minimal ds_list,
   json_decode/json_encode and file_text_*.

   ds_map keeps its pairs in insertion order (find_first/find_next walk
   that order; GameMaker's own order is its hash table's and no game may
   rely on it) with each key's hash beside it, so a lookup compares hashes
   before strings. Keys and values are Values (reals or strings).

   json_decode gives a ds_map; a nested object is another map and an array
   a ds_list, each stored as its id (a real), as GameMaker does. A JSON
   number is a real, true/false 1/0, null undefined.

   Text files are read whole into memory on open: files_read() is the one
   place that touches a file system (stdio here; the console gives it its
   own). A file opened for writing takes the writes and drops them on
   close -- there is no save directory yet, and every game tested so far
   falls back to its defaults when its config is missing. Paths are taken
   as given: working_directory is the data file's directory (main.c). */
#include "gm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ maps */

typedef struct { Value k, v; uint32_t h; } Pair;
typedef struct { bool used; int n, cap; Pair *p; } Map;
typedef struct { bool used; int n, cap; Value *v; } List;

static Map *maps;
static int nmaps;
static List *lists;
static int nlists;

static uint32_t key_hash(Value k)
{
    if (k.t == V_STR) {
        uint32_t h = 2166136261u;                 /* FNV-1a */
        for (int i = 0; i < k.s->len; i++) h = (h ^ (uint8_t)k.s->s[i]) * 16777619u;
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
    if (a.t == V_STR || p->k.t == V_STR)
        return a.t == V_STR && p->k.t == V_STR && a.s->len == p->k.s->len &&
               !memcmp(a.s->s, p->k.s->s, (size_t)a.s->len);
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
    for (int i = 0; i < m->n; i++) { v_dec(m->p[i].k); v_dec(m->p[i].v); }
    m->n = 0;
}

static List *list_get(Value id)
{
    int l = (int)v_num(id);
    return l >= 0 && l < nlists && lists[l].used ? &lists[l] : NULL;
}

static int list_new(void)
{
    int l = 0;
    while (l < nlists && lists[l].used) l++;
    if (l == nlists) {
        List *nl = realloc(lists, sizeof(List) * (size_t)(nlists + 8));
        if (!nl) return -1;
        lists = nl;
        memset(lists + nlists, 0, sizeof(List) * 8);
        nlists += 8;
    }
    lists[l] = (List){ .used = true };
    return l;
}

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

static Value js_object(Json *j, int depth)
{
    int id = map_new();
    j->p++;
    for (;;) {
        js_ws(j);
        if (j->p >= j->end) break;
        if (*j->p == '}') { j->p++; break; }
        if (*j->p == ',') { j->p++; continue; }
        if (*j->p != '"') { j->p++; continue; }   /* malformed: skip */
        Value k = js_string(j);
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
    int id = list_new();
    j->p++;
    for (;;) {
        js_ws(j);
        if (j->p >= j->end) break;
        if (*j->p == ']') { j->p++; break; }
        if (*j->p == ',') { j->p++; continue; }
        Value v = js_value(j, depth + 1);
        if (id >= 0) list_add(&lists[id], v); else v_dec(v);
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

uint8_t *files_read(const char *path, size_t *size)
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

#define TFILES 16
static struct { bool used, write; uint8_t *buf; size_t len, pos; } tf[TFILES];

static int tf_open(const char *path, bool write)
{
    int k = 0;
    while (k < TFILES && tf[k].used) k++;
    if (k == TFILES) return -1;
    size_t n = 0;
    uint8_t *b = NULL;
    if (!write && !(b = files_read(path, &n))) return -1;
    tf[k].used = true; tf[k].write = write; tf[k].buf = b; tf[k].len = n; tf[k].pos = 0;
    return k;
}

static int tf_id(Value v, bool write)
{
    int k = (int)v_num(v);
    return k >= 0 && k < TFILES && tf[k].used && tf[k].write == write ? k : -1;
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
FN(ds_list_destroy)
{
    UNUSED;
    List *l = list_get(A(0));
    if (l) {
        for (int i = 0; i < l->n; i++) v_dec(l->v[i]);
        free(l->v);
        *l = (List){0};
    }
    return v_real(0);
}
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

FN(json_decode)
{
    UNUSED;
    Value s = v_tostring(A(0));
    Json j = { v_cstr(s), v_cstr(s) + strlen(v_cstr(s)) };
    js_ws(&j);
    Value r;
    if (j.p < j.end && *j.p == '{') r = js_value(&j, 0);
    else r = v_real(-1);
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
            bool q = v.t == V_STR || w == 0;
            if (v.t == V_STR) s = v_cstr(v);
            else { snprintf(num, sizeof num, "%.15g", v_num(v)); s = num; }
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

FN(file_exists)
{
    UNUSED;
    size_t n;
    uint8_t *b = files_read(v_cstr(A(0)), &n);
    free(b);
    return v_real(b != NULL);
}
FN(file_text_open_read) { UNUSED; return v_real(tf_open(v_cstr(A(0)), false)); }
FN(file_text_open_write) { UNUSED; return v_real(tf_open(v_cstr(A(0)), true)); }
FN(file_text_close)
{
    UNUSED;
    int k = (int)N(0);
    if (k >= 0 && k < TFILES && tf[k].used) { free(tf[k].buf); tf[k] = (typeof(tf[0])){0}; }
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
FN(file_text_write) { UNUSED; return v_real(0); }

static const struct { const char *name; BuiltinFn fn; } table[] = {
#define E(n) { #n, f_##n }
    E(ds_map_create), E(ds_map_destroy), E(ds_map_clear), E(ds_map_exists), E(ds_map_size),
    E(ds_map_find_value), E(ds_map_add), E(ds_map_replace), E(ds_map_delete),
    E(ds_map_find_first), E(ds_map_find_next), { "ds_map_set", f_ds_map_replace },
    E(ds_list_create), E(ds_list_destroy), E(ds_list_size), E(ds_list_add),
    E(ds_list_find_value), E(json_decode), E(json_encode),
    E(file_exists), E(file_text_open_read), E(file_text_open_write), E(file_text_close),
    E(file_text_eof), E(file_text_read_string), E(file_text_read_real), E(file_text_readln),
    { "file_text_open_append", f_file_text_open_write },
    { "file_text_write_string", f_file_text_write }, { "file_text_write_real", f_file_text_write },
    { "file_text_writeln", f_file_text_write },
#undef E
};

BuiltinFn ds_fn(const char *name)
{
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++)
        if (!strcmp(table[i].name, name)) return table[i].fn;
    return NULL;
}
