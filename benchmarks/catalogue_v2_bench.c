/*
 * Resident v2 lifecycle and access benchmark. All catalogue timing starts
 * after timer setup; result bytes are consumed into a deterministic checksum.
 */
#include "catalogue.h"
#include "memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if WHDF_PLATFORM_AMIGA
#include <dos/dosextens.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <devices/timer.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/timer.h>
#else
#include <time.h>
#endif

#if WHDF_PLATFORM_AMIGA
struct Device *TimerBase;
typedef struct EClockVal BenchTime;
#else
typedef clock_t BenchTime;
#endif

static unsigned long frequency, checksum;

static BenchTime now(void)
{
#if WHDF_PLATFORM_AMIGA
    BenchTime value;
    ReadEClock(&value);
    return value;
#else
    return clock();
#endif
}

static unsigned long elapsed(BenchTime start, BenchTime end)
{
#if WHDF_PLATFORM_AMIGA
    return end.ev_lo - start.ev_lo;
#else
    return (unsigned long)(end - start);
#endif
}

static unsigned long milliseconds(unsigned long ticks)
{
    return ticks / frequency * 1000UL +
           ((ticks % frequency) * 1000UL + frequency / 2UL) / frequency;
}

static void consume(const unsigned char *bytes, size_t length)
{
    size_t index;
    for (index = 0; index < length; ++index)
        checksum = checksum * 33UL + bytes[index] + 1UL;
}

static int traverse(WHDF_CatalogueV2 *catalogue,
                    unsigned long *title_ticks, unsigned long *display_ticks,
                    unsigned long *variant_ticks,
                    unsigned long *archive_ticks)
{
    WHDF_CatalogueV2Cursor cursor = {0, 0};
    WHDF_CatalogueV2Info info;
    WHDF_CatalogueV2TitleView title;
    WHDF_CatalogueV2VariantView variant;
    unsigned char output[2050];
    unsigned long title_index, variant_index;
    size_t written;
    BenchTime start;
    if (whdf_catalogue_v2_info(catalogue, &info) != WHDF_CAT_OK)
        return 0;
    start = now();
    for (title_index = 0; title_index < info.title_count; ++title_index) {
        if (whdf_catalogue_v2_title_next(catalogue, &cursor, &title) !=
            WHDF_CAT_OK)
            return 0;
        consume(title.raw, title.raw_length);
    }
    *title_ticks = elapsed(start, now());
    start = now();
    for (title_index = 0; title_index < info.title_count; ++title_index) {
        if (whdf_catalogue_v2_title(catalogue, title_index, &title) !=
                WHDF_CAT_OK ||
            title.display_length >= sizeof(output) ||
            whdf_catalogue_v2_display(
                catalogue, title_index, output, sizeof(output), &written) !=
                WHDF_CAT_OK)
            return 0;
        consume(output, written);
    }
    *display_ticks = elapsed(start, now());
    start = now();
    for (variant_index = 0; variant_index < info.variant_count; ++variant_index) {
        if (whdf_catalogue_v2_variant(catalogue, variant_index, &variant) !=
            WHDF_CAT_OK)
            return 0;
        checksum = checksum * 33UL + variant.size + 1UL;
    }
    *variant_ticks = elapsed(start, now());
    start = now();
    for (title_index = 0; title_index < info.title_count; ++title_index) {
        if (whdf_catalogue_v2_title(catalogue, title_index, &title) !=
            WHDF_CAT_OK)
            return 0;
        for (variant_index = title.first_variant;
             variant_index < title.first_variant + title.variant_count;
             ++variant_index) {
            if (whdf_catalogue_v2_variant(
                    catalogue, variant_index, &variant) != WHDF_CAT_OK ||
                variant.expanded_name_length >= sizeof(output) ||
                whdf_catalogue_v2_archive_name(
                    catalogue, title_index, variant_index, output,
                    sizeof(output), &written) != WHDF_CAT_OK)
                return 0;
            consume(output, written);
        }
    }
    *archive_ticks = elapsed(start, now());
    return 1;
}

static int sample(const char *path, unsigned long pass)
{
    WHDF_CatalogueV2 *catalogue = NULL;
    WHDF_CatalogueV2Info info;
    BenchTime open_start;
    unsigned long open_ticks, close_ticks, title_ticks, display_ticks;
    unsigned long variant_ticks, archive_ticks;
    open_start = now();
    if (whdf_catalogue_v2_open(path, &catalogue) != WHDF_CAT_OK ||
        whdf_catalogue_v2_info(catalogue, &info) != WHDF_CAT_OK)
        return 0;
    open_ticks = elapsed(open_start, now());
    if (!traverse(catalogue, &title_ticks, &display_ticks,
                  &variant_ticks, &archive_ticks))
        return 0;
    open_start = now();
    whdf_catalogue_v2_close(&catalogue);
    close_ticks = elapsed(open_start, now());
    printf("sample path=%s pass=%lu open=%lu/%lums titles=%lu/%lums "
           "display=%lu/%lums variants=%lu/%lums archives=%lu/%lums "
           "close=%lu/%lums count=%lu/%lu checksum=%lu\n",
           path, pass, open_ticks, milliseconds(open_ticks),
           title_ticks, milliseconds(title_ticks),
           display_ticks, milliseconds(display_ticks),
           variant_ticks, milliseconds(variant_ticks),
           archive_ticks, milliseconds(archive_ticks),
           close_ticks, milliseconds(close_ticks),
           info.title_count, info.variant_count, checksum);
    return 1;
}

static int lifecycle(const char *path)
{
    unsigned long cycle;
    WHDF_CatalogueV2 *catalogue = NULL;
    WHDF_CatalogueV2Info initial, current;
    if (whdf_catalogue_v2_open(path, &catalogue) != WHDF_CAT_OK ||
        whdf_catalogue_v2_info(catalogue, &initial) != WHDF_CAT_OK)
        return 0;
    whdf_catalogue_v2_close(&catalogue);
    for (cycle = 0; cycle < 25; ++cycle) {
        if (whdf_catalogue_v2_open(path, &catalogue) != WHDF_CAT_OK ||
            whdf_catalogue_v2_info(catalogue, &current) != WHDF_CAT_OK ||
            current.title_count != initial.title_count ||
            current.variant_count != initial.variant_count)
            return 0;
        whdf_catalogue_v2_close(&catalogue);
    }
#if WHDF_MEMDEBUG
    if (whdf_mem_check() || whdf_mem_stats().live_blocks)
        return 0;
#endif
    printf("lifecycle path=%s cycles=25 result=ok\n", path);
    return 1;
}

int main(int argc, char **argv)
{
    unsigned long pass, timer_overhead;
    int argument;
#if WHDF_PLATFORM_AMIGA
    struct MsgPort *port = CreateMsgPort();
    struct timerequest request;
    struct EClockVal value;
    int marker;
    struct Process *process = (struct Process *)FindTask(NULL);
    if (!port) {
        fprintf(stderr, "cannot create timer port\n");
        return 20;
    }
    memset(&request, 0, sizeof(request));
    request.tr_node.io_Message.mn_ReplyPort = port;
    if (OpenDevice((STRPTR)"timer.device", UNIT_ECLOCK,
                   (struct IORequest *)&request, 0)) {
        DeleteMsgPort(port);
        return 20;
    }
    TimerBase = request.tr_node.io_Device;
    frequency = ReadEClock(&value);
    printf("timer frequency=%lu stack_lower=%08lx stack_upper=%08lx "
           "stack_sample=%08lx\n", frequency,
           (unsigned long)process->pr_Task.tc_SPLower,
           (unsigned long)process->pr_Task.tc_SPUpper,
           (unsigned long)&marker);
#else
    frequency = (unsigned long)CLOCKS_PER_SEC;
    printf("timer frequency=%lu host_clock=cpu\n", frequency);
#endif
    if (argc < 2) {
        fprintf(stderr, "usage: catalogue_v2_bench image [image ...]\n");
        return 20;
    }
    {
        BenchTime start = now(), end;
        for (pass = 0; pass < 10000; ++pass)
            (void)now();
        end = now();
        timer_overhead = elapsed(start, end);
    }
    printf("timer_overhead operations=10001 ticks=%lu ms=%lu\n",
           timer_overhead, milliseconds(timer_overhead));
    for (argument = 1; argument < argc; ++argument) {
        if (!lifecycle(argv[argument]))
            return 20;
        for (pass = 1; pass <= 6; ++pass)
            if (!sample(argv[argument], pass))
                return 20;
    }
#if WHDF_MEMPROFILE || WHDF_MEMDEBUG
    {
        WHDF_MemoryStats stats = whdf_mem_stats();
        printf("memory peak=%lu largest=%lu live=%lu allocations=%lu "
               "releases=%lu failures=%lu\n",
               (unsigned long)stats.peak_bytes,
               (unsigned long)stats.largest_request,
               (unsigned long)stats.live_blocks,
               stats.allocations, stats.releases, stats.failures);
    }
#endif
#if WHDF_PLATFORM_AMIGA
    CloseDevice((struct IORequest *)&request);
    TimerBase = NULL;
    DeleteMsgPort(port);
#endif
    return 0;
}
