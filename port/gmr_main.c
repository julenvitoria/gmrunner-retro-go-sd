/* gmrunner on the Game & Watch: the Retro-Go SD external core.

   The firmware loads this core into RAM_EMU and calls app_main(); the game is
   the selected .gmr pack (tools/pack.py), which the firmware caches into the
   QSPI flash and maps, so the runner reads it in place as it reads a mapped
   file on the PC (Game.d is const). What lives here: the heap, the frame
   loop, and the three things the PC's main.c does with files instead --
   the screen, the sound and the keys.

   Screen: the runner draws RGB565 straight into the LCD's back buffer
   (draw_set_fb16), its frame centred on the 320x240 panel, and the buffers
   swap at the end of the frame. Every frame is cleared by the runner
   (draw_frame), so nothing relies on the previous frame being there.
   Sound: the runner's stereo mix at SAMPLE_RATE, summed to mono, a game
   frame's worth into a ring the firmware's DMA interrupt plays from (the
   menu volume applied there). Pacing: the firmware's frame loop at the
   room's speed, and the ring, kept at most two frames full. */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>

#include "common.h"
#include "gw_lcd.h"
#include "gw_audio.h"
#include "rom_manager.h"
#include "odroid_system.h"
#include "odroid_overlay.h"
#include "odroid_settings.h"
#include "odroid_sdcard.h"
#include "gw_malloc.h"
#include "gw_core_bridge.h"

#include "gm.h"
#include "gmr_heap.h"

#define APP_ID          1           /* APPID_CORE */
#define SAMPLE_RATE     22050
#define LCD_W           GW_LCD_WIDTH
#define LCD_H           GW_LCD_HEIGHT
/* RAM_EMU left free for the firmware's own ram_malloc callers (none run
   while a core does, but the overlay's file cache can) */
#define RAM_RESERVE     (8 * 1024)
/* the firmware's AHB heap left to it: FatFs file objects and buffers */
#define AHB_LEAVE       (24 * 1024)

/* Read by a probe (probe.py --watch): how far start-up got, frames run */
volatile uint32_t gmr_stage, gmr_frames, gmr_heap_used, gmr_heap_peak;
/* and the sound: the menu volume, muted, the half-buffer, the loudest
   sample of the last mix and of what was written */
volatile uint32_t gmr_snd_respeeds, gmr_snd_restarts, gmr_snd_offedges;  /* speed changes with no silence, with it; edges counted while the DMA was off */
volatile uint32_t gmr_snd_vol, gmr_snd_muted, gmr_snd_len, gmr_snd_mixpeak, gmr_snd_outpeak;
volatile uint32_t gmr_snd_under;            /* samples the DMA found the ring without (silence) */
volatile uint32_t gmr_snd_fill;             /* samples queued when the last frame's were added */
/* and the work: DWT cycles of a game frame (runtime_frame and the sound mix,
   not the waits), the mean and the most over the last 64 frames. On the
   console these are real cycles (280 MHz: 4.67 M a frame at 60 fps); under
   gwemu with -icount 0 they count executed instructions (DWT at 280 MHz,
   1 ns an instruction: 0.28 a one) */
volatile uint32_t gmr_cyc_mean, gmr_cyc_max, gmr_cyc_room;
volatile uint32_t gmr_skipped;              /* frames run without drawing */
volatile uint32_t gmr_tick;                 /* HAL_GetTick() at the last frame: frames / ms */
volatile uint32_t gmr_direct;               /* drawing straight into the LCD (no off-screen frame) */
volatile uint32_t gmr_cyc_present;          /* DWT cycles presenting a frame (copy, wait), mean */
/* for a probe comparing two builds over the same frames: the work (as
   gmr_cyc_mean counts it) and the presenting, summed in units of 1024
   cycles, and the frames drawn */
volatile uint32_t gmr_work_k, gmr_present_k, gmr_drawn, gmr_work_drawn_k;
volatile uint32_t gmr_heap_size;            /* the heap with DTCM and AHB added */
volatile uint32_t gmr_ahb_at, gmr_ahb_room;  /* the AHB block as the firmware gave it, and what was free */
enum { ST_ENTRY = 1, ST_HEAP, ST_CACHED, ST_LOADED, ST_RUNNING, ST_FAILED = 0xDEAD };

static Game game;
static int fb_x, fb_y;              /* the game's frame on the panel */
static int speed;                   /* frames a second, the room's */
static uint16_t *drawn;             /* the buffer the last frame went into */
static int16_t mix[2 * AUDIO_BUFFER_LENGTH];

/* ---------------------------------------------------------------- platform */

int gmr_mkdir(const char *path) { return odroid_sdcard_mkdir(path); }

static void sound_keep(int low, int to);
static void fail(const char *what, const char *detail);
/* The firmware's stack is the last 24 KB of DTCM, the core's DTCM heap right
   below, and only 32 bytes between them that fault: a frame of vm_run's
   (1 KB) can step over them and write in the heap, with no word of it. So
   the interpreter stops 5 KB before, room for a builtin, the decoder of a
   sound and the interrupts, with the name of the code. */
#define STACK_BOTTOM (0x20000000u + 128 * 1024 - 24 * 1024 + 32)
uintptr_t gmr_stack_mark;                  /* the deepest so far: a probe reads what was left */
void gmr_stack_deep(uintptr_t sp, const char *code)
{
    gmr_stack_mark = sp;
    if (sp >= STACK_BOTTOM + 5 * 1024) return;
    gmr_stack_mark = 0;
    fail("the game nests too many events", code);
}
static bool snd_long;               /* this frame makes a room: its first drawing and the panel's wait come after */
void gmr_poll(void) { wdog_refresh(); if (snd_long) sound_keep(3, 4); else sound_keep(1, 2); }
void gmr_long(void) { wdog_refresh(); snd_long = true; sound_keep(4, 4); }

static void target_back_buffer(void);
void gmr_before_draw(void) { target_back_buffer(); }
#ifdef GMR_TRACE
/* every phase of every frame: the log is a ring and the crash screen shows
   its tail, so the last line says where a hang is */
void gmr_trace(const char *what)
{
    printf("f%lu %s\n", (unsigned long)gmr_frames, what);
}
#endif

/* ------------------------------------------------------------------- input */

/* The buttons the game sees, as keys: the pack's <name>.keys beside it on
   the card (tools/gmr_prep.py writes one from the keys the game reads; the
   format is keymap.c's), else keymap_default(): D-pad -> arrows, A -> Z,
   B -> X, GAME -> Enter, TIME -> Escape. Mario's console has GAME and TIME
   (ODROID_INPUT_START / _SELECT); Zelda's also START and SELECT (_X / _Y).
   PAUSE/SET stays the firmware's menu. */
static Keymap keys;
volatile uint32_t gmr_keys_loaded;          /* for a probe: mappings read from the file */

static const int pad_button[KB_N] = {
    [KB_UP] = ODROID_INPUT_UP, [KB_DOWN] = ODROID_INPUT_DOWN,
    [KB_LEFT] = ODROID_INPUT_LEFT, [KB_RIGHT] = ODROID_INPUT_RIGHT,
    [KB_A] = ODROID_INPUT_A, [KB_B] = ODROID_INPUT_B,
    [KB_GAME] = ODROID_INPUT_START, [KB_TIME] = ODROID_INPUT_SELECT,
    [KB_START] = ODROID_INPUT_X, [KB_SELECT] = ODROID_INPUT_Y,
};

static void keys_load(const char *rom)
{
    keymap_default(&keys);
    char path[300];
    snprintf(path, sizeof path, "%s", rom);
    char *dot = strrchr(path, '.'), *slash = strrchr(path, '/');
    if (!dot || (slash && dot < slash)) dot = path + strlen(path);
    if ((size_t)(dot - path) + 6 > sizeof path) return;
    strcpy(dot, ".keys");
    FILE *f = fopen(path, "rb");
    if (!f) return;
    static char text[4096];
    size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    char err[96];
    Keymap m;
    int k = keymap_parse(&m, text, err, sizeof err);
    if (k <= 0) {
        printf("gmrunner: %s: %s -- the default keys instead\n", path, k < 0 ? err : "no mappings");
        return;
    }
    keys = m;
    gmr_keys_loaded = (uint32_t)k;
    printf("gmrunner: %d key mappings from %s\n", k, path);
}

static void input_read(const odroid_gamepad_state_t *joy)
{
    unsigned pressed = 0;
    for (int b = 0; b < KB_N; b++)
        if (joy->values[pad_button[b]]) pressed |= 1u << b;
    memset(R->key, 0, sizeof R->key);
    keymap_apply(&keys, pressed, R->key, &R->keyboard_lastkey);
}

/* ------------------------------------------------------------------- video */

/* The LCD's buffers are mapped strongly-ordered (no cache, no write buffer:
   the firmware's MPU setup, so LTDC's DMA reads what was written): every
   access to them waits for the bus. The runner draws a frame with 3.5x
   overdraw and blends that read the pixel under them, so it draws into
   an off-screen frame in cached RAM instead, copied whole into the LCD's
   back buffer at the end of a drawn frame (present). Without the memory for
   one -- or once the game's own needs take it back (gmr_heap_low) -- it
   draws straight into the back buffer, as it first did (direct). */
static uint16_t *offscreen;
static int fb_w, fb_h;

/* A pending swap waited out as idle time. The firmware's
   lcd_sleep_while_swap_pending() sleeps with a bare __WFI that retro-go's
   CPU monitor never hears of: the wait for the panel counted as work, and
   the pause menu's BUSY read ~93% whatever the frame cost (Maldita
   Castilla's old-TV overlay on or off made no difference to it). The same
   loop -- capped at 100 ms, the watchdog kept -- through cpumon_sleep(). */
static void wait_swap(void)
{
    uint32_t t0 = HAL_GetTick();
    while (lcd_is_swap_pending()) {
        wdog_refresh();
        if (HAL_GetTick() - t0 >= 100) break;
        cpumon_sleep();
    }
}

/* direct: point the runner at this frame's back buffer -- from
   runtime_frame once the frame's logic has run (gmr_before_draw), so a
   pending swap is waited out as late as it can be, and not at all for a
   frame not drawn */
static void target_back_buffer(void)
{
    if (draw_skip || offscreen) return;
    /* lcd_swap() turns the draw buffer over at once, but until the vblank
       the new one is still on the glass: drawing now would tear */
    wait_swap();
    uint16_t *fb = lcd_get_active_buffer();
    draw_set_fb16(fb + fb_y * LCD_W + fb_x, LCD_W);
    drawn = fb;
}

/* the frame into the LCD's back buffer, with the border around it black
   (the pause menu may have drawn there) */
static void present(void)
{
    if (!offscreen) return;
    wait_swap();
    uint16_t *fb = lcd_get_active_buffer();
    if (fb_y > 0) {
        memset(fb, 0, (size_t)fb_y * LCD_W * 2);
        memset(fb + (fb_y + fb_h) * LCD_W, 0, (size_t)(LCD_H - fb_y - fb_h) * LCD_W * 2);
    }
    for (int y = 0; y < fb_h; y++) {
        uint16_t *d = fb + (fb_y + y) * LCD_W;
        if (fb_x > 0) {
            memset(d, 0, (size_t)fb_x * 2);
            memset(d + fb_x + fb_w, 0, (size_t)(LCD_W - fb_x - fb_w) * 2);
        }
        memcpy(d + fb_x, offscreen + y * fb_w, (size_t)fb_w * 2);
    }
    drawn = fb;
}

/* out of memory: give the off-screen frame back and draw straight into
   the LCD from now on (gmr_heap.c tries the allocation again) */
size_t gmr_heap_low_size(void) { return offscreen ? (size_t)fb_w * fb_h * 2 : 0; }

bool gmr_heap_low(void)
{
    if (!offscreen) return false;
    uint16_t *fb = lcd_get_active_buffer();
    draw_set_fb16(fb + fb_y * LCD_W + fb_x, LCD_W);
    drawn = fb;
    free(offscreen);
    offscreen = NULL;
    gmr_direct = 1;
    printf("gmrunner: out of memory: drawing straight into the LCD from now on\n");
    return true;
}

/* the allocation it was given up for did not fit even so: taken back --
   the free memory is counted over three regions and no gap of it need be
   that large (Tempus Locus lost its frame at its first step for a surface
   that never fitted, and drew straight into the LCD from then on) */
void gmr_heap_unlow(void)
{
    if (offscreen) return;
    gmr_heap_soft++;
    offscreen = malloc((size_t)fb_w * fb_h * 2);
    gmr_heap_soft--;
    if (!offscreen) return;
    draw_set_fb16(offscreen, fb_w);
    gmr_direct = 0;
}

/* the pause menu repaints over the last frame: put it in the back buffer */
static void repaint(void)
{
    if (offscreen) { present(); return; }
    uint16_t *fb = lcd_get_active_buffer();
    if (drawn && drawn != fb) memcpy(fb, drawn, LCD_W * LCD_H * sizeof(uint16_t));
}

/* ------------------------------------------------------------------- sound */

static int room_speed(void)
{
    int s = R->room >= 0 && R->room < game.nrooms ? game.rooms[R->room].speed : 0;
    return s > 0 ? s : 30;
}

/* The mix goes into a ring that the firmware's SAI DMA interrupt empties
   (pcm_fill: one DMA half at a time, the menu volume applied there), not
   into the DMA half itself. Written straight into the half, the frame's
   sound had to land before that half started playing: a frame over 16.7 ms
   -- which a game running behind, as Maldita Castilla does with frames
   skipped, has every few frames -- left the half to play its sound of two
   frames before, and the next frame, run without waiting, wrote over the
   one after. Now the loop waits only while QUEUE frames of sound are
   queued: the game keeps the DMA's pace as before, and a frame up to that
   late is absorbed by the queue instead of heard. */
#define RING 8192                           /* samples, a power of two: 372 ms -- room for the top-up
                                               of a slow game's longest frame (Pac-Man ROM's drawn
                                               frames take 127 ms on the console: with 4096 the
                                               floor stopped at 88 ms and left a gap of 8 ms each) */
static int16_t ring[RING];
static volatile uint16_t ring_head, ring_tail;
static int frame_n;                         /* samples a game frame */
#define QUEUE 3                             /* frames of sound queued at most */
#define DEBT 2                              /* frames a slow game may owe at most */
static uint32_t snd_edges;                  /* dma_counter, and the ring's tail, at the last frame */
static uint16_t snd_tail;

static int ring_fill(void) { return (ring_head - ring_tail) & (RING - 1); }

/* The game's clock and the sound's queue, apart. game_q is the sound the
   GAME has made ahead of the DMA, a frame's worth a frame: it says whether
   the game is behind (draw or not) and paces it. The ring can hold more:
   a game slower than its speed -- Pac-Man ROM at ~19 frames of its 30 on
   the console -- made 33 ms of sound a frame for 50 ms of the DMA's, and
   the speaker played it in bursts with gaps between. Now each frame tops
   the ring up to more than the DMA has taken in the longest recent frame,
   the voices advancing in real time to fill it: continuous sound, at its
   pitch, a little ahead of a slow game -- GameMaker's own sound runs in
   real time, not in frames. Only a frame that finds the game behind (the
   DMA took all it had made) tops up: a game at speed is as before. */
static int game_q;                          /* samples */
static int snd_peak;                        /* the most the DMA took between two frames, decaying */
static int snd_vol;                         /* the menu's, 0..255 */
static int snd_ahead;                       /* samples sound_keep() made that no frame has given back */
static uint32_t frame_sp;                   /* the stack where runtime_frame() is running from, 0 out of it */
static int game_fill(void) { return game_q - (int)(dma_counter - snd_edges) * frame_n; }

static void audio_restart(void)
{
    frame_n = SAMPLE_RATE / speed;
    if (frame_n > AUDIO_BUFFER_LENGTH) frame_n = AUDIO_BUFFER_LENGTH;
    common_emu_state.frame_time_10us = (int16_t)(100000 / speed);
    gmr_snd_restarts++;
    uint32_t e = dma_counter;
    audio_stop_playing();
    audio_clear_buffers();
    audio_start_playing((uint16_t)frame_n);  /* drops the ring's owner: take it back */
    pcm_attach(ring, RING, &ring_head, &ring_tail);
    pcm_audio_enable(1);
    snd_edges = dma_counter;
    gmr_snd_offedges += snd_edges - e;
    snd_tail = ring_tail;
    game_q = 0;
    snd_peak = 0;
    snd_ahead = ring_fill();                 /* what the ring keeps from before is given back */
}

static void audio_release(void)
{
    pcm_audio_enable(0);
    audio_stop_playing();
}

/* n samples of mix[] (stereo) into the ring, mono, if they fit; the peaks */
static void ring_put(int n, int vol)
{
    if (ring_fill() + n >= RING) return;         /* cannot happen while paced */
    uint16_t h = ring_head;
    int mp = 0, op = 0;
    for (int k = 0; k < n; k++) {
        int s = (mix[2 * k] + mix[2 * k + 1]) >> 1;
        ring[h] = (int16_t)s;
        h = (uint16_t)((h + 1) & (RING - 1));
        int m = mix[2 * k] < 0 ? -mix[2 * k] : mix[2 * k];
        if (m > mp) mp = m;
        int o = (s < 0 ? -s : s) * vol >> 8;
        if (o > op) op = o;
    }
    __asm__ volatile("" ::: "memory");      /* the samples before the head that shows them */
    ring_head = h;
    if (mp) gmr_snd_mixpeak = (uint32_t)mp;
    if (op) gmr_snd_outpeak = (uint32_t)op;
}

/* Another room, another speed: the DMA's halves change length, and the
   firmware starts the DMA with its buffer cleared -- two halves of silence,
   and the two it had not played were lost (Plague, 59 frames a second in
   its levels and 60 on their titles, at every start of a level). Here it
   changes right after an edge, when both halves are still to be played: the
   ring still has their samples, just behind the tail, so the tail goes back
   and the new buffer is filled from there. Without a sound to go on with
   (the ring ran out) it is audio_restart(). */
static void audio_respeed(void)
{
    int o = frame_n, n = SAMPLE_RATE / speed;
    if (n > AUDIO_BUFFER_LENGTH) n = AUDIO_BUFFER_LENGTH;
    if (n == o) {
        common_emu_state.frame_time_10us = (int16_t)(100000 / speed);
        return;
    }
    while (ring_fill() < 2 * o) {                /* an edge or two are still to come */
        audio_mix(mix, o, SAMPLE_RATE);
        ring_put(o, snd_vol);
    }
    uint32_t e = dma_counter, t0 = HAL_GetTick();
    while (dma_counter == e && HAL_GetTick() - t0 < 100) wdog_refresh();
    int due = (int)(dma_counter - snd_edges) * o;
    int took = (ring_tail - snd_tail) & (RING - 1);     /* a load may take the ring round */
    int fill = ring_fill();
    if (dma_counter == e || ((due - took) & (RING - 1)) || fill + 2 * o + 4 * n >= RING) {
        audio_restart();
        return;
    }
    while (fill + 2 * o < 3 * n) {               /* the new buffer's, and a half to go on with */
        audio_mix(mix, n, SAMPLE_RATE);
        ring_put(n, snd_vol);
        fill += n;
    }
    e = dma_counter;
    int16_t *a = audio_get_active_buffer();      /* the buffer's start or its half: which, the new length tells */
    audio_stop_playing();
    ring_tail = (uint16_t)((ring_tail - 2 * o) & (RING - 1));
    frame_n = n;
    common_emu_state.frame_time_10us = (int16_t)(100000 / speed);
    audio_start_playing((uint16_t)n);
    gmr_snd_respeeds++;
    int16_t *b = audio_get_active_buffer();
    if (b != a && b != a - o) b -= n;            /* whatever half each call told */
    int vol = gmr_snd_muted ? 0 : snd_vol;
    for (int k = 0; k < 2 * n; k++) {
        b[k] = (int16_t)((ring[ring_tail] * vol) >> 8);
        ring_tail = (uint16_t)((ring_tail + 1) & (RING - 1));
    }
    pcm_attach(ring, RING, &ring_head, &ring_tail);
    pcm_audio_enable(1);
    game_q += 2 * (o - n) - due;                 /* what the ring has more or less */
    if (game_q > QUEUE * n) game_q = QUEUE * n;
    snd_peak = 0;
    snd_ahead = ring_fill() - (game_q > 0 ? game_q : 0);
    if (snd_ahead < 0) snd_ahead = 0;
    snd_edges = dma_counter;
    gmr_snd_offedges += snd_edges - e;
    snd_tail = ring_tail;
}

/* A frame that lasts more than the queue -- another room: Kikai's take 170
   ms on the console, and its music was cut 0.1 s at each. It says so
   before it starts (gmr_long) and calls gmr_poll() all along: with less
   than low DMA halves in the ring it gets up to `to` more, the voices
   going on in real time. The frames that follow give it back, an eighth of
   their sound each: they mix fewer samples, so nothing is skipped or
   repeated, and at most one frame of delay is left, which does not grow
   with the next ones. An Ogg
   track is decoded on the stack, 24 KB with the firmware's own: not from
   scripts that have already used 8. */
static void sound_keep(int low, int to)
{
    if (!frame_sp || ring_fill() >= low * frame_n) return;
    if (frame_sp - (uint32_t)(uintptr_t)__builtin_frame_address(0) > 8192) return;
    while (ring_fill() < to * frame_n && ring_fill() + frame_n < RING) {
        audio_mix(mix, frame_n, SAMPLE_RATE);
        ring_put(frame_n, snd_vol);
        snd_ahead += frame_n;
    }
}

static void audio_submit(void)
{
    int n = frame_n;
    gmr_snd_len = (uint32_t)n;
    /* the menu's mute and volume, every 4 frames: two calls through the
       firmware's table, 1% of a frame when made every one */
    if ((gmr_frames & 3) == 0 || gmr_frames < 4) {
        gmr_snd_muted = common_emu_sound_loop_is_muted();
        snd_vol = common_emu_sound_get_volume();  /* 0..255 */
        gmr_snd_vol = (uint32_t)snd_vol;
    }
    /* muted: played at volume 0, never with play = 0 -- the firmware's
       pcm_fill then writes silence WITHOUT taking from the ring, the ring
       stays full and audio_pace() waited out its 200 ms every few frames:
       every game at ~14 frames a second with the volume at 0, on the
       console, and the sound "restarted" ~4 times a second */
    int vol = snd_vol;
    pcm_audio_set(gmr_snd_muted ? 0 : vol, 1);
    pcm_audio_enable(1);                     /* in case the menu restarted the DMA */
    int due, held;
    {   /* each DMA half takes frame_n samples; what it did not find was silence */
        uint32_t e = dma_counter;
        uint16_t tl = ring_tail;
        held = (int)(e - snd_edges) > QUEUE + 4;    /* the game held (menu, load) */
        due = (int)(e - snd_edges) * n;
        int took = (tl - snd_tail) & (RING - 1);
        if (due > took && !gmr_snd_muted && gmr_frames > 8 && !held)
            gmr_snd_under += (uint32_t)(due - took);
        snd_edges = e;
        snd_tail = tl;
    }
    game_q -= due;                               /* the game's clock: a frame made, what was taken */
    bool behind = game_q <= 0;                   /* the DMA took all the game had made */
    /* what it is behind is remembered, up to two frames, and made up for by
       frames that are not drawn: forgotten, a game whose drawn frame lasts
       more than the queue lost a little at every one and never got it back
       (Pentasma at 55 of 60 with time to spare in the other frames). After
       a menu or a load there is nothing to make up for */
    if (held) game_q = 0;
    else if (game_q < -DEBT * n) game_q = -DEBT * n;
    game_q += n;
    /* what sound_keep() made and the ring still has over the game's clock is
       given back, but never the usual queue: a game that came out of a load
       with no time to spare (Plague's levels, 59 a second on a 60 Hz panel)
       does not make it again, and any frame a little late was heard. Of a
       game behind, the top-up below keeps the account */
    int usual = (QUEUE - 1) * n;
    int over = ring_fill() - (game_q - n > usual ? game_q - n : usual);
    if (snd_ahead > over) snd_ahead = over > 0 ? over : 0;
    if (!held && behind) snd_ahead = 0;
    int back = snd_ahead < n / 8 ? snd_ahead : n / 8;
    snd_ahead -= back;
    audio_mix(mix, n - back, SAMPLE_RATE);       /* always: voices advance with the game */
    ring_put(n - back, vol);
    /* only a game behind its speed: one at speed adds no latency (Maldita
       Castilla's sound as it was) */
    if (!held && behind) {                       /* a slow game: the ring topped up */
        if (due > snd_peak) snd_peak = due;
        else snd_peak -= (snd_peak - due) / 16;
        /* a whole half over the longest stretch between two frames: Pentasma's
           drawn frame lasts three, give or take, and with half a one more
           every fourth it needed was half silence -- 100 ms of cuts in 25 s
           on the console */
        int floor = snd_peak + n;
        if (floor < 2 * n) floor = 2 * n;
        if (floor > RING - 2 * AUDIO_BUFFER_LENGTH) floor = RING - 2 * AUDIO_BUFFER_LENGTH;
        int fill = ring_fill();
        while (fill < floor) {
            int c = floor - fill < AUDIO_BUFFER_LENGTH ? floor - fill : AUDIO_BUFFER_LENGTH;
            audio_mix(mix, c, SAMPLE_RATE);      /* the voices on, in real time */
            ring_put(c, vol);
            fill += c;
        }
    }
    gmr_snd_fill = (uint32_t)ring_fill();
}

/* whether the frame about to run may draw: a drawn frame can take more
   than a DMA half (Maldita Castilla's do, on the console), so it starts
   only with more than one frame of sound queued; otherwise the frame runs
   without drawing, which is quick, and the queue fills back up. The
   firmware's pacer would let the game fall two frames behind before it
   skipped a drawing -- the whole queue. */
static bool audio_can_draw(void)
{
    return game_fill() > frame_n;                /* the game's clock, not the topped-up ring */
}

/* the frame's pacing: no more than QUEUE frames of sound queued. The wait
   is for the SAI DMA's interrupt to take a half: if it never comes -- the
   DMA not running, which on the console a restart of the sound at start-up
   could leave it (gwemu has no such timing) -- the wait had no end and the
   watchdog reset the console: Maldita Castilla, every time, from v0.4.1,
   whose only change for it was 7 KB more code and so other timings. Now
   the wait refreshes the watchdog, and after 200 ms (12 frames at 60) with
   the DMA standing still the queue is dropped and the sound started again. */
volatile uint32_t gmr_snd_stalls;           /* the sound DMA found stopped and restarted */
volatile uint32_t gmr_snd_test_stall;       /* a probe's: 1 stops the sound DMA, as the console's race did */
static void audio_pace(void)
{
    uint32_t t0 = HAL_GetTick();
    while (game_fill() > (QUEUE - 1) * frame_n) {
        uint32_t d = dma_counter;
        while (dma_counter == d) {
            wdog_refresh();
            if (HAL_GetTick() - t0 > 200) {
                gmr_snd_stalls++;
                printf("gmrunner: the sound DMA stood still: started again (%lu)\n",
                       (unsigned long)gmr_snd_stalls);
                ring_head = ring_tail;               /* the queue dropped: the producer's side */
                audio_restart();
                return;
            }
            cpumon_sleep();
        }
    }
}

/* ------------------------------------------------------- firmware callbacks */

/* ------------------------------------------------------------- save states */

/* A save state is the core's memory as it is between two frames: its data
   and BSS ([__CORE_INIT_ARRAY_END__, __CORE_BSS_END__) -- .data follows
   .core_entry with no gap) and the heap's regions, TLSF's control structure
   with them. Loaded over the same addresses after the same start-up, every
   pointer in it still holds, as long as the memory is where it was: the
   same core (a CRC of its code) and the same regions. The pack may have
   moved: the flash cache is a ring, other games cached after this one may
   overwrite it, and it is cached again elsewhere -- then, the same pack
   (its size, and a CRC of its first and last 64 KB), every pointer into it
   follows it (game_rebase). The header says where everything was; a state
   that does not match is refused, not loaded. Free heap blocks are zeroed
   first, and 256-byte chunks of zeros are not written. */
extern uint32_t __CORE_INIT_ARRAY_END__, __RAM_EMU_START__;
unsigned int crc32_le(unsigned int crc, const unsigned char *buf, unsigned int len);

#define SS_MAGIC    0x53524D47u              /* "GMRS" */
#define SS_VERSION  2
#define SS_CHUNK    256
#define SS_REGIONS  5
#define SS_MAP      1024                     /* bytes of chunk map: 2 MB of regions */
typedef struct {
    uint32_t magic, version, code_crc, total;
    uint32_t pack_base, pack_size, pack_fp, nreg;
    uint32_t base[SS_REGIONS], size[SS_REGIONS];
} SsHeader;

static const uint8_t *pack_base;
static uint32_t pack_size, pack_fp;          /* pack_fp: CRC of its first and last 64 KB */
static uint8_t ss_boot_pending;
static int8_t ss_boot_slot;
/* for a probe: 1 save, 2 load, 3 save and load it 120 frames on (the test
   file), and what came of it; the state hashed a frame after a save and a
   frame after a load, which must agree */
volatile uint32_t gmr_ss_request;
volatile uint32_t gmr_ss_saves, gmr_ss_loads, gmr_ss_refused, gmr_ss_errors, gmr_ss_bytes;
volatile uint32_t gmr_ss_rebased;           /* loads that found the pack moved */
volatile uint32_t gmr_ss_hash_save, gmr_ss_hash_load;
static uint32_t ss_test_load_at, ss_hash_next;  /* 1: hash for a save, 2: for a load */
static const char ss_test_path[] = "/roms/gmr/gmr_ss_test.sav";

static void ss_header(SsHeader *h)
{
    memset(h, 0, sizeof *h);
    h->magic = SS_MAGIC;
    h->version = SS_VERSION;
    uint32_t code = (uint32_t)&__RAM_EMU_START__, end = (uint32_t)&__CORE_INIT_ARRAY_END__;
    h->code_crc = crc32_le(0, (const unsigned char *)code, end - code);
    h->pack_base = (uint32_t)pack_base;
    h->pack_size = pack_size;
    h->pack_fp = pack_fp;
    h->base[0] = end;
    h->size[0] = (uint32_t)&__CORE_BSS_END__ - end;
    void *mem[SS_REGIONS - 1];
    size_t sz[SS_REGIONS - 1];
    int n = gmr_heap_regions(mem, sz, SS_REGIONS - 1);
    for (int k = 0; k < n; k++) {
        h->base[k + 1] = (uint32_t)mem[k];
        h->size[k + 1] = (uint32_t)sz[k];
    }
    h->nreg = (uint32_t)n + 1;
}

/* the state's regions where this start-up's are: the data and BSS exactly,
   a heap region at the same address and no smaller (TLSF uses what the
   state's pool had, and the rest of the region lies unused) */
static bool ss_regions_fit(const SsHeader *h, const SsHeader *now)
{
    for (uint32_t r = 0; r < h->nreg && r < SS_REGIONS; r++) {
        if (h->base[r] != now->base[r]) return false;
        if (r == 0 ? h->size[r] != now->size[r] : h->size[r] > now->size[r]) return false;
    }
    return true;
}

static uint32_t ss_chunks(const SsHeader *h, int r) { return (h->size[r] + SS_CHUNK - 1) / SS_CHUNK; }
static uint32_t ss_chunk_len(const SsHeader *h, int r, uint32_t c)
{
    uint32_t off = c * SS_CHUNK;
    return h->size[r] - off < SS_CHUNK ? h->size[r] - off : SS_CHUNK;
}

static bool chunk_zero(const uint8_t *p, uint32_t n)
{
    for (uint32_t k = 0; k < n; k++)
        if (p[k]) return false;
    return true;
}

/* the map of every region's non-zero chunks, one after the other; the
   bytes of map, and the file's whole size into h->total */
static int ss_map(SsHeader *h, uint8_t *map)
{
    uint32_t bit = 0, data = 0;
    memset(map, 0, SS_MAP);
    for (uint32_t r = 0; r < h->nreg; r++)
        for (uint32_t c = 0, n = ss_chunks(h, (int)r); c < n; c++, bit++) {
            if (bit >= 8 * SS_MAP) return -1;
            uint32_t len = ss_chunk_len(h, (int)r, c);
            if (chunk_zero((const uint8_t *)(h->base[r] + c * SS_CHUNK), len)) continue;
            map[bit >> 3] |= (uint8_t)(1u << (bit & 7));
            data += len;
        }
    int mb = (int)((bit + 7) / 8);
    h->total = (uint32_t)sizeof *h + (uint32_t)mb + data;
    return mb;
}

/* the chunks the map marks, a run at a time, written from memory (load:
   read into it, and the others zeroed) */
static bool ss_runs(const SsHeader *h, const uint8_t *map, FILE *f, bool load)
{
    uint32_t bit = 0;
    for (uint32_t r = 0; r < h->nreg; r++) {
        uint32_t n = ss_chunks(h, (int)r);
        for (uint32_t c = 0; c < n;) {
            bool set = map[(bit + c) >> 3] >> ((bit + c) & 7) & 1;
            uint32_t e = c;
            uint32_t len = 0;
            while (e < n && (bool)(map[(bit + e) >> 3] >> ((bit + e) & 7) & 1) == set)
                len += ss_chunk_len(h, (int)r, e++);
            uint8_t *p = (uint8_t *)(h->base[r] + c * SS_CHUNK);
            if (set) {
                size_t done = load ? fread(p, 1, len, f) : fwrite(p, 1, len, f);
                if (done != len) return false;
            } else if (load) memset(p, 0, len);
            c = e;
        }
        bit += n;
        wdog_refresh();
    }
    return true;
}

static bool save_state(const char *path)
{
    if (!path || gmr_stage != ST_RUNNING) return false;
    SsHeader h;
    static uint8_t map[SS_MAP];             /* .bss: written before the regions, read back the same */
    gmr_heap_scrub();
    ss_header(&h);
    int mb = ss_map(&h, map);
    if (mb < 0) { gmr_ss_errors++; return false; }
    FILE *f = fopen(path, "wb");
    if (!f) { gmr_ss_errors++; return false; }
    bool ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(map, 1, (size_t)mb, f) == (size_t)mb &&
              ss_runs(&h, map, f, false);
    fclose(f);
    if (!ok) {
        remove(path);
        gmr_ss_errors++;
        return false;
    }
    gmr_ss_saves++;
    gmr_ss_bytes = h.total;
    return true;
}

static bool load_state(const char *path)
{
    if (!path || gmr_stage != ST_RUNNING) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    SsHeader want, h;
    ss_header(&want);
    uint8_t map[SS_MAP];
    int mb = -1;
    long len = -1;
    if (fread(&h, sizeof h, 1, f) == 1 && h.magic == SS_MAGIC && h.version == SS_VERSION &&
        h.code_crc == want.code_crc && h.pack_size == want.pack_size &&
        h.pack_fp == want.pack_fp && h.nreg == want.nreg && ss_regions_fit(&h, &want)) {
        uint32_t bits = 0;
        for (uint32_t r = 0; r < h.nreg; r++) bits += ss_chunks(&h, (int)r);
        mb = (int)((bits + 7) / 8);
        if (mb > SS_MAP || fread(map, 1, (size_t)mb, f) != (size_t)mb) mb = -1;
        if (mb >= 0 && !fseek(f, 0, SEEK_END)) len = ftell(f);
        if (mb >= 0 && (len != (long)h.total || fseek(f, (long)(sizeof h + (uint32_t)mb), SEEK_SET)))
            mb = -1;
    }
    if (mb < 0) {                           /* another core, layout or pack place: refused */
        printf("gmrunner: save state refused: code %08lx/%08lx pack %08lx/%08lx size %lu/%lu "
               "fp %08lx/%08lx\n",
               (unsigned long)h.code_crc, (unsigned long)want.code_crc,
               (unsigned long)h.pack_base, (unsigned long)want.pack_base,
               (unsigned long)h.pack_size, (unsigned long)want.pack_size,
               (unsigned long)h.pack_fp, (unsigned long)want.pack_fp);
        for (uint32_t r = 0; r < want.nreg; r++)
            printf("gmrunner:   region %lu %08lx+%lu / %08lx+%lu\n", (unsigned long)r,
                   (unsigned long)h.base[r], (unsigned long)h.size[r],
                   (unsigned long)want.base[r], (unsigned long)want.size[r]);
        fclose(f);
        gmr_ss_refused++;
        return false;
    }
    /* from here on memory is overwritten: what must outlive it is kept here */
    bool moved = h.pack_base != want.pack_base;
    uint32_t keep[8] = { gmr_ss_saves, gmr_ss_loads + 1, gmr_ss_refused, gmr_ss_errors,
                         gmr_ss_bytes, gmr_ss_hash_save, gmr_stage, gmr_ss_rebased + moved };
    /* the firmware's reent, which the SDK copies into the BSS once at start-up:
       a state saved under another firmware would bring that one's back */
    struct _reent *impure = _impure_ptr;
    pcm_audio_enable(0);                     /* the ring is in the BSS */
    bool ok = ss_runs(&h, map, f, true);
    _impure_ptr = impure;
    fclose(f);
    if (!ok) fail("the save state could not be read", path);  /* half of it is loaded */
    gmr_ss_saves = keep[0]; gmr_ss_loads = keep[1]; gmr_ss_refused = keep[2];
    gmr_ss_errors = keep[3]; gmr_ss_bytes = keep[4]; gmr_ss_hash_save = keep[5];
    gmr_stage = keep[6];
    gmr_ss_rebased = keep[7];
    if (moved) {                             /* the pack was cached again elsewhere */
        pack_base = (const uint8_t *)want.pack_base;
        game_rebase(&game, pack_base);
        printf("gmrunner: save state: the pack moved %08lx -> %08lx\n",
               (unsigned long)h.pack_base, (unsigned long)want.pack_base);
    }
    gmr_ss_request = 0;
    ss_boot_pending = 0;
    ss_test_load_at = 0;
    ss_hash_next = 2;
    ring_head = ring_tail = 0;
    audio_restart();
    return true;
}

/* the game's state, for a probe comparing it a frame after a save and a
   frame after a load */
static uint32_t state_hash(void)
{
    uint32_t h = 2166136261u;
#define MIX(v) do { uint32_t x_ = (uint32_t)(v); h = (h ^ x_) * 16777619u; } while (0)
    MIX(R->room);
    MIX(R->ninst);
    for (int k = 0; k < R->ninst; k++) {
        Inst *i = R->inst[k];
        MIX(i->id); MIX(i->obj); MIX(i->dead); MIX(i->sprite);
        MIX(i->x * 256); MIX(i->y * 256); MIX(i->image_index * 256);
    }
#undef MIX
    return h;
}

/* at the top of a frame: the resumed state at start-up (once a frame has
   run), and a probe's requests */
static void ss_frame(void)
{
    if (ss_boot_pending && gmr_frames > 0) {
        ss_boot_pending = 0;
        odroid_system_emu_load_state(ss_boot_slot);
    }
    if (gmr_ss_request) {
        uint32_t r = gmr_ss_request;
        gmr_ss_request = 0;
        if (r == 1 || r == 3) {
            if (save_state(ss_test_path)) ss_hash_next = 1;
        } else if (r == 2) load_state(ss_test_path);
        if (r == 3) ss_test_load_at = gmr_frames + 120;
    }
    if (ss_test_load_at && gmr_frames >= ss_test_load_at) {
        ss_test_load_at = 0;
        load_state(ss_test_path);
    }
}

/* after the frame: the hash a probe compares */
static void ss_after_frame(void)
{
    if (ss_hash_next == 1) gmr_ss_hash_save = state_hash();
    else if (ss_hash_next == 2) gmr_ss_hash_load = state_hash();
    ss_hash_next = 0;
}

static void *screenshot(void)
{
    repaint();
    return lcd_get_active_buffer();
}

/* leaving for the launcher (retro-go's own menu, or game_end): the game's
   Game End, where it writes its settings, before the SD card is let go */
static void core_shutdown(void)
{
    if (gmr_stage == ST_RUNNING) runtime_game_end();
}

static void sleep_wake(void)
{
    odroid_audio_init(SAMPLE_RATE);
    audio_restart();
}

/* ------------------------------------------------------------------ errors */

static void fail(const char *what, const char *detail)
{
    gmr_stage = ST_FAILED;
    audio_release();
    printf("gmrunner: %s %s\n", what, detail ? detail : "");
    gw_firmware_abi()->draw_error_screen("gmrunner", what, detail ? detail : "");
    lcd_swap();
    for (;;) {
        wdog_refresh();
        odroid_gamepad_state_t joy;
        odroid_input_read_gamepad(&joy);
        if (joy.values[ODROID_INPUT_B] || joy.values[ODROID_INPUT_POWER])
            odroid_system_switch_app(0);
        HAL_Delay(20);
    }
}

void gmr_heap_exhausted(size_t n)
{
    char d[48];
    size_t size, used, peak;
    gmr_heap_stats(&size, &used, &peak);
    snprintf(d, sizeof d, "%u bytes refused, %u of %u KB in use", (unsigned)n,
             (unsigned)(used / 1024), (unsigned)(size / 1024));
    fail("out of memory", d);
}

/* the save directory: /data/gmr/<pack's name without extension> */
/* the game's directory and its save directory, made: before runtime_init,
   whose Game Start events read their settings from there */
static char work_dir[256], save_dir[256];
static void set_paths(const char *rom)
{
    const char *base = strrchr(rom, '/');
    base = base ? base + 1 : rom;
    size_t dir = (size_t)(base - rom);
    if (dir < sizeof work_dir) {
        memcpy(work_dir, rom, dir);
        work_dir[dir] = 0;
    }
    char stem[96];
    snprintf(stem, sizeof stem, "%.95s", base);
    char *dot = strrchr(stem, '.');
    if (dot) *dot = 0;
    gmr_mkdir("/data");
    gmr_mkdir("/data/gmr");
    snprintf(save_dir, sizeof save_dir, "/data/gmr/%s", stem);
    gmr_mkdir(save_dir);
}

/* -------------------------------------------------------------------- main */

/* A block for the heap with its start rounded up and its end down to 4 KB,
   and no more than cap. A save state is the heap at its addresses, and the
   firmware's own use of AHB before the core starts moves the free space
   from one start-up to another -- by a few dozen bytes at its start
   (0x3000a1d0, 0x3000a1f8), by 4 KB at its end (caching a pack or not):
   rounded and capped, the region is the same each time. */
#define DTCM_HEAP_MAX   (96 * 1024)
#define AHB_HEAP_MAX    (44 * 1024)
/* Rounding is not enough for AHB: a game opened from the launcher finds the
   free space over 2 KB further on than one resumed at power on, and each
   core on the card takes some 200 bytes more, so with some cards the two
   starts got the block at another address or of another size, and each
   refused the other's states -- a game opened from the launcher began again
   after Power off. On a console with 31 cores and v2.0.0 the space starts at
   0x3000c4e8 and 0x3000ce78, 392 bytes under a 4 KB boundary. The block goes
   at an address of its own, some 8 KB above that, always of the same size;
   20 KB stay free after it. Where that does not fit, as before. */
#define AHB_HEAP_AT     0x3000F000u
#define AHB_HEAP_FIXED  (40 * 1024)
#define AHB_HEAP_END    0x3001E000u          /* the firmware's: 8 KB of sound buffer above it */
static void *heap_block(void *p, size_t n, size_t cap, size_t *out)
{
    *out = 0;
    if (!p) return NULL;
    uintptr_t a = ((uintptr_t)p + 4095) & ~(uintptr_t)4095, e = ((uintptr_t)p + n) & ~(uintptr_t)4095;
    if (e <= a) return NULL;
    *out = e - a < cap ? e - a : cap;
    return (void *)a;
}

/* The Cortex-M7's data cache written back and emptied, line by line (set and
   way, their number read from CCSIDR: the ARMv7-M Architecture Reference
   Manual's cache maintenance registers). */
static void dcache_drop(void)
{
    volatile uint32_t *const ccsidr = (volatile uint32_t *)0xE000ED80u;
    volatile uint32_t *const csselr = (volatile uint32_t *)0xE000ED84u;
    volatile uint32_t *const dccisw = (volatile uint32_t *)0xE000EF74u;

    *csselr = 0;                                 /* level 1, data */
    __asm volatile("dsb" ::: "memory");
    uint32_t id = *ccsidr;
    uint32_t last_set = (id >> 13) & 0x7FFF, last_way = (id >> 3) & 0x3FF;
    unsigned set_shift = (id & 7) + 4;           /* log2 of the line's bytes */
    unsigned way_shift = last_way ? (unsigned)__builtin_clz(last_way) : 0;
    for (uint32_t set = 0; set <= last_set; set++)
        for (uint32_t way = 0; way <= last_way; way++)
            *dccisw = way << way_shift | set << set_shift;
    __asm volatile("dsb" ::: "memory");
    __asm volatile("isb" ::: "memory");
}

void app_main(uint8_t load, uint8_t start_paused, int8_t save_slot)
{
    /* The launcher resumes the last game at boot with load and start_paused
       set: paused so a restored save state does not run off at once. This
       core has no save states yet, so there is nothing to hold still for:
       it starts running (as DosAT does). */
    start_paused = 0;
    ss_boot_pending = load ? 1 : 0;
    ss_boot_slot = save_slot;
    gw_core_bridge_init();
    gmr_stage = ST_ENTRY;

    /* the heap: RAM_EMU after the core's BSS, all of it but a reserve */
    ram_start = (uint32_t)&__CORE_BSS_END__;
    size_t avail = ram_get_free_size();
    size_t heap_n = avail > RAM_RESERVE ? avail - RAM_RESERVE : 0;
    void *heap_mem = heap_n ? heap_block(ram_malloc(heap_n), heap_n, SIZE_MAX, &heap_n) : NULL;

    common_emu_state.pause_after_frames = start_paused ? 2 : 0;
    odroid_system_init(APP_ID, SAMPLE_RATE);
    odroid_system_emu_init(&load_state, &save_state, &screenshot, &core_shutdown, &sleep_wake, NULL, NULL);
    if (start_paused) odroid_audio_mute(true);
    lcd_clear_buffers();

    if (!heap_mem || !gmr_heap_init(heap_mem, heap_n)) fail("no memory for the heap", NULL);
    /* and DTCM (zero wait states, ~100 KB the core may have) and part of the
       AHB heap (the firmware's own malloc: some left to it, for its file
       buffers) */
    size_t dn = dtc_get_free_size(), an = ahb_get_free_size(), dtc_n = 0, ahb_n = 0;
    if (dn > 16 * 1024) {
        dtc_n = dn - 2 * 1024;
        void *p = heap_block(dtc_malloc(dtc_n), dtc_n, DTCM_HEAP_MAX, &dtc_n);
        if (!gmr_heap_add_fast(p, dtc_n)) dtc_n = 0;
    }
    if (an > AHB_LEAVE + 16 * 1024) {
        gmr_ahb_room = (uint32_t)an;
        /* the free block reaches the end of the firmware's heap */
        uint32_t at = AHB_HEAP_END - (uint32_t)an - 8, end = AHB_HEAP_AT + AHB_HEAP_FIXED;
        void *raw = NULL, *p = NULL;
        if (at < AHB_HEAP_AT) raw = ahb_malloc(ahb_n = end - at);
        if (!raw) raw = ahb_malloc(ahb_n = an - AHB_LEAVE);
        gmr_ahb_at = (uint32_t)raw;
        if (gmr_ahb_at <= AHB_HEAP_AT && gmr_ahb_at + ahb_n >= end) {
            p = (void *)AHB_HEAP_AT;
            ahb_n = AHB_HEAP_FIXED;
        } else p = heap_block(raw, ahb_n, AHB_HEAP_MAX, &ahb_n);
        if (!gmr_heap_add(p, ahb_n)) ahb_n = 0;
    }
    gmr_heap_size = (uint32_t)(heap_n + dtc_n + ahb_n);
    printf("gmrunner: heap %u KB at %p + DTCM %u KB + AHB %u KB\n", (unsigned)(heap_n >> 10),
           heap_mem, (unsigned)(dtc_n >> 10), (unsigned)(ahb_n >> 10));
    gmr_stage = ST_HEAP;

    if (!ACTIVE_FILE || !ACTIVE_FILE->path[0]) fail("no game selected", NULL);
    uint32_t size = ACTIVE_FILE->size;
    const uint8_t *data = odroid_overlay_cache_file_in_flash(ACTIVE_FILE->path, &size, false);
    /* a precaution: no line cached from those addresses before the copy may
       be taken for the pack */
    dcache_drop();
    if (!data || size < 16) fail("cannot read", ACTIVE_FILE->path);
    gmr_stage = ST_CACHED;
    pack_base = data;
    pack_size = size;
    {
        uint32_t n = size < 65536 ? size : 65536;
        pack_fp = crc32_le(0, data, n);
        pack_fp = crc32_le(pack_fp, data + size - n, n);
    }
    if (game_load_mem(&game, data, size)) fail("not a pack this runner reads", ACTIVE_FILE->name);

    int w, h;
    game_fb_size(&game, &w, &h);
    if (w <= 0 || h <= 0) fail("no resolution", NULL);
    /* larger than the panel: drawn scaled down to fit (draw.c), the frame
       below is the scaled one */
    draw_fit_w = LCD_W;
    draw_fit_h = LCD_H;
    double scale = draw_fit(w, h, &w, &h);
    if (scale != 1) printf("gmrunner: %dx%d drawn at %.3f: %dx%d\n", (int)(w / scale + 0.5),
                           (int)(h / scale + 0.5), scale, w, h);
    gmr_stage = ST_LOADED;
    fb_x = (LCD_W - w) / 2;
    fb_y = (LCD_H - h) / 2;

    fb_w = w;
    fb_h = h;
    gmr_heap_soft++;                             /* without it, draw straight into the LCD */
    offscreen = malloc((size_t)w * h * 2);
    gmr_heap_soft--;
    if (offscreen) draw_set_fb16(offscreen, w);  /* runtime_init draws into it */
    else {
        gmr_direct = 1;
        target_back_buffer();
    }
    set_paths(ACTIVE_FILE->path);
    gmr_stack_mark = UINTPTR_MAX;
    gmr_heap_fast_first();
    if (runtime_init(&game, work_dir, save_dir)) fail("the game did not start", NULL);
    keys_load(ACTIVE_FILE->path);
    speed = room_speed();
    audio_restart();

    odroid_dialog_choice_t options[] = { ODROID_DIALOG_CHOICE_LAST };
    gmr_stage = ST_RUNNING;
    common_emu_enable_dwt_cycles();
    TRACE("main loop");
    for (;;) {
        wdog_refresh();
        TRACE("frame_loop");
        bool draw = common_emu_frame_loop() && audio_can_draw();
        /* a game slower than real time never gets its sound queue ahead,
           and audio_can_draw() said no to every frame: Pac-Man ROM,
           Pentasma and Neo-Gensokyo ran, and the screen stayed on
           "Caching game file". At most 3 frames in a row go undrawn. */
        static int skip_run;
        if (draw || ++skip_run > 3) { draw = true; skip_run = 0; }
        TRACE("input");
        odroid_gamepad_state_t joy;
        odroid_input_read_gamepad(&joy);
        common_emu_input_loop(&joy, options, &repaint);
        input_read(&joy);
        ss_frame();

        /* a frame the firmware's pacer will not show (behind time): the game
           runs it, Draw events and all, but no pixel is written -- drawing
           is most of a frame's cost (Maldita Castilla: 80%) */
        draw_skip = !draw;
        gmr_skipped += !draw;
        uint32_t c0 = common_emu_get_dwt_cycles();
        TRACE("runtime_frame");
        frame_sp = (uint32_t)(uintptr_t)__builtin_frame_address(0);
        runtime_frame();
        if (snd_long) gmr_poll();
        snd_long = false;
        frame_sp = 0;
        TRACE("after frame");
        if (R->quit) { runtime_game_end(); audio_release(); odroid_system_switch_app(0); }
        ss_after_frame();
        gmr_frames++;
        gmr_tick = HAL_GetTick();
        if ((gmr_frames & 31) == 0) {
            size_t hs;
            gmr_heap_stats(&hs, (size_t *)&gmr_heap_used, (size_t *)&gmr_heap_peak);
        }
        uint32_t c1 = common_emu_get_dwt_cycles();
        if (draw) {
            TRACE("present");
            present();
            TRACE("overlay");
            common_ingame_overlay();
            TRACE("swap");
            lcd_swap();
        }
        uint32_t c2 = common_emu_get_dwt_cycles();

        if (room_speed() != speed) {
            speed = room_speed();
            audio_respeed();
        }
        audio_submit();
        {
            static uint32_t sum, top, k, psum;
            uint32_t c = common_emu_get_dwt_cycles() - c0 - (c2 - c1);
            gmr_work_k += c >> 10;
            if (draw) gmr_work_drawn_k += c >> 10;
            gmr_present_k += (c2 - c1) >> 10;
            gmr_drawn += draw;
            sum += c;
            psum += c2 - c1;
            if (c > top) top = c;
            if (++k == 64) {
                gmr_cyc_mean = sum / 64;
                gmr_cyc_present = psum / 64;
                gmr_cyc_max = top;
                psum = 0;
                gmr_cyc_room = (uint32_t)R->room;
                sum = top = k = 0;
            }
        }
        if (gmr_snd_test_stall) { gmr_snd_test_stall = 0; audio_stop_playing(); }
        audio_pace();
    }
}
