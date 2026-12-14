/* stb_vorbis, compiled on its own: its single-letter macros must not reach
   the rest of the runner (see audio.c). */
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "../third_party/stb_vorbis.c"
