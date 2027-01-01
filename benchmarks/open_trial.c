/* Matched ordinary v2 opens. Keep reporting and release outside timing. */
#include "memory.h"
#include "catalogue.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if WHDF_PLATFORM_AMIGA
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/timer.h>
struct Device *TimerBase;
static struct timerequest request;
#endif
#define CHECK(x)                                                                       \
    do {                                                                               \
        if (!(x)) {                                                                    \
            printf("ERROR %d\n", __LINE__);                                            \
            exit(10);                                                                  \
        }                                                                              \
    } while (0)
#define OK(x) CHECK((x) == WHDF_CAT_OK)
typedef unsigned long UL;
static UL hz;
static UL now(void)
{
#if WHDF_PLATFORM_AMIGA
    struct EClockVal v;
    hz = ReadEClock(&v);
    return v.ev_lo;
#else
    hz = CLOCKS_PER_SEC;
    return (UL)clock();
#endif
}

#ifdef OPEN_CALLS
#include "open_calls.h"
#endif

#if WHDF_CATALOGUE_OPEN_DIAG
#include "catalogue_open_diag.h"
static UL begin[WHDF_OPEN_PHASE_COUNT], elapsed[WHDF_OPEN_PHASE_COUNT];
static UL reads, bytes, seeks;

/* Inclusive intervals. Nested validators share a traversal. */
static void observe(void *context, const WHDF_CatalogueOpenEvent *event)
{
    unsigned p = event->phase;
    (void)context;
    if (event->kind == WHDF_OPEN_EVENT_BEGIN)
        begin[p] = now();
    else if (event->kind == WHDF_OPEN_EVENT_END)
        elapsed[p] += now() - begin[p];
    else if (event->counter == WHDF_OPEN_READS)
        reads += event->amount;
    else if (event->counter == WHDF_OPEN_BYTES)
        bytes += event->amount;
    else if (event->counter == WHDF_OPEN_SEEKS)
        seeks += event->amount;
}
static const WHDF_CatalogueOpenObserver observer = {NULL, observe};
#endif

#ifdef OPEN_TEST_WRAP
/* GNU ld redirects ordinary test calls without changing their fixtures. */
WHDF_CatalogueCode __wrap_whdf_catalogue_v2_open(
    const char *path, WHDF_CatalogueV2 **out)
{
    return whdf_catalogue_v2_open_diagnosed(path, NULL, &observer, out);
}
#else
/* Reopen from scratch each pass. Verify separately when requested. */
int main(int argc, char **argv)
{
    WHDF_CatalogueV2 *cat = NULL;
    WHDF_CatalogueV2Info info;
    UL start, ticks;
    int pass;
    CHECK(argc == 2 || argc == 3);
#if WHDF_PLATFORM_AMIGA
    request.tr_node.io_Message.mn_ReplyPort = CreateMsgPort();
    CHECK(request.tr_node.io_Message.mn_ReplyPort);
    CHECK(!OpenDevice((STRPTR) "timer.device", UNIT_ECLOCK,
                      (struct IORequest *)&request, 0));
    TimerBase = request.tr_node.io_Device;
#endif

#ifdef OPEN_CALLS
    /* Approximate per-call clock cost including the empty loop. */
    start = now();
    for (pass = 0; pass < 1000; ++pass)
        (void)now();
    printf("CLOCK1001 %lu\n", now() - start);
#endif
    for (pass = 0; pass < 2; ++pass) {
#if WHDF_CATALOGUE_OPEN_DIAG
        unsigned i;
        memset(elapsed, 0, sizeof(elapsed));
        reads = bytes = seeks = 0;
        start = now();
        OK(whdf_catalogue_v2_open_diagnosed(argv[1], NULL, &observer, &cat));
#else
        start = now();
        OK(whdf_catalogue_v2_open(argv[1], &cat));
#endif
        ticks = now() - start;
        OK(whdf_catalogue_v2_info(cat, &info));
        printf("OPEN %d %lu %lu %lu\n", pass, hz, ticks, (UL)info.title_count);
#if WHDF_CATALOGUE_OPEN_DIAG
        printf("IO %lu %lu %lu\nPHASE", reads, bytes, seeks);
        for (i = 0; i < WHDF_OPEN_PHASE_COUNT; ++i)
            printf(" %lu", elapsed[i]);
        puts("");
#endif
#ifdef OPEN_CALLS
        printf("CALLS %lu %lu %lu %lu %lu %lu\n", reading.calls, reading.ticks,
               seeking.calls, seeking.ticks, allocating.calls, allocating.ticks);
        reading.calls = reading.ticks = seeking.calls = seeking.ticks = 0;
        allocating.calls = allocating.ticks = 0;
#endif
        whdf_catalogue_v2_close(&cat);
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
        {
            WHDF_MemoryStats stats = whdf_mem_stats();
            printf("MEM %lu %lu %lu %lu\n", (UL)stats.peak_bytes,
                   (UL)stats.largest_request, (UL)stats.live_bytes, stats.errors);
            CHECK(!stats.live_bytes && !stats.errors);
        }
#endif
    }
    if (argc == 3) {
        start = now();
        OK(whdf_catalogue_v2_verify(argv[1]));
        printf("VERIFY %lu\n", now() - start);
    }
#if WHDF_PLATFORM_AMIGA
    CloseDevice((struct IORequest *)&request);
    DeleteMsgPort(request.tr_node.io_Message.mn_ReplyPort);
#endif
    puts("DONE");
    return 0;
}
#endif
