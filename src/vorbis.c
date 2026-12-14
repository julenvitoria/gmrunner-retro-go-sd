/* stb_vorbis, compiled on its own: its single-letter macros must not reach
   the rest of the runner (see audio.c). */
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
/* Smaller decoder state, same samples: every codebook holds a fast Huffman
   table of 2^LENGTH int16 inline (2 KB at the default 10: 73 KB of
   Maldita Castilla's music decoder), and the lookup-1 multiplicands are
   pre-expanded unless DIVIDES_IN_CODEBOOK (30 KB more). With both, that
   decoder is 98 KB instead of 174 and decodes 5% slower (0.13% of a
   run); the mixed output is bit-identical. */
#define STB_VORBIS_FAST_HUFFMAN_LENGTH 8
#define STB_VORBIS_DIVIDES_IN_CODEBOOK
#include "../third_party/stb_vorbis.c"

/* audio.c's voice decoding from the game file, now delta further on (gm.h
   cannot come here: its R and stb_vorbis's macros clash) */
void vorbis_rebase(void *vb, const unsigned char *lo, const unsigned char *hi, long delta)
{
    stb_vorbis *f = vb;
    if (f->stream_start >= lo && f->stream_start <= hi) {
        f->stream += delta;
        f->stream_start += delta;
        f->stream_end += delta;
    }
}
