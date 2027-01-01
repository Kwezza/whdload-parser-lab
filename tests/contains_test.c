/*
 * Private matcher boundaries and native ordinal replay. Compile the
 * production engine here to reach private helpers without exporting them.
 */
#include "../src/catalogue/search_v2.c"
#include <stdio.h>

static int stop(void *context)
{
    return *(const int *)context;
}

/* Sweep odd/even pointers, high bytes, overlaps, absent tails and last
 * legal starts against KMP, independently constructing positive shifts. */
static int boundaries(void)
{
    static unsigned char data[2051];
    WHDF_SearchV2Session s;
    unsigned char shifts[256];
    size_t n, offset, i;
    int cancel = 1;
    memset(&s, 0, sizeof(s));
    s.mode = WHDF_SEARCH_CONTAINS;
    for (n = 1; n <= 32; ++n) {
        s.query_length = n;
        memset(shifts, (int)n, sizeof(shifts));
        for (i = 0; i < n; ++i) {
            s.query[i] = i == n - 1 ? 255 : (i & 1 ? 'B' : 'A');
            if (i + 1 < n)
                shifts[s.query[i]] = (unsigned char)(n - i - 1);
        }
        prepare_filter_prefix(&s);
        for (offset = 0; offset <= 1; ++offset) {
            unsigned char *raw = data + offset;
            for (i = 0; i < 80; ++i)
                raw[i] = (80 - n + i) & 1 ? 'b' : 'a';
            raw[79] = 255;
            for (i = 78; i <= 80; ++i) {
                int hit = contiguous_hit(raw, i, s.query, n,
                                         n < 3 ? NULL : shifts);
                if (hit != (i == 80) || hit != text_matches(&s, raw, i))
                    return 0;
            }
            if (contiguous_hit(raw, n - 1, s.query, n, n < 3 ? NULL : shifts))
                return 0;
        }
    }
    memset(data, 'x', sizeof(data));
    memcpy(data + 1022, "ab- a'ba", 8);
    memcpy(s.query, "ABABA", 5);
    s.query_length = 5;
    prepare_filter_prefix(&s);
    s.control.cancelled = stop;
    s.control.context = &cancel;
    if (text_matches(&s, data, sizeof(data)) != -1)
        return 0;
    cancel = 0;
    if (text_matches(&s, data, sizeof(data)) != 1)
        return 0;
    /* Split a prefix over a polling boundary, including exact trailing
     * separator handling. */
    memset(data, '-', sizeof(data));
    data[0] = 'a';
    data[2048] = 'B';
    s.query_length = 2;
    s.mode = WHDF_SEARCH_STARTS_WITH;
    cancel = 1;
    if (text_matches(&s, data, sizeof(data)) != -1)
        return 0;
    cancel = 0;
    if (text_matches(&s, data, sizeof(data)) != 1)
        return 0;
    s.mode = WHDF_SEARCH_EXACT;
    if (text_matches(&s, data, sizeof(data)) != 1)
        return 0;
    data[2050] = '+';
    if (text_matches(&s, data, sizeof(data)) != 0)
        return 0;
    s.mode = WHDF_SEARCH_CONTAINS;
    memset(data, 'X', sizeof(data));
    memset(s.query, 'X', sizeof(s.query));
    s.query_length = sizeof(s.query);
    prepare_filter_prefix(&s);
    return !text_matches(&s, data, 255) && text_matches(&s, data, 256);
}

/* Emit every ordinal for independent host decoding, including broad hits.
 * A complete packed cache avoids quadratic page replay on the 68000. */
static int replay(WHDF_CatalogueV2 *cat, WHDF_SearchV2Session *s)
{
    static const char *terms[] = {
        "L", "LO", "LOT", "LOTU", "LOTUS", "E", "ER", "THE", "IK+",
        "&", "4THANDINCHES", "KOLUMBUS", "MANSION", "ABABA", "ZZZZZZ",
        "NOHIT999"
    };
    size_t i;
    for (i = 0; i < sizeof(terms) / sizeof(terms[0]); ++i) {
        WHDF_SearchContinuation token;
        WHDF_SearchRow rows[20];
        unsigned long total, seen = 0;
        size_t count, j;
        if (whdf_search_v2_query(s, WHDF_SEARCH_CONTAINS, NULL, 0, &total) ||
            total != whdf_catalogue_v2_title_count(cat) ||
            whdf_search_v2_query(s, WHDF_SEARCH_CONTAINS,
                (const unsigned char *)terms[i], strlen(terms[i]), &total) ||
            whdf_search_v2_continue_first(s, &token))
            return 0;
        printf("%s %lu", terms[i], total);
        do {
            if (whdf_search_v2_page(s, &token, rows, 20, &count))
                return 0;
            for (j = 0; j < count; ++j)
                printf(" %lu", rows[j].title_index);
            seen += count;
        } while (count);
        putchar('\n');
        if (seen != total)
            return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    WHDF_CatalogueV2 *cat = NULL;
    WHDF_SearchV2Session *s = NULL;
    WHDF_SearchV2StoragePolicy policy = {WHDF_SEARCH_V2_STORAGE_PACKED, 5808};
    int ok = boundaries();
    if (argc == 2 || argc == 3) {
        ok = ok && whdf_catalogue_v2_open(argv[1], &cat) == WHDF_CAT_OK &&
             whdf_search_v2_open_policy(cat, NULL, &policy, NULL, &s)
                 == WHDF_CAT_OK;
        if (ok && argc == 3) {
            WHDF_SearchV2IndexInfo info;
            WHDF_SearchV2Index kind = !strcmp(argv[2], "chars") ?
                WHDF_INDEX_CHARS : !strcmp(argv[2], "pairs") ?
                WHDF_INDEX_PAIRS : !strcmp(argv[2], "both") ?
                WHDF_INDEX_BOTH : !strcmp(argv[2], "text") ?
                WHDF_INDEX_TEXT : WHDF_INDEX_NONE;
            ok = kind && whdf_search_v2_prepare_index(s, kind, 131072UL, &info)
                     == WHDF_CAT_OK && info.selected == kind;
        }
        ok = ok && replay(cat, s);
    }
    whdf_search_v2_close(&s);
    whdf_catalogue_v2_close(&cat);
    puts(ok ? "PASS" : "FAIL");
    return ok && !ferror(stdout) ? 0 : 20;
}
