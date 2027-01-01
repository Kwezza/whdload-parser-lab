/*
 * Differential resident v2 search regressions. AUTO is checked page-for-page
 * against the independent exhaustive path, including every encoded display
 * spelling category and the sparse-prefix exceptions represented by a pack.
 */
#include "search_v2.h"
#include "catalogue_io.h"
#include "memory.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int failures;
static int mismatch_reported;
static unsigned long comparisons, title_queries, spelling_queries;
static unsigned long prefix_queries, paired_comparisons, edge_queries;
static WHDF_SearchSession *paired_v1;
#define SEARCH_V2_RANDOM_SEED 0x5c31a7edUL

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "search v2 check failed at line %d: %s\n", \
            __LINE__, #test); \
    ++failures; } } while (0)

typedef struct CancelControl {
    unsigned long calls, cancel_at;
} CancelControl;

/* vbcc may emit the entire filename for a zero precision %.*s. Copy
 * the parent explicitly so even a long basename yields a 12-byte leaf. */
static int scratch_name(const char *source, unsigned long marker,
                        char *directory, size_t capacity)
{
    size_t i, prefix = 0;
    for (i = 0; source[i]; ++i)
        if (source[i] == '/' || source[i] == '\\' || source[i] == ':')
            prefix = i + 1U;
    if (prefix >= capacity || capacity - prefix < 13U)
        return 0;
    memcpy(directory, source, prefix);
    return snprintf(directory + prefix, capacity - prefix,
                    "sv2-%08lx", marker & 0xffffffffUL) == 12;
}

static int copy_owned_file_with_marker(
    const char *source, unsigned long marker, size_t fail_after,
    char *target, size_t target_size, char *directory, size_t directory_size)
{
    unsigned int attempt;
    for (attempt = 0; attempt < 1000; ++attempt) {
        FILE *input, *output;
        unsigned char buffer[4096];
        size_t used, copied = 0;
        int failed = 0;
        int length;
        if (!scratch_name(source, marker + attempt, directory, directory_size))
            return 0;
        if (whdf_catalogue_io_mkdir(directory) != 0)
            continue;
        length = snprintf(target, target_size, "%s/copy.cat", directory);
        if (length < 0 || (size_t)length >= target_size) {
            whdf_catalogue_io_rmdir(directory);
            return 0;
        }
        input = fopen(source, "rb");
        if (!input) {
            whdf_catalogue_io_rmdir(directory);
            return 0;
        }
        output = fopen(target, "wb");
        if (!output) {
            fclose(input);
            whdf_catalogue_io_rmdir(directory);
            return 0;
        }
        while ((used = fread(buffer, 1, sizeof(buffer), input)) != 0) {
            if (fail_after && copied >= fail_after) {
                failed = 1;
                break;
            }
            if (fail_after && used > fail_after - copied)
                used = fail_after - copied;
            if (fwrite(buffer, 1, used, output) != used) {
                failed = 1;
                break;
            }
            copied += used;
            if (fail_after && copied == fail_after) {
                failed = 1;
                break;
            }
        }
        if (ferror(input))
            failed = 1;
        if (fclose(output) != 0)
            failed = 1;
        if (fclose(input) != 0)
            failed = 1;
        if (!failed)
            return 1;
        remove(target);
        whdf_catalogue_io_rmdir(directory);
        return 0;
    }
    return 0;
}

static int copy_owned_file(const char *source, char *target,
                           size_t target_size, char *directory,
                           size_t directory_size)
{
    unsigned long marker =
        (unsigned long)(size_t)source ^ (unsigned long)clock();
    return copy_owned_file_with_marker(
        source, marker, 0, target, target_size, directory, directory_size);
}

static int remove_owned_file(const char *target, const char *directory)
{
    return remove(target) == 0 &&
           whdf_catalogue_io_rmdir(directory) == 0;
}

static int cancelled(void *opaque)
{
    CancelControl *control = (CancelControl *)opaque;
    return ++control->calls >= control->cancel_at;
}

static void mismatch_bytes(const char *label,
                           WHDF_SearchMode mode,
                           const unsigned char *query, size_t length)
{
    size_t i;
    if (mismatch_reported)
        return;
    mismatch_reported = 1;
    fprintf(stderr, "first mismatch: %s mode=%d query[%lu]=",
            label, (int)mode, (unsigned long)length);
    for (i = 0; i < length; ++i)
        fprintf(stderr, "%02x", (unsigned int)query[i]);
    fputc('\n', stderr);
}

static void compare(const WHDF_CatalogueV2 *catalogue,
                    WHDF_SearchV2Session *automatic,
                    WHDF_SearchV2Session *reference,
                    WHDF_SearchMode mode, const unsigned char *query,
                    size_t length, size_t page_size)
{
    WHDF_SearchContinuation ac, rc;
    WHDF_SearchRow ar[20], rr[20];
    unsigned long at, rt, total = 0;
    size_t an, rn, i;
    CHECK(page_size && page_size <= sizeof(ar) / sizeof(ar[0]));
    CHECK(whdf_search_v2_query(automatic, mode, query, length, &at) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_v2_query(reference, mode, query, length, &rt) ==
          WHDF_CAT_OK);
    if (at != rt) {
        mismatch_bytes("v2 AUTO/exhaustive count", mode, query, length);
        ++failures;
    }
    CHECK(whdf_search_v2_continue_first(automatic, &ac) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_continue_first(reference, &rc) == WHDF_CAT_OK);
    do {
        CHECK(whdf_search_v2_page(automatic, &ac, ar, page_size, &an) ==
              WHDF_CAT_OK);
        CHECK(whdf_search_v2_page(reference, &rc, rr, page_size, &rn) ==
              WHDF_CAT_OK);
        if (an != rn) {
            mismatch_bytes("v2 AUTO/exhaustive page", mode, query, length);
            ++failures;
        }
        for (i = 0; i < an; ++i) {
            if (ar[i].title_index != rr[i].title_index) {
                mismatch_bytes("v2 AUTO/exhaustive index", mode, query,
                               length);
                ++failures;
                break;
            }
            CHECK(ar[i].title_index <
                  whdf_catalogue_v2_title_count(catalogue));
            if (i)
                CHECK(ar[i - 1].title_index < ar[i].title_index);
        }
        total += (unsigned long)an;
    } while (an);
    CHECK(total == at);
    ++comparisons;

    if (paired_v1) {
        WHDF_SearchContinuation pc;
        WHDF_SearchRow pr[20];
        unsigned long pt, paired_total = 0;
        size_t pn, common, ai = 0, pi;
        if (whdf_search_query(paired_v1, mode, query, length, &pt) !=
                WHDF_CAT_OK || whdf_search_continue_first(paired_v1, &pc) !=
                WHDF_CAT_OK || pt != at) {
            mismatch_bytes("v1/v2 count", mode, query, length);
            ++failures;
        } else {
            CHECK(whdf_search_v2_continue_first(automatic, &ac) ==
                  WHDF_CAT_OK);
            do {
                CHECK(whdf_search_v2_page(
                          automatic, &ac, ar, page_size, &an) ==
                      WHDF_CAT_OK);
                CHECK(whdf_search_page(
                          paired_v1, &pc, pr, page_size, &pn) ==
                      WHDF_CAT_OK);
                common = an < pn ? an : pn;
                for (pi = 0; pi < common; ++pi) {
                    if (ar[pi].title_index != pr[pi].title_index) {
                        mismatch_bytes("v1/v2 index", mode, query, length);
                        ++failures;
                        break;
                    }
                }
                if (an != pn) {
                    mismatch_bytes("v1/v2 page", mode, query, length);
                    ++failures;
                }
                ai += an;
                paired_total += (unsigned long)pn;
            } while (an || pn);
            if (ai != pt || paired_total != pt) {
                mismatch_bytes("v1/v2 total", mode, query, length);
                ++failures;
            }
        }
        ++paired_comparisons;
    }
}

static void differential_cases(const WHDF_CatalogueV2 *catalogue,
                               WHDF_SearchV2Session *automatic,
                               WHDF_SearchV2Session *reference)
{
    static const unsigned char *queries[] = {
        (const unsigned char *)"", (const unsigned char *)"A",
        (const unsigned char *)"Lo", (const unsigned char *)"Lotus",
        (const unsigned char *)"not-a-real-title",
        (const unsigned char *)"4th&Inches",
        (const unsigned char *)"IK+", (const unsigned char *)"IK",
        (const unsigned char *)"StripPoker2",
        (const unsigned char *)"Maniac Mansion"
    };
    static unsigned char seen_prefix[8192];
    unsigned long i, j, count =
        whdf_catalogue_v2_title_count(catalogue);
    int kinds = 0;
    CHECK(count > 0);
    memset(seen_prefix, 0, sizeof(seen_prefix));
    for (i = 0; i < count; ++i) {
        WHDF_CatalogueV2TitleView title;
        if (whdf_catalogue_v2_title(catalogue, i, &title) != WHDF_CAT_OK)
            continue;
        kinds |= 1 << title.display_kind;
        compare(catalogue, automatic, reference,
                WHDF_SEARCH_STARTS_WITH, title.raw,
                title.raw_length, (size_t)(1 + (i % 3) * 9 + (i % 3 == 2)));
        compare(catalogue, automatic, reference,
                WHDF_SEARCH_EXACT, title.raw, title.raw_length, 10);
        compare(catalogue, automatic, reference,
                WHDF_SEARCH_CONTAINS, title.raw, title.raw_length, 20);
        title_queries += 3;
        if (title.display_kind == 3) {
            compare(catalogue, automatic, reference,
                    WHDF_SEARCH_STARTS_WITH, title.display_payload,
                    title.display_payload_length, 1);
            compare(catalogue, automatic, reference,
                    WHDF_SEARCH_EXACT, title.display_payload,
                    title.display_payload_length, 10);
            compare(catalogue, automatic, reference,
                    WHDF_SEARCH_CONTAINS, title.display_payload,
                    title.display_payload_length, 20);
            spelling_queries += 3;
        }
        {
            unsigned int prefix = 0, relaxed = 0, found = 0;
            size_t p;
            prefix |= title.raw_length ?
                ((title.raw[0] >= 'a' && title.raw[0] <= 'z') ?
                 title.raw[0] - 32 : title.raw[0]) << 8 : 0;
            if (title.raw_length > 1)
                prefix |= (title.raw[1] >= 'a' && title.raw[1] <= 'z') ?
                           title.raw[1] - 32 : title.raw[1];
            for (p = 0; p < title.raw_length && found < 2; ++p) {
                unsigned int byte = title.raw[p];
                if (byte == ' ' || byte == '-' || byte == '\'')
                    continue;
                if (byte >= 'a' && byte <= 'z')
                    byte -= 32;
                relaxed = found ? relaxed | byte : byte << 8;
                ++found;
            }
            if (!(seen_prefix[prefix >> 3] & (1U << (prefix & 7)))) {
                unsigned char bytes[2] = {
                    (unsigned char)(prefix >> 8),
                    (unsigned char)prefix
                };
                seen_prefix[prefix >> 3] |=
                    (unsigned char)(1U << (prefix & 7));
                compare(catalogue, automatic, reference,
                        WHDF_SEARCH_STARTS_WITH, bytes,
                        bytes[1] ? 2 : 1, 10);
                ++prefix_queries;
            }
            if (!(seen_prefix[relaxed >> 3] & (1U << (relaxed & 7)))) {
                unsigned char bytes[2] = {
                    (unsigned char)(relaxed >> 8),
                    (unsigned char)relaxed
                };
                seen_prefix[relaxed >> 3] |=
                    (unsigned char)(1U << (relaxed & 7));
                compare(catalogue, automatic, reference,
                        WHDF_SEARCH_STARTS_WITH, bytes,
                        bytes[1] ? 2 : 1, 20);
                ++prefix_queries;
            }
        }
    }
    for (j = 0; j < sizeof(queries) / sizeof(queries[0]); ++j) {
        compare(catalogue, automatic, reference, WHDF_SEARCH_STARTS_WITH,
                queries[j], strlen((const char *)queries[j]), 19);
        compare(catalogue, automatic, reference, WHDF_SEARCH_CONTAINS,
                queries[j], strlen((const char *)queries[j]), 5);
        compare(catalogue, automatic, reference, WHDF_SEARCH_EXACT,
                queries[j], strlen((const char *)queries[j]), 2);
    }
    for (i = 0; i < whdf_catalogue_v2_exception_count(catalogue); ++i) {
        WHDF_CatalogueV2ExceptionView exception;
        WHDF_CatalogueV2TitleView title;
        unsigned char prefix[2];
        CHECK(whdf_catalogue_v2_exception(catalogue, i, &exception) ==
              WHDF_CAT_OK);
        prefix[0] = (unsigned char)(exception.prefix >> 8);
        prefix[1] = (unsigned char)exception.prefix;
        CHECK(whdf_catalogue_v2_title(
                  catalogue, exception.title_index, &title) == WHDF_CAT_OK);
        compare(catalogue, automatic, reference, WHDF_SEARCH_STARTS_WITH,
                prefix, prefix[1] ? 2 : 1, 4);
        compare(catalogue, automatic, reference, WHDF_SEARCH_CONTAINS,
                prefix, prefix[1] ? 2 : 1, 6);
    }
    CHECK(kinds & 1);
    {
        unsigned char bytes[257], high[] = {0x80, 0xff};
        unsigned long seed = SEARCH_V2_RANDOM_SEED, r, n;
        memset(bytes, 'A', sizeof(bytes));
        compare(catalogue, automatic, reference, WHDF_SEARCH_STARTS_WITH,
                bytes, 255, 1);
        compare(catalogue, automatic, reference, WHDF_SEARCH_EXACT,
                bytes, 256, 10);
        CHECK(whdf_search_v2_query(automatic, WHDF_SEARCH_CONTAINS,
              bytes, 257, &seed) == WHDF_CAT_ARGUMENT);
        for (n = 0; n < 32; ++n) {
            size_t length;
            seed = seed * 1664525UL + 1013904223UL;
            length = (size_t)((seed >> 16) % 24UL) + 1;
            for (r = 0; r < length; ++r) {
                seed = seed * 1664525UL + 1013904223UL;
                bytes[r] = (unsigned char)((seed >> 16) & 0xffU);
                if (!bytes[r] || bytes[r] == 0)
                    bytes[r] = (unsigned char)(1 + (seed & 127UL));
            }
            compare(catalogue, automatic, reference,
                    (WHDF_SearchMode)(n % 3), bytes, length,
                    (size_t)(n % 3 == 0 ? 1 : n % 3 == 1 ? 10 : 20));
        }
        compare(catalogue, automatic, reference, WHDF_SEARCH_STARTS_WITH,
                high, 2, 1);
        compare(catalogue, automatic, reference, WHDF_SEARCH_CONTAINS,
                high, 2, 10);
        compare(catalogue, automatic, reference, WHDF_SEARCH_EXACT,
                high, 2, 20);
        edge_queries += 38;
    }
}

static void compact_cases(const WHDF_CatalogueV2 *catalogue,
                          WHDF_SearchV2Session *automatic,
                          WHDF_SearchV2Session *reference)
{
    typedef struct CompactCase {
        WHDF_SearchMode mode;
        const unsigned char *text;
    } CompactCase;
    static const CompactCase cases[] = {
        {WHDF_SEARCH_STARTS_WITH, (const unsigned char *)""},
        {WHDF_SEARCH_STARTS_WITH, (const unsigned char *)"Lotus"},
        {WHDF_SEARCH_CONTAINS, (const unsigned char *)"Lotus"},
        {WHDF_SEARCH_EXACT, (const unsigned char *)"Lotus"},
        {WHDF_SEARCH_STARTS_WITH, (const unsigned char *)"L"},
        {WHDF_SEARCH_STARTS_WITH, (const unsigned char *)"Lo"},
        {WHDF_SEARCH_STARTS_WITH, (const unsigned char *)"Lot"},
        {WHDF_SEARCH_STARTS_WITH, (const unsigned char *)"Lotu"},
        {WHDF_SEARCH_STARTS_WITH, (const unsigned char *)"Lotus"},
        {WHDF_SEARCH_EXACT, (const unsigned char *)"IK+"},
        {WHDF_SEARCH_EXACT, (const unsigned char *)"IK"},
        {WHDF_SEARCH_EXACT, (const unsigned char *)"4th&Inches"},
        {WHDF_SEARCH_EXACT, (const unsigned char *)"StripPoker2"},
        {WHDF_SEARCH_CONTAINS, (const unsigned char *)"Maniac Mansion"},
        {WHDF_SEARCH_STARTS_WITH, (const unsigned char *)"unlikely-search-text"}
    };
    size_t index;
    for (index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        compare(catalogue, automatic, reference, cases[index].mode,
                cases[index].text, strlen((const char *)cases[index].text),
                (size_t)(1 + (index % 3) * 9));
    }
}

static void guards_and_sessions(WHDF_SearchV2Session *automatic,
                                WHDF_SearchV2Session *reference)
{
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow row;
    unsigned long total, automatic_total;
    size_t count;
    unsigned char too_long[WHDF_SEARCH_TEXT_CAP + 1];
    unsigned char embedded[] = {'A', 0, 'B'};
    CHECK(whdf_search_v2_query(automatic, WHDF_SEARCH_STARTS_WITH,
          (const unsigned char *)"Lo", 2, &total) == WHDF_CAT_OK);
    automatic_total = total;
    CHECK(whdf_search_v2_continue_first(automatic, &continuation) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_v2_query(reference, WHDF_SEARCH_EXACT,
          (const unsigned char *)"Lotus", 5, &total) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_page(automatic, &continuation, &row, 1, &count) ==
          WHDF_CAT_OK);
    CHECK(count == (automatic_total != 0));
    CHECK(whdf_search_v2_query(automatic, WHDF_SEARCH_STARTS_WITH,
          (const unsigned char *)"Lot", 3, &total) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_page(automatic, &continuation, &row, 1, &count) ==
          WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_v2_continue_first(automatic, &continuation) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_v2_page(automatic, &continuation, NULL, 0, &count) ==
          WHDF_CAT_OK && count == 0);
    continuation.guard ^= 1;
    CHECK(whdf_search_v2_page(automatic, &continuation, &row, 1, &count) ==
          WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_v2_continue_first(automatic, &continuation) ==
          WHDF_CAT_OK);
    continuation.next_index = ULONG_MAX;
    CHECK(whdf_search_v2_page(automatic, &continuation, &row, 1, &count) ==
          WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_v2_continue_first(automatic, &continuation) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_v2_page(automatic, &continuation, NULL, 1, &count) ==
          WHDF_CAT_ARGUMENT);
    memset(too_long, 'A', sizeof(too_long));
    CHECK(whdf_search_v2_query(automatic, WHDF_SEARCH_STARTS_WITH,
          too_long, sizeof(too_long), &total) == WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_v2_query(automatic, WHDF_SEARCH_STARTS_WITH,
          embedded, sizeof(embedded), &total) == WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_v2_query(automatic, WHDF_SEARCH_STARTS_WITH,
          (const unsigned char *)"---", 3, &total) == WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_v2_query(automatic, WHDF_SEARCH_CONTAINS,
          (const unsigned char *)" - '", 4, &total) == WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_v2_query(automatic, WHDF_SEARCH_EXACT,
          (const unsigned char *)"''", 2, &total) == WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_v2_continue_first(NULL, &continuation) ==
          WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_v2_continue_first(automatic, NULL) ==
          WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_v2_page(automatic, NULL, &row, 1, &count) ==
          WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_v2_page(NULL, &continuation, &row, 1, &count) ==
          WHDF_CAT_ARGUMENT);
}

static void incremental_and_interleaved(
    WHDF_SearchV2Session *automatic, WHDF_SearchV2Session *reference,
    WHDF_SearchV2Session *cached)
{
    WHDF_SearchContinuation ac, rc;
    WHDF_SearchRow arow[20], rrow[20];
    unsigned long at, rt;
    size_t an, rn, i;
    static const char *queries[] = {"L", "Lo", "Lot", "Lotu", "Lotus"};
    for (i = 0; i < sizeof(queries) / sizeof(queries[0]); ++i) {
        CHECK(whdf_search_v2_query(
                  cached, WHDF_SEARCH_STARTS_WITH,
                  (const unsigned char *)queries[i], strlen(queries[i]),
                  &at) == WHDF_CAT_OK);
        CHECK(whdf_search_v2_query(
                  reference, WHDF_SEARCH_STARTS_WITH,
                  (const unsigned char *)queries[i], strlen(queries[i]),
                  &rt) == WHDF_CAT_OK);
        CHECK(at == rt);
    }
    CHECK(whdf_search_v2_query(
              automatic, WHDF_SEARCH_CONTAINS,
              (const unsigned char *)"Lotus", 5, &at) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_query(
              reference, WHDF_SEARCH_EXACT,
              (const unsigned char *)"Lotus", 5, &rt) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_continue_first(automatic, &ac) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_continue_first(reference, &rc) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_page(automatic, &ac, arow, 10, &an) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_v2_page(reference, &rc, rrow, 20, &rn) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_v2_query(
              automatic, WHDF_SEARCH_STARTS_WITH,
              (const unsigned char *)"L", 1, &at) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_query(
              automatic, WHDF_SEARCH_STARTS_WITH,
              (const unsigned char *)"", 0, &at) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_continue_first(automatic, &ac) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_page(automatic, &ac, arow, 20, &an) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_v2_page(automatic, &ac, arow, 0, &an) ==
          WHDF_CAT_OK && an == 0);
#if WHDF_MEMDEBUG
    {
        WHDF_MemoryIdentity baseline[128];
        size_t baseline_count = whdf_mem_snapshot(
            baseline, sizeof(baseline) / sizeof(baseline[0]));
        CHECK(baseline_count <= sizeof(baseline) / sizeof(baseline[0]));
        for (i = 0; i < 1000; ++i) {
            CHECK(whdf_search_v2_query(
                      automatic, WHDF_SEARCH_CONTAINS,
                      (const unsigned char *)"Lotus", 5, &at) ==
                  WHDF_CAT_OK);
            CHECK(whdf_search_v2_continue_first(automatic, &ac) ==
                  WHDF_CAT_OK);
            CHECK(whdf_search_v2_page(automatic, &ac, arow, 20, &an) ==
                  WHDF_CAT_OK);
        }
        CHECK(whdf_mem_matches(baseline, baseline_count));
    }
#endif
}

static void cancellation(const WHDF_SearchOptions *options,
                         const WHDF_CatalogueV2 *catalogue)
{
    CancelControl control = {0, 1};
    WHDF_SearchOptions selected = *options;
    WHDF_SearchV2Session *search = NULL;
    unsigned long total;
    selected.algorithm = WHDF_SEARCH_EXHAUSTIVE;
    selected.control.context = &control;
    selected.control.cancelled = cancelled;
    CHECK(whdf_search_v2_open(catalogue, &selected, &search) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_query(search, WHDF_SEARCH_CONTAINS,
          (const unsigned char *)"A", 1, &total) == WHDF_CAT_CANCELLED);
    control.calls = 0;
    control.cancel_at = ULONG_MAX;
    CHECK(whdf_search_v2_query(search, WHDF_SEARCH_EXACT,
          (const unsigned char *)"not-a-real-title", 16, &total) ==
          WHDF_CAT_OK);
    whdf_search_v2_close(&search);

    /* Cancel AUTO after a full batch, then retry on the same session. */
    if (whdf_catalogue_v2_title_count(catalogue) > 64) {
        selected.algorithm = WHDF_SEARCH_AUTO;
        control.calls = 0;
        control.cancel_at = 2;
        CHECK(whdf_search_v2_open(catalogue, &selected, &search) ==
              WHDF_CAT_OK);
        CHECK(whdf_search_v2_query(search, WHDF_SEARCH_CONTAINS,
              (const unsigned char *)"LOTUS", 5, &total) ==
              WHDF_CAT_CANCELLED);
        CHECK(control.calls == 2 && total == 0);
        control.cancel_at = ULONG_MAX;
        CHECK(whdf_search_v2_query(search, WHDF_SEARCH_CONTAINS,
              (const unsigned char *)"LOTUS", 5, &total) == WHDF_CAT_OK);
        whdf_search_v2_close(&search);
    }
}

static void bitmap_cancellation(const WHDF_SearchOptions *options,
                                const WHDF_CatalogueV2 *catalogue)
{
    CancelControl control = {0, ULONG_MAX};
    WHDF_SearchOptions selected = *options;
    WHDF_SearchV2StoragePolicy policy;
    WHDF_SearchV2Session *search = NULL;
    unsigned long total;
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow row;
    size_t count;
    selected.control.context = &control;
    selected.control.cancelled = cancelled;
    policy.strategy = WHDF_SEARCH_V2_STORAGE_BITMAP;
    policy.optional_byte_ceiling =
        (whdf_catalogue_v2_title_count(catalogue) + 7UL) / 8UL;
    CHECK(whdf_search_v2_open_policy(
              catalogue, &selected, &policy, NULL, &search) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_query(search, WHDF_SEARCH_STARTS_WITH,
              (const unsigned char *)"", 0, &total) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_query(search, WHDF_SEARCH_STARTS_WITH,
              (const unsigned char *)"Z", 1, &total) == WHDF_CAT_OK);
    control.calls = 0;
    CHECK(whdf_search_v2_continue_first(search, &continuation) ==
          WHDF_CAT_OK);
    /* Games has a long empty bitmap before its first Z hit. */
    if (whdf_catalogue_v2_title_count(catalogue) > 2000UL && total) {
        control.cancel_at = 2;
        CHECK(whdf_search_v2_page(search, &continuation, &row, 1, &count) ==
              WHDF_CAT_CANCELLED);
        CHECK(count == 0 && continuation.next_index == 0 && control.calls == 2);
        control.calls = 0;
    }
    /* The second significant byte now selects a fresh prefix group.
     * Start inside a two-byte group to exercise bitmap narrowing. */
    control.cancel_at = ULONG_MAX;
    CHECK(whdf_search_v2_query(search, WHDF_SEARCH_STARTS_WITH,
              (const unsigned char *)"LO", 2, &total) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_continue_first(search, &continuation) ==
          WHDF_CAT_OK);
    control.calls = 0;
    control.cancel_at = whdf_catalogue_v2_title_count(catalogue) > 64 ? 2 : 1;
    CHECK(whdf_search_v2_query(search, WHDF_SEARCH_STARTS_WITH,
              (const unsigned char *)"L-O-T-U", 7, &total) ==
          WHDF_CAT_CANCELLED);
    CHECK(control.calls == control.cancel_at);
    CHECK(whdf_search_v2_page(search, &continuation, &row, 1, &count) ==
          WHDF_CAT_ARGUMENT);
    control.calls = 0;
    control.cancel_at = ULONG_MAX;
    CHECK(whdf_search_v2_query(search, WHDF_SEARCH_STARTS_WITH,
              (const unsigned char *)"A", 1, &total) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_continue_first(search, &continuation) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_v2_page(search, &continuation, &row, 1, &count) ==
          WHDF_CAT_OK);
    whdf_search_v2_close(&search);
}

static void cache_strategies(const WHDF_CatalogueV2 *catalogue,
                             WHDF_SearchV2Session *reference)
{
    static const size_t fixed_budgets[] = {
        0, 1, 4, 79, 80, 160, 363, 400, 5808, 11616
    };
    WHDF_CatalogueV2Info info;
    size_t index;
    CHECK(whdf_catalogue_v2_info(catalogue, &info) == WHDF_CAT_OK);
    for (index = 0;
         index < sizeof(fixed_budgets) / sizeof(fixed_budgets[0]);
         ++index) {
        WHDF_SearchOptions options;
        WHDF_SearchV2Session *selected = NULL;
        static const char *typing[] = {"L", "Lo", "Lot", "Lotu", "Lotus"};
        size_t query;
        memset(&options, 0, sizeof(options));
        options.cache_budget = fixed_budgets[index];
        CHECK(whdf_search_v2_open(
                  catalogue, &options, &selected) == WHDF_CAT_OK);
        if (!selected)
            continue;
        compare(catalogue, selected, reference, WHDF_SEARCH_STARTS_WITH,
                (const unsigned char *)"", 0, 20);
        for (query = 0;
             query < sizeof(typing) / sizeof(typing[0]); ++query)
            compare(catalogue, selected, reference,
                    WHDF_SEARCH_STARTS_WITH,
                    (const unsigned char *)typing[query],
                    strlen(typing[query]), (size_t)(1 + query * 4));
        compare(catalogue, selected, reference, WHDF_SEARCH_CONTAINS,
                (const unsigned char *)"Lotus", 5, 1);
        compare(catalogue, selected, reference, WHDF_SEARCH_CONTAINS,
                (const unsigned char *)"Lotus", 5, 7);
        compare(catalogue, selected, reference, WHDF_SEARCH_EXACT,
                (const unsigned char *)"Lotus", 5, 20);
        whdf_search_v2_close(&selected);
    }
    if (info.title_count <= 32767UL) {
        size_t short_bytes =
            (size_t)info.title_count * sizeof(unsigned short);
        size_t boundaries[] = {
            short_bytes ? short_bytes - 1 : 0, short_bytes};
        for (index = 0;
             index < sizeof(boundaries) / sizeof(boundaries[0]);
             ++index) {
            WHDF_SearchOptions options;
            WHDF_SearchV2Session *selected = NULL;
            memset(&options, 0, sizeof(options));
            options.cache_budget = boundaries[index];
            CHECK(whdf_search_v2_open(
                      catalogue, &options, &selected) == WHDF_CAT_OK);
            if (selected)
                compare(catalogue, selected, reference,
                        WHDF_SEARCH_CONTAINS,
                        (const unsigned char *)"Lotus", 5, 20);
            whdf_search_v2_close(&selected);
        }
    }
    {
        WHDF_SearchV2StoragePolicy policy;
        WHDF_SearchV2StorageInfo storage;
        WHDF_SearchV2Session *selected = NULL;
        size_t packed_bytes =
            (size_t)info.title_count * sizeof(unsigned short);
        policy.strategy = WHDF_SEARCH_V2_STORAGE_DISABLED;
        policy.optional_byte_ceiling = 11616;
        CHECK(whdf_search_v2_open_policy(
                  catalogue, NULL, &policy, &storage, &selected) ==
              WHDF_CAT_OK);
        CHECK(storage.selected == WHDF_SEARCH_V2_STORAGE_DISABLED &&
              storage.payload == 0);
        whdf_search_v2_close(&selected);
        policy.strategy = WHDF_SEARCH_V2_STORAGE_PAGE;
        policy.optional_byte_ceiling = 79;
        CHECK(whdf_search_v2_open_policy(
                  catalogue, NULL, &policy, &storage, &selected) ==
              WHDF_CAT_OK);
        CHECK(storage.selected == WHDF_SEARCH_V2_STORAGE_PAGE &&
              storage.capacity ==
                  (info.title_count < 19UL ? (size_t)info.title_count : 19U) &&
              storage.payload == storage.capacity * sizeof(unsigned long) &&
              storage.fallback ==
                  (info.title_count > 19UL ?
                   WHDF_SEARCH_V2_STORAGE_FALLBACK_INSUFFICIENT_BUDGET :
                   WHDF_SEARCH_V2_STORAGE_FALLBACK_NONE));
        whdf_search_v2_close(&selected);
        policy.optional_byte_ceiling = 80;
        CHECK(whdf_search_v2_open_policy(
                  catalogue, NULL, &policy, &storage, &selected) ==
              WHDF_CAT_OK);
        CHECK(storage.selected == WHDF_SEARCH_V2_STORAGE_PAGE &&
              storage.capacity ==
                  (info.title_count < 20UL ? (size_t)info.title_count : 20U) &&
              storage.payload == storage.capacity * sizeof(unsigned long) &&
              storage.fallback == WHDF_SEARCH_V2_STORAGE_FALLBACK_NONE);
        CHECK(whdf_search_v2_storage_info(selected, &storage) == WHDF_CAT_OK);
        whdf_search_v2_close(&selected);
        policy.strategy = WHDF_SEARCH_V2_STORAGE_PACKED;
        policy.optional_byte_ceiling = packed_bytes - 1;
        CHECK(whdf_search_v2_open_policy(
                  catalogue, NULL, &policy, &storage, &selected) ==
              WHDF_CAT_OK);
        CHECK(storage.selected ==
              (policy.optional_byte_ceiling >= sizeof(unsigned long) ?
               WHDF_SEARCH_V2_STORAGE_PAGE :
               WHDF_SEARCH_V2_STORAGE_DISABLED) &&
              storage.fallback ==
                  WHDF_SEARCH_V2_STORAGE_FALLBACK_INSUFFICIENT_BUDGET);
        whdf_search_v2_close(&selected);
        policy.optional_byte_ceiling = packed_bytes;
        CHECK(whdf_search_v2_open_policy(
                  catalogue, NULL, &policy, &storage, &selected) ==
              WHDF_CAT_OK);
        CHECK(storage.selected == WHDF_SEARCH_V2_STORAGE_PACKED &&
              storage.capacity == (size_t)info.title_count &&
              storage.payload == packed_bytes);
        whdf_search_v2_close(&selected);
        policy.optional_byte_ceiling = 11616;
        CHECK(whdf_search_v2_open_policy(
                  catalogue, NULL, &policy, &storage, &selected) ==
              WHDF_CAT_OK);
        CHECK(storage.selected == WHDF_SEARCH_V2_STORAGE_PACKED &&
              storage.payload == packed_bytes);
        whdf_search_v2_close(&selected);
    }
}

/* Compare one page including its position. The caller may use an old
 * copy of a valid token while the session hint points much farther on. */
static void compare_slice(WHDF_SearchV2Session *s, WHDF_SearchV2Session *ref,
                          WHDF_SearchContinuation *a,
                          WHDF_SearchContinuation *b, size_t capacity)
{
    WHDF_SearchRow rows[20], wanted[20];
    size_t i, n = 0, m = 0;
    CHECK(whdf_search_v2_page(s, a, rows, capacity, &n) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_page(ref, b, wanted, capacity, &m) == WHDF_CAT_OK);
    CHECK(n == m && a->next_index == b->next_index);
    for (i = 0; i < n && i < m; ++i)
        CHECK(rows[i].title_index == wanted[i].title_index);
}

/* Cancel inside a resumed scan and inside a multi-batch ancestor restore.
 * A failed page preserves the caller's token. A failed edit invalidates it. */
static void cancel_edits(const WHDF_CatalogueV2 *cat, WHDF_SearchV2Session *ref)
{
    WHDF_SearchOptions options;
    WHDF_SearchV2Session *s = NULL;
    WHDF_SearchContinuation a, b, saved;
    WHDF_SearchRow rows[128];
    WHDF_SearchV2StoragePolicy policy = {WHDF_SEARCH_V2_STORAGE_PACKED, 5808};
    CancelControl control = {0, ULONG_MAX};
    unsigned long total, expected;
    size_t count = 0;
    const unsigned char *e = (const unsigned char *)"E";
    const unsigned char *lot = (const unsigned char *)"LOT";
    memset(&options, 0, sizeof(options));
    options.control.context = &control;
    options.control.cancelled = cancelled;
    CHECK(whdf_search_v2_open(cat, &options, &s) == WHDF_CAT_OK);
    if (!s)
        return;
    CHECK(whdf_search_v2_query(s, WHDF_SEARCH_CONTAINS, e, 1, &total)
          == WHDF_CAT_OK);
    if (total > 129) {
        CHECK(whdf_search_v2_query(ref, WHDF_SEARCH_CONTAINS, e, 1, &expected)
              == WHDF_CAT_OK && expected == total);
        CHECK(whdf_search_v2_continue_first(s, &a) == WHDF_CAT_OK);
        CHECK(whdf_search_v2_continue_first(ref, &b) == WHDF_CAT_OK);
        compare_slice(s, ref, &a, &b, 1);
        saved = a;
        control.calls = 0;
        control.cancel_at = 2;
        CHECK(whdf_search_v2_page(s, &a, rows, 128, &count)
              == WHDF_CAT_CANCELLED);
        CHECK(!count && a.next_index == saved.next_index &&
              a.guard == saved.guard && control.calls == 2);
        control.cancel_at = ULONG_MAX;
        compare_slice(s, ref, &a, &b, 20);
        control.cancel_at = control.calls + 1;
        CHECK(whdf_search_v2_query(s, WHDF_SEARCH_CONTAINS, e, 1, &total)
              == WHDF_CAT_CANCELLED);
        CHECK(whdf_search_v2_page(s, &a, rows, 1, &count) == WHDF_CAT_ARGUMENT);
    }
    whdf_search_v2_close(&s);
    control.cancel_at = ULONG_MAX;
    CHECK(whdf_search_v2_open_policy(cat, &options, &policy, NULL, &s)
          == WHDF_CAT_OK);
    if (!s)
        return;
    CHECK(whdf_search_v2_query(s, WHDF_SEARCH_CONTAINS, lot, 2, &expected)
          == WHDF_CAT_OK);
    if (expected > 64 && expected <= whdf_catalogue_v2_title_count(cat) / 8) {
        CHECK(whdf_search_v2_query(s, WHDF_SEARCH_CONTAINS, lot, 3, &total)
              == WHDF_CAT_OK);
        CHECK(whdf_search_v2_continue_first(s, &a) == WHDF_CAT_OK);
        control.calls = 0;
        control.cancel_at = 2;
        CHECK(whdf_search_v2_query(s, WHDF_SEARCH_CONTAINS, lot, 2, &total)
              == WHDF_CAT_CANCELLED);
        CHECK(!total && control.calls == 2);
        CHECK(whdf_search_v2_page(s, &a, rows, 1, &count) == WHDF_CAT_ARGUMENT);
        control.cancel_at = ULONG_MAX;
        CHECK(whdf_search_v2_query(s, WHDF_SEARCH_CONTAINS, lot, 2, &total)
              == WHDF_CAT_OK && total == expected);
    }
    whdf_search_v2_close(&s);
}

/* Exercise complete, partial and absent storage, including a page that
 * straddles the cached prefix. Reject old tokens even on equivalent edits. */
static void index_lifecycle(const WHDF_CatalogueV2 *cat, WHDF_SearchV2Index kind)
{
    WHDF_SearchV2IndexInfo info;
    WHDF_SearchV2Session *s = NULL;
    WHDF_SearchOptions options;
    CancelControl control = {0, 1};
    size_t bytes;
    memset(&options, 0, sizeof(options));
    options.control.context = &control;
    options.control.cancelled = cancelled;
    CHECK(whdf_search_v2_open(cat, &options, &s) == WHDF_CAT_OK);
    if (!s)
        return;
    CHECK(whdf_search_v2_prepare_index(s, kind, 131072, &info)
          == WHDF_CAT_CANCELLED);
    control.cancel_at = ULONG_MAX;
#if WHDF_MEMDEBUG
    {
        int i;
        for (i = 0; i < (kind == WHDF_INDEX_TEXT ? 2 : 3); ++i) {
            whdf_mem_fail_after(i, 0);
            CHECK(whdf_search_v2_prepare_index(s, kind, 131072, &info)
                  == WHDF_CAT_OK);
            whdf_mem_clear_failure();
            CHECK(!info.selected && !info.bytes && info.fallback == WHDF_CAT_MEMORY);
        }
    }
#endif
    CHECK(whdf_search_v2_prepare_index(s, kind, 131072, &info) == WHDF_CAT_OK);
    CHECK(info.selected == kind && info.bytes);
    bytes = info.bytes;
    CHECK(whdf_search_v2_prepare_index(s, kind, bytes, &info) == WHDF_CAT_ARGUMENT);
    whdf_search_v2_close(&s);
    CHECK(whdf_search_v2_open(cat, NULL, &s) == WHDF_CAT_OK);
    CHECK(whdf_search_v2_prepare_index(s, kind, bytes - 1, &info) == WHDF_CAT_OK);
    CHECK(!info.selected && !info.bytes && info.fallback == WHDF_CAT_MEMORY);
    CHECK(whdf_search_v2_prepare_index(s, kind, bytes, &info) == WHDF_CAT_OK);
    CHECK(info.selected == kind && info.bytes == bytes);
    whdf_search_v2_close(&s);
}

static void edit_history(const WHDF_CatalogueV2 *cat,
                         WHDF_SearchV2Session *ref, WHDF_SearchV2Index kind)
{
    static const char *edits[] = {
        "L", "l- ", "LO", "LOT", "LOTU", "LOTUS", "lo-tus", "LOTU",
        "LOT", "LOTZ", "LOTZZ", "LOT", "LO", "L", "IK+", "", "LOTUS"
    };
    static const WHDF_SearchV2StorageStrategy policies[] = {
        WHDF_SEARCH_V2_STORAGE_DISABLED, WHDF_SEARCH_V2_STORAGE_PAGE,
        WHDF_SEARCH_V2_STORAGE_BITMAP, WHDF_SEARCH_V2_STORAGE_PACKED
    };
    WHDF_SearchV2StoragePolicy policy;
    size_t k, i, n;
    for (k = 0; k < sizeof(policies) / sizeof(policies[0]); ++k) {
        WHDF_SearchV2Session *s = NULL;
        WHDF_SearchContinuation a, b, saved_a, saved_b;
        WHDF_SearchRow row;
        unsigned long total, expected;
        WHDF_SearchMode mode;
        policy.strategy = policies[k];
        policy.optional_byte_ceiling = policy.strategy ==
            WHDF_SEARCH_V2_STORAGE_PAGE ? 20 * sizeof(unsigned long) : 5808;
        CHECK(whdf_search_v2_open_policy(cat, NULL, &policy, NULL, &s)
              == WHDF_CAT_OK);
        if (!s)
            continue;
        if (kind) {
            WHDF_SearchV2IndexInfo info;
            CHECK(whdf_search_v2_prepare_index(s, kind, 131072, &info)
                  == WHDF_CAT_OK && info.selected == kind);
        }
        for (mode = WHDF_SEARCH_STARTS_WITH; mode <= WHDF_SEARCH_EXACT;
             mode = (WHDF_SearchMode)(mode + 1)) {
            for (i = 0; i < sizeof(edits) / sizeof(edits[0]); ++i) {
                const unsigned char *q = (const unsigned char *)edits[i];
                size_t len = strlen(edits[i]);
                CHECK(whdf_search_v2_query(s, mode, q, len, &total)
                      == WHDF_CAT_OK);
                CHECK(whdf_search_v2_query(ref, mode, q, len, &expected)
                      == WHDF_CAT_OK);
                CHECK(total == expected);
                if (i)
                    CHECK(whdf_search_v2_page(s, &a, &row, 1, &n)
                          == WHDF_CAT_ARGUMENT);
                CHECK(whdf_search_v2_continue_first(s, &a) == WHDF_CAT_OK);
                CHECK(whdf_search_v2_continue_first(ref, &b) == WHDF_CAT_OK);
                compare_slice(s, ref, &a, &b, 10);
                saved_a = a;
                saved_b = b;
                compare_slice(s, ref, &a, &b, 20);
                compare_slice(s, ref, &a, &b, 20);
                compare_slice(s, ref, &saved_a, &saved_b, 1);
                compare_slice(s, ref, &a, &b, 10);
            }
        }
        whdf_search_v2_close(&s);
    }
}

static void fixture_safety(const char *source)
{
    char collision[1024], target[1024], directory[1024], sentinel[1024];
    unsigned long marker = 0x5d000001UL;
    FILE *file;
    int length;
    /* Only enter a directory we created. Parallel tests may own the
     * initial marker, so reserve a fresh collision fixture on each run. */
    for (;;) {
        if (!scratch_name(source, marker, collision, sizeof(collision)) ||
            marker >= 0x5d000400UL) {
            CHECK(0);
            return;
        }
        if (whdf_catalogue_io_mkdir(collision) == 0)
            break;
        ++marker;
    }
    length = snprintf(sentinel, sizeof(sentinel), "%s/sentinel", collision);
    CHECK(length >= 0 && (size_t)length < sizeof(sentinel));
    if (length < 0 || (size_t)length >= sizeof(sentinel)) {
        whdf_catalogue_io_rmdir(collision);
        return;
    }
    file = fopen(sentinel, "wb");
    CHECK(file != NULL);
    if (file) {
        /* The vbcc runtime can return a non-character success value from
         * fputc. Check the byte count and independently read it back. */
        CHECK(fwrite("!", 1, 1, file) == 1);
        CHECK(fclose(file) == 0);
    }
    if (copy_owned_file_with_marker(
            source, marker, 0, target, sizeof(target),
            directory, sizeof(directory))) {
        CHECK(strcmp(directory, collision) != 0);
        CHECK(remove_owned_file(target, directory));
    } else {
        CHECK(0);
    }
    file = fopen(sentinel, "rb");
    CHECK(file != NULL && fgetc(file) == '!');
    if (file)
        CHECK(fclose(file) == 0);
    CHECK(remove(sentinel) == 0);
    CHECK(whdf_catalogue_io_rmdir(collision) == 0);

    /* The verifier compares the entire directory before/after. Reopening
     * the released name here could race a new owner in a parallel test. */
    CHECK(!copy_owned_file_with_marker(
              source, marker + 2UL, 1, target, sizeof(target),
              directory, sizeof(directory)));
}

int main(int argc, char **argv)
{
    WHDF_Catalogue *catalogue_v1 = NULL;
    WHDF_CatalogueV2 *catalogue = NULL;
    WHDF_SearchV2Session *automatic = NULL, *reference = NULL, *cached = NULL;
    WHDF_SearchOptions automatic_options, reference_options, cache_options;
    WHDF_CatalogueV2Info info;
    unsigned long total;
    const char *v2_source, *v1_source = NULL;
    char v2_path[1024], v1_path[1024];
    char v2_directory[1024], v1_directory[1024];
    int own_v2 = 0, own_v1 = 0;
    int compact = 0;
    if (argc == 4 && !strcmp(argv[1], "--compact")) {
        compact = 1;
        v2_source = argv[2];
        v1_source = argv[3];
    } else if (argc >= 2 && argc <= 3) {
        v2_source = argv[1];
        if (argc == 3)
            v1_source = argv[2];
    } else {
        fprintf(stderr, "usage: search_v2_test [--compact] file.v2.cat "
                        "[file.v1.cat]\n");
        return 20;
    }
    memset(&automatic_options, 0, sizeof(automatic_options));
    automatic_options.algorithm = WHDF_SEARCH_AUTO;
    reference_options = automatic_options;
    reference_options.algorithm = WHDF_SEARCH_EXHAUSTIVE;
    cache_options = automatic_options;
    CHECK(whdf_search_v2_open(NULL, &automatic_options, &cached) ==
          WHDF_CAT_ARGUMENT && cached == NULL);
    CHECK(whdf_search_v2_open(catalogue, NULL, NULL) == WHDF_CAT_ARGUMENT);
    fixture_safety(v2_source);
    if (!copy_owned_file(v2_source, v2_path, sizeof(v2_path),
                         v2_directory, sizeof(v2_directory))) {
        fprintf(stderr, "cannot create owned v2 test copy\n");
        return 20;
    }
    own_v2 = 1;
    if (v1_source &&
        !copy_owned_file(v1_source, v1_path, sizeof(v1_path),
                         v1_directory, sizeof(v1_directory))) {
        fprintf(stderr, "cannot create owned v1 test copy\n");
        remove_owned_file(v2_path, v2_directory);
        return 20;
    }
    own_v1 = v1_source != NULL;
    CHECK(whdf_catalogue_v2_open(v2_path, &catalogue) == WHDF_CAT_OK);
    if (!catalogue) {
        remove_owned_file(v2_path, v2_directory);
        if (own_v1)
            remove_owned_file(v1_path, v1_directory);
        return 20;
    }
    CHECK(whdf_catalogue_v2_info(catalogue, &info) == WHDF_CAT_OK);
    if (v1_source) {
        WHDF_SearchOptions v1_options = reference_options;
        CHECK(whdf_catalogue_open(v1_path, &catalogue_v1) == WHDF_CAT_OK);
        if (catalogue_v1)
            CHECK(whdf_search_open(catalogue_v1, &v1_options, &paired_v1) ==
                  WHDF_CAT_OK);
    }
    cache_options.cache_budget = (size_t)info.title_count *
                                 sizeof(unsigned long);
    CHECK(whdf_search_v2_open(catalogue, &automatic_options, &automatic) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_v2_open(catalogue, &reference_options, &reference) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_v2_open(catalogue, &cache_options, &cached) ==
          WHDF_CAT_OK);
    if (automatic && reference && cached) {
        if (compact)
            compact_cases(catalogue, automatic, reference);
        else {
            differential_cases(catalogue, automatic, reference);
            {
                int k;
                for (k = WHDF_INDEX_NONE; k <= WHDF_INDEX_BOTH; ++k) {
                    if (k)
                        index_lifecycle(catalogue, (WHDF_SearchV2Index)k);
                    edit_history(catalogue, reference, (WHDF_SearchV2Index)k);
                }
            }
            cancel_edits(catalogue, reference);
        }
        guards_and_sessions(automatic, reference);
        incremental_and_interleaved(automatic, reference, cached);
        cache_strategies(catalogue, reference);
        cancellation(&automatic_options, catalogue);
        bitmap_cancellation(&automatic_options, catalogue);
        CHECK(whdf_search_v2_query(cached, WHDF_SEARCH_STARTS_WITH,
              (const unsigned char *)"A", 1, &total) == WHDF_CAT_OK);
    }
#if WHDF_MEMDEBUG
    {
        WHDF_SearchV2Session *failed = NULL;
        WHDF_SearchOptions small_cache;
        whdf_mem_fail_after(0, 0);
        CHECK(whdf_search_v2_open(
                  catalogue, &automatic_options, &failed) == WHDF_CAT_MEMORY);
        whdf_mem_clear_failure();
        whdf_mem_fail_after(1, 0);
        CHECK(whdf_search_v2_open(
                  catalogue, &cache_options, &failed) == WHDF_CAT_OK);
        whdf_mem_clear_failure();
        whdf_search_v2_close(&failed);
        whdf_mem_fail_after(1, 0);
        CHECK(whdf_search_v2_open(
                  catalogue, &cache_options, &failed) == WHDF_CAT_OK);
        if (failed)
            CHECK(whdf_search_v2_query(
                      failed, WHDF_SEARCH_STARTS_WITH,
                      (const unsigned char *)"A", 1, &total) ==
                  WHDF_CAT_OK);
        whdf_mem_clear_failure();
        whdf_search_v2_close(&failed);
        small_cache = cache_options;
        small_cache.cache_budget = 80;
        whdf_mem_fail_after(1, 0);
        CHECK(whdf_search_v2_open(catalogue, &small_cache, &failed) ==
              WHDF_CAT_OK);
        whdf_mem_clear_failure();
        whdf_search_v2_close(&failed);
    }
#endif
    CHECK(own_v2 && remove_owned_file(v2_path, v2_directory));
    CHECK(automatic && whdf_search_v2_query(
          automatic, WHDF_SEARCH_CONTAINS,
          (const unsigned char *)"A", 1, &total) == WHDF_CAT_OK);
    CHECK(reference && whdf_search_v2_query(
          reference, WHDF_SEARCH_EXACT,
          (const unsigned char *)"not-a-real-title", 16, &total) ==
          WHDF_CAT_OK);
    whdf_search_v2_close(&cached);
    whdf_search_v2_close(&reference);
    whdf_search_v2_close(&automatic);
    whdf_search_v2_close(&automatic);
    whdf_search_close(&paired_v1);
    if (own_v1)
        CHECK(remove_owned_file(v1_path, v1_directory));
    whdf_catalogue_close(&catalogue_v1);
    whdf_catalogue_v2_close(&catalogue);
    whdf_catalogue_v2_close(&catalogue);
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    {
        WHDF_MemoryStats memory = whdf_mem_stats();
        CHECK(memory.live_blocks == 0);
        printf("search v2 memory: peak=%lu largest=%lu live=%lu\n",
               (unsigned long)memory.peak_bytes,
               (unsigned long)memory.largest_request,
               (unsigned long)memory.live_blocks);
    }
#endif
    printf("search v2 coverage: comparisons=%lu titles=%lu spellings=%lu "
           "prefixes=%lu edges=%lu paired=%lu random_seed=%08lx\n",
           comparisons, title_queries, spelling_queries, prefix_queries,
           edge_queries, paired_comparisons, SEARCH_V2_RANDOM_SEED);
    printf("search v2 tests: %d failures\n", failures);
    return failures ? 20 : 0;
}
