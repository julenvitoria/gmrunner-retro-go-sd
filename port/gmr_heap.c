/* The runner's heap on the console: TLSF (third_party/tlsf) over what is
   left of RAM_EMU after the core's code and BSS.

   The SDK's malloc is the firmware's AHB newlib heap, ~56 KB; the runner
   keeps several hundred KB of instances, variables, strings and decoders,
   and frees as it goes (a `with` list, a string, a destroyed instance every
   frame), which the RAM_EMU bump pool (ram_malloc, no free) cannot serve.
   TLSF: O(1) malloc and free, 4 bytes a block, low fragmentation.

   The names malloc/calloc/realloc/free defined here are renamed to core_*
   by the SDK's objcopy step like every call to them, so they meet; the
   Makefile sets GW_CORE_BRIDGE_DISABLE_SDK_MALLOC so the bridge defines
   neither. Blocks are 4-byte aligned on a 32-bit build, which is all a
   Cortex-M7 needs for a double (VLDR/LDRD take any word address). */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define tlsf_assert(x) ((void)0)
#include "../third_party/tlsf/tlsf.c"

#include "gmr_heap.h"

static tlsf_t heap;
static size_t heap_size, heap_used, heap_peak;
/* the memory it was given, for a save state: the first holds TLSF's control
   structure too */
#define MAX_REGIONS 4
static struct { void *mem; size_t size; pool_t pool; } regions[MAX_REGIONS];
static int nregions;
/* DTCM apart, a TLSF of its own: no wait states, and what is there takes no
   place in the 16 KB data cache, which a walk over a game's instances
   empties several times a frame. Once the game's tables are loaded
   (gmr_heap_fast_first) what is small -- instances, their variables, lists,
   strings -- goes there first; either takes what the other has no room for. */
static tlsf_t fast;
static uintptr_t fast_at, fast_end;
static bool fast_first;
#define FAST_MAX 4096
static inline tlsf_t home(const void *p)
{
    return (uintptr_t)p >= fast_at && (uintptr_t)p < fast_end ? fast : heap;
}
static void *take(size_t n)
{
    if (!n) n = 1;
    void *p = NULL;
    bool f = fast && fast_first && n <= FAST_MAX;
    if (f) p = tlsf_malloc(fast, n);
    if (!p) p = tlsf_malloc(heap, n);
    if (!p && fast && !f) p = tlsf_malloc(fast, n);
    return p;
}
/* for a probe: allocations refused, and the size of the last one */
volatile uint32_t gmr_heap_fails, gmr_heap_fail_size;

static void *refused(size_t n)
{
    gmr_heap_fails++;
    gmr_heap_fail_size = (uint32_t)n;
    if (!gmr_heap_soft) gmr_heap_exhausted(n);
    return NULL;
}

bool gmr_heap_init(void *mem, size_t size)
{
    heap = tlsf_create_with_pool(mem, size);
    heap_size = heap ? size : 0;
    heap_used = heap_peak = 0;
    nregions = 0;
    if (heap) {
        regions[0].mem = mem;
        regions[0].size = size;
        regions[0].pool = tlsf_get_pool(heap);
        nregions = 1;
    }
    return heap != NULL;
}

static void count(void *p, int sign)
{
    if (!p) return;
    size_t n = tlsf_block_size(p);
    if (sign > 0) {
        heap_used += n;
        if (heap_used > heap_peak) heap_peak = heap_used;
    } else heap_used -= n;
}

bool gmr_heap_add(void *mem, size_t size)
{
    if (!heap || !mem || size < 4096 || nregions == MAX_REGIONS) return false;
    pool_t pool = tlsf_add_pool(heap, mem, size);
    if (!pool) return false;
    regions[nregions].mem = mem;
    regions[nregions].size = size;
    regions[nregions].pool = pool;
    nregions++;
    heap_size += size;
    return true;
}

bool gmr_heap_add_fast(void *mem, size_t size)
{
    if (!heap || fast || !mem || size < 16384 || nregions == MAX_REGIONS) return false;
    fast = tlsf_create_with_pool(mem, size);
    if (!fast) return false;
    fast_at = (uintptr_t)mem;
    fast_end = fast_at + size;
    regions[nregions].mem = mem;
    regions[nregions].size = size;
    regions[nregions].pool = tlsf_get_pool(fast);
    nregions++;
    heap_size += size;
    return true;
}

void gmr_heap_fast_first(void) { fast_first = true; }

void *gmr_fast_malloc(size_t n)
{
    void *p = fast ? tlsf_malloc(fast, n) : NULL;
    count(p, 1);
    return p;
}

/* out of memory: the platform may give something back (gmr_main.c drops its
   off-screen frame), and then it is tried once more */
static void *retry(size_t n)
{
    /* not given up for nothing: an allocation the off-screen frame's
       memory with all that is free could still not hold (Tempus Locus asks
       for a 225 KB surface every frame, with ~90 KB free: it lost the
       frame at its start, and the surface did not fit after either) */
    /* nor for an allocation its caller copes without (a surface, an Ogg
       decoder, sprite_add): given back, the frame cannot be had again --
       TLSF rounds a large request up past the very block just freed */
    if (gmr_heap_soft) return NULL;
    static bool retrying;                    /* gmr_heap_unlow's own malloc */
    /* one that did not fit even so is not tried that way again (Tempus
       Locus asks every frame) until 16 KB more is free than then */
    static size_t fail_n, fail_used;
    if (retrying || n >= heap_size || heap_size - heap_used + gmr_heap_low_size() < n + 4096 ||
        (fail_n && n >= fail_n && heap_used + 16384 > fail_used) || !gmr_heap_low()) return NULL;
    void *p = take(n);
    if (!p) {
        retrying = true;
        gmr_heap_unlow();
        retrying = false;
        fail_n = n;
        fail_used = heap_used;
    }
    return p;
}

void *malloc(size_t n)
{
    if (!heap) return NULL;
    void *p = take(n);
    if (!p && !(p = retry(n))) return refused(n);
    count(p, 1);
    return p;
}

void free(void *p)
{
    if (!p || !heap) return;
    count(p, -1);
    tlsf_free(home(p), p);
}

/* tlsf_malloc, not malloc: GCC turns malloc + memset(0) into a call to
   calloc, which here is this function -- an endless tail call */
void *calloc(size_t a, size_t b)
{
    if (!heap || (b && a > SIZE_MAX / b)) return NULL;
    size_t n = a * b;
    void *p = take(n);
    if (!p && !(p = retry(n))) return refused(n);
    count(p, 1);
    memset(p, 0, n);
    return p;
}

/* in the block's own heap, else moved to the other */
static void *resize(void *p, size_t old, size_t n)
{
    tlsf_t h = home(p);
    void *q = tlsf_realloc(h, p, n);
    if (q || !fast) return q;
    q = tlsf_malloc(h == heap ? fast : heap, n);
    if (!q) return NULL;
    memcpy(q, p, old < n ? old : n);
    tlsf_free(h, p);
    return q;
}

void *realloc(void *p, size_t n)
{
    if (!heap) return NULL;
    if (!p) return malloc(n);
    if (!n) { free(p); return NULL; }
    size_t old = tlsf_block_size(p);
    void *q = resize(p, old, n);
    if (!q && !gmr_heap_soft && n < heap_size && heap_size - heap_used + gmr_heap_low_size() >= n + 4096 &&
        gmr_heap_low() && !(q = resize(p, old, n))) gmr_heap_unlow();
    if (!q) return refused(n);
    heap_used -= old;                        /* moved or resized: count the new block */
    count(q, 1);
    return q;
}

void gmr_heap_stats(size_t *size, size_t *used, size_t *peak)
{
    *size = heap_size;
    *used = heap_used;
    *peak = heap_peak;
}

int gmr_heap_regions(void **mem, size_t *size, int max)
{
    int n = nregions < max ? nregions : max;
    for (int k = 0; k < n; k++) {
        mem[k] = regions[k].mem;
        size[k] = regions[k].size;
    }
    return n;
}

/* A free block keeps its two free-list links at the start of its payload,
   and the next block's prev_phys_block in its last word: the rest is
   garbage, zeroed so that a save state of the heap compresses. */
static void scrub_block(void *ptr, size_t size, int used, void *user)
{
    (void)user;
    const size_t keep = 2 * sizeof(void *), tail = sizeof(size_t);
    if (!used && size > keep + tail) memset((char *)ptr + keep, 0, size - keep - tail);
}

void gmr_heap_scrub(void)
{
    for (int k = 0; k < nregions; k++) tlsf_walk_pool(regions[k].pool, scrub_block, NULL);
}
