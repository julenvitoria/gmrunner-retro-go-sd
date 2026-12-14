/* The console's buttons as the game's keys (keymap.h).

   A text file, one mapping a line:

       # comment
       A = Z                  the A button is the Z key
       GAME = ENTER           (a key the game reads as 13)
       TIME+A = A             a chord: TIME held, then A: the A key
       GAME+RIGHT = SHIFT, RIGHT   up to three keys at once

   Buttons: UP DOWN LEFT RIGHT A B GAME TIME START SELECT (START and SELECT
   are the Zelda console's). Keys: a letter or digit, ENTER ESCAPE SPACE
   SHIFT CONTROL ALT TAB BACKSPACE UP DOWN LEFT RIGHT HOME END PAGEUP
   PAGEDOWN INSERT DELETE F1..F12, or a number (GameMaker's vk code).

   How a frame's buttons become keys:
   - a chord is on while all its buttons are held, unless a chord with more
     buttons has taken one of them (two of the same size may share one, and
     both fire); its buttons then give nothing else;
   - in a chord the last button is the one pressed to fire it, the others are
     held first: modifiers (typically GAME or TIME). A modifier gives its own
     keys only when it is let go without having been part of a chord, for
     KM_TAP_FRAMES frames -- so holding TIME to reach TIME+A does not first
     fire TIME's key;
   - any other button gives its keys while it is held. */
#include "gm.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const btn_names[KB_N] = {
    "UP", "DOWN", "LEFT", "RIGHT", "A", "B", "GAME", "TIME", "START", "SELECT",
};

static const struct { const char *name; int vk; } key_names[] = {
    { "ENTER", 13 }, { "RETURN", 13 }, { "ESCAPE", 27 }, { "ESC", 27 }, { "SPACE", 32 },
    { "SHIFT", 16 }, { "CONTROL", 17 }, { "CTRL", 17 }, { "ALT", 18 }, { "TAB", 9 },
    { "BACKSPACE", 8 }, { "LEFT", 37 }, { "UP", 38 }, { "RIGHT", 39 }, { "DOWN", 40 },
    { "HOME", 36 }, { "END", 35 }, { "PAGEUP", 33 }, { "PAGEDOWN", 34 },
    { "INSERT", 45 }, { "DELETE", 46 },
};

/* s (n characters) is name, ignoring case */
static bool is_name(const char *s, size_t n, const char *name)
{
    if (strlen(name) != n) return false;
    for (size_t i = 0; i < n; i++)
        if (toupper((unsigned char)s[i]) != name[i]) return false;
    return true;
}

static int btn_of(const char *s, size_t n)
{
    for (int b = 0; b < KB_N; b++)
        if (is_name(s, n, btn_names[b])) return b;
    return -1;
}

static int key_of(const char *s, size_t n)
{
    if (n == 1 && isalnum((unsigned char)s[0])) return toupper((unsigned char)s[0]);
    if (n >= 2 && (s[0] == 'F' || s[0] == 'f') && isdigit((unsigned char)s[1])) {
        int f = atoi(s + 1);
        if (f >= 1 && f <= 12 && n <= 3) return 111 + f;           /* F1 = 112 */
    }
    if (isdigit((unsigned char)s[0])) {
        char b[8];
        if (n >= sizeof b) return -1;
        memcpy(b, s, n);
        b[n] = 0;
        char *e;
        long v = strtol(b, &e, 10);
        return *e == 0 && v > 0 && v < 256 ? (int)v : -1;
    }
    for (size_t k = 0; k < sizeof key_names / sizeof key_names[0]; k++)
        if (is_name(s, n, key_names[k].name)) return key_names[k].vk;
    return -1;
}

static int popcount16(unsigned v) { int n = 0; for (; v; v &= v - 1) n++; return n; }

/* chords first, the bigger first: keymap_apply's order */
static void km_sort(Keymap *m)
{
    for (int i = 1; i < m->n; i++) {
        KmEntry e = m->e[i];
        int j = i;
        while (j > 0 && popcount16(m->e[j - 1].buttons) < popcount16(e.buttons)) {
            m->e[j] = m->e[j - 1];
            j--;
        }
        m->e[j] = e;
    }
    m->modifiers = 0;
    for (int i = 0; i < m->n; i++)
        if (popcount16(m->e[i].buttons) > 1)
            m->modifiers |= m->e[i].buttons & ~(1u << m->e[i].trigger);
}

static void km_add(Keymap *m, unsigned buttons, int trigger, int k0, int k1, int k2)
{
    if (m->n >= KM_MAX) return;
    KmEntry *e = &m->e[m->n++];
    e->buttons = (uint16_t)buttons;
    e->trigger = (uint8_t)trigger;
    e->nkeys = 0;
    int ks[3] = { k0, k1, k2 };
    for (int i = 0; i < 3; i++) if (ks[i] > 0) e->key[e->nkeys++] = (uint8_t)ks[i];
}

void keymap_default(Keymap *m)
{
    memset(m, 0, sizeof *m);
    km_add(m, 1u << KB_UP, KB_UP, 38, 0, 0);
    km_add(m, 1u << KB_DOWN, KB_DOWN, 40, 0, 0);
    km_add(m, 1u << KB_LEFT, KB_LEFT, 37, 0, 0);
    km_add(m, 1u << KB_RIGHT, KB_RIGHT, 39, 0, 0);
    km_add(m, 1u << KB_A, KB_A, 'Z', 0, 0);
    km_add(m, 1u << KB_B, KB_B, 'X', 0, 0);
    km_add(m, 1u << KB_GAME, KB_GAME, 13, 0, 0);
    km_add(m, 1u << KB_TIME, KB_TIME, 27, 0, 0);
    km_add(m, 1u << KB_START, KB_START, 32, 0, 0);
    km_add(m, 1u << KB_SELECT, KB_SELECT, 16, 0, 0);
    km_sort(m);
}

int keymap_parse(Keymap *m, const char *text, char *err, size_t errcap)
{
    memset(m, 0, sizeof *m);
    int line = 0;
    for (const char *p = text; *p; ) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        line++;
        char buf[160];
        if (len >= sizeof buf) len = sizeof buf - 1;
        memcpy(buf, p, len);
        buf[len] = 0;
        p += len + (eol ? 1 : 0);
        char *hash = strchr(buf, '#');
        if (hash) *hash = 0;
        char *eq = strchr(buf, '=');
        char *s = buf;
        while (*s && isspace((unsigned char)*s)) s++;
        if (!*s) continue;                                  /* blank or comment */
        if (!eq) { snprintf(err, errcap, "line %d: no '='", line); return -1; }
        *eq = 0;
        unsigned buttons = 0;
        int trigger = 0;
        for (char *t = s; *t; ) {                           /* BUTTON+BUTTON... */
            while (*t == '+' || isspace((unsigned char)*t)) t++;
            if (!*t) break;
            char *u = t;
            while (*u && *u != '+' && !isspace((unsigned char)*u)) u++;
            int b = btn_of(t, (size_t)(u - t));
            if (b < 0) {
                snprintf(err, errcap, "line %d: no button %.*s", line, (int)(u - t), t);
                return -1;
            }
            buttons |= 1u << b;
            trigger = b;                                    /* the last one named */
            t = u;
        }
        if (!buttons) { snprintf(err, errcap, "line %d: no button", line); return -1; }
        int ks[3] = { 0, 0, 0 }, nk = 0;
        for (char *t = eq + 1; *t; ) {                      /* KEY, KEY... */
            while (*t == ',' || isspace((unsigned char)*t)) t++;
            if (!*t) break;
            char *u = t;
            while (*u && *u != ',' && !isspace((unsigned char)*u)) u++;
            int k = key_of(t, (size_t)(u - t));
            if (k < 0) {
                snprintf(err, errcap, "line %d: no key %.*s", line, (int)(u - t), t);
                return -1;
            }
            if (nk == 3) { snprintf(err, errcap, "line %d: more than 3 keys", line); return -1; }
            ks[nk++] = k;
            t = u;
        }
        if (!nk) { snprintf(err, errcap, "line %d: no key", line); return -1; }
        if (m->n >= KM_MAX) { snprintf(err, errcap, "line %d: more than %d mappings", line, KM_MAX); return -1; }
        km_add(m, buttons, trigger, ks[0], ks[1], ks[2]);
    }
    km_sort(m);
    return m->n;
}

void keymap_apply(Keymap *m, unsigned pressed, uint8_t *key, int *lastkey)
{
    unsigned taken = 0;                     /* by an active chord */
    int size = KB_N + 1;
    unsigned taken_bigger = 0;
    for (int i = 0; i < m->n; i++) {        /* chords, by size */
        KmEntry *e = &m->e[i];
        int sz = popcount16(e->buttons);
        if (sz < 2) break;
        if (sz < size) { taken_bigger = taken; size = sz; }
        if ((pressed & e->buttons) != e->buttons || (e->buttons & taken_bigger)) continue;
        taken |= e->buttons;
        for (int k = 0; k < e->nkeys; k++) {
            if (!key[e->key[k]]) *lastkey = e->key[k];
            key[e->key[k]] = 1;
        }
    }
    m->chorded |= taken & m->modifiers;
    for (int b = 0; b < KB_N; b++) {        /* modifiers: a tap on release */
        unsigned bit = 1u << b;
        if (!(m->modifiers & bit)) continue;
        if ((m->prev & bit) && !(pressed & bit)) {
            if (!(m->chorded & bit)) m->tap[b] = KM_TAP_FRAMES;
            m->chorded &= ~bit;
        }
    }
    for (int i = 0; i < m->n; i++) {        /* single buttons */
        KmEntry *e = &m->e[i];
        if (popcount16(e->buttons) != 1) continue;
        int b = __builtin_ctz(e->buttons);
        bool on = (m->modifiers & e->buttons) ? m->tap[b] > 0
                                              : (pressed & e->buttons) && !(taken & e->buttons);
        if (!on) continue;
        for (int k = 0; k < e->nkeys; k++) {
            if (!key[e->key[k]]) *lastkey = e->key[k];
            key[e->key[k]] = 1;
        }
    }
    for (int b = 0; b < KB_N; b++)
        if (m->tap[b]) m->tap[b]--;
    m->prev = (uint16_t)pressed;
}
