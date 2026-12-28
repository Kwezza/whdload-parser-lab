/*
 * Native alias-preparation A/B driver. It is linked only with a disposable
 * search.c instrumented by tools/instrument_search_benchmark.py. EClock ticks
 * delimit real setup phases while all result queries remain on resident data.
 */
#include "search.h"
#include "memory.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if WHDF_PLATFORM_AMIGA
#include <exec/memory.h>
#include <dos/dosextens.h>
#include <devices/timer.h>
#include <exec/execbase.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/timer.h>
#endif

static unsigned long phase_ticks[4], phase_at[4], benchmark_frequency;
static unsigned long benchmark_checksum, failures;
static unsigned long benchmark_pass;
static FILE *report;

static int benchmark_printf(const char *format, ...)
{
    va_list arguments;
    int result;
    va_start(arguments, format);
    result = vfprintf(report ? report : stdout, format, arguments);
    va_end(arguments);
    return result;
}

#if WHDF_PLATFORM_AMIGA
struct Device *TimerBase;

typedef struct EClockVal BenchmarkTime;

static BenchmarkTime benchmark_now(void)
{
    BenchmarkTime value;
    ReadEClock(&value);
    return value;
}

static unsigned long benchmark_elapsed(BenchmarkTime start, BenchmarkTime end)
{
    return end.ev_lo - start.ev_lo;
}
#else
#include <time.h>
typedef clock_t BenchmarkTime;

static BenchmarkTime benchmark_now(void)
{
    return clock();
}

static unsigned long benchmark_elapsed(BenchmarkTime start, BenchmarkTime end)
{
    return (unsigned long)(end - start);
}
#endif

void whdf_benchmark_phase(unsigned long stage)
{
    unsigned long now;
    BenchmarkTime value;
    if (stage >= 4)
        return;
    value = benchmark_now();
    now = benchmark_elapsed(
        (BenchmarkTime){0},
        value);
    phase_at[stage] = now;
}

static unsigned long milliseconds(unsigned long ticks)
{
    return ticks / benchmark_frequency * 1000UL +
           ((ticks % benchmark_frequency) * 1000UL +
            benchmark_frequency / 2UL) / benchmark_frequency;
}

static void memory_line(const char *label)
{
#if WHDF_PLATFORM_AMIGA
    benchmark_printf("memory pass=%lu phase=%s chip=%lu chip_largest=%lu fast=%lu "
           "fast_largest=%lu\n",
           benchmark_pass, label,
           (unsigned long)AvailMem(MEMF_CHIP),
           (unsigned long)AvailMem(MEMF_CHIP | MEMF_LARGEST),
           (unsigned long)AvailMem(MEMF_FAST),
           (unsigned long)AvailMem(MEMF_FAST | MEMF_LARGEST));
#else
    benchmark_printf("memory phase=%s unavailable\n", label);
#endif
}

static int raw_read(const char *path, size_t expected, unsigned long *ticks)
{
    unsigned char *buffer = (unsigned char *)whdf_malloc(expected);
    FILE *stream;
    BenchmarkTime start;
    size_t got;
    if (!buffer)
        return 0;
    stream = fopen(path, "rb");
    if (!stream) {
        whdf_free(buffer);
        return 0;
    }
    start = benchmark_now();
    got = fread(buffer, 1, expected, stream);
    *ticks = benchmark_elapsed(start, benchmark_now());
    fclose(stream);
    whdf_free(buffer);
    return got == expected;
}

static int update_checksum(WHDF_SearchSession *search)
{
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow rows[32];
    size_t count, i;
    if (whdf_search_continue_first(search, &continuation) != WHDF_CAT_OK)
        return 0;
    do {
        if (whdf_search_page(search, &continuation, rows,
                             sizeof(rows) / sizeof(rows[0]), &count) !=
            WHDF_CAT_OK)
            return 0;
        for (i = 0; i < count; ++i)
            benchmark_checksum = benchmark_checksum * 33UL +
                                 rows[i].title_index + 1UL;
    } while (count);
    return 1;
}

static int query_once(WHDF_SearchSession *search, WHDF_SearchMode mode,
                      const char *query, unsigned long expected,
                      const char *name, unsigned long operations)
{
    BenchmarkTime start;
    unsigned long total = 0, iteration, ticks;
    size_t length = strlen(query);
    start = benchmark_now();
    for (iteration = 0; iteration < operations; ++iteration) {
        if (whdf_search_query(search, mode,
                              (const unsigned char *)query, length, &total) !=
                WHDF_CAT_OK ||
            total != expected)
            return 0;
        benchmark_checksum = benchmark_checksum * 33UL + total;
    }
    ticks = benchmark_elapsed(start, benchmark_now());
    if (strcmp(name, "blank") == 0 || strcmp(name, "contains") == 0) {
        BenchmarkTime page_start = benchmark_now();
        if (!update_checksum(search))
            return 0;
        ticks += benchmark_elapsed(page_start, benchmark_now());
    }
    benchmark_printf("timing name=%s operations=%lu ticks=%lu ms=%lu\n",
           name, operations, ticks, milliseconds(ticks));
    return 1;
}

static int pages(WHDF_SearchSession *search)
{
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow rows[16];
    BenchmarkTime start;
    unsigned long total, ticks;
    size_t count, i;
    if (whdf_search_query(search, WHDF_SEARCH_STARTS_WITH, NULL, 0, &total) !=
            WHDF_CAT_OK ||
        total != 2904 ||
        whdf_search_continue_first(search, &continuation) != WHDF_CAT_OK)
        return 0;
    start = benchmark_now();
    if (whdf_search_page(search, &continuation, rows, 16, &count) !=
            WHDF_CAT_OK ||
        count != 16)
        return 0;
    ticks = benchmark_elapsed(start, benchmark_now());
    benchmark_printf("timing name=first_page operations=1 ticks=%lu ms=%lu\n",
           ticks, milliseconds(ticks));
    for (i = 0; i < count; ++i)
        benchmark_checksum = benchmark_checksum * 33UL +
                             rows[i].title_index + 1UL;
    start = benchmark_now();
    if (whdf_search_page(search, &continuation, rows, 16, &count) !=
            WHDF_CAT_OK ||
        count != 16)
        return 0;
    ticks = benchmark_elapsed(start, benchmark_now());
    benchmark_printf("timing name=second_page operations=1 ticks=%lu ms=%lu\n",
           ticks, milliseconds(ticks));
    return 1;
}

static int one_pass(const char *path, const char *experiment,
                    unsigned long pass, unsigned long short_operations)
{
    WHDF_Catalogue *catalogue = NULL;
    WHDF_SearchSession *search = NULL;
    WHDF_SearchOptions options;
    WHDF_CatalogueInfo info;
    BenchmarkTime ready, opened, setup;
    unsigned long raw_ticks, open_ticks, setup_ticks, ready_ticks;
    memset(&options, 0, sizeof(options));
    options.cache_budget = 2904UL * sizeof(unsigned long);
    options.algorithm = WHDF_SEARCH_AUTO;
    benchmark_pass = pass;
    memset(phase_at, 0, sizeof(phase_at));
    memset(phase_ticks, 0, sizeof(phase_ticks));
    if (!raw_read(path, 389260UL, &raw_ticks)) {
        fprintf(stderr, "raw read failed\n");
        return 0;
    }
#if WHDF_MEMPROFILE
    if (!whdf_mem_reset()) {
        fprintf(stderr, "memory statistics reset failed\n");
        return 0;
    }
#endif
    benchmark_printf("[pass]\nexperiment=%s\npass=%lu\nraw_ticks=%lu\nraw_ms=%lu\n",
           experiment, pass, raw_ticks, milliseconds(raw_ticks));
    memory_line("before");
    ready = benchmark_now();
    if (whdf_catalogue_open(path, &catalogue) != WHDF_CAT_OK)
        return 0;
    opened = benchmark_now();
    open_ticks = benchmark_elapsed(ready, opened);
    if (whdf_catalogue_info(catalogue, &info) != WHDF_CAT_OK ||
        info.archive_count != 3973 || info.title_count != 2904)
        goto failed;
    setup = benchmark_now();
    if (whdf_search_open(catalogue, &options, &search) != WHDF_CAT_OK)
        goto failed;
    ready_ticks = benchmark_elapsed(ready, benchmark_now());
    setup_ticks = benchmark_elapsed(setup, benchmark_now());
    if (!phase_at[0] || phase_at[0] > phase_at[1] ||
        phase_at[1] > phase_at[2] || phase_at[2] > phase_at[3])
        goto failed;
    phase_ticks[0] = phase_at[1] - phase_at[0];
    phase_ticks[1] = phase_at[2] - phase_at[1];
    phase_ticks[2] = phase_at[3] - phase_at[2];
    benchmark_printf("timing name=open_validate operations=1 ticks=%lu ms=%lu\n",
           open_ticks, milliseconds(open_ticks));
    benchmark_printf("timing name=prefix_prepare operations=1 ticks=%lu ms=%lu\n",
           phase_ticks[0], milliseconds(phase_ticks[0]));
    benchmark_printf("timing name=alias_prepare operations=1 ticks=%lu ms=%lu\n",
           phase_ticks[1], milliseconds(phase_ticks[1]));
    benchmark_printf("timing name=cache_prepare operations=1 ticks=%lu ms=%lu\n",
           phase_ticks[2], milliseconds(phase_ticks[2]));
    benchmark_printf("timing name=search_prepare operations=1 ticks=%lu ms=%lu\n",
           setup_ticks, milliseconds(setup_ticks));
    benchmark_printf("timing name=ready operations=1 ticks=%lu ms=%lu\n",
           ready_ticks, milliseconds(ready_ticks));
    memory_line("ready");
    if (!query_once(search, WHDF_SEARCH_STARTS_WITH, "", 2904, "blank", 1) ||
        !query_once(search, WHDF_SEARCH_STARTS_WITH, "Lotus", 3, "starts",
                    short_operations) ||
        !query_once(search, WHDF_SEARCH_CONTAINS, "Lotus", 3, "contains",
                    1) ||
        !query_once(search, WHDF_SEARCH_EXACT, "Lotus", 1, "exact",
                    short_operations) ||
        !pages(search))
        goto failed;
    whdf_search_close(&search);
    memory_line("session_closed");
    whdf_catalogue_close(&catalogue);
    memory_line("catalogue_closed");
#if WHDF_MEMPROFILE
    {
        WHDF_MemoryStats stats = whdf_mem_stats();
        benchmark_printf("memory_tracking peak=%lu largest=%lu bookkeeping=%lu "
               "allocations=%lu reallocations=%lu failures=%lu live=%lu\n",
               (unsigned long)stats.peak_bytes,
               (unsigned long)stats.largest_request,
               (unsigned long)stats.peak_bookkeeping_bytes,
               (unsigned long)stats.allocations,
               (unsigned long)stats.reallocations,
               (unsigned long)stats.failures,
               (unsigned long)stats.live_blocks);
        if (stats.live_blocks)
            goto failed;
    }
#endif
    benchmark_printf("pass_result=ok checksum=%lu\n", benchmark_checksum);
    if (fflush(report ? report : stdout))
        goto failed;
    return 1;
failed:
    whdf_search_close(&search);
    whdf_catalogue_close(&catalogue);
    ++failures;
    return 0;
}

int main(int argc, char **argv)
{
    int result;
#if WHDF_PLATFORM_AMIGA
    struct MsgPort *port = CreateMsgPort();
    struct timerequest request;
    struct EClockVal clock_value;
    struct ExecBase *exec = (struct ExecBase *)SysBase;
    int cpu;
    if (!port) {
        fprintf(stderr, "cannot create timer port\n");
        return 20;
    }
    memset(&request, 0, sizeof(request));
    request.tr_node.io_Message.mn_ReplyPort = port;
    if (OpenDevice((STRPTR)"timer.device", UNIT_ECLOCK,
                   (struct IORequest *)&request, 0)) {
        DeleteMsgPort(port);
        fprintf(stderr, "cannot open timer.device\n");
        return 20;
    }
    TimerBase = request.tr_node.io_Device;
    benchmark_frequency = ReadEClock(&clock_value);
    cpu = exec->AttnFlags & AFF_68060 ? 68060 :
          exec->AttnFlags & AFF_68040 ? 68040 :
          exec->AttnFlags & AFF_68030 ? 68030 :
          exec->AttnFlags & AFF_68020 ? 68020 :
          exec->AttnFlags & AFF_68010 ? 68010 : 68000;
#else
    benchmark_frequency = (unsigned long)CLOCKS_PER_SEC;
#endif
    unsigned long passes = 5, short_operations = 100, pass, success = 0;
    if (argc < 4 || argc > 5 ||
        (passes = strtoul(argv[3], NULL, 10)) == 0)
        goto usage;
    if (argc == 5) {
        report = fopen(argv[4], "w");
        if (!report)
            goto usage;
    }
    benchmark_printf("benchmark=alias-single-pass experiment=%s frequency=%lu\n",
           argv[2], benchmark_frequency);
#if WHDF_PLATFORM_AMIGA
    benchmark_printf("cpu=%d fpu=%lu os=%u.%u chip_total=%lu fast_total=%lu\n",
           cpu,
           (unsigned long)(exec->AttnFlags &
               (AFF_68881 | AFF_68882 | AFF_FPU40)),
           (unsigned)DOSBase->dl_lib.lib_Version,
           (unsigned)DOSBase->dl_lib.lib_Revision,
           (unsigned long)AvailMem(MEMF_CHIP | MEMF_TOTAL),
           (unsigned long)AvailMem(MEMF_FAST | MEMF_TOTAL));
#endif
    for (pass = 1; pass <= passes; ++pass)
        if (one_pass(argv[1], argv[2], pass, short_operations))
            ++success;
    result = success == passes ? 0 : 20;
    benchmark_printf("benchmark_result=%s passes=%lu valid=%lu failed=%lu "
           "checksum=%lu\n", result ? "failed" : "ok",
           passes, success, failures, benchmark_checksum);
    if (report) {
        int close_failed = fflush(report) != 0;
        if (fclose(report))
            close_failed = 1;
        report = NULL;
        if (close_failed)
            result = 20;
    }
#if WHDF_PLATFORM_AMIGA
    CloseDevice((struct IORequest *)&request);
    TimerBase = NULL;
    DeleteMsgPort(port);
#endif
    return result;
usage:
    if (report)
        fclose(report);
    report = NULL;
#if WHDF_PLATFORM_AMIGA
    CloseDevice((struct IORequest *)&request);
    TimerBase = NULL;
    DeleteMsgPort(port);
#endif
    fprintf(stderr,
            "usage: alias_bench catalogue.cat experiment passes [report]\n");
    return 20;
}
