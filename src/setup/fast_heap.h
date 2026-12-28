#pragma once
#include <stddef.h>
/* A quick memory allocator for the compiler's threads. A compile asks for small pieces of memory millions of times; ps5-kit's heap
   takes a lock for each, and has eight locks for all threads. Here each compiler thread has its own free pieces and needs no lock.
   Every other thread, and every large piece, still uses ps5-kit's heap. */
enum { FAST_HEAPS = 16 };
/* This thread uses heap number index (0 to FAST_HEAPS - 1) until fast_heap_leave. No two threads may use one at the same time. */
void fast_heap_enter(int index);
void fast_heap_leave(void);
/* Gives this thread's empty pages to all heaps, for pieces of any size. Call it after each file: otherwise every heap keeps the most it
   ever needed of every size, and a whole game's files take more memory than the PS5 has. */
void fast_heap_tidy(void);
/* Gives memory that no heap needs now back to ps5-kit's heap, for everyone else. Returns how much.
   No thread may have a heap (between fast_heap_enter and fast_heap_leave) during this. */
size_t fast_heap_release(void);
