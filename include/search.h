/*
 * Resident title search and ordered browsing. Search sessions borrow one open
 * catalogue and own only bounded query/preparation storage. Query and page
 * operations never allocate, access files or decode variants/archive names.
 */
#ifndef WHDF_SEARCH_H
#define WHDF_SEARCH_H
#include <stddef.h>
#include "catalogue.h"

#define WHDF_SEARCH_TEXT_CAP 256u

typedef enum WHDF_SearchMode {
    WHDF_SEARCH_STARTS_WITH = 0,
    WHDF_SEARCH_CONTAINS,
    WHDF_SEARCH_EXACT
} WHDF_SearchMode;

typedef enum WHDF_SearchAlgorithm {
    WHDF_SEARCH_AUTO = 0,
    WHDF_SEARCH_EXHAUSTIVE
} WHDF_SearchAlgorithm;

typedef struct WHDF_SearchSession WHDF_SearchSession;

typedef struct WHDF_SearchOptions {
    size_t cache_budget;
    WHDF_SearchAlgorithm algorithm;
    WHDF_CatalogueControl control;
} WHDF_SearchOptions;

typedef struct WHDF_SearchContinuation {
    unsigned long query_generation, next_index;
    unsigned long guard;
} WHDF_SearchContinuation;

typedef struct WHDF_SearchRow {
    unsigned long title_index;
} WHDF_SearchRow;

/*
 * Open a search session after the catalogue is resident. NULL options selects
 * automatic search and no optional cache. A session borrows the catalogue and
 * must be closed first. Setup failures leave *out NULL.
 */
WHDF_CatalogueCode whdf_search_open(const WHDF_Catalogue *catalogue,
                                    const WHDF_SearchOptions *options,
                                    WHDF_SearchSession **out);

/*
 * Replace the complete resident query. Length is explicit and text cannot
 * contain NUL. A blank query browses all groups. A nonblank query that becomes
 * empty after normalisation, or one exceeding WHDF_SEARCH_TEXT_CAP, is rejected.
 * On success total is the complete ordered match count and prior continuations
 * become invalid.
 */
WHDF_CatalogueCode whdf_search_query(WHDF_SearchSession *search,
                                     WHDF_SearchMode mode,
                                     const unsigned char *text, size_t length,
                                     unsigned long *total);

/*
 * Read at most capacity rows from a complete query. The continuation is
 * advanced only on success and is bound to the query generation. A zero
 * capacity is valid with rows NULL. Rows contain title indexes in catalogue
 * order and do not own text.
 */
WHDF_CatalogueCode whdf_search_page(WHDF_SearchSession *search,
                                     WHDF_SearchContinuation *continuation,
                                     WHDF_SearchRow *rows, size_t capacity,
                                     size_t *count);

/* Reset pagination without changing the complete query. */
WHDF_CatalogueCode whdf_search_continue_first(
    WHDF_SearchSession *search, WHDF_SearchContinuation *continuation);

/* Release all session-owned resources and clear the caller's handle. */
void whdf_search_close(WHDF_SearchSession **search);

#endif
