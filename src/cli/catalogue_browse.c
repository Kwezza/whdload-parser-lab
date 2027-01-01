/*
 * Resident catalogue browser for terminal and redirected scripts. The command
 * owns presentation, command state and both optional readers; engine state is
 * borrowed or closed in strict search-before-catalogue order.
 */
#include "search_v2.h"
#include "cli_break.h"
#include "memory.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if WHDF_PLATFORM_AMIGA
#include <devices/timer.h>
#include <exec/memory.h>
#include <exec/tasks.h>
#include <proto/exec.h>
#include <proto/timer.h>
#elif defined(_WIN32)
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#endif

#define BROWSE_LINE_CAP 1024u
#define BROWSE_NAME_CAP 1024u
#define BROWSE_PAGE_MAX 20u

typedef struct BrowseTicks {
    unsigned long high, low;
} BrowseTicks;

#if WHDF_PLATFORM_AMIGA
struct Device *TimerBase;
typedef struct EClockVal BrowseInstant;
static struct MsgPort *browse_timer_port;
static struct timerequest browse_timer_request;
#else
typedef unsigned long long BrowseInstant;
#endif

typedef struct BrowseClient {
    int v2, query_valid;
    size_t page_size, displayed;
    unsigned char query[WHDF_SEARCH_TEXT_CAP];
    size_t query_length;
    WHDF_SearchMode mode;
    WHDF_Catalogue *catalogue_v1;
    WHDF_CatalogueV2 *catalogue_v2;
    WHDF_SearchSession *search_v1;
    WHDF_SearchV2Session *search_v2;
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow rows[BROWSE_PAGE_MAX];
    unsigned long matches;
    size_t cache_budget, index_budget;
    int index_file;
    WHDF_SearchV2Index index_kind;
    WHDF_SearchV2IndexInfo index_info;
    WHDF_SearchV2StoragePolicy v2_policy;
    WHDF_SearchV2StorageInfo storage;
#if WHDF_MEMDEBUG
    size_t fail_search_allocation;
    int fail_search_set;
#endif
    FILE *timing_stream;
    unsigned long timer_frequency, timing_sequence;
    BrowseInstant open_start;
    int timing_enabled, initial_page;
    char path[BROWSE_LINE_CAP];
} BrowseClient;

static BrowseInstant browse_clock_now(void)
{
#if WHDF_PLATFORM_AMIGA
    BrowseInstant value = {0, 0};
    if (TimerBase)
        (void)ReadEClock(&value);
    return value;
#elif defined(_WIN32)
    LARGE_INTEGER value;
    QueryPerformanceCounter(&value);
    return ((unsigned long long)value.HighPart << 32) |
           (unsigned long long)(unsigned long)value.LowPart;
#else
    return (BrowseInstant)clock();
#endif
}

static BrowseTicks browse_elapsed(BrowseInstant start, BrowseInstant end)
{
    BrowseTicks ticks;
#if WHDF_PLATFORM_AMIGA
    ticks.low = end.ev_lo - start.ev_lo;
    ticks.high = end.ev_hi - start.ev_hi -
                 (end.ev_lo < start.ev_lo ? 1UL : 0UL);
#else
    unsigned long long value = end - start;
    ticks.low = (unsigned long)(value & 0xffffffffUL);
    ticks.high = (unsigned long)(value >> 32);
#endif
    return ticks;
}

static int browse_timer_open(BrowseClient *client, const char *path)
{
    if (!path)
        return 1;
    /* A report must never replace a catalogue or an earlier run. */
#if WHDF_PLATFORM_AMIGA
    {
        FILE *prior = fopen(path, "rb");
        if (prior) {
            fclose(prior);
            return 0;
        }
        client->timing_stream = fopen(path, "w");
    }
#elif defined(_WIN32)
    {
        int descriptor = _open(path, _O_CREAT | _O_EXCL | _O_WRONLY |
                               _O_BINARY, _S_IREAD | _S_IWRITE);
        if (descriptor < 0)
            return 0;
        client->timing_stream = _fdopen(descriptor, "wb");
        if (!client->timing_stream)
            _close(descriptor);
    }
#else
    client->timing_stream = fopen(path, "wx");
#endif
    if (!client->timing_stream)
        return 0;
#if WHDF_PLATFORM_AMIGA
    {
        struct EClockVal value;
        browse_timer_port = CreateMsgPort();
        if (!browse_timer_port)
            return 0;
        memset(&browse_timer_request, 0, sizeof(browse_timer_request));
        browse_timer_request.tr_node.io_Message.mn_ReplyPort =
            browse_timer_port;
        if (OpenDevice((STRPTR)"timer.device", UNIT_ECLOCK,
                       (struct IORequest *)&browse_timer_request, 0)) {
            DeleteMsgPort(browse_timer_port);
            browse_timer_port = NULL;
            return 0;
        }
        TimerBase = browse_timer_request.tr_node.io_Device;
        client->timer_frequency = ReadEClock(&value);
    }
#elif defined(_WIN32)
    {
        LARGE_INTEGER value;
        if (!QueryPerformanceFrequency(&value) || value.HighPart)
            return 0;
        client->timer_frequency = (unsigned long)value.LowPart;
    }
#else
    client->timer_frequency = (unsigned long)CLOCKS_PER_SEC;
#endif
    if (!client->timer_frequency)
        return 0;
    client->timing_enabled = 1;
    return 1;
}

static void browse_timer_close(BrowseClient *client)
{
    if (client->timing_stream) {
        fclose(client->timing_stream);
        client->timing_stream = NULL;
    }
#if WHDF_PLATFORM_AMIGA
    if (browse_timer_port) {
        CloseDevice((struct IORequest *)&browse_timer_request);
        TimerBase = NULL;
        DeleteMsgPort(browse_timer_port);
        browse_timer_port = NULL;
    }
#endif
    client->timing_enabled = 0;
}

/* Defer text formatting until after the measured page has been flushed.
 * One command has at most 20 rows. Long variant lists drain in batches. */
typedef struct Sample {
    const char *name;
    BrowseTicks ticks;
    unsigned long operations;
} Sample;
static Sample pending[48];
static size_t used;

static int drain_samples(BrowseClient *client)
{
    size_t i;
    for (i = 0; i < used; ++i) {
        Sample *sample = &pending[i];
        if (fprintf(client->timing_stream,
                    "{\"type\":\"operation\",\"sequence\":%lu,\"name\":\"%s\","
                    "\"ticks_hi\":%lu,\"ticks_lo\":%lu,\"operations\":%lu,"
                    "\"frequency\":%lu}\n",
                    ++client->timing_sequence, sample->name,
                    sample->ticks.high, sample->ticks.low, sample->operations,
                    client->timer_frequency) < 0)
            return 0;
    }
    used = 0;
    return 1;
}

static int timing_record(BrowseClient *client, const char *operation,
                         BrowseInstant start, unsigned long operations)
{
    BrowseTicks ticks;
    if (!client->timing_enabled)
        return 1;
    ticks = browse_elapsed(start, browse_clock_now());
    if (used == sizeof(pending) / sizeof(pending[0]) &&
        !drain_samples(client))
        return 0;
    pending[used].ticks = ticks;
    pending[used].name = operation;
    pending[used++].operations = operations;
    return 1;
}

static int timing_header(BrowseClient *client)
{
    if (!client->timing_enabled)
        return 1;
    if (fprintf(client->timing_stream,
                "{\"type\":\"header\",\"frequency\":%lu,\"format\":\"%s\""
                ",\"cache\":%lu,\"page_size\":%lu",
                client->timer_frequency, client->v2 ? "v2" : "v1",
                (unsigned long)client->cache_budget,
                (unsigned long)client->page_size) < 0)
        return 0;
#if WHDF_PLATFORM_AMIGA
    {
        struct Task *task = FindTask(NULL);
        volatile unsigned char stack_marker = 0;
        if (task)
            fprintf(client->timing_stream,
                    ",\"stack_lower\":%lu,\"stack_upper\":%lu,"
                    "\"stack_sample\":%lu",
                    (unsigned long)(size_t)task->tc_SPLower,
                    (unsigned long)(size_t)task->tc_SPUpper,
                    (unsigned long)(size_t)&stack_marker);
    }
#else
    fputs(",\"stack_lower\":null,\"stack_upper\":null,"
          "\"stack_sample\":null", client->timing_stream);
#endif
    return fputs("}\n", client->timing_stream) != EOF;
}

static int timing_memory(BrowseClient *client, const char *phase)
{
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    WHDF_MemoryStats memory = whdf_mem_stats();
    if (!client->timing_enabled)
        return 1;
#if WHDF_PLATFORM_AMIGA
    if (fprintf(client->timing_stream,
                "{\"type\":\"system\",\"phase\":\"%s\",\"chip\":%lu,"
                "\"chip_largest\":%lu,\"fast\":%lu,\"fast_largest\":%lu}\n",
                phase, AvailMem(MEMF_CHIP), AvailMem(MEMF_CHIP | MEMF_LARGEST),
                AvailMem(MEMF_FAST), AvailMem(MEMF_FAST | MEMF_LARGEST)) < 0)
        return 0;
#endif
    return fprintf(
        client->timing_stream,
        "{\"type\":\"memory\",\"phase\":\"%s\",\"live_blocks\":%lu,"
        "\"live_bytes\":%lu,"
        "\"peak_bytes\":%lu,\"largest_request\":%lu,"
        "\"allocations\":%lu,\"failures\":%lu}\n",
        phase,
        (unsigned long)memory.live_blocks,
        (unsigned long)memory.live_bytes,
        (unsigned long)memory.peak_bytes,
        (unsigned long)memory.largest_request,
        memory.allocations, memory.failures) >= 0;
#else
    (void)client;
    (void)phase;
    return 1;
#endif
}

static int timing_storage(BrowseClient *client)
{
    if (!client->timing_enabled || !client->v2)
        return 1;
    if (client->index_kind && fprintf(client->timing_stream,
            "{\"type\":\"index\",\"requested\":%d,\"selected\":%d,"
            "\"ceiling\":%lu,\"bytes\":%lu,\"fallback\":%d}\n",
            (int)client->index_kind, (int)client->index_info.selected,
            (unsigned long)client->index_budget,
            (unsigned long)client->index_info.bytes,
            (int)client->index_info.fallback) < 0)
        return 0;
    return fprintf(
        client->timing_stream,
        "{\"type\":\"storage\",\"requested\":%d,\"selected\":%d,"
        "\"fallback\":%d,\"ceiling\":%lu,\"capacity\":%lu,"
        "\"payload\":%lu}\n",
        (int)client->storage.requested,
        (int)client->storage.selected,
        (int)client->storage.fallback,
        (unsigned long)client->storage.optional_byte_ceiling,
        (unsigned long)client->storage.capacity,
        (unsigned long)client->storage.payload) >= 0;
}

static int break_requested(void *context)
{
    (void)context;
    return whdf_cli_break_requested();
}

static int output_bytes(const unsigned char *bytes, size_t length)
{
    return fwrite(bytes, 1, length, stdout) == length;
}

static int output_flush(void)
{
    return fflush(stdout) != EOF && !ferror(stdout);
}

static void clear_page(BrowseClient *client)
{
    client->displayed = 0;
    memset(client->rows, 0, sizeof(client->rows));
    memset(&client->continuation, 0, sizeof(client->continuation));
}

static void unload(BrowseClient *client)
{
    clear_page(client);
    client->query_valid = 0;
    if (client->v2) {
        whdf_search_v2_close(&client->search_v2);
        whdf_catalogue_v2_close(&client->catalogue_v2);
    } else {
        whdf_search_close(&client->search_v1);
        whdf_catalogue_close(&client->catalogue_v1);
    }
    client->matches = 0;
}

static int parse_unsigned(const char *text, unsigned long maximum,
                          size_t *out)
{
    char *end;
    unsigned long value;
    errno = 0;
    value = strtoul(text, &end, 10);
    if (errno || !text[0] || *end || value > maximum)
        return 0;
    *out = (size_t)value;
    return 1;
}

static const char *mode_name(WHDF_SearchMode mode)
{
    if (mode == WHDF_SEARCH_CONTAINS)
        return "contains";
    if (mode == WHDF_SEARCH_EXACT)
        return "exact";
    return "starts";
}

static int parse_mode(const char *text, WHDF_SearchMode *mode)
{
    if (!strcmp(text, "starts")) {
        *mode = WHDF_SEARCH_STARTS_WITH;
        return 1;
    }
    if (!strcmp(text, "contains")) {
        *mode = WHDF_SEARCH_CONTAINS;
        return 1;
    }
    if (!strcmp(text, "exact")) {
        *mode = WHDF_SEARCH_EXACT;
        return 1;
    }
    return 0;
}

static int parse_storage(const char *text,
                         WHDF_SearchV2StorageStrategy *strategy)
{
    if (!strcmp(text, "auto"))
        *strategy = WHDF_SEARCH_V2_STORAGE_AUTO;
    else if (!strcmp(text, "disabled"))
        *strategy = WHDF_SEARCH_V2_STORAGE_DISABLED;
    else if (!strcmp(text, "page"))
        *strategy = WHDF_SEARCH_V2_STORAGE_PAGE;
    else if (!strcmp(text, "packed"))
        *strategy = WHDF_SEARCH_V2_STORAGE_PACKED;
    else if (!strcmp(text, "bitmap"))
        *strategy = WHDF_SEARCH_V2_STORAGE_BITMAP;
    else
        return 0;
    return 1;
}

static WHDF_CatalogueCode query_catalogue(
    BrowseClient *client, unsigned long *total)
{
    WHDF_SearchMode engine_mode = client->mode;
    if (!client->query_length && !client->v2)
        engine_mode = WHDF_SEARCH_STARTS_WITH;
    if (client->v2)
        return whdf_search_v2_query(
            client->search_v2, client->mode,
            client->query, client->query_length, total);
    return whdf_search_query(
        client->search_v1, engine_mode,
        client->query, client->query_length, total);
}

static WHDF_CatalogueCode continue_first(BrowseClient *client)
{
    return client->v2 ?
           whdf_search_v2_continue_first(
               client->search_v2, &client->continuation) :
           whdf_search_continue_first(
               client->search_v1, &client->continuation);
}

static WHDF_CatalogueCode read_page(BrowseClient *client,
                                    size_t *count)
{
    return client->v2 ?
           whdf_search_v2_page(
               client->search_v2, &client->continuation,
               client->rows, client->page_size, count) :
           whdf_search_page(
               client->search_v1, &client->continuation,
               client->rows, client->page_size, count);
}

static int print_title(BrowseClient *client, size_t ordinal,
                       WHDF_SearchRow row)
{
    unsigned char display[BROWSE_NAME_CAP];
    const unsigned char *bytes;
    unsigned int length;
    size_t written = 0;
    BrowseInstant start, output_start;
    WHDF_CatalogueCode code;
    start = browse_clock_now();
    if (client->v2) {
        code = whdf_catalogue_v2_display(
            client->catalogue_v2, row.title_index,
            display, sizeof(display), &written);
        if (code != WHDF_CAT_OK)
            return 0;
        if (!timing_record(client, "display_decode", start, 1))
            return 0;
        output_start = browse_clock_now();
        if (printf("ROW %lu %lu ", (unsigned long)(ordinal + 1U),
                   row.title_index) < 0 ||
            !output_bytes(display, written) || putchar('\n') == EOF)
            return 0;
        return timing_record(client, "display_output", output_start, 1);
    }
    code = whdf_catalogue_display_title(
        client->catalogue_v1, row.title_index, &bytes, &length);
    if (code != WHDF_CAT_OK ||
        (!timing_record(client, "display_decode", start, 1)))
        return 0;
    output_start = browse_clock_now();
    if (printf("ROW %lu %lu ", (unsigned long)(ordinal + 1U),
               row.title_index) < 0 ||
        !output_bytes(bytes, length) || putchar('\n') == EOF)
        return 0;
    return timing_record(client, "display_output", output_start, 1);
}

static int load_page(BrowseClient *client)
{
    size_t count = 0, index;
    BrowseInstant start = browse_clock_now(), output_start;
    WHDF_CatalogueCode code = read_page(client, &count);
    if (!timing_record(client, "page_indices", start, 1))
        return 0;
    if (code != WHDF_CAT_OK) {
        clear_page(client);
        client->query_valid = 0;
        printf("ERROR page=%d\n", (int)code);
        return code == WHDF_CAT_CANCELLED ? 1 : 0;
    }
    client->displayed = count;
    output_start = browse_clock_now();
    printf("PAGE %lu %lu\n",
           (unsigned long)client->continuation.next_index - (unsigned long)count,
           (unsigned long)client->continuation.next_index);
    for (index = 0; index < count; ++index)
        if (!print_title(client, index, client->rows[index]))
            return 0;
    printf("MORE %s\n",
           client->continuation.next_index < client->matches ? "yes" : "no");
    if (!output_flush() ||
        (!timing_record(client, "page_output", output_start, 1)))
        return 0;
    if (client->initial_page) {
        client->initial_page = 0;
        return timing_record(client, "first_blank_page", start, 1) &&
               timing_record(client, "open_to_flush", client->open_start, 1);
    }
    return 1;
}

static int set_query(BrowseClient *client)
{
    unsigned long total = 0;
    BrowseInstant start = browse_clock_now();
    WHDF_CatalogueCode code = query_catalogue(client, &total);
    if (!timing_record(client, "query", start, 1))
        return 0;
    if (code != WHDF_CAT_OK) {
        clear_page(client);
        client->query_valid = 0;
        printf("ERROR query=%d\n", (int)code);
        return code == WHDF_CAT_CANCELLED || code == WHDF_CAT_ARGUMENT;
    }
    client->matches = total;
    client->query_valid = 1;
    code = continue_first(client);
    if (code != WHDF_CAT_OK) {
        clear_page(client);
        client->query_valid = 0;
        printf("ERROR continuation=%d\n", (int)code);
        return 0;
    }
    printf("MATCHES %lu MODE %s\n", total, mode_name(client->mode));
    return load_page(client) && timing_record(client, "edit_to_flush", start, 1);
}

static int show_ready(BrowseClient *client)
{
    unsigned long total = 0;
    WHDF_CatalogueCode code;
    BrowseInstant query_start, output_start;
    client->mode = WHDF_SEARCH_STARTS_WITH;
    client->query_length = 0;
    query_start = browse_clock_now();
    code = query_catalogue(client, &total);
    if (!timing_record(client, "blank_query", query_start, 1))
        return 0;
    if (code != WHDF_CAT_OK) {
        printf("ERROR query=%d\n", (int)code);
        return 0;
    }
    client->matches = total;
    client->query_valid = 1;
    code = continue_first(client);
    if (code != WHDF_CAT_OK) {
        printf("ERROR continuation=%d\n", (int)code);
        return 0;
    }
    output_start = browse_clock_now();
    printf("READY format=%s page=%lu matches=%lu\n",
           client->v2 ? "v2" : "v1",
           (unsigned long)client->page_size, client->matches);
    if (!output_flush() ||
        !timing_record(client, "ready_output", output_start, 1))
        return 0;
    return load_page(client) && timing_memory(client, "resident");
}

static int open_catalogue(BrowseClient *client, const char *path)
{
    WHDF_SearchOptions options;
    WHDF_CatalogueControl control;
    WHDF_CatalogueCode code;
    client->open_start = browse_clock_now();
    client->initial_page = 1;
    memset(&options, 0, sizeof(options));
    memset(&control, 0, sizeof(control));
    control.context = client;
    control.cancelled = break_requested;
    options.algorithm = WHDF_SEARCH_AUTO;
    options.cache_budget = client->cache_budget;
    options.control = control;
    if (strlen(path) >= sizeof(client->path))
        return 0;
    if (client->v2) {
        code = whdf_catalogue_v2_open_controlled(
            path, &control, &client->catalogue_v2);
        if (code == WHDF_CAT_OK) {
#if WHDF_MEMDEBUG
            if (client->fail_search_set)
                whdf_mem_fail_after(client->fail_search_allocation, 0);
#endif
            code = whdf_search_v2_open_policy(
                client->catalogue_v2, &options, &client->v2_policy,
                &client->storage, &client->search_v2);
            if (code == WHDF_CAT_OK && client->index_kind) {
                BrowseInstant start = browse_clock_now();
                if (client->index_file) {
                    /* Derive a fresh companion for each pack switch. */
                    char companion[BROWSE_LINE_CAP + 4];
                    strcpy(companion, path);
                    strcat(companion, ".wix");
                    code = whdf_search_v2_load_index(client->search_v2,
                        companion, client->index_budget, &client->index_info);
                } else
                    code = whdf_search_v2_prepare_index(client->search_v2,
                        client->index_kind, client->index_budget, &client->index_info);
                if (!timing_record(client, "index_prepare", start, 1))
                    code = WHDF_CAT_IO;
            }
#if WHDF_MEMDEBUG
            if (client->fail_search_set)
                whdf_mem_clear_failure();
#endif
        }
    } else {
        code = whdf_catalogue_open_controlled(
            path, &control, &client->catalogue_v1);
        if (code == WHDF_CAT_OK)
            code = whdf_search_open(
                client->catalogue_v1, &options, &client->search_v1);
    }
    if (code != WHDF_CAT_OK) {
        unload(client);
        printf("ERROR open=%d path=", (int)code);
        if (output_bytes((const unsigned char *)path, strlen(path)))
            putchar('\n');
        output_flush();
        return 0;
    }
    strcpy(client->path, path);
    return timing_record(client, "ready", client->open_start, 1) &&
           show_ready(client) && timing_storage(client);
}

static int known_pack(const char *text)
{
    static const char *packs[] = {
        "Games", "Demos", "Magazines", "GamesBeta", "DemosBeta"
    };
    size_t index;
    for (index = 0; index < sizeof(packs) / sizeof(packs[0]); ++index)
        if (!strcmp(text, packs[index]))
            return 1;
    return 0;
}

static int resolve_pack_path(const char *current, const char *requested,
                             char *output, size_t capacity)
{
    const char *slash = strrchr(current, '/');
    const char *backslash = strrchr(current, '\\');
    const char *basename;
    size_t prefix, index, current_length, request_length;
    static const char *packs[] = {
        "GamesBeta", "DemosBeta", "Magazines", "Games", "Demos"
    };
    if (backslash && (!slash || backslash > slash))
        slash = backslash;
    if (strchr(requested, '/') || strchr(requested, '\\') ||
        strchr(requested, ':') || strstr(requested, ".cat")) {
        if (strlen(requested) >= capacity)
            return 0;
        strcpy(output, requested);
        return 1;
    }
    if (!known_pack(requested))
        return 0;
    prefix = slash ? (size_t)(slash - current) + 1U : 0;
    basename = current + prefix;
    for (index = 0; index < sizeof(packs) / sizeof(packs[0]); ++index) {
        const char *position = strstr(basename, packs[index]);
        if (!position)
            continue;
        current_length = strlen(packs[index]);
        request_length = strlen(requested);
        if (prefix + (size_t)(position - basename) + request_length +
                strlen(position + current_length) >= capacity)
            return 0;
        memcpy(output, current, prefix + (size_t)(position - basename));
        memcpy(output + prefix + (size_t)(position - basename),
               requested, request_length);
        strcpy(output + prefix + (size_t)(position - basename) +
               request_length, position + current_length);
        return 1;
    }
    return 0;
}

static int inspect_row(BrowseClient *client, const char *text)
{
    unsigned char name[BROWSE_NAME_CAP];
    size_t position, written = 0, index;
    WHDF_TitleView title;
    WHDF_CatalogueV2TitleView title_v2;
    unsigned long first, count, variant;
    WHDF_CatalogueCode code;
    BrowseInstant start, output_start;
    if (!parse_unsigned(text, client->displayed, &position) ||
        !position || position > client->displayed) {
        printf("ERROR inspect-row\n");
        return output_flush();
    }
    if (client->v2) {
        code = whdf_catalogue_v2_title(
            client->catalogue_v2,
            client->rows[position - 1].title_index, &title_v2);
        if (code != WHDF_CAT_OK)
            return 0;
        first = title_v2.first_variant;
        count = title_v2.variant_count;
    } else {
        code = whdf_catalogue_title(
            client->catalogue_v1,
            client->rows[position - 1].title_index, &title);
        if (code != WHDF_CAT_OK)
            return 0;
        first = title.variant_index;
        count = title.variant_count;
    }
    printf("VARIANTS %lu\n", count);
    for (index = 0; index < (size_t)count; ++index) {
        variant = first + (unsigned long)index;
        if (whdf_cli_break_requested()) {
            printf("ERROR inspect=7\n");
            return output_flush();
        }
        start = browse_clock_now();
        if (client->v2)
            code = whdf_catalogue_v2_archive_name(
                client->catalogue_v2,
                client->rows[position - 1].title_index, variant,
                name, sizeof(name), &written);
        else
            code = whdf_catalogue_archive_name(
                client->catalogue_v1, variant,
                name, sizeof(name), &written) == 1 ?
                WHDF_CAT_OK : WHDF_CAT_FORMAT;
        if (code != WHDF_CAT_OK) {
            printf("ERROR archive=%d variant=%lu\n",
                   (int)code, variant);
            return 0;
        }
        if (!timing_record(client, "inspect_decode", start, 1))
            return 0;
        output_start = browse_clock_now();
        printf("VAR %lu ", variant);
        if (!output_bytes(name, written) || putchar('\n') == EOF)
            return 0;
        if (!timing_record(client, "inspect_output", output_start, 1))
            return 0;
    }
    return output_flush();
}

static int command_loop(BrowseClient *client)
{
    char line[BROWSE_LINE_CAP], *command, *argument;
    for (;;) {
        size_t length = 0;
        int value, invalid = 0;
        if (whdf_cli_break_requested())
            return 10;
        if (!drain_samples(client) || !output_flush())
            return 22;
        /* Drain exactly one physical line even with NUL or excess bytes. */
        while ((value = getchar()) != EOF && value != '\n') {
            if (!value || length == sizeof(line) - 1U)
                invalid = 1;
            else
                line[length++] = (char)value;
        }
        if (invalid) {
            printf("ERROR line-too-long\n");
            continue;
        }
        if (value == EOF && !length)
            break;
        if (length && line[length - 1] == '\r')
            --length;
        line[length] = 0;
        command = line;
        argument = strchr(command, ' ');
        if (argument)
            *argument++ = 0;
        else
            argument = command + strlen(command);
        if (whdf_cli_break_requested()) {
            return 10;
        }
        if (!strcmp(command, "quit"))
            return 0;
        if (!client->search_v1 && !client->search_v2 &&
            strcmp(command, "pack")) {
            printf("ERROR unloaded retry-or-quit\n");
            continue;
        }
        if (!client->query_valid && !strcmp(command, "restart")) {
            printf("ERROR no-page\n");
            continue;
        }
        if (!strcmp(command, "next")) {
            if (!client->query_valid ||
                (!client->displayed &&
                 client->continuation.next_index == client->matches)) {
                printf("ERROR no-page\n");
                if (!output_flush())
                    return 22;
            } else if (!load_page(client))
                return 20;
        } else if (!strcmp(command, "restart")) {
            if (!client->query_valid || continue_first(client) != WHDF_CAT_OK ||
                !load_page(client))
                return 20;
        } else if (!strcmp(command, "clear")) {
            client->query_length = 0;
            if (!set_query(client))
                return 20;
        } else if (!strcmp(command, "mode")) {
            if (!parse_mode(argument, &client->mode)) {
                printf("ERROR invalid-mode\n");
                if (!output_flush())
                    return 22;
            } else if (!set_query(client))
                return 20;
        } else if (!strcmp(command, "query")) {
            size_t argument_length = strlen(argument);
            if (argument_length > sizeof(client->query)) {
                printf("ERROR query-too-long\n");
                if (!output_flush())
                    return 22;
            } else {
                memcpy(client->query, argument, argument_length);
                client->query_length = argument_length;
                if (!set_query(client))
                    return 20;
            }
        } else if (!strcmp(command, "inspect")) {
            if (!inspect_row(client, argument))
                return 20;
        } else if (!strcmp(command, "pack")) {
            char path[BROWSE_LINE_CAP];
            BrowseInstant switch_start = browse_clock_now();
            if (!resolve_pack_path(client->path, argument,
                                   path, sizeof(path))) {
                printf("ERROR invalid-pack\n");
                if (!output_flush())
                    return 22;
            } else {
                unload(client);
                if (!open_catalogue(client, path)) {
                    unload(client);
                    printf("ERROR unloaded retry-or-quit\n");
                    if (!output_flush())
                        return 22;
                } else if (!timing_record(
                               client, "pack_switch", switch_start, 1)) {
                    return 22;
                }
            }
        } else {
            printf("ERROR unknown-command\n");
            if (!output_flush())
                return 22;
        }
    }
    if (whdf_cli_break_requested())
        return 10;
    if (ferror(stdin)) {
        fprintf(stderr, "input read failed\n");
        return 20;
    }
    return 0;
}

static int usage(void)
{
    fprintf(stderr,
            "usage: catalogue_browse [--v2] [--page-size 1..20] "
            "[--cache 0..2147483647] "
            "[--cache-policy auto|disabled|page|packed|bitmap] "
            "[--index chars|pairs|text|both|file --index-budget bytes] "
            "[--timing-file file.jsonl] file.cat\n"
            "commands: query <literal>, mode starts|contains|exact, clear, "
            "next, restart, inspect <row>, pack <name-or-file>, quit\n");
    return 20;
}

int main(int argc, char **argv)
{
    BrowseClient client;
    const char *path = NULL, *timing_path = NULL;
    int index, status, have_index_budget = 0;
    memset(&client, 0, sizeof(client));
    client.page_size = 20;
    client.v2_policy.strategy = WHDF_SEARCH_V2_STORAGE_AUTO;
    for (index = 1; index < argc; ++index) {
        if (!strcmp(argv[index], "--v2")) {
            client.v2 = 1;
        } else if (!strcmp(argv[index], "--page-size") &&
                   index + 1 < argc &&
                   parse_unsigned(argv[++index], BROWSE_PAGE_MAX,
                                  &client.page_size) &&
                   client.page_size) {
            ;
        } else if (!strcmp(argv[index], "--cache") &&
                   index + 1 < argc &&
                   parse_unsigned(argv[++index], 0x7fffffffUL,
                                  &client.cache_budget)) {
            client.v2_policy.optional_byte_ceiling = client.cache_budget;
        } else if (!strcmp(argv[index], "--cache-policy") &&
                   index + 1 < argc &&
                   parse_storage(argv[++index],
                                 &client.v2_policy.strategy)) {
            ;
        } else if (!strcmp(argv[index], "--index") && index + 1 < argc) {
            const char *kind = argv[++index];
            client.index_file = !strcmp(kind, "file");
            if (!strcmp(kind, "chars"))
                client.index_kind = WHDF_INDEX_CHARS;
            else if (!strcmp(kind, "pairs"))
                client.index_kind = WHDF_INDEX_PAIRS;
            else if (!strcmp(kind, "text"))
                client.index_kind = WHDF_INDEX_TEXT;
            else if (client.index_file || !strcmp(kind, "both"))
                client.index_kind = WHDF_INDEX_BOTH;
            else
                return usage();
        } else if (!strcmp(argv[index], "--index-budget") &&
                   index + 1 < argc &&
                   parse_unsigned(argv[++index], 0x7fffffffUL,
                                  &client.index_budget)) {
            have_index_budget = 1;
        } else if (!strcmp(argv[index], "--timing-file") &&
                   index + 1 < argc) {
            timing_path = argv[++index];
#if WHDF_MEMDEBUG
        } else if (!strcmp(argv[index], "--fail-search-allocation") &&
                   index + 1 < argc &&
                   parse_unsigned(argv[++index], 1,
                                  &client.fail_search_allocation)) {
            client.fail_search_set = 1;
#endif
        } else if (!strncmp(argv[index], "--", 2)) {
            return usage();
        } else if (!path) {
            path = argv[index];
        } else {
            return usage();
        }
    }
    if (!path || !!client.index_kind != have_index_budget ||
        (!client.v2 && client.index_kind) ||
        (!client.v2 && client.v2_policy.strategy !=
                         WHDF_SEARCH_V2_STORAGE_AUTO))
        return usage();
    client.v2_policy.optional_byte_ceiling = client.cache_budget;
    if (!whdf_cli_break_begin())
        return 20;
    if (!browse_timer_open(&client, timing_path) ||
        !timing_header(&client))
        status = 20;
    else if (!open_catalogue(&client, path))
        status = whdf_cli_break_requested() ? 10 : 20;
    else
        status = command_loop(&client);
    {
        BrowseInstant close_start = browse_clock_now();
        unload(&client);
        if (!timing_record(&client, "close", close_start, 1) ||
            !drain_samples(&client) ||
            !timing_memory(&client, "after_close") ||
            (client.timing_stream && (fflush(client.timing_stream) == EOF ||
                                      ferror(client.timing_stream))))
            status = 22;
    }
    browse_timer_close(&client);
    whdf_cli_break_end();
    if (fflush(stdout) == EOF || ferror(stdout))
        status = 22;
    return status;
}
