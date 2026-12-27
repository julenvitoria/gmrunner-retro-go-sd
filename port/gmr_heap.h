#pragma once
#include <stdbool.h>
#include <stddef.h>

/* The runner's heap (gmr_heap.c): size bytes at mem, given once at start */
bool gmr_heap_init(void *mem, size_t size);
/* more memory for it (DTCM, AHB): false if refused */
bool gmr_heap_add(void *mem, size_t size);
/* the fast memory (DTCM), a heap apart; from gmr_heap_fast_first() on, what
   is small goes there first. gmr_fast_malloc: there or NULL, never refused */
bool gmr_heap_add_fast(void *mem, size_t size);
void gmr_heap_fast_first(void);
void *gmr_fast_malloc(size_t n);
/* the platform's: called when an allocation fails; true if it gave memory
   back, and the allocation is tried again */
bool gmr_heap_low(void);
size_t gmr_heap_low_size(void);
void gmr_heap_unlow(void);          /* gmr_heap_low() undone: it did not help */     /* what gmr_heap_low() would give back, 0 if nothing */
/* out of memory for good (the off-screen frame given back already): the
   platform stops the game with a message (gmr_main.c). A refused allocation
   returned NULL to the runner, much of which does not test for it, and on
   the STM32H7 a write through NULL lands in ITCM, the firmware's RAM: it
   corrupted the heap and ended in a HardFault seconds later. */
void gmr_heap_exhausted(size_t n);
/* > 0 while an allocation may fail: its caller copes (the off-screen frame) */
extern volatile int gmr_heap_soft;
/* the pool's size, the bytes in blocks now and at most so far (TLSF block
   sizes, so a little over what was asked) */
void gmr_heap_stats(size_t *size, size_t *used, size_t *peak);
/* the memory the heap was given (at most max regions), for a save state */
int gmr_heap_regions(void **mem, size_t *size, int max);
/* zero the unused bytes of every free block (their links stay) */
void gmr_heap_scrub(void);
