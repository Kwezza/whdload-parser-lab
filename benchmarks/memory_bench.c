/*
 * One deterministic allocation workload for release/API and direct-runtime
 * comparisons. Allocation/free calls are in different translation units in the
 * API build; a volatile function pointer prevents folding the direct pair away.
 * clock() reports process CPU time, not a claim about Amiga user-visible speed.
 */
#include "memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#ifdef WHDF_DIRECT_BASELINE
static void *(*volatile allocate_bytes)(size_t) = malloc;
static void (*volatile release_bytes)(void *) = free;
#else
static void *allocate_bytes(size_t n) { return whdf_malloc(n); }
static void release_bytes(void *p) { whdf_free(p); }
#endif

int main(void)
{
    unsigned long i;
    unsigned long checksum = 0;
    clock_t start = clock();
    clock_t elapsed;
    for (i = 0; i < 200000UL; ++i) {
        size_t size = 1 + (size_t)(i % 127);
        unsigned char *p = allocate_bytes(size);
        if (p == NULL) return 20;
        p[0] = (unsigned char)i;
        p[size - 1] = (unsigned char)(i >> 8);
        checksum += p[0] + p[size - 1];
        release_bytes(p);
    }
    elapsed = clock() - start;
    printf("iterations=200000 checksum=%lu cpu_ticks=%lu ticks_per_second=%lu\n",
           checksum, (unsigned long)elapsed, (unsigned long)CLOCKS_PER_SEC);
#if (WHDF_MEMDEBUG || WHDF_MEMPROFILE) && !defined(WHDF_DIRECT_BASELINE)
    {
        WHDF_MemoryStats s = whdf_mem_stats();
        printf("requested_peak=%lu bookkeeping_peak=%lu live=%lu failures=%lu\n",
               (unsigned long)s.peak_bytes,
               (unsigned long)s.peak_bookkeeping_bytes,
               (unsigned long)s.live_bytes, s.failures);
        if (s.live_blocks != 0 || s.errors != 0) return 20;
    }
#endif
    return 0;
}
