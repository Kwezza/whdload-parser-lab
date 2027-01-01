/*
 * Opt-in resident title search for format-v2 catalogues. The public mode,
 * options, continuation and result-row types deliberately match search.h.
 * Query and page operations borrow the validated resident catalogue only.
 */
#ifndef WHDF_SEARCH_V2_H
#define WHDF_SEARCH_V2_H
#include "search.h"

typedef struct WHDF_SearchV2Session WHDF_SearchV2Session;

/* Optional resident Contains accelerators. The index ceiling is separate
 * from result storage and includes all index-owned project allocations. */
typedef enum WHDF_SearchV2Index {
    WHDF_INDEX_NONE = 0,
    WHDF_INDEX_CHARS,
    WHDF_INDEX_PAIRS,
    WHDF_INDEX_TEXT,
    WHDF_INDEX_BOTH
} WHDF_SearchV2Index;

typedef struct WHDF_SearchV2IndexInfo {
    WHDF_SearchV2Index selected;
    size_t bytes;
    WHDF_CatalogueCode fallback;
} WHDF_SearchV2IndexInfo;

/* Call once after opening an AUTO session, before the first query.
 * Insufficient space or unsupported dimensions leave normal scanning
 * available and report the reason in info. A cancelled build can retry. */
WHDF_CatalogueCode whdf_search_v2_prepare_index(
    WHDF_SearchV2Session *search, WHDF_SearchV2Index kind,
    size_t ceiling, WHDF_SearchV2IndexInfo *info);

/* Opt in before the first AUTO query. Use only locally verified WIX2
 * files. The session owns a successful load and closes the file before
 * returning. On rejection inspect info->fallback and continue scanning.
 * Cancellation returns WHDF_CAT_CANCELLED and leaves the session reusable. */
WHDF_CatalogueCode whdf_search_v2_load_index(WHDF_SearchV2Session *search,
    const char *path, size_t ceiling, WHDF_SearchV2IndexInfo *info);

typedef enum WHDF_SearchV2StorageStrategy {
    WHDF_SEARCH_V2_STORAGE_AUTO = 0,
    WHDF_SEARCH_V2_STORAGE_DISABLED,
    WHDF_SEARCH_V2_STORAGE_PAGE,
    WHDF_SEARCH_V2_STORAGE_PACKED,
    WHDF_SEARCH_V2_STORAGE_BITMAP
} WHDF_SearchV2StorageStrategy;

typedef enum WHDF_SearchV2StorageFallback {
    WHDF_SEARCH_V2_STORAGE_FALLBACK_NONE = 0,
    WHDF_SEARCH_V2_STORAGE_FALLBACK_ZERO_BUDGET,
    WHDF_SEARCH_V2_STORAGE_FALLBACK_INSUFFICIENT_BUDGET,
    WHDF_SEARCH_V2_STORAGE_FALLBACK_UNREPRESENTABLE,
    WHDF_SEARCH_V2_STORAGE_FALLBACK_ALLOCATION
} WHDF_SearchV2StorageFallback;

/* PAGE retains at most 20 ordinals. PACKED and BITMAP request complete
 * coverage and fall back to PAGE if it cannot fit. A zero ceiling always
 * disables storage. This ceiling replaces options.cache_budget. */
typedef struct WHDF_SearchV2StoragePolicy {
    WHDF_SearchV2StorageStrategy strategy;
    size_t optional_byte_ceiling;
} WHDF_SearchV2StoragePolicy;

typedef struct WHDF_SearchV2StorageInfo {
    WHDF_SearchV2StorageStrategy requested, selected;
    WHDF_SearchV2StorageFallback fallback;
    size_t optional_byte_ceiling, capacity, payload;
} WHDF_SearchV2StorageInfo;

/*
 * Explicit v2 storage policy for clients and benchmarks. Existing callers
 * using WHDF_SearchOptions retain their current automatic selection.
 */
WHDF_CatalogueCode whdf_search_v2_open_policy(
    const WHDF_CatalogueV2 *catalogue, const WHDF_SearchOptions *options,
    const WHDF_SearchV2StoragePolicy *policy,
    WHDF_SearchV2StorageInfo *storage_info, WHDF_SearchV2Session **out);

/* Copy the effective session policy without exposing borrowed pointers. */
WHDF_CatalogueCode whdf_search_v2_storage_info(
    const WHDF_SearchV2Session *search,
    WHDF_SearchV2StorageInfo *out);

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
