/*
 * Alternate integrated AUTO strategies on one open pack, independent of
 * display I/O. Round zero warms both sides. Compare first-page ordinals
 * and counts outside timing. The full differential tests cover later pages.
 */
static int trial;
#define MATCH_TRIAL trial
#include "../src/catalogue/search_v2.c"
#include "search_timer.h"

static int pair(WHDF_SearchV2Session *session, const char *term,
                int first, int second, int rounds)
{
    int round, side;
    size_t length = strlen(term);
    for (round = 0; round <= rounds; ++round) {
        unsigned long total[2];
        size_t count[2], i;
        WHDF_SearchRow page[2][20];
        for (side = 0; side < 2; ++side) {
            WHDF_SearchContinuation token;
            unsigned long start, end;
            trial = (round + side) % 2 ? second : first;
            /* Prevent narrowing even when one query prefixes another. */
            if (whdf_search_v2_query(session, WHDF_SEARCH_CONTAINS,
                        NULL, 0, &total[side]) != WHDF_CAT_OK)
                return 0;
            start = tick();
            if (whdf_search_v2_query(session, WHDF_SEARCH_CONTAINS,
                        (const unsigned char *)term, length,
                        &total[side]) != WHDF_CAT_OK)
                return 0;
            end = tick();
            if (whdf_search_v2_continue_first(session, &token) != WHDF_CAT_OK ||
                whdf_search_v2_page(session, &token, page[side], 20,
                                    &count[side]) != WHDF_CAT_OK)
                return 0;
            printf("%s %d %d %lu %lu %lu\n", term, round, trial,
                   start, end, total[side]);
            fflush(stdout);
        }
        if (total[0] != total[1] || count[0] != count[1])
            return 0;
        for (i = 0; i < count[0]; ++i)
            if (page[0][i].title_index != page[1][i].title_index)
                return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    WHDF_CatalogueV2 *cat = NULL;
    WHDF_SearchV2Session *session = NULL;
    WHDF_SearchV2StoragePolicy policy = {WHDF_SEARCH_V2_STORAGE_PAGE, 80};
    int ok = 0;
    if (argc == 2 && start_timer() &&
        whdf_catalogue_v2_open(argv[1], &cat) == WHDF_CAT_OK &&
        whdf_search_v2_open_policy(cat, NULL, &policy, NULL, &session)
            == WHDF_CAT_OK) {
        printf("frequency %lu\n", frequency);
        ok = pair(session, "LOTUS", 0, 2, 6) &&
             pair(session, "LO", 2, 5, 6) &&
             pair(session, "LOT", 2, 4, 6);
#if WHDF_SEARCH_TRIAL == 3
        ok = ok && pair(session, "LOTUS", 2, 3, 6) &&
             pair(session, "L", 2, 3, 6) &&
             pair(session, "LO", 2, 3, 6);
#endif
    }
    whdf_search_v2_close(&session);
    whdf_catalogue_v2_close(&cat);
    stop_timer();
    puts(ok ? "PASS" : "FAIL");
    return ok && !ferror(stdout) ? 0 : 20;
}
