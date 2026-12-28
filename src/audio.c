/* Audio: a small mixer for the game's sounds.
 *
 * Effects are PCM WAV in the data.win (mono, 16-bit, 44.1 kHz in Maldita
 * Castilla); music is Ogg Vorbis, decoded a chunk at a time with stb_vorbis
 * rather than unpacked whole -- 39 MB of music would not fit anywhere on the
 * Game & Watch, and a streaming decoder is what the port will need anyway.
 *
 * The runner mixes one video frame's worth of samples per frame. The PC build
 * writes them to a WAV file (--wav); a voice that has played to its end
 * disappears, which is what audio_is_playing() reports.
 */
#include "gm.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* declarations only: the implementation is compiled alone in vorbis.c, whose
   one-letter macros would otherwise clash with this file's names */
#define STB_VORBIS_HEADER_ONLY
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "../third_party/stb_vorbis.c"

#define VOICES 32
#define CHUNK 1024

typedef struct Voice {
    bool used, loop, paused;
    int sound, handle;
    double gain, gain_to, gain_step;      /* a fade: to gain_to, a step a second; 0 none */
    /* WAV */
    const int16_t *pcm;
    int frames, channels, rate;
    double pos;
    /* IMA ADPCM (a pack's effects): blocks of 1024 mono samples, decoded
       one sample at a time as the voice advances -- no buffer */
    const uint8_t *adp;
    int adp_block, adp_k, adp_n, adp_pred, adp_index;
    short adp_cur;
    /* OGG: a buffer of its own, allocated when the voice opens */
    stb_vorbis *vb;
    short *buf;
    int buf_n, buf_pos;
    double frac;
} Voice;

static Voice voices[VOICES];
static int next_handle = 1;
static bool all_paused;

static bool wav_parse(const uint8_t *a, uint32_t n, const int16_t **pcm, int *frames,
                      int *channels, int *rate)
{
    uint32_t o = 12;
    int ch = 1, bits = 16, r = 44100;
    *pcm = NULL;
    while (o + 8 <= n) {
        uint32_t cs; memcpy(&cs, a + o + 4, 4);
        if (!memcmp(a + o, "fmt ", 4)) {
            uint16_t c16, b16; uint32_t r32;
            memcpy(&c16, a + o + 10, 2); memcpy(&r32, a + o + 12, 4); memcpy(&b16, a + o + 22, 2);
            ch = c16; r = (int)r32; bits = b16;
        } else if (!memcmp(a + o, "data", 4)) {
            if (bits != 16 || ch < 1) return false;
            if (o + 8 + cs > n) cs = n - o - 8;
            *pcm = (const int16_t *)(a + o + 8);
            *frames = (int)(cs / (2 * ch));
            *channels = ch;
            *rate = r;
            return true;
        }
        o += 8 + cs + (cs & 1);
    }
    return false;
}

static void voice_free(Voice *v)
{
    if (v->vb) stb_vorbis_close(v->vb);
    free(v->buf);
    memset(v, 0, sizeof *v);
}

int audio_play(int sound, bool loop)
{
    Game *g = R->g;
    if (sound < 0 || sound >= g->nsounds) return -1;
    Sound *s = &g->sounds[sound];
    if (s->audio < 0 || s->audio >= g->naudio) return -1;
    Voice *v = NULL;
    for (int k = 0; k < VOICES && !v; k++) if (!voices[k].used) v = &voices[k];
    if (!v) return -1;                    /* all voices busy: the sound is lost */
    const uint8_t *a = g->audio[s->audio];
    uint32_t n = g->audio_len[s->audio];
    memset(v, 0, sizeof *v);
    int codec = g->audio_codec ? g->audio_codec[s->audio] : 0;
    if (codec == 1) {
        v->adp = a;
        v->frames = (int)g->audio_frames[s->audio];
        v->rate = (int)g->audio_rate[s->audio];
        v->channels = 1;
    } else if (!memcmp(a, "RIFF", 4)) {
        if (!wav_parse(a, n, &v->pcm, &v->frames, &v->channels, &v->rate)) return -1;
    } else if (!memcmp(a, "OggS", 4)) {
        int err = 0;
        gmr_heap_soft++;                          /* no room for a decoder: it is not heard */
        v->vb = stb_vorbis_open_memory(a, (int)n, &err, NULL);
        v->buf = v->vb ? malloc(sizeof(short) * CHUNK * 2) : NULL;
        gmr_heap_soft--;
        if (!v->vb) return -1;
        if (!v->buf) { voice_free(v); return -1; }
        stb_vorbis_info info = stb_vorbis_get_info(v->vb);
        v->channels = info.channels;
        v->rate = (int)info.sample_rate;
    } else {
        return -1;
    }
    v->used = true;
    v->loop = loop;
    v->sound = sound;
    v->gain = s->volume;                  /* 0 too: a track started unheard, to fade in */
    v->handle = next_handle++;
    return v->handle;
}

static const int16_t ima_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
    253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
    11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767 };
static const int8_t ima_index[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

/* decode sample k of the current block into adp_cur */
static void adpcm_step(Voice *v, int k)
{
    const uint8_t *p = v->adp + (size_t)v->adp_block * (4 + CHUNK / 2) + 4;
    int code = (k & 1) ? p[k >> 1] >> 4 : p[k >> 1] & 15;
    int step = ima_step[v->adp_index];
    int delta = step >> 3;
    if (code & 4) delta += step;
    if (code & 2) delta += step >> 1;
    if (code & 1) delta += step >> 2;
    int pred = v->adp_pred + ((code & 8) ? -delta : delta);
    if (pred > 32767) pred = 32767;
    if (pred < -32768) pred = -32768;
    v->adp_pred = pred;
    int index = v->adp_index + ima_index[code & 7];
    v->adp_index = index < 0 ? 0 : index > 88 ? 88 : index;
    v->adp_cur = (short)pred;
}

/* open block b at its first sample; false past the end */
static bool adpcm_block(Voice *v, int b)
{
    int start = b * CHUNK;
    if (start >= v->frames) return false;
    v->adp_block = b;
    v->adp_n = v->frames - start < CHUNK ? v->frames - start : CHUNK;
    const uint8_t *p = v->adp + (size_t)b * (4 + CHUNK / 2);
    int16_t pred16; memcpy(&pred16, p, 2);
    v->adp_pred = pred16;
    v->adp_index = p[2] > 88 ? 88 : p[2];
    v->adp_k = 0;
    adpcm_step(v, 0);
    return true;
}

/* the voice's next frame at the output rate, as a stereo pair; false at end */
static bool voice_next(Voice *v, int out_rate, int *l, int *r)
{
    double step = (double)v->rate / out_rate;
    if (v->pcm) {
        int i = (int)v->pos;
        if (i >= v->frames) {
            if (!v->loop || v->frames == 0) return false;
            v->pos -= v->frames;
            i = (int)v->pos;
        }
        const int16_t *p = v->pcm + i * v->channels;
        int16_t s0, s1;
        /* not memcpy: a call on the console (see gm.h's rd32), every sample */
        const uint8_t *pb = (const uint8_t *)p;
        s0 = (int16_t)(pb[0] | pb[1] << 8);
        s1 = s0;
        if (v->channels > 1) s1 = (int16_t)(pb[2] | pb[3] << 8);
        *l = s0; *r = s1;
        v->pos += step;
        return true;
    }
    if (v->adp) {
        /* a step that runs off the end of a block is dropped, not carried
           into the next one (as when blocks were decoded whole) */
        if (v->adp_k >= v->adp_n) {
            int next = v->adp_n ? v->adp_block + 1 : 0;
            if (!adpcm_block(v, next)) {
                if (!v->loop || !adpcm_block(v, 0)) return false;
            }
        }
        *l = *r = v->adp_cur;
        v->frac += step;
        while (v->frac >= 1) {
            v->frac -= 1;
            if (++v->adp_k < v->adp_n) adpcm_step(v, v->adp_k);
        }
        return true;
    }
    if (v->vb) {
        /* a mono stream decoded as mono: stb_vorbis would spread it to two
           channels only for the mix to sum them again */
        int ch = v->channels == 1 ? 1 : 2;
        while (v->buf_pos >= v->buf_n) {
            v->buf_n = stb_vorbis_get_samples_short_interleaved(v->vb, ch, v->buf, CHUNK * 2);
            v->buf_pos = 0;
            if (v->buf_n == 0) {
                if (!v->loop) return false;
                stb_vorbis_seek_start(v->vb);
                v->buf_n = stb_vorbis_get_samples_short_interleaved(v->vb, ch, v->buf, CHUNK * 2);
                if (v->buf_n == 0) return false;
            }
        }
        *l = v->buf[v->buf_pos * ch];
        *r = v->buf[v->buf_pos * ch + ch - 1];
        v->frac += step;
        while (v->frac >= 1) { v->frac -= 1; v->buf_pos++; }
        return true;
    }
    return false;
}

/* Voice by voice over a block, into 32-bit sums clamped once: the 32
   voices were visited for every sample, playing or not. Integer sums do
   not depend on their order, and a voice ends at the same sample, so the
   output is the same. */
#define MIX_BLOCK 256
void audio_mix(int16_t *out, int frames, int out_rate)
{
    static int32_t acc[2 * MIX_BLOCK];
    for (int base = 0; base < frames; base += MIX_BLOCK) {
        int nf = frames - base < MIX_BLOCK ? frames - base : MIX_BLOCK;
        memset(acc, 0, sizeof(int32_t) * 2 * (size_t)nf);
        for (int k = 0; k < VOICES && !all_paused; k++) {
            Voice *v = &voices[k];
            if (!v->used || v->paused) continue;
            if (v->gain_step != 0) {
                v->gain += v->gain_step * nf / out_rate;
                if (v->gain_step > 0 ? v->gain >= v->gain_to : v->gain <= v->gain_to)
                    v->gain = v->gain_to, v->gain_step = 0;
            }
            for (int f = 0; f < nf; f++) {
                int l, r;
                if (!voice_next(v, out_rate, &l, &r)) { voice_free(v); break; }
                acc[2 * f] += (int)(l * v->gain);
                acc[2 * f + 1] += (int)(r * v->gain);
            }
        }
        int16_t *o = out + 2 * base;
        for (int k = 0; k < 2 * nf; k++)
            o[k] = (int16_t)(acc[k] > 32767 ? 32767 : acc[k] < -32768 ? -32768 : acc[k]);
    }
}

/* `which` is a handle or a sound index, as GML allows; -1 is neither (a
   handle never set, a sound that did not play) and stops nothing: every
   voice stopped there, and Neo-Gensokyo's music with the level's first text */
void audio_stop(int which)
{
    for (int k = 0; k < VOICES; k++)
        if (voices[k].used && (voices[k].handle == which || voices[k].sound == which))
            voice_free(&voices[k]);
}

void audio_stop_all(void)
{
    for (int k = 0; k < VOICES; k++) if (voices[k].used) voice_free(&voices[k]);
}

/* sound_volume, audio_sound_gain: of a sound index, its own volume, for what
   plays now and later; of a handle, that voice's. What is playing gets there
   in ms milliseconds */
void audio_set_volume(int which, double vol, double ms)
{
    if (vol < 0) vol = 0;                 /* Pac-Man ROM's siren, far away: 1.2 minus a distance */
    if (which >= 0 && which < R->g->nsounds) R->g->sounds[which].volume = (float)vol;
    for (int k = 0; k < VOICES; k++) {
        Voice *v = &voices[k];
        if (!v->used || (v->handle != which && v->sound != which)) continue;
        v->gain_to = vol;
        v->gain_step = ms > 0 ? (vol - v->gain) * 1000 / ms : 0;
        if (v->gain_step == 0) v->gain = vol;
    }
}

/* the gain a sound or a voice has, or is going to */
double audio_get_volume(int which)
{
    if (which >= 0 && which < R->g->nsounds) return R->g->sounds[which].volume;
    for (int k = 0; k < VOICES; k++)
        if (voices[k].used && voices[k].handle == which)
            return voices[k].gain_step != 0 ? voices[k].gain_to : voices[k].gain;
    return 1;
}

bool audio_playing(int which)
{
    for (int k = 0; k < VOICES; k++)
        if (voices[k].used && (voices[k].handle == which || voices[k].sound == which))
            return true;
    return false;
}

void audio_pause_all(bool pause) { all_paused = pause; }
void audio_pause_one(int which, bool pause)
{
    for (int k = 0; k < VOICES; k++)
        if (voices[k].used && (voices[k].handle == which || voices[k].sound == which))
            voices[k].paused = pause;
}

/* sound handles and sound indices must not collide: GML hands out handles
   above every index */
void audio_init(void)
{
    next_handle = R->g->nsounds + 100000;
}

void audio_rebase(const Rebase *r)
{
    for (int k = 0; k < VOICES; k++) {
        Voice *v = &voices[k];
        if (!v->used) continue;
        REBASE(r, v->pcm);
        REBASE(r, v->adp);
        if (v->vb) vorbis_rebase(v->vb, r->lo, r->hi, (long)r->delta);
    }
}
