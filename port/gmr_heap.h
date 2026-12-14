#pragma once
#include <stdbool.h>
#include <stddef.h>

/* The runner's heap (gmr_heap.c): size bytes at mem, given once at start */
bool gmr_heap_init(void *mem, size_t size);
/* more memory for it (DTCM, AHB): false if refused */
bool gmr_heap_add(void *mem, size_t size);
/* the platform's: called when an allocation fails; true if it gave memory
   back, and the allocation is tried again */
bool gmr_heap_low(void);
/* the pool's size, the bytes in blocks now and at most so far (TLSF block
   sizes, so a little over what was asked) */
void gmr_heap_stats(size_t *size, size_t *used, size_t *peak);
