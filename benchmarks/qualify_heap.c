/* Host debug backend for the Games qualification. Only memory.c calls
 * these functions. Model disjoint holes with no coalescing. Each holds
 * one live request including the real tracking header and guards. */
#include <stdio.h>
#include <stdlib.h>
#include "memory.h"

#if !WHDF_MEMDEBUG || WHDF_PLATFORM_AMIGA
#error Host debug only
#endif

typedef union {
    WHDF_MemoryAlignment alignment;
    unsigned char data[98304];
} Slot;

static Slot pool[32];
static int used[32];

/* Fixed holes fit catalogue sections and staging. The last region models
 * either a large extent, the same bytes split up, or exhausted memory. */
static size_t capacity(int i)
{
    static const size_t holes[] = {
        256, 256, 320, 320, 512, 640, 1536, 1792, 2048, 3072, 6144,
        6656, 6656, 9728, 12288, 48128, 77824, 89088, 95232
    };
    const int count = sizeof(holes) / sizeof(holes[0]);
    if (i < count)
        return holes[i];
    if (getenv("LOW_HEAP"))
        return 0;
    if (getenv("SPLIT_HEAP"))
        return i < count + 9 ? 8192 : 0;
    return i == count ? 73728 : 0;
}

/* First fit in slot order. A denied request must exercise real fallback. */
void *reserve_slot(size_t bytes)
{
    int i;
    for (i = 0; i < 32; ++i)
        if (!used[i] && bytes <= capacity(i)) {
            used[i] = 1;
            fprintf(stderr, "slot %d %zu\n", i, bytes);
            return pool[i].data;
        }
    fprintf(stderr, "denied %zu\n", bytes);
    return NULL;
}

void release_slot(void *block)
{
    int i;
    for (i = 0; i < 32; ++i)
        if (block == pool[i].data && used[i]) {
            used[i] = 0;
            return;
        }
    abort();
}
