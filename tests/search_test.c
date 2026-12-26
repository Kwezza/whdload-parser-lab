/*
 * Resident search regressions. The exhaustive session is the implementation
 * oracle; Python supplies independent all-pack expected identities/counts.
 */
#include "search.h"
#include "catalogue_io.h"
#include "memory.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "search check failed at line %d: %s\n", __LINE__, #test); \
    ++failures; } } while (0)

typedef struct CancelControl {
    unsigned long calls, cancel_at;
} CancelControl;

static int cancelled(void *opaque)
{
    CancelControl *control = (CancelControl *)opaque;
    return ++control->calls >= control->cancel_at;
}

static int same_text(const WHDF_Catalogue *catalogue, unsigned long index,
                     const char *expected)
{
    const unsigned char *text;
    unsigned int length;
    return whdf_catalogue_display_title(catalogue, index, &text, &length) ==
               WHDF_CAT_OK &&
           length == strlen(expected) &&
           memcmp(text, expected, length) == 0;
}

static void compare_pages(const WHDF_Catalogue *catalogue,
                          WHDF_SearchSession *automatic,
                          WHDF_SearchSession *reference,
                          WHDF_SearchMode mode, const char *query,
                          size_t page_size, unsigned long expected_total)
{
    WHDF_SearchContinuation ac, rc;
    WHDF_SearchRow ar[19], rr[19];
    unsigned long at, rt, compared = 0;
    size_t an, rn, i;
    CHECK(page_size <= sizeof(ar) / sizeof(ar[0]));
    CHECK(whdf_search_query(automatic, mode,
          (const unsigned char *)query, strlen(query), &at) == WHDF_CAT_OK);
    CHECK(whdf_search_query(reference, mode,
          (const unsigned char *)query, strlen(query), &rt) == WHDF_CAT_OK);
    CHECK(at == rt);
    if (expected_total != ULONG_MAX)
        CHECK(at == expected_total);
    CHECK(whdf_search_continue_first(automatic, &ac) == WHDF_CAT_OK);
    CHECK(whdf_search_continue_first(reference, &rc) == WHDF_CAT_OK);
    do {
        an = rn = 0;
        CHECK(whdf_search_page(automatic, &ac, ar, page_size, &an) ==
              WHDF_CAT_OK);
        CHECK(whdf_search_page(reference, &rc, rr, page_size, &rn) ==
              WHDF_CAT_OK);
        CHECK(an == rn);
        for (i = 0; i < an; ++i) {
            CHECK(ar[i].title_index == rr[i].title_index);
            CHECK(ar[i].title_index < whdf_catalogue_title_count(catalogue));
        }
        compared += (unsigned long)an;
    } while (an != 0);
    CHECK(compared == at);
}

static void required_examples(const WHDF_Catalogue *catalogue,
                              WHDF_SearchSession *automatic,
                              WHDF_SearchSession *reference)
{
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow rows[8];
    unsigned long total;
    size_t count;

    compare_pages(catalogue, automatic, reference,
                  WHDF_SEARCH_STARTS_WITH, "", 19,
                  whdf_catalogue_title_count(catalogue));
    compare_pages(catalogue, automatic, reference,
                  WHDF_SEARCH_STARTS_WITH, "Lotus", 1, 3);
    CHECK(whdf_search_query(automatic, WHDF_SEARCH_STARTS_WITH,
          (const unsigned char *)"Lotus", 5, &total) == WHDF_CAT_OK);
    CHECK(total == 3);
    CHECK(whdf_search_continue_first(automatic, &continuation) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_page(automatic, &continuation, rows, 8, &count) ==
          WHDF_CAT_OK);
    CHECK(count == 3);
    CHECK(same_text(catalogue, rows[0].title_index, "Lotus"));
    CHECK(same_text(catalogue, rows[1].title_index, "Lotus 2"));
    CHECK(same_text(catalogue, rows[2].title_index, "Lotus 3"));
    compare_pages(catalogue, automatic, reference, WHDF_SEARCH_EXACT,
                  "Lotus", 2, 1);
    compare_pages(catalogue, automatic, reference, WHDF_SEARCH_CONTAINS,
                  "Lotus", 3, 3);
    compare_pages(catalogue, automatic, reference, WHDF_SEARCH_STARTS_WITH,
                  "4th and Inches", 2, 1);
    compare_pages(catalogue, automatic, reference, WHDF_SEARCH_EXACT,
                  "BlastaBall", 2, 2);
    compare_pages(catalogue, automatic, reference, WHDF_SEARCH_EXACT,
                  "Deathbringer", 2, 2);
    compare_pages(catalogue, automatic, reference, WHDF_SEARCH_EXACT,
                  "Dragonflight", 2, 2);
    compare_pages(catalogue, automatic, reference, WHDF_SEARCH_EXACT,
                  "Spellbound", 2, 2);
}

static void paging_and_errors(WHDF_SearchSession *search)
{
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow row;
    unsigned long total;
    size_t count = 1;
    unsigned char oversized[WHDF_SEARCH_TEXT_CAP + 1];
    unsigned char nul_text[] = {'A', 0, 'B'};
    CHECK(whdf_search_query(search, WHDF_SEARCH_STARTS_WITH,
          (const unsigned char *)"Lotus", 5, &total) == WHDF_CAT_OK);
    CHECK(whdf_search_continue_first(search, &continuation) == WHDF_CAT_OK);
    CHECK(whdf_search_page(search, &continuation, &row, 1, &count) ==
          WHDF_CAT_OK);
    CHECK(count == 1);
    CHECK(whdf_search_query(search, WHDF_SEARCH_STARTS_WITH,
          (const unsigned char *)"Lo", 2, &total) == WHDF_CAT_OK);
    CHECK(whdf_search_page(search, &continuation, &row, 1, &count) ==
          WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_continue_first(search, &continuation) == WHDF_CAT_OK);
    CHECK(whdf_search_page(search, &continuation, NULL, 0, &count) ==
          WHDF_CAT_OK);
    CHECK(count == 0);
    continuation.guard ^= 1;
    CHECK(whdf_search_page(search, &continuation, &row, 1, &count) ==
          WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_continue_first(search, &continuation) == WHDF_CAT_OK);
    continuation.next_index = ULONG_MAX;
    CHECK(whdf_search_page(search, &continuation, &row, 1, &count) ==
          WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_continue_first(search, &continuation) == WHDF_CAT_OK);
    CHECK(whdf_search_page(search, &continuation, NULL, 1, &count) ==
          WHDF_CAT_ARGUMENT);
    memset(oversized, 'A', sizeof(oversized));
    CHECK(whdf_search_query(search, WHDF_SEARCH_STARTS_WITH, oversized,
          sizeof(oversized), &total) == WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_query(search, WHDF_SEARCH_STARTS_WITH, nul_text,
          sizeof(nul_text), &total) == WHDF_CAT_ARGUMENT);
    CHECK(whdf_search_query(search, WHDF_SEARCH_STARTS_WITH,
          (const unsigned char *)"---", 3, &total) == WHDF_CAT_ARGUMENT);
}

static void prefix_sweep(const WHDF_Catalogue *catalogue,
                         WHDF_SearchSession *automatic,
                         WHDF_SearchSession *reference)
{
    WHDF_TitleView title;
    WHDF_SearchContinuation ac, rc;
    WHDF_SearchRow ar[2], rr[2];
    unsigned char prefix[WHDF_SEARCH_TEXT_CAP];
    unsigned long i, length, at, rt;
    size_t an, rn;
    for (i = 0; i < whdf_catalogue_title_count(catalogue); ++i) {
        CHECK(whdf_catalogue_title(catalogue, i, &title) == WHDF_CAT_OK);
        for (length = 1; length <= title.key_length &&
             length <= sizeof(prefix); ++length) {
            memcpy(prefix, title.key, (size_t)length);
            CHECK(whdf_search_query(automatic, WHDF_SEARCH_STARTS_WITH,
                  prefix, (size_t)length, &at) == WHDF_CAT_OK);
            CHECK(whdf_search_query(reference, WHDF_SEARCH_STARTS_WITH,
                  prefix, (size_t)length, &rt) == WHDF_CAT_OK);
            CHECK(at == rt);
            CHECK(whdf_search_continue_first(automatic, &ac) ==
                  WHDF_CAT_OK);
            CHECK(whdf_search_continue_first(reference, &rc) ==
                  WHDF_CAT_OK);
            for (;;) {
                CHECK(whdf_search_page(automatic, &ac, ar, 2, &an) ==
                      WHDF_CAT_OK);
                CHECK(whdf_search_page(reference, &rc, rr, 2, &rn) ==
                      WHDF_CAT_OK);
                CHECK(an == rn);
                if (an && ar[0].title_index != rr[0].title_index) {
                    CHECK(0);
                    break;
                }
                if (an > 1 && ar[1].title_index != rr[1].title_index) {
                    CHECK(0);
                    break;
                }
                if (!an)
                    break;
            }
        }
    }
}

static void incremental_and_resources(const WHDF_Catalogue *catalogue,
                                      const WHDF_SearchOptions *options,
                                      WHDF_SearchSession *automatic)
{
    WHDF_SearchSession *cached = NULL, *reference = NULL;
    WHDF_SearchOptions cache_options = *options;
    WHDF_SearchContinuation continuation;
    WHDF_SearchRow row;
    static const char *queries[] = {"L", "Lo", "Lot", "Lotu", "Lotus"};
    unsigned long total, i, reference_total, title_count =
        whdf_catalogue_title_count(catalogue);
    size_t count;
#if WHDF_MEMDEBUG
    WHDF_MemoryIdentity baseline[64];
    size_t baseline_count;
#endif
    cache_options.cache_budget = (size_t)title_count *
                                  sizeof(unsigned long);
    CHECK(whdf_search_open(catalogue, &cache_options, &cached) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_open(catalogue, options, &reference) ==
          WHDF_CAT_OK);
    if (!cached || !reference)
        goto done;
#if WHDF_MEMDEBUG
    baseline_count = whdf_mem_snapshot(baseline,
                                       sizeof(baseline) / sizeof(baseline[0]));
    CHECK(baseline_count <= sizeof(baseline) / sizeof(baseline[0]));
#endif
    for (i = 0; i < sizeof(queries) / sizeof(queries[0]); ++i) {
        CHECK(whdf_search_query(cached, WHDF_SEARCH_STARTS_WITH,
              (const unsigned char *)queries[i], strlen(queries[i]),
              &total) == WHDF_CAT_OK);
        CHECK(whdf_search_query(reference, WHDF_SEARCH_STARTS_WITH,
              (const unsigned char *)queries[i], strlen(queries[i]),
              &reference_total) == WHDF_CAT_OK);
        CHECK(total == reference_total);
    }
    CHECK(whdf_search_query(cached, WHDF_SEARCH_STARTS_WITH,
          (const unsigned char *)"Lot", 3, &total) == WHDF_CAT_OK);
    CHECK(whdf_search_continue_first(cached, &continuation) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_page(cached, &continuation, &row, 1, &count) ==
          WHDF_CAT_OK);
    CHECK(count == 1 && total >= 3);
    for (i = 0; i < 10000UL; ++i) {
        CHECK(whdf_search_query(automatic, WHDF_SEARCH_STARTS_WITH,
              (const unsigned char *)"Lotus", 5, &total) ==
              WHDF_CAT_OK);
        CHECK(whdf_search_continue_first(automatic, &continuation) ==
              WHDF_CAT_OK);
        CHECK(whdf_search_page(automatic, &continuation, &row, 1, &count) ==
              WHDF_CAT_OK);
        CHECK(count == 1 && total == 3);
    }
#if WHDF_MEMDEBUG
    CHECK(whdf_mem_matches(baseline, baseline_count));
    whdf_mem_fail_after(0, 1);
    CHECK(whdf_search_query(automatic, WHDF_SEARCH_CONTAINS,
          (const unsigned char *)"Lotus", 5, &total) == WHDF_CAT_OK);
    whdf_mem_clear_failure();
    CHECK(whdf_mem_matches(baseline, baseline_count));
#endif
done:
    whdf_search_close(&reference);
    whdf_search_close(&cached);
}

int main(int argc, char **argv)
{
    WHDF_Catalogue *catalogue = NULL;
    WHDF_SearchSession *automatic = NULL, *reference = NULL;
#if WHDF_MEMDEBUG
    WHDF_SearchSession *probe = NULL;
#endif
    WHDF_SearchOptions automatic_options, reference_options;
    CancelControl cancel = {0, ULONG_MAX};
    WHDF_CatalogueCode code;
    unsigned long total;
    if (argc != 2) {
        fprintf(stderr, "usage: search_test disposable.cat\n");
        return 20;
    }
    memset(&automatic_options, 0, sizeof(automatic_options));
    automatic_options.algorithm = WHDF_SEARCH_AUTO;
    automatic_options.control.context = &cancel;
    automatic_options.control.cancelled = cancelled;
    reference_options = automatic_options;
    reference_options.algorithm = WHDF_SEARCH_EXHAUSTIVE;
    CHECK(whdf_catalogue_open(argv[1], &catalogue) == WHDF_CAT_OK);
    if (!catalogue)
        return 20;
    CHECK(whdf_search_open(catalogue, &automatic_options, &automatic) ==
          WHDF_CAT_OK);
    CHECK(whdf_search_open(catalogue, &reference_options, &reference) ==
          WHDF_CAT_OK);
    CHECK(automatic && reference);
    if (automatic && reference) {
        required_examples(catalogue, automatic, reference);
        if (whdf_catalogue_title_count(catalogue) == 2904)
            prefix_sweep(catalogue, automatic, reference);
        paging_and_errors(automatic);
        incremental_and_resources(catalogue, &automatic_options, automatic);
        cancel.calls = 0;
        cancel.cancel_at = 2;
        code = whdf_search_query(automatic, WHDF_SEARCH_CONTAINS,
            (const unsigned char *)"a", 1, &total);
        CHECK(code == WHDF_CAT_CANCELLED);
        cancel.cancel_at = ULONG_MAX;
        CHECK(whdf_search_query(automatic, WHDF_SEARCH_EXACT,
              (const unsigned char *)"Lotus", 5, &total) == WHDF_CAT_OK);
        CHECK(total == 1);
#if WHDF_MEMDEBUG
        whdf_mem_fail_after(0, 0);
        CHECK(whdf_search_open(catalogue, &automatic_options, &probe) ==
              WHDF_CAT_MEMORY);
        CHECK(probe == NULL);
        whdf_mem_clear_failure();
        whdf_mem_fail_after(1, 0);
        CHECK(whdf_search_open(catalogue, &automatic_options, &probe) ==
              WHDF_CAT_OK);
        whdf_mem_clear_failure();
        if (probe)
            CHECK(whdf_search_query(probe, WHDF_SEARCH_EXACT,
                  (const unsigned char *)"Lotus", 5, &total) ==
                  WHDF_CAT_OK);
        whdf_search_close(&probe);
        {
            WHDF_SearchOptions cache_failure = automatic_options;
            cache_failure.cache_budget =
                (size_t)whdf_catalogue_title_count(catalogue) *
                sizeof(unsigned long);
            whdf_mem_fail_after(2, 0);
            CHECK(whdf_search_open(catalogue, &cache_failure, &probe) ==
                  WHDF_CAT_OK);
            whdf_mem_clear_failure();
            if (probe)
                CHECK(whdf_search_query(probe, WHDF_SEARCH_STARTS_WITH,
                      (const unsigned char *)"Lotus", 5, &total) ==
                      WHDF_CAT_OK && total == 3);
            whdf_search_close(&probe);
        }
#endif
    }
    CHECK(remove(argv[1]) == 0);
    CHECK(automatic && whdf_search_query(automatic, WHDF_SEARCH_CONTAINS,
          (const unsigned char *)"Lotus", 5, &total) == WHDF_CAT_OK);
    CHECK(whdf_search_query(reference, WHDF_SEARCH_EXACT,
          (const unsigned char *)"Lotus", 5, &total) == WHDF_CAT_OK);
    whdf_search_close(&reference);
    whdf_search_close(&automatic);
    whdf_catalogue_close(&catalogue);
#if WHDF_MEMPROFILE || WHDF_MEMDEBUG
    {
        WHDF_MemoryStats stats = whdf_mem_stats();
        CHECK(stats.live_blocks == 0);
        printf("search memory: peak=%lu largest=%lu bookkeeping=%lu "
               "failures=%lu live=%lu\n",
               (unsigned long)stats.peak_bytes,
               (unsigned long)stats.largest_request,
               (unsigned long)stats.peak_bookkeeping_bytes,
               (unsigned long)stats.failures,
               (unsigned long)stats.live_blocks);
    }
#endif
    printf("search tests: %d failures\n", failures);
    return failures ? 20 : 0;
}
