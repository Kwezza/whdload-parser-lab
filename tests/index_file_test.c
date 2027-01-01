/*
 * Host WIX qualification. Faults apply only during optional startup.
 * Compare every page with resident scanning after denying further I/O.
 */
#include "search_v2.h"
#include "catalogue_io.h"
#include "memory.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define REQUIRE(test) do { if (!(test)) { \
    fprintf(stderr, "index check failed at %d\n", __LINE__); exit(1); \
} } while (0)

static int polls, stop_at, reads, short_at, close_error, slow, opens;

static int cancel(void *context)
{
    (void)context;
    return ++polls == stop_at;
}

static size_t read_chunk(void *context, void *p, size_t size, size_t n, FILE *f)
{
    (void)context;
    REQUIRE(n <= 2048 && size == 1);
#ifdef _WIN32
    if (slow)
        Sleep(10);
#endif
    if (++reads == short_at)
        return 0;
    return fread(p, size, n, f);
}

static int close_file(void *context, FILE *f)
{
    (void)context;
    return fclose(f) || close_error;
}

static FILE *deny(void *context, const char *path, const char *mode)
{
    (void)context;
    (void)path;
    (void)mode;
    ++opens;
    return NULL;
}

/* Compare complete ordered pages, including continuations and misses. */
static void compare(WHDF_SearchV2Session *a, WHDF_SearchV2Session *b)
{
    static const char *terms[] = {"L", "LO", "LOTUS", "E", "ER", "A",
                                  "TH", "IK+", "ZZZZZZ", "4th-and-inches"};
    size_t i;
    for (i = 0; i < sizeof(terms) / sizeof(terms[0]); ++i) {
        const unsigned char *q = (const unsigned char *)terms[i];
        WHDF_SearchContinuation ta, tb;
        unsigned long na, nb, seen = 0;
        REQUIRE(!whdf_search_v2_query(a, WHDF_SEARCH_CONTAINS, q,
                                      strlen(terms[i]), &na));
        REQUIRE(!whdf_search_v2_query(b, WHDF_SEARCH_CONTAINS, q,
                                      strlen(terms[i]), &nb));
        REQUIRE(na == nb && !whdf_search_v2_continue_first(a, &ta) &&
                !whdf_search_v2_continue_first(b, &tb));
        while (seen < na) {
            WHDF_SearchRow ra[17], rb[17];
            size_t n, m, j;
            REQUIRE(!whdf_search_v2_page(a, &ta, ra, 17, &n));
            REQUIRE(!whdf_search_v2_page(b, &tb, rb, 17, &m));
            REQUIRE(n && n == m);
            for (j = 0; j < n; ++j)
                REQUIRE(ra[j].title_index == rb[j].title_index);
            seen += n;
        }
        REQUIRE(seen == na);
    }
}

int main(int argc, char **argv)
{
    WHDF_CatalogueV2 *cat = NULL;
    WHDF_SearchV2Session *scan = NULL, *s = NULL;
    WHDF_SearchOptions options;
    WHDF_SearchV2IndexInfo ix;
    WHDF_CatalogueIO io;
    int i, checks, calls;
    size_t bytes;
    REQUIRE(argc == 3);
    memset(&options, 0, sizeof(options));
    options.control.cancelled = cancel;
    options.cache_budget = 8192;
    REQUIRE(!whdf_catalogue_v2_open(argv[1], &cat));
    REQUIRE(!whdf_search_v2_open(cat, &options, &scan));
    REQUIRE(!whdf_search_v2_open(cat, &options, &s));
    memset(&io, 0, sizeof(io));
    io.read = read_chunk;
    io.close = close_file;
    whdf_catalogue_io_set(&io);
    polls = 0;
    slow = 1;
    REQUIRE(!whdf_search_v2_load_index(s, argv[2], 81920, &ix));
    REQUIRE(ix.selected == WHDF_INDEX_BOTH);
    checks = polls;
    calls = reads;
    bytes = ix.bytes;
    slow = 0;
    whdf_search_v2_close(&s);
    REQUIRE(!whdf_search_v2_open(cat, &options, &s));
    for (i = 1; i <= checks; ++i) {
        polls = 0;
        stop_at = i;
        REQUIRE(whdf_search_v2_load_index(s, argv[2], bytes, &ix) ==
                WHDF_CAT_CANCELLED);
        REQUIRE(!ix.selected && !ix.bytes);
    }
    stop_at = 0;
    for (i = 1; i <= calls; ++i) {
        reads = 0;
        short_at = i;
        REQUIRE(!whdf_search_v2_load_index(s, argv[2], bytes, &ix));
        REQUIRE(!ix.selected && ix.fallback == WHDF_CAT_IO);
    }
    short_at = 0;
    close_error = 1;
    REQUIRE(!whdf_search_v2_load_index(s, argv[2], bytes, &ix));
    REQUIRE(!ix.selected && ix.fallback == WHDF_CAT_IO);
    close_error = 0;
    REQUIRE(!whdf_search_v2_load_index(s, argv[2], bytes - 1, &ix));
    REQUIRE(!ix.selected && ix.fallback == WHDF_CAT_MEMORY);
#if WHDF_MEMDEBUG
    for (i = 0; i < 5; ++i) {
        size_t live = whdf_mem_stats().live_bytes;
        if (i < 3)
            whdf_mem_fail_after(i, 0);
        else if (i == 3)
            whdf_mem_set_budget(live + bytes - 1);
        else
            whdf_mem_set_max_block(bytes / 4);
        REQUIRE(!whdf_search_v2_load_index(s, argv[2], bytes, &ix));
        REQUIRE(!ix.selected && ix.fallback == WHDF_CAT_MEMORY);
        whdf_mem_clear_failure();
        whdf_mem_clear_budget();
        whdf_mem_clear_max_block();
        REQUIRE(whdf_mem_stats().live_bytes == live);
    }
#endif
    io.open = deny;
    whdf_catalogue_io_set(&io);
    compare(scan, s);
    REQUIRE(!opens);
    whdf_search_v2_close(&s);
    io.open = NULL;
    whdf_catalogue_io_set(&io);
    REQUIRE(!whdf_search_v2_open(cat, &options, &s));
    REQUIRE(!whdf_search_v2_load_index(s, argv[2], bytes, &ix));
    REQUIRE(ix.selected == WHDF_INDEX_BOTH && ix.bytes == bytes);
    io.open = deny;
    whdf_catalogue_io_set(&io);
    compare(scan, s);
    REQUIRE(!opens);
    whdf_catalogue_io_reset();
    whdf_search_v2_close(&s);
    whdf_search_v2_close(&scan);
    whdf_catalogue_v2_close(&cat);
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    REQUIRE(!whdf_mem_stats().live_blocks && !whdf_mem_stats().errors);
#endif
    printf("PASS %s bytes=%lu polls=%d delayed_reads=%d\n",
           argv[1], (unsigned long)bytes, checks, calls);
    return 0;
}
