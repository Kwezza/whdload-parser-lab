/*
 * Paired v1/v2 resident search benchmark. Each sample has exactly one live
 * catalogue and session; warm-up and semantic comparison are separate passes.
 * JSON-lines output contains raw clock values so conversion remains host-side.
 */
#include "search.h"
#include "search_v2.h"
#include "memory.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if WHDF_PLATFORM_AMIGA
#include <devices/timer.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/timer.h>
#elif defined(_WIN32)
#include <windows.h>
#endif

#define BENCH_QUERY_MAX 64u
#define BENCH_PAGE_MAX 32u

typedef struct BenchTicks {
    unsigned long high, low;
} BenchTicks;

typedef struct BenchTiming {
    BenchTicks ready, open, prepare, first_result, query, first_page, display;
    BenchTicks full_browse_index, full_browse_display, raw_read, close;
    BenchTicks query_ticks[BENCH_QUERY_MAX];
    BenchTicks page_ticks[BENCH_QUERY_MAX];
    BenchTicks display_ticks[BENCH_QUERY_MAX];
    unsigned long query_hits[BENCH_QUERY_MAX];
    unsigned long display_operations[BENCH_QUERY_MAX];
    unsigned long browse_rows, browse_page_operations, raw_bytes;
} BenchTiming;

typedef struct BenchConfig {
    const char *v1_path, *v2_path, *corpus_path;
    unsigned long pairs, warmup, iterations;
    size_t page_size, read_buffer, v1_cache, v2_cache;
    WHDF_SearchAlgorithm v1_algorithm, v2_algorithm;
} BenchConfig;

typedef struct BenchQuery {
    WHDF_SearchMode mode;
    unsigned char text[WHDF_SEARCH_TEXT_CAP + 1u];
    size_t length;
} BenchQuery;

typedef struct BenchSemantic {
    unsigned long checksum, hits, browsed, displays;
} BenchSemantic;

typedef struct BenchMemory {
    unsigned long chip, chip_largest, fast, fast_largest;
    unsigned long peak, largest, allocations, failures, live;
    unsigned long resident_chip, resident_chip_largest;
    unsigned long resident_fast, resident_fast_largest;
    unsigned long resident_peak, resident_largest, resident_allocations;
    unsigned long resident_failures, resident_live;
    int system_available, tracked_available;
    int resident_system_available, resident_tracked_available;
} BenchMemory;

#if WHDF_PLATFORM_AMIGA
struct Device *TimerBase;
typedef struct EClockVal BenchInstant;
static struct MsgPort *timer_port;
static struct timerequest timer_request;
#else
typedef unsigned long long BenchInstant;
#endif

static BenchQuery queries[BENCH_QUERY_MAX];
static size_t query_count;
static unsigned long timer_frequency;
static BenchTicks timer_overhead;
static unsigned long timer_overhead_operations;
static FILE *report;

static BenchInstant clock_now(void)
{
#if WHDF_PLATFORM_AMIGA
    BenchInstant value;
    (void)ReadEClock(&value);
    return value;
#elif defined(_WIN32)
    LARGE_INTEGER value;
    QueryPerformanceCounter(&value);
    return ((unsigned long long)value.HighPart << 32) |
           (unsigned long)value.LowPart;
#else
    return (BenchInstant)clock();
#endif
}

static BenchTicks ticks_difference(BenchInstant start, BenchInstant end)
{
    BenchTicks result;
#if WHDF_PLATFORM_AMIGA
    result.low = end.ev_lo - start.ev_lo;
    result.high = end.ev_hi - start.ev_hi -
                  (end.ev_lo < start.ev_lo ? 1UL : 0UL);
#else
    unsigned long long difference = end - start;
    result.low = (unsigned long)(difference & 0xffffffffULL);
    result.high = (unsigned long)(difference >> 32);
#endif
    return result;
}

static void ticks_clear(BenchTicks *ticks)
{
    ticks->high = ticks->low = 0;
}

static void ticks_add(BenchTicks *total, BenchTicks value)
{
    unsigned long previous = total->low;
    total->low += value.low;
    total->high += value.high + (total->low < previous ? 1UL : 0UL);
}

static int ticks_overflow;

static void ticks_add_checked(BenchTicks *total, BenchTicks value)
{
    unsigned long previous_high = total->high;
    ticks_add(total, value);
    if (total->high < previous_high)
        ticks_overflow = 1;
}

static int timer_open(void)
{
#if WHDF_PLATFORM_AMIGA
    struct EClockVal unused;
    timer_port = CreateMsgPort();
    if (!timer_port)
        return 0;
    memset(&timer_request, 0, sizeof(timer_request));
    timer_request.tr_node.io_Message.mn_ReplyPort = timer_port;
    if (OpenDevice((STRPTR)"timer.device", UNIT_ECLOCK,
                   (struct IORequest *)&timer_request, 0)) {
        DeleteMsgPort(timer_port);
        timer_port = NULL;
        return 0;
    }
    TimerBase = timer_request.tr_node.io_Device;
    timer_frequency = ReadEClock(&unused);
#elif defined(_WIN32)
    {
        LARGE_INTEGER value;
        if (!QueryPerformanceFrequency(&value) || value.HighPart)
            return 0;
        timer_frequency = (unsigned long)value.LowPart;
    }
#else
    timer_frequency = (unsigned long)CLOCKS_PER_SEC;
#endif
    return timer_frequency != 0;
}

static void timer_close(void)
{
#if WHDF_PLATFORM_AMIGA
    if (timer_port) {
        CloseDevice((struct IORequest *)&timer_request);
        TimerBase = NULL;
        DeleteMsgPort(timer_port);
        timer_port = NULL;
    }
#endif
}

static unsigned long checksum_bytes(unsigned long checksum,
                                    const unsigned char *bytes,
                                    size_t length)
{
    size_t index;
    for (index = 0; index < length; ++index)
        checksum = checksum * 33UL + bytes[index] + 1UL;
    return checksum;
}

static BenchMemory memory_snapshot(void)
{
    BenchMemory memory;
    memset(&memory, 0, sizeof(memory));
#if WHDF_PLATFORM_AMIGA
    memory.system_available = 1;
    memory.chip = (unsigned long)AvailMem(MEMF_CHIP);
    memory.chip_largest = (unsigned long)AvailMem(MEMF_CHIP | MEMF_LARGEST);
    memory.fast = (unsigned long)AvailMem(MEMF_FAST);
    memory.fast_largest = (unsigned long)AvailMem(MEMF_FAST | MEMF_LARGEST);
#endif
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    memory.tracked_available = 1;
    {
        WHDF_MemoryStats stats = whdf_mem_stats();
        memory.peak = (unsigned long)stats.peak_bytes;
        memory.largest = (unsigned long)stats.largest_request;
        memory.allocations = stats.allocations;
        memory.failures = stats.failures;
        memory.live = (unsigned long)stats.live_blocks;
    }
#endif
    return memory;
}

static void memory_preserve_resident(BenchMemory *memory,
                                     const BenchMemory *resident)
{
    memory->resident_chip = resident->chip;
    memory->resident_chip_largest = resident->chip_largest;
    memory->resident_fast = resident->fast;
    memory->resident_fast_largest = resident->fast_largest;
    memory->resident_peak = resident->peak;
    memory->resident_largest = resident->largest;
    memory->resident_allocations = resident->allocations;
    memory->resident_failures = resident->failures;
    memory->resident_live = resident->live;
    memory->resident_system_available = resident->system_available;
    memory->resident_tracked_available = resident->tracked_available;
}

static void memory_reset(void)
{
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    (void)whdf_mem_reset();
#endif
}

static int parse_unsigned(const char *text, unsigned long maximum,
                          unsigned long *out)
{
    char *end;
    unsigned long value;
    errno = 0;
    value = strtoul(text, &end, 10);
    if (errno || !text[0] || *end || value > maximum)
        return 0;
    *out = value;
    return 1;
}

static int parse_size(const char *text, size_t *out)
{
    unsigned long value;
    if (!parse_unsigned(text, 0x7fffffffUL, &value))
        return 0;
    *out = (size_t)value;
    return 1;
}

static int parse_algorithm(const char *text, WHDF_SearchAlgorithm *out)
{
    if (!strcmp(text, "auto")) {
        *out = WHDF_SEARCH_AUTO;
        return 1;
    }
    if (!strcmp(text, "exhaustive")) {
        *out = WHDF_SEARCH_EXHAUSTIVE;
        return 1;
    }
    return 0;
}

static int parse_mode(const char *text, WHDF_SearchMode *out)
{
    if (!strcmp(text, "starts")) {
        *out = WHDF_SEARCH_STARTS_WITH;
        return 1;
    }
    if (!strcmp(text, "contains")) {
        *out = WHDF_SEARCH_CONTAINS;
        return 1;
    }
    if (!strcmp(text, "exact")) {
        *out = WHDF_SEARCH_EXACT;
        return 1;
    }
    return 0;
}

static int read_corpus(const char *path)
{
    char line[WHDF_SEARCH_TEXT_CAP + 32u];
    FILE *file = fopen(path, "r");
    if (!file)
        return 0;
    query_count = 0;
    while (fgets(line, sizeof(line), file)) {
        char *separator, *newline = line + strlen(line);
        size_t length;
        while (newline > line &&
               (newline[-1] == '\n' || newline[-1] == '\r'))
            *--newline = 0;
        if (!line[0] || line[0] == '#')
            continue;
        separator = strchr(line, '\t');
        if (!separator || query_count >= BENCH_QUERY_MAX)
            goto failed;
        *separator++ = 0;
        length = strlen(separator);
        if (length > WHDF_SEARCH_TEXT_CAP ||
            !parse_mode(line, &queries[query_count].mode))
            goto failed;
        memcpy(queries[query_count].text, separator, length);
        queries[query_count].text[length] = 0;
        queries[query_count].length = length;
        ++query_count;
    }
    if (ferror(file) || !query_count)
        goto failed;
    fclose(file);
    return 1;
failed:
    fclose(file);
    return 0;
}

static int v1_query(WHDF_SearchSession *session, size_t index,
                    unsigned long *total)
{
    BenchQuery *query = &queries[index];
    return whdf_search_query(session, query->mode, query->text,
                             query->length, total) == WHDF_CAT_OK;
}

static int v2_query(WHDF_SearchV2Session *session, size_t index,
                    unsigned long *total)
{
    BenchQuery *query = &queries[index];
    return whdf_search_v2_query(session, query->mode, query->text,
                                query->length, total) == WHDF_CAT_OK;
}

static int semantic_v1(const BenchConfig *config, BenchSemantic *result)
{
    WHDF_Catalogue *catalogue = NULL;
    WHDF_SearchSession *session = NULL;
    WHDF_SearchOptions options;
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow rows[BENCH_PAGE_MAX];
    WHDF_CatalogueCode code;
    unsigned long total;
    size_t qi, row, count;
    const unsigned char *display;
    unsigned int display_length;
    memset(&options, 0, sizeof(options));
    options.cache_budget = config->v1_cache;
    options.algorithm = config->v1_algorithm;
    memset(result, 0, sizeof(*result));
    code = whdf_catalogue_open(config->v1_path, &catalogue);
    if (code != WHDF_CAT_OK)
        return 0;
    code = whdf_search_open(catalogue, &options, &session);
    if (code != WHDF_CAT_OK)
        goto failed;
    for (qi = 0; qi < query_count; ++qi) {
        if (!v1_query(session, qi, &total))
            goto failed;
        result->hits += total;
        code = whdf_search_continue_first(session, &continuation);
        if (code != WHDF_CAT_OK)
            goto failed;
        for (;;) {
            code = whdf_search_page(session, &continuation, rows,
                                    config->page_size, &count);
            if (code != WHDF_CAT_OK)
                goto failed;
            if (!count)
                break;
            for (row = 0; row < count; ++row) {
                result->checksum =
                    result->checksum * 33UL + rows[row].title_index + 1UL;
                code = whdf_catalogue_display_title(
                    catalogue, rows[row].title_index,
                    &display, &display_length);
                if (code != WHDF_CAT_OK)
                    goto failed;
                result->checksum =
                    checksum_bytes(result->checksum, display, display_length);
                ++result->displays;
            }
        }
    }
    code = whdf_search_query(session, WHDF_SEARCH_STARTS_WITH, NULL, 0, &total);
    if (code != WHDF_CAT_OK)
        goto failed;
    result->browsed = total;
    whdf_search_close(&session);
    whdf_catalogue_close(&catalogue);
    return 1;
failed:
    whdf_search_close(&session);
    whdf_catalogue_close(&catalogue);
    return 0;
}

static int semantic_v2(const BenchConfig *config, BenchSemantic *result)
{
    WHDF_CatalogueV2 *catalogue = NULL;
    WHDF_SearchV2Session *session = NULL;
    WHDF_SearchOptions options;
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow rows[BENCH_PAGE_MAX];
    unsigned char display[WHDF_SEARCH_TEXT_CAP + 1u];
    WHDF_CatalogueCode code;
    unsigned long total;
    size_t qi, row, count, written;
    memset(&options, 0, sizeof(options));
    options.cache_budget = config->v2_cache;
    options.algorithm = config->v2_algorithm;
    memset(result, 0, sizeof(*result));
    code = whdf_catalogue_v2_open(config->v2_path, &catalogue);
    if (code != WHDF_CAT_OK)
        return 0;
    code = whdf_search_v2_open(catalogue, &options, &session);
    if (code != WHDF_CAT_OK)
        goto failed;
    for (qi = 0; qi < query_count; ++qi) {
        if (!v2_query(session, qi, &total))
            goto failed;
        result->hits += total;
        code = whdf_search_v2_continue_first(session, &continuation);
        if (code != WHDF_CAT_OK)
            goto failed;
        for (;;) {
            code = whdf_search_v2_page(session, &continuation, rows,
                                       config->page_size, &count);
            if (code != WHDF_CAT_OK)
                goto failed;
            if (!count)
                break;
            for (row = 0; row < count; ++row) {
                result->checksum =
                    result->checksum * 33UL + rows[row].title_index + 1UL;
                code = whdf_catalogue_v2_display(
                    catalogue, rows[row].title_index, display,
                    sizeof(display), &written);
                if (code != WHDF_CAT_OK)
                    goto failed;
                result->checksum =
                    checksum_bytes(result->checksum, display, written);
                ++result->displays;
            }
        }
    }
    code = whdf_search_v2_query(
        session, WHDF_SEARCH_STARTS_WITH, NULL, 0, &total);
    if (code != WHDF_CAT_OK)
        goto failed;
    result->browsed = total;
    whdf_search_v2_close(&session);
    whdf_catalogue_v2_close(&catalogue);
    return 1;
failed:
    whdf_search_v2_close(&session);
    whdf_catalogue_v2_close(&catalogue);
    return 0;
}

static int raw_sequential_read(const char *path, size_t capacity,
                               BenchTicks *elapsed,
                               unsigned long *bytes_read)
{
    unsigned char *buffer =
        (unsigned char *)whdf_malloc(capacity);
    FILE *file;
    BenchInstant start;
    size_t count;
    unsigned long overflow = 0;
    if (!buffer)
        return 0;
    file = fopen(path, "rb");
    if (!file) {
        whdf_free(buffer);
        return 0;
    }
    ticks_clear(elapsed);
    *bytes_read = 0;
    for (;;) {
        start = clock_now();
        count = fread(buffer, 1, capacity, file);
        ticks_add_checked(elapsed, ticks_difference(start, clock_now()));
        if (!count)
            break;
        if ((unsigned long)count > 0xffffffffUL - *bytes_read)
            overflow = 1;
        *bytes_read += (unsigned long)count;
    }
    if (ferror(file))
        overflow = 1;
    fclose(file);
    whdf_free(buffer);
    return !overflow && !ticks_overflow;
}

static int run_v1(const BenchConfig *config, BenchTiming *timing,
                  BenchMemory *memory)
{
    WHDF_Catalogue *catalogue = NULL;
    WHDF_SearchSession *session = NULL;
    WHDF_SearchOptions options;
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow rows[BENCH_PAGE_MAX];
    WHDF_CatalogueCode code, last_code = WHDF_CAT_OK;
    BenchInstant launch_start, start;
    BenchMemory resident;
    unsigned long iteration, total;
    size_t qi, count, row;
    const unsigned char *display;
    unsigned int display_length;
    memset(&options, 0, sizeof(options));
    options.cache_budget = config->v1_cache;
    options.algorithm = config->v1_algorithm;
    memset(timing, 0, sizeof(*timing));
    memory_reset();
    launch_start = clock_now();
    start = clock_now();
    code = whdf_catalogue_open(config->v1_path, &catalogue);
    timing->open = ticks_difference(start, clock_now());
    if (code != WHDF_CAT_OK)
        return 0;
    start = clock_now();
    code = whdf_search_open(catalogue, &options, &session);
    {
        BenchInstant ready_end = clock_now();
        timing->prepare = ticks_difference(start, ready_end);
        timing->ready = ticks_difference(launch_start, ready_end);
    }
    if (code != WHDF_CAT_OK)
        goto failed;

    code = whdf_search_query(session, WHDF_SEARCH_STARTS_WITH,
                             NULL, 0, &total);
    if (code != WHDF_CAT_OK ||
        whdf_search_continue_first(session, &continuation) != WHDF_CAT_OK)
        goto failed;
    code = whdf_search_page(session, &continuation, rows,
                            config->page_size, &count);
    if (code != WHDF_CAT_OK)
        goto failed;
    for (row = 0; row < count; ++row) {
        code = whdf_catalogue_display_title(
            catalogue, rows[row].title_index, &display, &display_length);
        if (code != WHDF_CAT_OK)
            goto failed;
    }
    timing->first_result = ticks_difference(launch_start, clock_now());
    if (!count)
        goto failed;
    resident = memory_snapshot();

    for (iteration = 0; iteration < config->iterations; ++iteration)
        for (qi = 0; qi < query_count; ++qi) {
            start = clock_now();
            code = whdf_search_query(
                session, queries[qi].mode, queries[qi].text,
                queries[qi].length, &total);
            ticks_add_checked(&timing->query_ticks[qi],
                              ticks_difference(start, clock_now()));
            if (code != WHDF_CAT_OK)
                goto failed;
            timing->query_hits[qi] = total;
            if (whdf_search_continue_first(session, &continuation) !=
                    WHDF_CAT_OK)
                goto failed;
            start = clock_now();
            code = whdf_search_page(
                session, &continuation, rows, config->page_size, &count);
            ticks_add_checked(&timing->page_ticks[qi],
                              ticks_difference(start, clock_now()));
            if (code != WHDF_CAT_OK)
                goto failed;
            for (row = 0; row < count; ++row) {
                start = clock_now();
                code = whdf_catalogue_display_title(
                    catalogue, rows[row].title_index, &display,
                    &display_length);
                ticks_add_checked(&timing->display_ticks[qi],
                                  ticks_difference(start, clock_now()));
                if (code != WHDF_CAT_OK)
                    goto failed;
                ++timing->display_operations[qi];
            }
        }

    for (qi = 0; qi < query_count; ++qi) {
        ticks_add_checked(&timing->query, timing->query_ticks[qi]);
        ticks_add_checked(&timing->first_page, timing->page_ticks[qi]);
        ticks_add_checked(&timing->display, timing->display_ticks[qi]);
    }

    for (iteration = 0; iteration < config->iterations; ++iteration) {
        if (whdf_search_query(session, WHDF_SEARCH_STARTS_WITH,
                              NULL, 0, &total) != WHDF_CAT_OK ||
            whdf_search_continue_first(session, &continuation) != WHDF_CAT_OK)
            goto failed;
        for (;;) {
            BenchInstant page_start = clock_now();
            last_code = whdf_search_page(session, &continuation, rows,
                                         config->page_size, &count);
            ticks_add_checked(&timing->full_browse_index,
                              ticks_difference(page_start, clock_now()));
            ++timing->browse_page_operations;
            if (last_code != WHDF_CAT_OK)
                goto failed;
            if (!count)
                break;
        }
        if (whdf_search_continue_first(session, &continuation) != WHDF_CAT_OK)
            goto failed;
        for (;;) {
            last_code = whdf_search_page(session, &continuation, rows,
                                         config->page_size, &count);
            if (last_code != WHDF_CAT_OK)
                goto failed;
            if (!count)
                break;
            for (row = 0; row < count; ++row) {
                start = clock_now();
                last_code = whdf_catalogue_display_title(
                    catalogue, rows[row].title_index, &display,
                    &display_length);
                ticks_add_checked(&timing->full_browse_display,
                                  ticks_difference(start, clock_now()));
                if (last_code != WHDF_CAT_OK)
                    goto failed;
                ++timing->browse_rows;
            }
        }
    }

    start = clock_now();
    whdf_search_close(&session);
    whdf_catalogue_close(&catalogue);
    timing->close = ticks_difference(start, clock_now());
    *memory = memory_snapshot();
    memory_preserve_resident(memory, &resident);
    if (!raw_sequential_read(config->v1_path, config->read_buffer,
                             &timing->raw_read, &timing->raw_bytes))
        return 0;
    if (ticks_overflow)
        return 0;
    return 1;
failed:
    whdf_search_close(&session);
    whdf_catalogue_close(&catalogue);
    return 0;
}

static int run_v2(const BenchConfig *config, BenchTiming *timing,
                  BenchMemory *memory)
{
    WHDF_CatalogueV2 *catalogue = NULL;
    WHDF_SearchV2Session *session = NULL;
    WHDF_SearchOptions options;
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow rows[BENCH_PAGE_MAX];
    WHDF_CatalogueCode code, last_code = WHDF_CAT_OK;
    BenchInstant launch_start, start;
    BenchMemory resident;
    unsigned char display[WHDF_SEARCH_TEXT_CAP + 1u];
    unsigned long iteration, total;
    size_t qi, count, row, written;
    memset(&options, 0, sizeof(options));
    options.cache_budget = config->v2_cache;
    options.algorithm = config->v2_algorithm;
    memset(timing, 0, sizeof(*timing));
    memory_reset();
    launch_start = clock_now();
    start = clock_now();
    code = whdf_catalogue_v2_open(config->v2_path, &catalogue);
    timing->open = ticks_difference(start, clock_now());
    if (code != WHDF_CAT_OK)
        return 0;
    start = clock_now();
    code = whdf_search_v2_open(catalogue, &options, &session);
    {
        BenchInstant ready_end = clock_now();
        timing->prepare = ticks_difference(start, ready_end);
        timing->ready = ticks_difference(launch_start, ready_end);
    }
    if (code != WHDF_CAT_OK)
        goto failed;

    code = whdf_search_v2_query(session, WHDF_SEARCH_STARTS_WITH,
                                NULL, 0, &total);
    if (code != WHDF_CAT_OK ||
        whdf_search_v2_continue_first(session, &continuation) != WHDF_CAT_OK)
        goto failed;
    code = whdf_search_v2_page(session, &continuation, rows,
                               config->page_size, &count);
    if (code != WHDF_CAT_OK)
        goto failed;
    for (row = 0; row < count; ++row) {
        code = whdf_catalogue_v2_display(
            catalogue, rows[row].title_index, display,
            sizeof(display), &written);
        if (code != WHDF_CAT_OK)
            goto failed;
    }
    timing->first_result = ticks_difference(launch_start, clock_now());
    if (!count)
        goto failed;
    resident = memory_snapshot();

    for (iteration = 0; iteration < config->iterations; ++iteration)
        for (qi = 0; qi < query_count; ++qi) {
            start = clock_now();
            code = whdf_search_v2_query(
                session, queries[qi].mode, queries[qi].text,
                queries[qi].length, &total);
            ticks_add_checked(&timing->query_ticks[qi],
                              ticks_difference(start, clock_now()));
            if (code != WHDF_CAT_OK)
                goto failed;
            timing->query_hits[qi] = total;
            if (whdf_search_v2_continue_first(session, &continuation) !=
                    WHDF_CAT_OK)
                goto failed;
            start = clock_now();
            code = whdf_search_v2_page(
                session, &continuation, rows, config->page_size, &count);
            ticks_add_checked(&timing->page_ticks[qi],
                              ticks_difference(start, clock_now()));
            if (code != WHDF_CAT_OK)
                goto failed;
            for (row = 0; row < count; ++row) {
                start = clock_now();
                code = whdf_catalogue_v2_display(
                    catalogue, rows[row].title_index, display,
                    sizeof(display), &written);
                ticks_add_checked(&timing->display_ticks[qi],
                                  ticks_difference(start, clock_now()));
                if (code != WHDF_CAT_OK)
                    goto failed;
                ++timing->display_operations[qi];
            }
        }

    for (qi = 0; qi < query_count; ++qi) {
        ticks_add_checked(&timing->query, timing->query_ticks[qi]);
        ticks_add_checked(&timing->first_page, timing->page_ticks[qi]);
        ticks_add_checked(&timing->display, timing->display_ticks[qi]);
    }

    for (iteration = 0; iteration < config->iterations; ++iteration) {
        if (whdf_search_v2_query(session, WHDF_SEARCH_STARTS_WITH,
                                 NULL, 0, &total) != WHDF_CAT_OK ||
            whdf_search_v2_continue_first(session, &continuation) !=
                WHDF_CAT_OK)
            goto failed;
        for (;;) {
            BenchInstant page_start = clock_now();
            last_code = whdf_search_v2_page(
                session, &continuation, rows, config->page_size, &count);
            ticks_add_checked(&timing->full_browse_index,
                              ticks_difference(page_start, clock_now()));
            ++timing->browse_page_operations;
            if (last_code != WHDF_CAT_OK)
                goto failed;
            if (!count)
                break;
        }
        if (whdf_search_v2_continue_first(session, &continuation) !=
                WHDF_CAT_OK)
            goto failed;
        for (;;) {
            last_code = whdf_search_v2_page(
                session, &continuation, rows, config->page_size, &count);
            if (last_code != WHDF_CAT_OK)
                goto failed;
            if (!count)
                break;
            for (row = 0; row < count; ++row) {
                start = clock_now();
                last_code = whdf_catalogue_v2_display(
                    catalogue, rows[row].title_index, display,
                    sizeof(display), &written);
                ticks_add_checked(&timing->full_browse_display,
                                  ticks_difference(start, clock_now()));
                if (last_code != WHDF_CAT_OK)
                    goto failed;
                ++timing->browse_rows;
            }
        }
    }

    start = clock_now();
    whdf_search_v2_close(&session);
    whdf_catalogue_v2_close(&catalogue);
    timing->close = ticks_difference(start, clock_now());
    *memory = memory_snapshot();
    memory_preserve_resident(memory, &resident);
    if (!raw_sequential_read(config->v2_path, config->read_buffer,
                             &timing->raw_read, &timing->raw_bytes))
        return 0;
    if (ticks_overflow)
        return 0;
    return 1;
failed:
    whdf_search_v2_close(&session);
    whdf_catalogue_v2_close(&catalogue);
    return 0;
}

static void json_string(const char *text)
{
    const unsigned char *p = (const unsigned char *)text;
    fputc('"', report);
    while (*p) {
        if (*p == '"' || *p == '\\')
            fprintf(report, "\\%c", *p);
        else if (*p < 0x20 || *p >= 0x80)
            fprintf(report, "\\u%04x", (unsigned int)*p);
        else
            fputc(*p, report);
        ++p;
    }
    fputc('"', report);
}

static const char *mode_name(WHDF_SearchMode mode)
{
    if (mode == WHDF_SEARCH_STARTS_WITH)
        return "starts";
    if (mode == WHDF_SEARCH_CONTAINS)
        return "contains";
    return "exact";
}

static const char *algorithm_name(WHDF_SearchAlgorithm algorithm)
{
    return algorithm == WHDF_SEARCH_AUTO ? "auto" : "exhaustive";
}

static void json_phase(const char *name, BenchTicks ticks,
                       unsigned long operations)
{
    fprintf(report, "\"%s\":{\"ticks_hi\":%lu,\"ticks_lo\":%lu,"
                    "\"operations\":%lu}", name,
            ticks.high, ticks.low, operations);
}

static void print_sample(unsigned long pair, int trial, int warmup,
                         const char *format,
                         const char *order, const BenchConfig *config,
                         const BenchTiming *timing,
                         const BenchSemantic *semantic,
                         const BenchMemory *memory)
{
    unsigned long query_operations = config->iterations *
                                     (unsigned long)query_count;
    unsigned long display_operations = 0;
    int is_v1 = !strcmp(format, "v1");
    size_t query_index;
    for (query_index = 0; query_index < query_count; ++query_index)
        display_operations += timing->display_operations[query_index];
    fprintf(report,
            "{\"type\":\"%s\",\"pair\":%lu,\"trial\":%d,"
            "\"format\":\"%s\",\"order\":\"%s\",\"algorithm\":\"%s\","
            "\"cache_budget\":%lu,\"frequency\":%lu,\"phases\":{",
            warmup ? "warmup" : "sample", pair, trial, format, order,
            algorithm_name(is_v1 ? config->v1_algorithm :
                           config->v2_algorithm),
            (unsigned long)(is_v1 ? config->v1_cache : config->v2_cache),
            timer_frequency);
    json_phase("ready", timing->ready, 1);
    fputc(',', report);
    json_phase("open", timing->open, 1);
    fputc(',', report);
    json_phase("prepare", timing->prepare, 1);
    fputc(',', report);
    json_phase("first_result", timing->first_result, 1);
    fputc(',', report);
    json_phase("query", timing->query, query_operations);
    fputc(',', report);
    json_phase("first_page", timing->first_page, query_operations);
    fputc(',', report);
    json_phase("display", timing->display,
               display_operations ? display_operations : 1);
    fputc(',', report);
    json_phase("full_browse_index", timing->full_browse_index,
               timing->browse_page_operations);
    fputc(',', report);
    json_phase("full_browse_display", timing->full_browse_display,
               timing->browse_rows ? timing->browse_rows : 1);
    fputc(',', report);
    json_phase("raw_read", timing->raw_read, 1);
    fputc(',', report);
    json_phase("close", timing->close, 1);
    fprintf(report, "},\"per_query\":[");
    for (query_index = 0; query_index < query_count; ++query_index) {
        if (query_index)
            fputc(',', report);
        fprintf(report, "{\"index\":%lu,\"mode\":",
                (unsigned long)query_index);
        json_string(mode_name(queries[query_index].mode));
        fprintf(report, ",\"hits\":%lu,\"query\":{",
                timing->query_hits[query_index]);
        json_phase("ticks", timing->query_ticks[query_index],
                   config->iterations);
        fprintf(report, "},\"page\":{");
        json_phase("ticks", timing->page_ticks[query_index],
                   config->iterations);
        fprintf(report, "},\"display\":{");
        json_phase("ticks", timing->display_ticks[query_index],
                   timing->display_operations[query_index] ?
                       timing->display_operations[query_index] : 1);
        fprintf(report, "}}");
    }
    fprintf(report,
            "],\"raw_bytes\":%lu,\"checksum\":%lu,\"hits\":%lu,\"browsed\":%lu,"
            "\"displays\":%lu,\"memory\":{\"chip\":%lu,"
            "\"chip_largest\":%lu,\"fast\":%lu,\"fast_largest\":%lu,"
            "\"peak\":%lu,\"largest\":%lu,\"allocations\":%lu,"
            "\"failures\":%lu,\"live\":%lu,\"system_available\":%d,"
            "\"tracked_available\":%d},\"resident_memory\":{"
            "\"chip\":%lu,\"chip_largest\":%lu,\"fast\":%lu,"
            "\"fast_largest\":%lu,\"peak\":%lu,\"largest\":%lu,"
            "\"allocations\":%lu,\"failures\":%lu,\"live\":%lu,"
            "\"system_available\":%d,\"tracked_available\":%d}}\n",
            timing->raw_bytes, semantic->checksum,
            semantic->hits, semantic->browsed,
            semantic->displays, memory->chip, memory->chip_largest,
            memory->fast, memory->fast_largest, memory->peak,
            memory->largest, memory->allocations, memory->failures,
            memory->live, memory->system_available,
            memory->tracked_available, memory->resident_chip,
            memory->resident_chip_largest, memory->resident_fast,
            memory->resident_fast_largest, memory->resident_peak,
            memory->resident_largest, memory->resident_allocations,
            memory->resident_failures, memory->resident_live,
            memory->resident_system_available,
            memory->resident_tracked_available);
}

static int run_sample(const BenchConfig *config, int v2,
                      BenchTiming *timing, BenchMemory *memory)
{
    ticks_overflow = 0;
    return v2 ? run_v2(config, timing, memory) :
                run_v1(config, timing, memory);
}

static void usage(void)
{
    fprintf(stderr,
        "usage: search_compare_bench --v1 v1.cat --v2 v2.cat\n"
        "       --corpus queries.txt [--pairs 6] [--warmup 1]\n"
        "       [--iterations 1] [--page-size 20] [--read-buffer 16384|32768]\n"
        "       [--algorithm auto|exhaustive]\n"
        "       [--v1-algorithm ...] [--v2-algorithm ...] [--cache bytes]\n"
        "       [--v1-cache bytes] [--v2-cache bytes] [--output report.jsonl]\n"
        "corpus: one starts|contains|exact TAB literal query per line\n");
}

static int parse_arguments(int argc, char **argv, BenchConfig *config,
                           const char **output_path)
{
    int index;
    WHDF_SearchAlgorithm algorithm;
    unsigned long value;
    size_t size;
    for (index = 1; index < argc; ++index) {
        if (!strcmp(argv[index], "--v1") && index + 1 < argc)
            config->v1_path = argv[++index];
        else if (!strcmp(argv[index], "--v2") && index + 1 < argc)
            config->v2_path = argv[++index];
        else if (!strcmp(argv[index], "--corpus") && index + 1 < argc)
            config->corpus_path = argv[++index];
        else if (!strcmp(argv[index], "--output") && index + 1 < argc)
            *output_path = argv[++index];
        else if (!strcmp(argv[index], "--pairs") && index + 1 < argc &&
                 parse_unsigned(argv[++index], 1000UL, &config->pairs))
            ;
        else if (!strcmp(argv[index], "--warmup") && index + 1 < argc &&
                 parse_unsigned(argv[++index], 100UL, &config->warmup))
            ;
        else if (!strcmp(argv[index], "--iterations") && index + 1 < argc &&
                 parse_unsigned(argv[++index], 100000UL,
                                &config->iterations) &&
                 config->iterations)
            ;
        else if (!strcmp(argv[index], "--page-size") && index + 1 < argc &&
                 parse_size(argv[++index], &size) && size &&
                 size <= BENCH_PAGE_MAX)
            config->page_size = size;
        else if (!strcmp(argv[index], "--read-buffer") && index + 1 < argc &&
                 parse_size(argv[++index], &size) &&
                 (size == 16384u || size == 32768u))
            config->read_buffer = size;
        else if (!strcmp(argv[index], "--algorithm") && index + 1 < argc &&
                 parse_algorithm(argv[++index], &algorithm))
            config->v1_algorithm = config->v2_algorithm = algorithm;
        else if (!strcmp(argv[index], "--v1-algorithm") &&
                 index + 1 < argc &&
                 parse_algorithm(argv[++index], &config->v1_algorithm))
            ;
        else if (!strcmp(argv[index], "--v2-algorithm") &&
                 index + 1 < argc &&
                 parse_algorithm(argv[++index], &config->v2_algorithm))
            ;
        else if (!strcmp(argv[index], "--cache") && index + 1 < argc &&
                 parse_size(argv[++index], &size))
            config->v1_cache = config->v2_cache = size;
        else if (!strcmp(argv[index], "--v1-cache") && index + 1 < argc &&
                 parse_size(argv[++index], &config->v1_cache))
            ;
        else if (!strcmp(argv[index], "--v2-cache") && index + 1 < argc &&
                 parse_size(argv[++index], &config->v2_cache))
            ;
        else
            return 0;
    }
    value = config->pairs;
    return config->v1_path && config->v2_path && config->corpus_path &&
           value >= 6UL && !(value & 1UL) && config->warmup != 0;
}

int main(int argc, char **argv)
{
    BenchConfig config;
    BenchTiming timing;
    BenchMemory memory;
    BenchSemantic v1_semantic, v2_semantic, unvalidated;
    const char *output_path = NULL;
    unsigned long pair, warm;
    size_t qi;
    int status = 20;
    memset(&config, 0, sizeof(config));
    memset(&unvalidated, 0, sizeof(unvalidated));
    config.pairs = 6;
    config.warmup = 1;
    config.iterations = 1;
    config.page_size = 20;
    config.read_buffer = 16384;
    if (!parse_arguments(argc, argv, &config, &output_path)) {
        usage();
        return status;
    }
    if (!read_corpus(config.corpus_path)) {
        fprintf(stderr, "invalid corpus: %s\n", config.corpus_path);
        return status;
    }
    if (!timer_open()) {
        fprintf(stderr, "timer setup failed\n");
        return status;
    }
    {
        BenchInstant overhead_start = clock_now(), overhead_end;
        unsigned long operation;
        timer_overhead_operations = 10000UL;
        for (operation = 0; operation < timer_overhead_operations; ++operation)
            (void)clock_now();
        overhead_end = clock_now();
        timer_overhead = ticks_difference(overhead_start, overhead_end);
    }
    if (output_path) {
        report = fopen(output_path, "w");
        if (!report) {
            fprintf(stderr, "cannot open output: %s\n", output_path);
            timer_close();
            return status;
        }
    } else
        report = stdout;
    fprintf(report,
            "{\"type\":\"header\",\"schema\":1,\"frequency\":%lu,"
            "\"pairs\":%lu,\"warmup\":%lu,\"iterations\":%lu,"
            "\"page_size\":%lu,\"read_buffer\":%lu,\"timer_overhead\":{"
            "\"operations\":%lu,\"ticks_hi\":%lu,\"ticks_lo\":%lu},"
            "\"query_count\":%lu,\"v1_path\":",
            timer_frequency, config.pairs, config.warmup, config.iterations,
            (unsigned long)config.page_size,
            (unsigned long)config.read_buffer, timer_overhead_operations,
            timer_overhead.high, timer_overhead.low,
            (unsigned long)query_count);
    json_string(config.v1_path);
    fprintf(report, ",\"v2_path\":");
    json_string(config.v2_path);
    fprintf(report, ",\"corpus\":");
    json_string(config.corpus_path);
    fprintf(report, ",\"queries\":[");
    for (qi = 0; qi < query_count; ++qi) {
        if (qi)
            fputc(',', report);
        fprintf(report, "{\"mode\":");
        json_string(mode_name(queries[qi].mode));
        fprintf(report, ",\"text\":");
        json_string((const char *)queries[qi].text);
        fputc('}', report);
    }
    fprintf(report, "]}\n");
    for (warm = 0; warm < config.warmup; ++warm) {
        if ((warm & 1UL) == 0UL) {
            if (!run_sample(&config, 0, &timing, &memory))
                goto failed_warmup;
            print_sample(warm + 1, 0, 1, "v1", "AB", &config, &timing,
                         &unvalidated, &memory);
            if (!run_sample(&config, 1, &timing, &memory))
                goto failed_warmup;
            print_sample(warm + 1, 1, 1, "v2", "AB", &config, &timing,
                         &unvalidated, &memory);
        } else {
            if (!run_sample(&config, 1, &timing, &memory))
                goto failed_warmup;
            print_sample(warm + 1, 0, 1, "v2", "BA", &config, &timing,
                         &unvalidated, &memory);
            if (!run_sample(&config, 0, &timing, &memory))
                goto failed_warmup;
            print_sample(warm + 1, 1, 1, "v1", "BA", &config, &timing,
                         &unvalidated, &memory);
        }
    }
    if (!semantic_v1(&config, &v1_semantic) ||
        !semantic_v2(&config, &v2_semantic) ||
        v1_semantic.checksum != v2_semantic.checksum ||
        v1_semantic.hits != v2_semantic.hits ||
        v1_semantic.browsed != v2_semantic.browsed ||
        v1_semantic.displays != v2_semantic.displays) {
        fprintf(stderr, "separate semantic pass failed\n");
        goto done;
    }
    fprintf(report,
            "{\"type\":\"semantic\",\"result\":\"ok\",\"checksum\":%lu,"
            "\"hits\":%lu,\"browsed\":%lu,\"displays\":%lu}\n",
            v1_semantic.checksum, v1_semantic.hits,
            v1_semantic.browsed, v1_semantic.displays);
    for (pair = 1; pair <= config.pairs; ++pair) {
        if ((pair & 1UL) == 1UL) {
            if (!run_sample(&config, 0, &timing, &memory))
                goto failed_trial;
            print_sample(pair, 0, 0, "v1", "AB", &config, &timing,
                         &v1_semantic, &memory);
            if (!run_sample(&config, 1, &timing, &memory))
                goto failed_trial;
            print_sample(pair, 1, 0, "v2", "AB", &config, &timing,
                         &v2_semantic, &memory);
        } else {
            if (!run_sample(&config, 1, &timing, &memory))
                goto failed_trial;
            print_sample(pair, 0, 0, "v2", "BA", &config, &timing,
                         &v2_semantic, &memory);
            if (!run_sample(&config, 0, &timing, &memory))
                goto failed_trial;
            print_sample(pair, 1, 0, "v1", "BA", &config, &timing,
                         &v1_semantic, &memory);
        }
    }
    status = 0;
    goto done;
failed_warmup:
    fprintf(stderr, "warm-up trial failed\n");
    goto done;
failed_trial:
    fprintf(stderr, "benchmark trial failed\n");
done:
    if (output_path)
        fclose(report);
    timer_close();
    return status;
}
