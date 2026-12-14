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
volatile uint32_t gmr_heap_size;            /* the heap with DTCM and AHB added */
enum { ST_ENTRY = 1, ST_HEAP, ST_CACHED, ST_LOADED, ST_RUNNING, ST_FAILED = 0xDEAD };

static Game game;
static int fb_x, fb_y;              /* the game's frame on the panel */
static int speed;                   /* frames a second, the room's */
static uint16_t *drawn;             /* the buffer the last frame went into */
static int16_t mix[2 * AUDIO_BUFFER_LENGTH];

/* ---------------------------------------------------------------- platform */

int gmr_mkdir(const char *path) { return odroid_sdcard_mkdir(path); }

void gmr_poll(void) { wdog_refresh(); }

static void target_back_buffer(void);
void gmr_before_draw(void) { target_back_buffer(); }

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

/* direct: point the runner at this frame's back buffer -- from
   runtime_frame once the frame's logic has run (gmr_before_draw), so a
   pending swap is waited out as late as it can be, and not at all for a
   frame not drawn */
static void target_back_buffer(void)
{
    if (draw_skip || offscreen) return;
    /* lcd_swap() turns the draw buffer over at once, but until the vblank
       the new one is still on the glass: drawing now would tear */
    if (lcd_is_swap_pending()) lcd_sleep_while_swap_pending();
    uint16_t *fb = lcd_get_active_buffer();
    draw_set_fb16(fb + fb_y * LCD_W + fb_x, LCD_W);
    drawn = fb;
}

/* the frame into the LCD's back buffer, with the border around it black
   (the pause menu may have drawn there) */
static void present(void)
{
    if (!offscreen) return;
    if (lcd_is_swap_pending()) lcd_sleep_while_swap_pending();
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
#define RING 4096                           /* samples, a power of two: 186 ms */
static int16_t ring[RING];
static volatile uint16_t ring_head, ring_tail;
static int frame_n;                         /* samples a game frame */
#define QUEUE 3                             /* frames of sound queued at most */
static uint32_t snd_edges;                  /* dma_counter, and the ring's tail, at the last frame */
static uint16_t snd_tail;

static int ring_fill(void) { return (ring_head - ring_tail) & (RING - 1); }

static void audio_restart(void)
{
    frame_n = SAMPLE_RATE / speed;
    if (frame_n > AUDIO_BUFFER_LENGTH) frame_n = AUDIO_BUFFER_LENGTH;
    common_emu_state.frame_time_10us = (int16_t)(100000 / speed);
    audio_stop_playing();
    audio_clear_buffers();
    audio_start_playing((uint16_t)frame_n);  /* drops the ring's owner: take it back */
    pcm_attach(ring, RING, &ring_head, &ring_tail);
    pcm_audio_enable(1);
    snd_edges = dma_counter;
    snd_tail = ring_tail;
}

static void audio_release(void)
{
    pcm_audio_enable(0);
    audio_stop_playing();
}

static void audio_submit(void)
{
    int n = frame_n;
    audio_mix(mix, n, SAMPLE_RATE);          /* always: voices advance with the game */
    gmr_snd_len = (uint32_t)n;
    gmr_snd_muted = common_emu_sound_loop_is_muted();
    int vol = common_emu_sound_get_volume();  /* 0..255 */
    gmr_snd_vol = (uint32_t)vol;
    pcm_audio_set(vol, !gmr_snd_muted);
    pcm_audio_enable(1);                     /* in case the menu restarted the DMA */
    {   /* each DMA half takes frame_n samples; what it did not find was silence */
        uint32_t e = dma_counter;
        uint16_t tl = ring_tail;
        int due = (int)(e - snd_edges) * n, took = (tl - snd_tail) & (RING - 1);
        if (due > took && !gmr_snd_muted && gmr_frames > 8
            && e - snd_edges <= QUEUE + 4)  /* not the game held (menu, load) */
            gmr_snd_under += (uint32_t)(due - took);
        snd_edges = e;
        snd_tail = tl;
    }
    int fill = ring_fill();
    gmr_snd_fill = (uint32_t)fill;
    if (fill + n >= RING) return;            /* cannot happen while paced */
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

/* whether the frame about to run may draw: a drawn frame can take more
   than a DMA half (Maldita Castilla's do, on the console), so it starts
   only with more than one frame of sound queued; otherwise the frame runs
   without drawing, which is quick, and the queue fills back up. The
   firmware's pacer would let the game fall two frames behind before it
   skipped a drawing -- the whole queue. */
static bool audio_can_draw(void)
{
    return ring_fill() > frame_n;
}

/* the frame's pacing: no more than QUEUE frames of sound queued */
static void audio_pace(void)
{
    while (ring_fill() > (QUEUE - 1) * frame_n) {
        uint32_t d = dma_counter;
        while (dma_counter == d) cpumon_sleep();
    }
}

/* ------------------------------------------------------- firmware callbacks */

static bool load_state(const char *path) { (void)path; return false; }
static bool save_state(const char *path) { (void)path; return false; }

static void *screenshot(void)
{
    repaint();
    return lcd_get_active_buffer();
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

/* the save directory: /data/gmr/<pack's name without extension> */
static void set_paths(const char *rom)
{
    const char *base = strrchr(rom, '/');
    base = base ? base + 1 : rom;
    size_t dir = (size_t)(base - rom);
    if (dir < sizeof R->work_dir) {
        memcpy(R->work_dir, rom, dir);
        R->work_dir[dir] = 0;
    }
    char stem[96];
    snprintf(stem, sizeof stem, "%.95s", base);
    char *dot = strrchr(stem, '.');
    if (dot) *dot = 0;
    gmr_mkdir("/data");
    gmr_mkdir("/data/gmr");
    snprintf(R->save_dir, sizeof R->save_dir, "/data/gmr/%s", stem);
    gmr_mkdir(R->save_dir);
}

/* -------------------------------------------------------------------- main */

void app_main(uint8_t load, uint8_t start_paused, int8_t save_slot)
{
    /* The launcher resumes the last game at boot with load and start_paused
       set: paused so a restored save state does not run off at once. This
       core has no save states yet, so there is nothing to hold still for:
       it starts running (as DosAT does). */
    (void)load; (void)save_slot;
    start_paused = 0;
    gw_core_bridge_init();
    gmr_stage = ST_ENTRY;

    /* the heap: RAM_EMU after the core's BSS, all of it but a reserve */
    ram_start = (uint32_t)&__CORE_BSS_END__;
    size_t avail = ram_get_free_size();
    size_t heap_n = avail > RAM_RESERVE ? avail - RAM_RESERVE : 0;
    void *heap_mem = heap_n ? ram_malloc(heap_n) : NULL;

    common_emu_state.pause_after_frames = start_paused ? 2 : 0;
    odroid_system_init(APP_ID, SAMPLE_RATE);
    odroid_system_emu_init(&load_state, &save_state, &screenshot, NULL, &sleep_wake, NULL, NULL);
    if (start_paused) odroid_audio_mute(true);
    lcd_clear_buffers();

    if (!heap_mem || !gmr_heap_init(heap_mem, heap_n)) fail("no memory for the heap", NULL);
    /* and DTCM (zero wait states, ~100 KB the core may have) and part of the
       AHB heap (the firmware's own malloc: some left to it, for its file
       buffers) */
    size_t dn = dtc_get_free_size(), an = ahb_get_free_size(), dtc_n = 0, ahb_n = 0;
    if (dn > 16 * 1024) {
        dtc_n = dn - 2 * 1024;
        if (!gmr_heap_add(dtc_malloc(dtc_n), dtc_n)) dtc_n = 0;
    }
    if (an > AHB_LEAVE + 16 * 1024) {
        ahb_n = an - AHB_LEAVE;
        if (!gmr_heap_add(ahb_malloc(ahb_n), ahb_n)) ahb_n = 0;
    }
    gmr_heap_size = (uint32_t)(heap_n + dtc_n + ahb_n);
    printf("gmrunner: heap %u KB at %p + DTCM %u KB + AHB %u KB\n", (unsigned)(heap_n >> 10),
           heap_mem, (unsigned)(dtc_n >> 10), (unsigned)(ahb_n >> 10));
    gmr_stage = ST_HEAP;

    if (!ACTIVE_FILE || !ACTIVE_FILE->path[0]) fail("no game selected", NULL);
    uint32_t size = ACTIVE_FILE->size;
    const uint8_t *data = odroid_overlay_cache_file_in_flash(ACTIVE_FILE->path, &size, false);
    if (!data || size < 16) fail("cannot read", ACTIVE_FILE->path);
    gmr_stage = ST_CACHED;
    if (game_load_mem(&game, data, size)) fail("not a pack this runner reads", ACTIVE_FILE->name);

    int w, h;
    game_fb_size(&game, &w, &h);
    if (w <= 0 || h <= 0 || w > LCD_W || h > LCD_H) {
        char d[48];
        snprintf(d, sizeof d, "%dx%d is larger than the screen", w, h);
        fail("resolution not supported yet", d);
    }
    gmr_stage = ST_LOADED;
    fb_x = (LCD_W - w) / 2;
    fb_y = (LCD_H - h) / 2;

    fb_w = w;
    fb_h = h;
    offscreen = malloc((size_t)w * h * 2);
    if (offscreen) draw_set_fb16(offscreen, w);  /* runtime_init draws into it */
    else {
        gmr_direct = 1;
        target_back_buffer();
    }
    if (runtime_init(&game)) fail("the game did not start", NULL);
    set_paths(ACTIVE_FILE->path);
    keys_load(ACTIVE_FILE->path);
    speed = room_speed();
    audio_restart();

    odroid_dialog_choice_t options[] = { ODROID_DIALOG_CHOICE_LAST };
    gmr_stage = ST_RUNNING;
    common_emu_enable_dwt_cycles();
    for (;;) {
        wdog_refresh();
        bool draw = common_emu_frame_loop() && audio_can_draw();
        odroid_gamepad_state_t joy;
        odroid_input_read_gamepad(&joy);
        common_emu_input_loop(&joy, options, &repaint);
        input_read(&joy);

        /* a frame the firmware's pacer will not show (behind time): the game
           runs it, Draw events and all, but no pixel is written -- drawing
           is most of a frame's cost (Maldita Castilla: 80%) */
        draw_skip = !draw;
        gmr_skipped += !draw;
        uint32_t c0 = common_emu_get_dwt_cycles();
        runtime_frame();
        if (R->quit) { audio_release(); odroid_system_switch_app(0); }
        gmr_frames++;
        gmr_tick = HAL_GetTick();
        if ((gmr_frames & 31) == 0) {
            size_t hs;
            gmr_heap_stats(&hs, (size_t *)&gmr_heap_used, (size_t *)&gmr_heap_peak);
        }
        uint32_t c1 = common_emu_get_dwt_cycles();
        if (draw) {
            present();
            common_ingame_overlay();
            lcd_swap();
        }
        uint32_t c2 = common_emu_get_dwt_cycles();

        if (room_speed() != speed) {
            speed = room_speed();
            audio_restart();
        }
        audio_submit();
        {
            static uint32_t sum, top, k, psum;
            uint32_t c = common_emu_get_dwt_cycles() - c0 - (c2 - c1);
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
        audio_pace();
    }
}
