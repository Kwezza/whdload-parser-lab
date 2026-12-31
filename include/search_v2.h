/*
 * Opt-in resident title search for format-v2 catalogues. The public mode,
 * options, continuation and result-row types deliberately match search.h.
 * Query and page operations borrow the validated resident catalogue only.
 */
#ifndef WHDF_SEARCH_V2_H
#define WHDF_SEARCH_V2_H
#include "search.h"

typedef struct WHDF_SearchV2Session WHDF_SearchV2Session;

WHDF_CatalogueCode whdf_search_v2_open(
    const WHDF_CatalogueV2 *catalogue, const WHDF_SearchOptions *options,
    WHDF_SearchV2Session **out);
WHDF_CatalogueCode whdf_search_v2_query(
    WHDF_SearchV2Session *search, WHDF_SearchMode mode,
    const unsigned char *text, size_t length, unsigned long *total);
WHDF_CatalogueCode whdf_search_v2_page(
    WHDF_SearchV2Session *search,
    WHDF_SearchContinuation *continuation,
    WHDF_SearchRow *rows, size_t capacity, size_t *count);
WHDF_CatalogueCode whdf_search_v2_continue_first(
    WHDF_SearchV2Session *search,
    WHDF_SearchContinuation *continuation);
void whdf_search_v2_close(WHDF_SearchV2Session **search);

#endif
