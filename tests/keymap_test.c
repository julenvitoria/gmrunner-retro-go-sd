/* keymap.c: parsing and what a frame's buttons give.  make test */
#include "../src/gm.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                           printf(__VA_ARGS__); printf("\n"); } } while (0)
#define B(x) (1u << KB_##x)

/* one frame: the keys set, as a string of vk codes "13,90" */
static void frame(Keymap *m, unsigned pressed, char *out)
{
    uint8_t key[256] = { 0 };
    int last = 0;
    keymap_apply(m, pressed, key, &last);
    out[0] = 0;
    for (int k = 0; k < 256; k++)
        if (key[k]) sprintf(out + strlen(out), "%s%d", out[0] ? "," : "", k);
}

int main(int argc, char **argv)
{
    Keymap m;
    char err[96], got[128];

    for (int i = 1; i < argc; i++) {        /* keymap_test FILE.keys...: parse them */
        FILE *f = fopen(argv[i], "rb");
        static char text[8192];
        size_t n = f ? fread(text, 1, sizeof text - 1, f) : 0;
        if (f) fclose(f);
        text[n] = 0;
        int k = keymap_parse(&m, text, err, sizeof err);
        printf("%s: %s\n", argv[i], k < 0 ? err : "");
        if (k < 0) fails++;
        else printf("  %d mappings, modifiers %#x\n", k, m.modifiers);
    }
    if (argc > 1) return fails != 0;

    CHECK(keymap_parse(&m, "# nothing\n\n   \n", err, sizeof err) == 0, "empty");
    CHECK(keymap_parse(&m, "A = Q\nFOO = Z\n", err, sizeof err) < 0 && strstr(err, "line 2"), "%s", err);
    CHECK(keymap_parse(&m, "A = NOKEY\n", err, sizeof err) < 0 && strstr(err, "NOKEY"), "%s", err);
    CHECK(keymap_parse(&m, "A Z\n", err, sizeof err) < 0, "no =");
    CHECK(keymap_parse(&m, "A = 1, 2, 3, 4\n", err, sizeof err) < 0, "4 keys");
    CHECK(keymap_parse(&m, "a = enter, f1, 200\n", err, sizeof err) == 1, "%s", err);
    frame(&m, B(A), got);
    CHECK(!strcmp(got, "13,112,200"), "names/case/numbers: %s", got);

    const char *spel =
        "UP = UP\nDOWN = DOWN\nLEFT = LEFT\nRIGHT = RIGHT\n"
        "A = Z          # jump\n"
        "B = X\n"
        "GAME = ENTER\n"
        "GAME+TIME = ESCAPE\n"
        "TIME+A = A     # bomb\n"
        "TIME+B = S\n"
        "GAME+RIGHT = SHIFT, RIGHT\n"
        "GAME+LEFT = SHIFT, LEFT\n";
    CHECK(keymap_parse(&m, spel, err, sizeof err) == 12, "%s", err);

    frame(&m, B(A), got);
    CHECK(!strcmp(got, "90"), "A alone: %s", got);
    frame(&m, 0, got);
    CHECK(!strcmp(got, ""), "nothing: %s", got);

    /* TIME is a modifier: nothing while held alone, nothing on release
       (TIME has no key of its own here), TIME+A gives A and not Z */
    frame(&m, B(TIME), got);
    CHECK(!strcmp(got, ""), "TIME held: %s", got);
    frame(&m, B(TIME) | B(A), got);
    CHECK(!strcmp(got, "65"), "TIME+A: %s", got);
    frame(&m, B(TIME), got);
    frame(&m, 0, got);
    CHECK(!strcmp(got, ""), "TIME released after a chord: %s", got);

    /* GAME tapped alone: ENTER on release, for KM_TAP_FRAMES frames */
    frame(&m, B(GAME), got);
    CHECK(!strcmp(got, ""), "GAME held: %s", got);
    frame(&m, 0, got);
    CHECK(!strcmp(got, "13"), "GAME tap: %s", got);
    for (int i = 1; i < KM_TAP_FRAMES; i++) frame(&m, 0, got);
    CHECK(!strcmp(got, "13"), "GAME tap, last frame: %s", got);
    frame(&m, 0, got);
    CHECK(!strcmp(got, ""), "GAME tap over: %s", got);

    /* GAME+RIGHT runs, and A still jumps while running; RIGHT gives
       nothing of its own while the chord has it */
    frame(&m, B(GAME) | B(RIGHT), got);
    CHECK(!strcmp(got, "16,39"), "run right: %s", got);
    frame(&m, B(GAME) | B(RIGHT) | B(A), got);
    CHECK(!strcmp(got, "16,39,90"), "run and jump: %s", got);
    frame(&m, B(RIGHT), got);
    CHECK(!strcmp(got, "39"), "walk right after: %s", got);
    frame(&m, 0, got);
    CHECK(!strcmp(got, ""), "GAME was in a chord: no tap: %s", got);

    /* chords of the same size may share a button and both fire:
       GAME+TIME and then A too is ESCAPE and TIME+A's bomb */
    frame(&m, B(GAME) | B(TIME), got);
    CHECK(!strcmp(got, "27"), "GAME+TIME: %s", got);
    frame(&m, B(GAME) | B(TIME) | B(A), got);
    CHECK(!strcmp(got, "27,65"), "GAME+TIME, A: %s", got);
    frame(&m, 0, got);
    CHECK(!strcmp(got, ""), "after GAME+TIME: %s", got);

    /* a bigger chord takes its buttons from smaller ones */
    CHECK(keymap_parse(&m, "TIME+A = A\nGAME+TIME+A = Q\nA = Z\n", err, sizeof err) == 3, "%s", err);
    frame(&m, B(GAME) | B(TIME) | B(A), got);
    CHECK(!strcmp(got, "81"), "three-button chord: %s", got);
    frame(&m, B(TIME) | B(A), got);
    CHECK(!strcmp(got, "65"), "two-button chord: %s", got);

    keymap_default(&m);
    frame(&m, B(UP) | B(A), got);
    CHECK(!strcmp(got, "38,90"), "default: %s", got);
    frame(&m, B(GAME), got);
    CHECK(!strcmp(got, "13"), "default GAME is a plain button: %s", got);

    printf("%s\n", fails ? "keymap: FAILED" : "keymap: all passed");
    return fails != 0;
}
