/*
 * Host installation gate. Build the normal C index independently of
 * the Python writer, then compare every usable field and posting before
 * atomic replacement. Keep private representations out of the public API.
 */
#include "../catalogue/search_v2.c"

static int identical(const TitleIndex *a, const TitleIndex *b, size_t bytes)
{
    size_t i, entries = (size_t)a->alphabet * (a->alphabet + 1);
    if (a->alphabet != b->alphabet || a->stride != b->stride ||
        memcmp(a->code, b->code, sizeof(a->code)))
        return 0;
    for (i = 0; i < entries; ++i)
        if (a->entries[i].count != b->entries[i].count ||
            a->entries[i].offset != b->entries[i].offset)
            return 0;
    /* The write cursor is scratch. Padding bytes must match too. */
    return !memcmp(a->data, b->data,
                   bytes - sizeof(*a) - entries * sizeof(IndexEntry));
}

int main(int argc, char **argv)
{
    WHDF_CatalogueV2 *cat = NULL;
    WHDF_SearchV2Session *runtime = NULL, *loaded = NULL;
    WHDF_SearchV2IndexInfo a, b;
    int ok = argc == 3 &&
        whdf_catalogue_v2_open(argv[1], &cat) == WHDF_CAT_OK &&
        whdf_search_v2_open(cat, NULL, &runtime) == WHDF_CAT_OK &&
        whdf_search_v2_open(cat, NULL, &loaded) == WHDF_CAT_OK &&
        whdf_search_v2_prepare_index(runtime, WHDF_INDEX_BOTH, 524288UL,
                                     &a) == WHDF_CAT_OK &&
        a.selected == WHDF_INDEX_BOTH &&
        whdf_search_v2_load_index(loaded, argv[2], a.bytes, &b) == WHDF_CAT_OK &&
        b.selected == a.selected && b.bytes == a.bytes &&
        identical(runtime->index, loaded->index, a.bytes);
    whdf_search_v2_close(&loaded);
    whdf_search_v2_close(&runtime);
    whdf_catalogue_v2_close(&cat);
    if (!ok)
        fprintf(stderr, "WIX verification failed\n");
    return ok ? 0 : 20;
}
