/* gmrunner, PC prototype: run a data.win headless and write frames as PNG.
 *
 *   gmrunner DATA.WIN [--frames N] [--every K] [--out DIR]
 *                     [--press FRAME:KEY[:LEN]]... [--room NAME] [-v]
 *                     [--watch OBJECT[:var,...]] [--wav FILE] [--rgb565] [--fit WxH] [--save DIR]
 *
 * --save DIR is where the game's file writes and ini files go (and are
 * read back from first); without it the game cannot save.
 * --wav writes everything the mixer produced, 44.1 kHz stereo 16-bit.
 * --stats prints, per room, the mean and worst per-frame work: bytecode
 * instructions, engine calls, instances alive, pixels blended.
 * --draw-every N draws only every Nth frame to the framebuffer, as the
 * console's frame skip does (Draw events still run): the frames written are
 * those, and the game's state must be what it is drawing every frame.
 * --rebase-at FRAME (up to 8) moves the game file before that frame, as a
 * console save state finds its pack cached elsewhere: a copy at a new
 * address, game_rebase(), and the old one made unreadable -- a pointer left
 * behind faults; the run must be the same frame for frame.
 *
 * KEY is left/right/up/down/enter/esc/space, a letter, or a decimal vk code.
 * A press holds the key for LEN frames (default 6).
 */
#include "gm.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/mman.h>

typedef struct { long frame; int key, len; } Press;

static int parse_key(const char *s)
{
    static const struct { const char *n; int k; } names[] = {
        {"left", 37}, {"up", 38}, {"right", 39}, {"down", 40}, {"enter", 13},
        {"esc", 27}, {"space", 32}, {"shift", 16}, {"ctrl", 17},
    };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
        if (!strcasecmp(s, names[i].n)) return names[i].k;
    if (strlen(s) == 1 && isalpha((unsigned char)s[0])) return toupper((unsigned char)s[0]);
    if (!strcasecmp(s, "escape")) return 27;
    if (!strcasecmp(s, "return")) return 13;
    char *end;
    long k = strtol(s, &end, 10);     /* a key code; a name not known was key 0, silently */
    return *s && !*end && k > 0 && k < 256 ? (int)k : -1;
}

int gmr_mkdir(const char *path) { return mkdir(path, 0755); }
void gmr_poll(void) {}
void gmr_long(void) {}
uintptr_t gmr_stack_mark;
void gmr_stack_deep(uintptr_t sp, const char *code) { (void)sp; (void)code; }
void gmr_before_draw(void) {}

int main(int argc, char **argv)
{
    const char *path = NULL, *out = "gmrunner-out", *start_room = NULL;
    const char *watch = NULL, *wav = NULL, *save = NULL;
    int stats = 0;
    long frames = 600, every = 60, draw_every = 1;
    long rebase_at[8]; int nrebase = 0;
    int verbose = 0;
    Press press[1024];
    int npress = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atol(argv[++i]);
        else if (!strcmp(argv[i], "--every") && i + 1 < argc) every = atol(argv[++i]);
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "--room") && i + 1 < argc) start_room = argv[++i];
        else if (!strcmp(argv[i], "--watch") && i + 1 < argc) watch = argv[++i];
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
        else if (!strcmp(argv[i], "--save") && i + 1 < argc) save = argv[++i];
        else if (!strcmp(argv[i], "--press") && i + 1 < argc && npress < 1024) {
            char buf[64];
            snprintf(buf, sizeof buf, "%s", argv[++i]);
            char *a = strtok(buf, ":"), *b = strtok(NULL, ":"), *c = strtok(NULL, ":");
            if (!a || !b) { fprintf(stderr, "--press FRAME:KEY[:LEN]\n"); return 2; }
            press[npress].frame = atol(a);
            press[npress].key = parse_key(b);
            if (press[npress].key < 0) { fprintf(stderr, "--press: no key %s\n", b); return 2; }
            press[npress].len = c ? atoi(c) : 6;
            npress++;
        } else if (!strcmp(argv[i], "-v")) verbose = 1;
        else if (!strcmp(argv[i], "--rgb565")) draw_rgb565 = 1;
        else if (!strcmp(argv[i], "--fit") && i + 1 < argc)     /* the console's panel: --fit 320x240 */
            sscanf(argv[++i], "%dx%d", &draw_fit_w, &draw_fit_h);
        else if (!strcmp(argv[i], "--stats")) stats = 1, draw_count_pixels = true;
        else if (!strcmp(argv[i], "--draw-every") && i + 1 < argc) draw_every = atol(argv[++i]);
        else if (!strcmp(argv[i], "--rebase-at") && i + 1 < argc && nrebase < 8)
            rebase_at[nrebase++] = atol(argv[++i]);
        else if (argv[i][0] != '-' && !path) path = argv[i];
        else { fprintf(stderr, "unknown argument %s\n", argv[i]); return 2; }
    }
    if (!path) {
        fprintf(stderr, "usage: gmrunner DATA.WIN [--frames N] [--every K] [--out DIR]"
                        " [--press FRAME:KEY[:LEN]] [--room NAME] [--watch OBJECT[:var,...]] [--wav FILE] [--rgb565] [--fit WxH] [--save DIR] [--stats] [--rebase-at FRAME] [-v]\n");
        return 2;
    }
    Game g;
    if (game_load(&g, path)) return 1;
    printf("%s: %dx%d, %d rooms, %d objects, %d code entries\n", g.name, g.win_w,
           g.win_h, g.nrooms, g.nobjects, g.ncodes);
    mkdir(out, 0755);
    char work[256] = "";
    {   /* working_directory: the data file's directory, the included files' */
        const char *sl = strrchr(path, '/');
        int n = sl ? (int)(sl - path) + 1 : 0;
        if (n >= (int)sizeof work) n = 0;
        memcpy(work, path, (size_t)n);
        work[n] = 0;
    }
    if (save) mkdir(save, 0755);
    if (runtime_init(&g, work, save ? save : "")) return 1;
    R->verbose = verbose;
    if (start_room) {
        int r = game_find_room(&g, start_room);
        if (r < 0) { fprintf(stderr, "no room %s\n", start_room); return 1; }
        room_goto(r);
    }
    FILE *wf = NULL;
    long wav_frames = 0;
    if (wav) {
        wf = fopen(wav, "wb");
        if (!wf) { perror(wav); return 1; }
        static const uint8_t hdr[44] = { 0 };
        fwrite(hdr, 1, 44, wf);                 /* rewritten at the end */
    }
    /* --stats: per room, printed when the room changes and at the end */
    int sroom = -1;
    long sn = 0;
    double s_ops = 0, s_pix = 0, s_calls = 0, s_inst = 0, m_ops = 0, m_pix = 0, m_inst = 0;
#define STATS_LINE() \
    printf("stats %-24s %5ld frames: ops %7.0f (max %7.0f)  calls %6.0f  " \
           "instances %4.0f (max %4.0f)  pixels %6.0f (max %6.0f)\n", \
           g.rooms[sroom].name, sn, s_ops / sn, m_ops, s_calls / sn, \
           s_inst / sn, m_inst, s_pix / sn, m_pix)
    for (long f = 0; f < frames && !R->quit; f++) {
        memset(R->key, 0, sizeof R->key);
        for (int k = 0; k < npress; k++)
            if (f >= press[k].frame && f < press[k].frame + press[k].len) {
                R->key[press[k].key] = 1;
                R->keyboard_lastkey = press[k].key;
            }
        for (int k = 0; k < nrebase; k++)
            if (f == rebase_at[k]) {
                /* the file moves, as a save state finds it cached elsewhere:
                   a copy at a new address, every pointer moved to it, and
                   the old one made unreadable -- a pointer left behind faults */
                uint8_t *nd = mmap(NULL, g.size, PROT_READ | PROT_WRITE,
                                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
                if (nd == MAP_FAILED) { perror("mmap"); return 1; }
                memcpy(nd, g.d, g.size);
                mprotect(nd, g.size, PROT_READ);
                const uint8_t *old = g.d;
                game_rebase(&g, nd);
                mprotect((void *)((uintptr_t)old & ~(uintptr_t)4095),
                         g.size + ((uintptr_t)old & 4095), PROT_NONE);
                if (verbose) printf("frame %ld: game file moved %p -> %p\n", f, (void *)old, (void *)nd);
            }
        int room_before = R->room;
        R->st_ops = R->st_pixels = R->st_calls = 0;
        draw_skip = draw_every > 1 && (f + 1) % draw_every != 0;   /* the console's frame skip */
        runtime_frame();
        if (stats) {
            if (sroom != room_before && sroom >= 0 && sn > 0)
                STATS_LINE();
            if (sroom != room_before) {
                sroom = room_before; sn = 0;
                s_ops = s_pix = s_calls = s_inst = m_ops = m_pix = m_inst = 0;
            }
            sn++;
            s_ops += R->st_ops; s_pix += R->st_pixels; s_calls += R->st_calls;
            s_inst += R->ninst;
            if (R->st_ops > m_ops) m_ops = R->st_ops;
            if (R->st_pixels > m_pix) m_pix = R->st_pixels;
            if (R->ninst > m_inst) m_inst = R->ninst;
        }
        {
            /* one video frame of sound at the room's speed (60 here) */
            int spd = g.rooms[R->room].speed > 0 ? g.rooms[R->room].speed : 60;
            int n = 44100 / spd;
            int16_t buf[2 * 44100 / 30];
            audio_mix(buf, n, 44100);
            if (wf) { fwrite(buf, 4, n, wf); wav_frames += n; }
        }
        if (verbose && R->room != room_before)
            printf("frame %ld: room %s\n", f, g.rooms[R->room].name);
        if (watch && every > 0 && (f + 1) % every == 0) {
            /* --watch OBJECT[:var,var...]: its instances, and those variables */
            char wobj[128];
            const char *vars = strchr(watch, ':');
            snprintf(wobj, sizeof wobj, "%.*s", vars ? (int)(vars - watch) : 127, watch);
            int n = 0;
            for (int k = 0; k < R->ninst; k++) {
                Inst *i = R->inst[k];
                if (i->dead || strcmp(g.objects[i->obj].name, wobj)) continue;
                printf("frame %ld %s#%d x=%.1f y=%.1f h=%.2f v=%.2f spr=%s img=%.1f "
                       "vis=%d act=%d solid=%d", f + 1, wobj, i->id, i->x, i->y, inst_mv(i)->hspeed,
                       inst_mv(i)->vspeed, i->sprite >= 0 ? g.sprites[i->sprite].name : "-",
                       i->image_index, i->visible, i->active, i->solid);
                for (const char *v = vars; v && *v; ) {
                    const char *e = strchr(++v, ',');
                    int len = e ? (int)(e - v) : (int)strlen(v);
                    for (int x = 0; x < g.nvars; x++) {
                        const char *nm = game_var_name(&g, x);
                        if ((int)strlen(nm) != len || strncmp(nm, v, (size_t)len)) continue;
                        Value *val = inst_var(i, x, false);
                        if (!val) continue;
                        Value sv = v_tostring(*val);
                        printf(" %s=%s", nm, v_cstr(sv));
                        v_dec(sv);
                        break;
                    }
                    v = e;
                }
                printf("\n");
                n++;
            }
            if (!n) printf("frame %ld %s: none (lives=%g health=%g room=%s)\n", f + 1,
                           wobj, R->lives, R->health, g.rooms[R->room].name);
        }
        if (every > 0 && (f + 1) % every == 0) {
            char p[512];
            snprintf(p, sizeof p, "%s/frame%05ld.png", out, f + 1);
            fb_write_png(p);
        }
    }
    if (wf) {
        uint32_t data = (uint32_t)(wav_frames * 4), riff = data + 36;
        uint8_t h[44];
        memcpy(h, "RIFF", 4); memcpy(h + 4, &riff, 4); memcpy(h + 8, "WAVEfmt ", 8);
        uint32_t fmt = 16, rate = 44100, brate = 44100 * 4;
        uint16_t pcm = 1, ch = 2, align = 4, bits = 16;
        memcpy(h + 16, &fmt, 4); memcpy(h + 20, &pcm, 2); memcpy(h + 22, &ch, 2);
        memcpy(h + 24, &rate, 4); memcpy(h + 28, &brate, 4); memcpy(h + 32, &align, 2);
        memcpy(h + 34, &bits, 2); memcpy(h + 36, "data", 4); memcpy(h + 40, &data, 4);
        fseek(wf, 0, SEEK_SET);
        fwrite(h, 1, 44, wf);
        fclose(wf);
    }
    if (stats && sroom >= 0 && sn > 0) STATS_LINE();
    printf("ran %llu frames, ended in room %s with %d instances\n",
           (unsigned long long)R->frame, g.rooms[R->room].name, R->ninst);
    runtime_game_end();                          /* as the window closing */
    if (verbose) {                               /* what the instances are */
        extern int vm_stack_peak;
        printf("  value stack peak: %d values\n", vm_stack_peak);
        int *cnt = calloc(g.nobjects ? g.nobjects : 1, sizeof(int));
        for (int k = 0; k < R->ninst; k++)
            if (R->inst[k]->obj >= 0 && R->inst[k]->obj < g.nobjects) cnt[R->inst[k]->obj]++;
        for (int o = 0; o < g.nobjects; o++)
            if (cnt[o]) printf("  %4d %s\n", cnt[o], g.objects[o].name);
        free(cnt);
    }
    return 0;
}
