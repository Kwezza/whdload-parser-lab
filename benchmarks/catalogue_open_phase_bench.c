/* Native ordinary-open phase diagnosis for v1/v2 catalogue readers. */
#if !WHDF_CATALOGUE_OPEN_DIAG
#error WHDF_CATALOGUE_OPEN_DIAG=1 is required
#endif

#include "catalogue.h"
#include "catalogue_open_diag.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if WHDF_PLATFORM_AMIGA
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/timer.h>
#elif defined(_WIN32)
#include <windows.h>
#else
#include <time.h>
#endif

#define OPEN_PHASE_SECTIONS 10U

typedef unsigned long long BenchU64;

#if WHDF_PLATFORM_AMIGA
struct Device *TimerBase;
typedef struct EClockVal BenchTime;
#elif defined(_WIN32)
typedef LARGE_INTEGER BenchTime;
#else
typedef clock_t BenchTime;
#endif

typedef struct OpenDiagState {
    BenchU64 inclusive[WHDF_OPEN_PHASE_COUNT];
    BenchU64 exclusive[WHDF_OPEN_PHASE_COUNT];
    BenchU64 section_ticks[OPEN_PHASE_SECTIONS];
    BenchU64 phase_start[WHDF_OPEN_PHASE_COUNT];
    BenchU64 section_start[OPEN_PHASE_SECTIONS];
    unsigned long counts[WHDF_OPEN_PHASE_COUNT][WHDF_OPEN_COUNTER_COUNT];
    unsigned long section_counts[OPEN_PHASE_SECTIONS][WHDF_OPEN_COUNTER_COUNT];
    unsigned long hits[WHDF_OPEN_PHASE_COUNT], section_hits[OPEN_PHASE_SECTIONS];
    unsigned int stack[WHDF_OPEN_PHASE_COUNT * 2], stack_size, active;
    BenchU64 active_start;
} OpenDiagState;

typedef struct RawResult {
    BenchU64 ticks;
    unsigned long bytes, chunks, reads, seeks;
    int ok;
} RawResult;

static unsigned long timer_frequency;

static BenchTime bench_now(void)
{
#if WHDF_PLATFORM_AMIGA
    BenchTime value;
    ReadEClock(&value);
    return value;
#elif defined(_WIN32)
    BenchTime value;
    QueryPerformanceCounter(&value);
    return value;
#else
    return clock();
#endif
}

static BenchU64 bench_value(BenchTime value)
{
#if WHDF_PLATFORM_AMIGA
    return ((BenchU64)value.ev_hi << 32) |
           (BenchU64)(unsigned long)value.ev_lo;
#elif defined(_WIN32)
    return (BenchU64)(unsigned long long)value.QuadPart;
#else
    return (BenchU64)value;
#endif
}

static BenchU64 bench_delta(BenchTime start, BenchTime end)
{
    BenchU64 a = bench_value(start), b = bench_value(end);
    return b - a;
}

static unsigned long bench_high(BenchU64 value)
{
    return (unsigned long)(value >> 32);
}

static unsigned long bench_low(BenchU64 value)
{
    return (unsigned long)value;
}

static unsigned long bench_microseconds(BenchU64 value)
{
    BenchU64 whole;
    if (!timer_frequency)
        return 0;
    whole = value / timer_frequency;
    return (unsigned long)(whole * 1000000ULL +
        (value % timer_frequency) * 1000000ULL / timer_frequency);
}

static void open_diag_callback(void *context,
                               const WHDF_CatalogueOpenEvent *event)
{
    OpenDiagState *state = (OpenDiagState *)context;
    BenchU64 now = bench_value(bench_now());
    unsigned int section = event->section;
    if (event->kind == WHDF_OPEN_EVENT_COUNT) {
        state->counts[event->phase][event->counter] += event->amount;
        if (section < OPEN_PHASE_SECTIONS)
            state->section_counts[section][event->counter] += event->amount;
        return;
    }
    if (event->kind == WHDF_OPEN_EVENT_BEGIN) {
        if (state->stack_size)
            state->exclusive[state->stack[state->stack_size - 1]] +=
                now - state->active_start;
        state->phase_start[event->phase] = now;
        ++state->hits[event->phase];
        if (event->phase == WHDF_OPEN_SECTION_READ &&
            section < OPEN_PHASE_SECTIONS) {
            state->section_start[section] = now;
            ++state->section_hits[section];
        }
        state->stack[state->stack_size++] = event->phase;
        state->active_start = now;
        state->active = 1;
        return;
    }
    if (!state->stack_size)
        return;
    state->inclusive[event->phase] += now - state->phase_start[event->phase];
    state->exclusive[event->phase] += now - state->active_start;
    if (event->phase == WHDF_OPEN_SECTION_READ &&
        section < OPEN_PHASE_SECTIONS)
        state->section_ticks[section] += now - state->section_start[section];
    --state->stack_size;
    state->active_start = now;
    state->active = state->stack_size != 0;
}

static const char *phase_name(WHDF_CatalogueOpenPhase phase)
{
    static const char *names[WHDF_OPEN_PHASE_COUNT] = {
        "public_open", "file_open", "header", "directory", "section_allocation",
        "section_read", "prefixes", "titles", "aliases", "variants",
        "archives", "dictionary", "definitions", "extensions", "facts",
        "exceptions", "finalise", "file_close", "release"
    };
    return names[phase];
}

static const char *counter_name(WHDF_CatalogueOpenCounter counter)
{
    static const char *names[WHDF_OPEN_COUNTER_COUNT] = {
        "attempts", "seeks", "reads", "bytes", "chunks", "allocations",
        "records"
    };
    return names[counter];
}

static RawResult raw_sequential_read(const char *path)
{
    RawResult result;
    unsigned char buffer[4096];
    BenchTime start, end;
    size_t amount;
    FILE *file;
    memset(&result, 0, sizeof(result));
    file = fopen(path, "rb");
    if (!file)
        return result;
    ++result.seeks;
    if (fseek(file, 0, SEEK_END) != 0)
        goto done;
    {
        long position = ftell(file);
        if (position < 0)
            goto done;
        result.bytes = (unsigned long)position;
    }
    ++result.seeks;
    if (fseek(file, 0, SEEK_SET) != 0)
        goto done;
    start = bench_now();
    while ((amount = fread(buffer, 1, sizeof(buffer), file)) != 0) {
        ++result.reads;
        ++result.chunks;
    }
    end = bench_now();
    result.ticks = bench_delta(start, end);
    result.ok = !ferror(file);
done:
    fclose(file);
    return result;
}

static void print_ticks(const char *label, BenchU64 ticks)
{
    printf("\"%s\":{\"ticks_hi\":%lu,\"ticks_lo\":%lu,\"us\":%lu}",
           label, bench_high(ticks), bench_low(ticks),
           bench_microseconds(ticks));
}

static void print_json_string(const char *text)
{
    const unsigned char *cursor = (const unsigned char *)text;
    putchar('"');
    while (*cursor) {
        if (*cursor == '\\' || *cursor == '"') {
            putchar('\\');
            putchar(*cursor);
        } else if (*cursor < 32)
            printf("\\u%04x", (unsigned int)*cursor);
        else
            putchar(*cursor);
        ++cursor;
    }
    putchar('"');
}

static int phase_available(const char *kind, WHDF_CatalogueOpenPhase phase)
{
    if (!strcmp(kind, "v1"))
        return phase != WHDF_OPEN_DIRECTORY &&
               phase != WHDF_OPEN_EXCEPTIONS;
    return phase != WHDF_OPEN_ALIASES;
}

static void print_phases(const OpenDiagState *state, const char *kind)
{
    unsigned int phase, counter;
    printf(",\"phases\":{");
    for (phase = 0; phase < WHDF_OPEN_PHASE_COUNT; ++phase) {
        if (phase)
            putchar(',');
        printf("\"%s\":{\"status\":\"%s\",\"hits\":%lu,\"inclusive_us\":%lu,"
               "\"inclusive_ticks_hi\":%lu,\"inclusive_ticks_lo\":%lu,"
               "\"exclusive_us\":%lu,\"exclusive_ticks_hi\":%lu,"
               "\"exclusive_ticks_lo\":%lu,\"counters\":{",
               phase_name((WHDF_CatalogueOpenPhase)phase),
               phase_available(kind, (WHDF_CatalogueOpenPhase)phase) ?
                   "measured" : "N/A",
               state->hits[phase],
               bench_microseconds(state->inclusive[phase]),
               bench_high(state->inclusive[phase]),
               bench_low(state->inclusive[phase]),
               bench_microseconds(state->exclusive[phase]),
               bench_high(state->exclusive[phase]),
               bench_low(state->exclusive[phase]));
        for (counter = 0; counter < WHDF_OPEN_COUNTER_COUNT; ++counter) {
            if (counter)
                putchar(',');
            printf("\"%s\":%lu",
                   counter_name((WHDF_CatalogueOpenCounter)counter),
                   state->counts[phase][counter]);
        }
        printf("}}");
    }
    putchar('}');
}

static void print_sections(const OpenDiagState *state)
{
    unsigned int section, counter;
    printf(",\"sections\":[");
    for (section = 0; section < OPEN_PHASE_SECTIONS; ++section) {
        if (section)
            putchar(',');
        printf("{\"id\":%u,\"read_hits\":%lu,\"read_us\":%lu,"
               "\"read_ticks_hi\":%lu,\"read_ticks_lo\":%lu,\"counters\":{",
               section, state->section_hits[section],
               bench_microseconds(state->section_ticks[section]),
               bench_high(state->section_ticks[section]),
               bench_low(state->section_ticks[section]));
        for (counter = 0; counter < WHDF_OPEN_COUNTER_COUNT; ++counter) {
            if (counter)
                putchar(',');
            printf("\"%s\":%lu",
                   counter_name((WHDF_CatalogueOpenCounter)counter),
                   state->section_counts[section][counter]);
        }
        printf("}}");
    }
    putchar(']');
}

static int diagnose_one(const char *pack, const char *kind, const char *path,
                        unsigned long pass, int full_verify)
{
    OpenDiagState state;
    WHDF_CatalogueOpenObserver observer;
    RawResult raw;
    WHDF_CatalogueCode code, verification = WHDF_CAT_OK;
    unsigned long titles = 0, variants = 0, archives = 0, prefixes = 0;
    BenchTime verify_start, verify_end;
    BenchU64 verify_ticks = 0;
    memset(&state, 0, sizeof(state));
    observer.context = &state;
    observer.event = open_diag_callback;
    if (!strcmp(kind, "v1")) {
        WHDF_Catalogue *catalogue = NULL;
        WHDF_CatalogueInfo info;
        code = whdf_catalogue_open_diagnosed(path, NULL, &observer,
                                            &catalogue);
        if (code == WHDF_CAT_OK &&
            whdf_catalogue_info(catalogue, &info) == WHDF_CAT_OK) {
            titles = info.title_count;
            variants = info.variant_count;
            archives = info.archive_count;
            prefixes = info.prefix_count;
        }
        whdf_catalogue_close_diagnosed(&catalogue, &observer);
        if (full_verify) {
            verify_start = bench_now();
            verification = whdf_catalogue_verify(path);
            verify_end = bench_now();
            verify_ticks = bench_delta(verify_start, verify_end);
        }
    } else {
        WHDF_CatalogueV2 *catalogue = NULL;
        WHDF_CatalogueV2Info info;
        code = whdf_catalogue_v2_open_diagnosed(path, NULL, &observer,
                                               &catalogue);
        if (code == WHDF_CAT_OK &&
            whdf_catalogue_v2_info(catalogue, &info) == WHDF_CAT_OK) {
            titles = info.title_count;
            variants = info.variant_count;
            archives = info.archive_count;
            prefixes = info.prefix_count;
        }
        whdf_catalogue_v2_close_diagnosed(&catalogue, &observer);
        if (full_verify) {
            verify_start = bench_now();
            verification = whdf_catalogue_v2_verify(path);
            verify_end = bench_now();
            verify_ticks = bench_delta(verify_start, verify_end);
        }
    }
    raw = raw_sequential_read(path);
    printf("{\"pack\":");
    print_json_string(pack);
    printf(",\"version\":");
    print_json_string(kind);
    printf(",\"pass\":%lu,\"path\":", pass);
    print_json_string(path);
    printf(",\"ordinary_crc\":\"N/A\",\"open_code\":%u,"
           "\"full_verify_code\":\"%s\","
           "\"titles\":%lu,\"variants\":%lu,\"archives\":%lu,\"prefixes\":%lu,"
           "\"raw_ok\":%u,\"raw_bytes\":%lu,\"raw_reads\":%lu,"
           "\"raw_chunks\":%lu,\"raw_seeks\":%lu,",
           (unsigned int)code,
           full_verify ? "measured" : "N/A",
           titles, variants, archives, prefixes, (unsigned int)raw.ok,
           raw.bytes, raw.reads, raw.chunks, raw.seeks);
    print_ticks("raw_time", raw.ticks);
    printf(",\"full_verify\":{\"requested\":%u,\"code\":%u,",
           full_verify ? 1U : 0U, (unsigned int)verification);
    print_ticks("time", verify_ticks);
    putchar('}');
    print_phases(&state, kind);
    print_sections(&state);
    printf("}\n");
    return code == WHDF_CAT_OK &&
           (!full_verify || verification == WHDF_CAT_OK);
}

int main(int argc, char **argv)
{
    unsigned long pass, passes = 1;
    int index = 1, base_index, full_verify = 0, ok = 1;
#if WHDF_PLATFORM_AMIGA
    struct MsgPort *port = CreateMsgPort();
    struct timerequest request;
    struct EClockVal value;
    if (!port)
        return 20;
    memset(&request, 0, sizeof(request));
    request.tr_node.io_Message.mn_ReplyPort = port;
    if (OpenDevice((STRPTR)"timer.device", UNIT_ECLOCK,
                   (struct IORequest *)&request, 0)) {
        DeleteMsgPort(port);
        return 20;
    }
    TimerBase = request.tr_node.io_Device;
    timer_frequency = ReadEClock(&value);
#elif defined(_WIN32)
    {
        LARGE_INTEGER value;
        if (!QueryPerformanceFrequency(&value))
            return 20;
        timer_frequency = (unsigned long)value.QuadPart;
    }
#else
    timer_frequency = (unsigned long)CLOCKS_PER_SEC;
#endif
    if (index < argc && !strcmp(argv[index], "--passes")) {
        char *end;
        unsigned long value;
        if (index + 1 >= argc)
            return 20;
        value = strtoul(argv[index + 1], &end, 10);
        if (value == 0 || !end || *end) {
            fprintf(stderr, "invalid --passes\n");
            return 20;
        }
        passes = value;
        index += 2;
    }
    if (index < argc && !strcmp(argv[index], "--verify-full")) {
        full_verify = 1;
        ++index;
    }
    if (index + 2 >= argc || ((argc - index) % 3) != 0) {
        fprintf(stderr,
                "usage: catalogue_open_phase_bench [--passes N] "
                "[--verify-full] pack v1.cat v2.cat ...\n");
        ok = 0;
    } else {
        BenchTime start = bench_now(), end;
        BenchU64 overhead;
        unsigned long iteration;
        for (iteration = 0; iteration < 10000UL; ++iteration)
            (void)bench_now();
        end = bench_now();
        overhead = bench_delta(start, end) / 10001ULL;
        printf("{\"timer_frequency\":%lu,",
               timer_frequency);
        print_ticks("timer_overhead", overhead);
        printf(",\"platform\":\"%s\"}\n",
               WHDF_PLATFORM_AMIGA ? "amiga" : "host");
        base_index = index;
        for (pass = 1; pass <= passes && ok; ++pass)
            for (index = base_index; index < argc; index += 3)
                if (!diagnose_one(argv[index], "v1", argv[index + 1],
                                  pass, full_verify) ||
                    !diagnose_one(argv[index], "v2", argv[index + 2],
                                  pass, full_verify))
                    ok = 0;
    }
#if WHDF_PLATFORM_AMIGA
    CloseDevice((struct IORequest *)&request);
    TimerBase = NULL;
    DeleteMsgPort(port);
#endif
    return ok ? 0 : 20;
}
