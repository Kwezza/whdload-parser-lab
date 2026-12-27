/*
 * Resident search benchmark for host and original 68000 validation. It times
 * complete operations with a host CPU clock or Amiga DateStamp wall clock,
 * checks simple expected totals and prints caller-visible result checksums so
 * native output can be compared with host evidence. No importer/CLI link.
 */
#include "search.h"
#include "memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if WHDF_PLATFORM_AMIGA
#include <exec/memory.h>
#include <dos/dos.h>
#include <proto/dos.h>
#include <proto/exec.h>
#endif

static unsigned long checksum;

#if WHDF_PLATFORM_AMIGA
typedef struct DateStamp WHDF_BenchmarkTime;

static WHDF_BenchmarkTime benchmark_now(void)
{
    WHDF_BenchmarkTime value;
    DateStamp(&value);
    return value;
}

static unsigned long benchmark_elapsed(WHDF_BenchmarkTime start,
                                       WHDF_BenchmarkTime end)
{
    long days = end.ds_Days - start.ds_Days;
    long minutes = end.ds_Minute - start.ds_Minute;
    long ticks = end.ds_Tick - start.ds_Tick;
    return (unsigned long)(days * 4320000L + minutes * 3000L + ticks);
}

#define WHDF_BENCHMARK_HZ 50UL
#else
typedef clock_t WHDF_BenchmarkTime;

static WHDF_BenchmarkTime benchmark_now(void)
{
    return clock();
}

static unsigned long benchmark_elapsed(WHDF_BenchmarkTime start,
                                       WHDF_BenchmarkTime end)
{
    return (unsigned long)(end - start);
}

#define WHDF_BENCHMARK_HZ ((unsigned long)CLOCKS_PER_SEC)
#endif

static void memory_snapshot(const char *phase)
{
#if WHDF_PLATFORM_AMIGA
    printf("memory phase=%s chip=%lu chip_largest=%lu fast=%lu "
           "fast_largest=%lu\n", phase,
           (unsigned long)AvailMem(MEMF_CHIP),
           (unsigned long)AvailMem(MEMF_CHIP | MEMF_LARGEST),
           (unsigned long)AvailMem(MEMF_FAST),
           (unsigned long)AvailMem(MEMF_FAST | MEMF_LARGEST));
#else
    printf("memory phase=%s unavailable\n", phase);
#endif
    fflush(stdout);
}

static void timing(const char *label, unsigned long elapsed,
                   unsigned long operations)
{
    unsigned long milliseconds =
        (elapsed * 1000UL + (WHDF_BENCHMARK_HZ / 2)) /
        WHDF_BENCHMARK_HZ;
    unsigned long microseconds = elapsed / WHDF_BENCHMARK_HZ * 1000000UL /
                                 (operations ? operations : 1) +
                                 elapsed % WHDF_BENCHMARK_HZ * 1000000UL /
                                     (WHDF_BENCHMARK_HZ *
                                      (operations ? operations : 1));
    printf("timing name=%s operations=%lu ticks=%lu ms=%lu ms_per_op=%lu "
           "us_per_op=%lu checksum=%lu\n",
           label, operations, (unsigned long)elapsed, milliseconds,
           operations ? milliseconds / operations : 0, microseconds, checksum);
    fflush(stdout);
}

static int query(WHDF_SearchSession *search, WHDF_SearchMode mode,
                 const char *text, unsigned long expected)
{
    unsigned long total;
    WHDF_CatalogueCode code =
        whdf_search_query(search, mode, (const unsigned char *)text,
                          strlen(text), &total);
    if (code != WHDF_CAT_OK || (expected != 0xffffffffUL && total != expected))
        return 0;
    checksum = checksum * 33UL + total;
    return 1;
}

static int page(WHDF_SearchSession *search, size_t capacity,
                unsigned long *advanced)
{
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow rows[32];
    size_t count;
    if (capacity > sizeof(rows) / sizeof(rows[0]) ||
        whdf_search_continue_first(search, &continuation) != WHDF_CAT_OK ||
        whdf_search_page(search, &continuation, rows, capacity, &count) !=
            WHDF_CAT_OK)
        return 0;
    *advanced = 0;
    while (*advanced < count) {
        checksum = checksum * 33UL + rows[*advanced].title_index + 1;
        ++*advanced;
    }
    return 1;
}

static int fresh_query(WHDF_SearchSession *search, WHDF_SearchMode mode,
                       const char *text, unsigned long *elapsed)
{
    WHDF_BenchmarkTime start;
    if (!query(search, WHDF_SEARCH_EXACT, "no-such-title", 0))
        return 0;
    start = benchmark_now();
    if (!query(search, mode, text, 0xffffffffUL))
        return 0;
    *elapsed += benchmark_elapsed(start, benchmark_now());
    return 1;
}

static int repeated_fresh(WHDF_SearchSession *search, WHDF_SearchMode mode,
                          const char *text, unsigned long operations,
                          unsigned long *elapsed)
{
    unsigned long i;
    for (i = 0; i < operations; ++i)
        if (!fresh_query(search, mode, text, elapsed))
            return 0;
    return 1;
}

static int repeated_query(WHDF_SearchSession *search, WHDF_SearchMode mode,
                          const char *text, unsigned long operations,
                          unsigned long *elapsed)
{
    unsigned long i;
    WHDF_BenchmarkTime start = benchmark_now();
    for (i = 0; i < operations; ++i)
        if (!query(search, mode, text, 0xffffffffUL))
            return 0;
    *elapsed += benchmark_elapsed(start, benchmark_now());
    return 1;
}

static int incremental(WHDF_SearchSession *search, unsigned long operations,
                       unsigned long *elapsed)
{
    static const char *const sequence[] = {"L", "Lo", "Lot", "Lotu", "Lotus"};
    unsigned long i, item;
    WHDF_BenchmarkTime start = benchmark_now();
    for (i = 0; i < operations; ++i) {
        /* Starting again at L forces the first query fresh and the next four
         * to be append-only narrowing. */
        for (item = 0; item < sizeof(sequence) / sizeof(sequence[0]); ++item)
            if (!query(search, WHDF_SEARCH_STARTS_WITH, sequence[item],
                       0xffffffffUL))
                return 0;
    }
    *elapsed += benchmark_elapsed(start, benchmark_now());
    return 1;
}

static int subsequent_pages(WHDF_SearchSession *search,
                            unsigned long operations, unsigned long *first,
                            unsigned long *subsequent)
{
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow rows[16];
    unsigned long i, shown = 0, total;
    size_t count, row;
    WHDF_BenchmarkTime start;
    for (i = 0; i < operations; ++i) {
        if (whdf_search_query(search, WHDF_SEARCH_STARTS_WITH, NULL, 0,
                              &total) != WHDF_CAT_OK ||
            whdf_search_continue_first(search, &continuation) != WHDF_CAT_OK)
            return 0;
        start = benchmark_now();
        if (whdf_search_page(search, &continuation, rows, 16, &count) !=
                WHDF_CAT_OK)
            return 0;
        *first += benchmark_elapsed(start, benchmark_now());
        for (row = 0; row < count; ++row)
            checksum = checksum * 33UL + rows[row].title_index + 1;
        start = benchmark_now();
        if (whdf_search_page(search, &continuation, rows, 16, &count) !=
                WHDF_CAT_OK)
            return 0;
        *subsequent += benchmark_elapsed(start, benchmark_now());
        for (row = 0; row < count; ++row)
            checksum = checksum * 33UL + rows[row].title_index + 1;
        shown += (unsigned long)count;
    }
    checksum += shown;
    return 1;
}

static int open_session(const WHDF_Catalogue *catalogue,
                        WHDF_SearchSession **search, int cached,
                        unsigned long *elapsed)
{
    WHDF_SearchOptions options;
    WHDF_CatalogueInfo info;
    WHDF_BenchmarkTime start;
    memset(&options, 0, sizeof(options));
    options.algorithm = WHDF_SEARCH_AUTO;
    if (cached) {
        if (whdf_catalogue_info(catalogue, &info) != WHDF_CAT_OK)
            return 0;
        options.cache_budget =
            (size_t)info.title_count * sizeof(unsigned long);
    }
    start = benchmark_now();
    if (whdf_search_open(catalogue, &options, search) != WHDF_CAT_OK)
        return 0;
    *elapsed = benchmark_elapsed(start, benchmark_now());
    return 1;
}

int main(int argc, char **argv)
{
    WHDF_Catalogue *catalogue = NULL;
    WHDF_SearchSession *uncached = NULL, *cached = NULL;
    WHDF_CatalogueInfo info;
    WHDF_BenchmarkTime start;
    unsigned long elapsed = 0, first_page = 0, next_page = 0;
    unsigned long operations = argc > 2 ? strtoul(argv[2], NULL, 10) : 1;
    unsigned long advanced;
    WHDF_CatalogueCode code;
    char *end;
    if (argc < 2 || argc > 4 || operations == 0)
        goto usage;
    if (argc >= 3) {
        operations = strtoul(argv[2], &end, 10);
        if (*end || operations == 0 || operations > 1000000UL)
            goto usage;
    }
    if (argc == 4 && !freopen(argv[3], "w", stdout))
        goto usage;
    memory_snapshot("before");
    start = benchmark_now();
    code = whdf_catalogue_open(argv[1], &catalogue);
    if (code != WHDF_CAT_OK)
        goto failed;
    timing("catalogue_open", benchmark_elapsed(start, benchmark_now()), 1);
    if (whdf_catalogue_info(catalogue, &info) != WHDF_CAT_OK)
        goto failed;
    printf("fixture titles=%lu variants=%lu archives=%lu\n",
           info.title_count, info.variant_count, info.archive_count);
    memory_snapshot("catalogue_open");
    if (!open_session(catalogue, &uncached, 0, &elapsed))
        goto failed;
    timing("session_uncached", elapsed, 1);
    elapsed = 0;
    if (!open_session(catalogue, &cached, 1, &elapsed))
        goto failed;
    timing("session_cached", elapsed, 1);
    memory_snapshot("search_sessions");

    elapsed = 0;
    if (!repeated_query(uncached, WHDF_SEARCH_STARTS_WITH, "",
                        operations, &elapsed))
        goto failed;
    timing("blank_browse_uncached", elapsed, operations);
    elapsed = 0;
    if (!repeated_query(uncached, WHDF_SEARCH_STARTS_WITH, "L",
                        operations, &elapsed))
        goto failed;
    timing("single_prefix_uncached", elapsed, operations);
    elapsed = 0;
    if (!incremental(uncached, operations, &elapsed))
        goto failed;
    timing("incremental_uncached_five_queries", elapsed, operations * 5);
    elapsed = 0;
    if (!incremental(cached, operations, &elapsed))
        goto failed;
    timing("incremental_cached_five_queries", elapsed, operations * 5);
    elapsed = 0;
    if (!repeated_fresh(cached, WHDF_SEARCH_STARTS_WITH, "Lotus",
                        operations, &elapsed))
        goto failed;
    timing("fresh_prefix_cached", elapsed, operations);
    elapsed = 0;
    if (!repeated_fresh(uncached, WHDF_SEARCH_STARTS_WITH, "Lotus",
                        operations, &elapsed))
        goto failed;
    timing("fresh_prefix_uncached", elapsed, operations);
    elapsed = 0;
    if (!repeated_query(uncached, WHDF_SEARCH_EXACT, "Lotus",
                        operations, &elapsed))
        goto failed;
    timing("exact", elapsed, operations);
    elapsed = 0;
    if (!repeated_query(uncached, WHDF_SEARCH_CONTAINS, "Lotus",
                        operations, &elapsed))
        goto failed;
    timing("contains_uncached", elapsed, operations);
    elapsed = 0;
    if (!query(cached, WHDF_SEARCH_CONTAINS, "Lotus", 0xffffffffUL))
        goto failed;
    if (!repeated_query(cached, WHDF_SEARCH_CONTAINS, "Lotus",
                        operations, &elapsed))
        goto failed;
    timing("contains_cached", elapsed, operations);
    elapsed = 0;
    if (!repeated_query(uncached, WHDF_SEARCH_STARTS_WITH,
                        "no-such-search-title", operations, &elapsed))
        goto failed;
    timing("no_result", elapsed, operations);
    elapsed = 0;
    if (!repeated_query(uncached, WHDF_SEARCH_STARTS_WITH,
                        "4th and Inches", operations, &elapsed))
        goto failed;
    timing("alias", elapsed, operations);
    if (!subsequent_pages(uncached, operations, &first_page, &next_page))
        goto failed;
    timing("first_page", first_page, operations);
    timing("second_page", next_page, operations);
    if (info.title_count == 2904) {
        if (!query(uncached, WHDF_SEARCH_STARTS_WITH, "Lotus", 3) ||
            !page(uncached, 32, &advanced) || advanced != 3)
            goto failed;
    } else {
        if (!query(uncached, WHDF_SEARCH_STARTS_WITH, "",
                   info.title_count) ||
            !page(uncached, 32, &advanced) ||
            advanced != (info.title_count < 32 ? info.title_count : 32))
            goto failed;
    }
#if WHDF_MEMPROFILE
    {
        WHDF_MemoryStats stats = whdf_mem_stats();
        printf("tracked peak=%lu largest=%lu bookkeeping=%lu live=%lu\n",
               (unsigned long)stats.peak_bytes,
               (unsigned long)stats.largest_request,
               (unsigned long)stats.peak_bookkeeping_bytes,
               (unsigned long)stats.live_blocks);
    }
#endif
    whdf_search_close(&cached);
    whdf_search_close(&uncached);
    memory_snapshot("sessions_closed");
    whdf_catalogue_close(&catalogue);
    memory_snapshot("catalogue_closed");
    printf("search benchmark: ok checksum=%lu\n", checksum);
    return 0;
failed:
    whdf_search_close(&cached);
    whdf_search_close(&uncached);
    whdf_catalogue_close(&catalogue);
    fprintf(stderr, "search benchmark failed code=%d\n", (int)code);
    return 20;
usage:
    fprintf(stderr,
            "usage: search_bench catalogue.cat [operations 1..1000000] "
            "[report.txt]\n");
    return 20;
}
