#pragma once
#include <stdbool.h>
#include <stddef.h>

/* The runner's heap (gmr_heap.c): size bytes at mem, given once at start */
bool gmr_heap_init(void *mem, size_t size);
/* the pool's size, the bytes in blocks now and at most so far (TLSF block
   sizes, so a little over what was asked) */
void gmr_heap_stats(size_t *size, size_t *used, size_t *peak);
