/*
 * Resident format-v2 title search. AUTO narrows raw spellings through the
 * prefix directory and merges the format's sparse exception table; exhaustive
 * scanning remains the correctness oracle and fallback. All query and paging
 * paths are allocation-free and use no file I/O.
 */
#include "search_v2.h"
#include "memory.h"
#include <limits.h>
#include <string.h>

struct WHDF_SearchV2Session {
    const WHDF_CatalogueV2 *catalogue;
    WHDF_CatalogueControl control;
    unsigned long *candidates;
    unsigned long candidate_count, candidate_capacity;
    unsigned char query[WHDF_SEARCH_TEXT_CAP];
    unsigned char next_query[WHDF_SEARCH_TEXT_CAP];
    int filter_prefix[WHDF_SEARCH_TEXT_CAP];
    size_t query_length;
    unsigned long total, generation;
    WHDF_SearchMode mode;
    int query_valid, accelerated;
};

typedef struct WHDF_SearchV2Source {
    unsigned long raw_position, raw_end, exception_position, exception_count;
    unsigned long raw_current, exception_current;
    unsigned long steps;
    WHDF_CatalogueCode error;
} WHDF_SearchV2Source;

static int search_cancelled(const WHDF_SearchV2Session *search)
{
    return search->control.cancelled &&
           search->control.cancelled(search->control.context);
}

static unsigned int folded_byte(unsigned int value)
{
    return value >= 'a' && value <= 'z' ? value - ('a' - 'A') : value;
}

static int ignored_byte(unsigned int value)
{
    return value == ' ' || value == '-' || value == '\'';
}

static size_t normalise(const unsigned char *text, size_t length,
                        unsigned char *output, int *was_blank)
{
    size_t i, used = 0;
    *was_blank = length == 0;
    for (i = 0; i < length; ++i) {
        if (text[i] == 0 || used >= WHDF_SEARCH_TEXT_CAP)
            return (size_t)-1;
        if (!ignored_byte(text[i]))
            output[used++] = (unsigned char)folded_byte(text[i]);
    }
    return used;
}

static int text_starts(const unsigned char *text, size_t length,
                       const unsigned char *query, size_t query_length)
{
    size_t i, used = 0;
    for (i = 0; i < length; ++i) {
        unsigned int value = text[i];
        if (ignored_byte(value))
            continue;
        if (used >= query_length)
            return 1;
        if (folded_byte(value) != query[used++])
            return 0;
    }
    return used >= query_length;
}

static int text_exact(const unsigned char *text, size_t length,
                      const unsigned char *query, size_t query_length)
{
    size_t i, used = 0;
    for (i = 0; i < length; ++i) {
        unsigned int value = text[i];
        if (ignored_byte(value))
            continue;
        if (used >= query_length ||
            folded_byte(value) != query[used++])
            return 0;
    }
    return used == query_length;
}

static int text_contains(const unsigned char *text, size_t length,
                         const unsigned char *query, size_t query_length,
                         const int filter[WHDF_SEARCH_TEXT_CAP])
{
    size_t i, matched = 0;
    if (!query_length)
        return 1;
    for (i = 0; i < length; ++i) {
        unsigned int value = text[i];
        if (ignored_byte(value))
            continue;
        value = folded_byte(value);
        while (matched && value != query[matched])
            matched = (size_t)filter[matched - 1];
        if (value == query[matched])
            ++matched;
        if (matched == query_length)
            return 1;
    }
    return 0;
}

static int text_matches(const WHDF_SearchV2Session *search,
                        const unsigned char *text, size_t length)
{
    if (search->mode == WHDF_SEARCH_STARTS_WITH)
        return text_starts(text, length, search->query,
                           search->query_length);
    if (search->mode == WHDF_SEARCH_EXACT)
        return text_exact(text, length, search->query,
                          search->query_length);
    return text_contains(text, length, search->query,
                         search->query_length, search->filter_prefix);
}

static int title_matches(const WHDF_SearchV2Session *search,
                         const WHDF_CatalogueV2TitleView *title)
{
    /*
     * Kinds 0, 1 and 2 have the same normalised spelling as raw. Kind 1 only
     * inserts ignored spaces and kind 2 changes ignored separators/case.
     * Kind 3 is the genuine spelling exception and its payload is searchable.
     */
    if (!search->query_length ||
        text_matches(search, title->raw, title->raw_length))
        return 1;
    return title->display_kind == 3 &&
           text_matches(search, title->display_payload,
                        title->display_payload_length);
}

static WHDF_CatalogueCode title_view(const WHDF_SearchV2Session *search,
                                     unsigned long index,
                                     WHDF_CatalogueV2TitleView *title)
{
    WHDF_CatalogueCode code = whdf_catalogue_v2_title(
        search->catalogue, index, title);
    return code == WHDF_CAT_OK ? code : WHDF_CAT_FORMAT;
}

static WHDF_CatalogueCode prefix_index(
    const WHDF_SearchV2Session *search, unsigned int target,
    unsigned long *out)
{
    unsigned long lo = 0, hi;
    WHDF_CatalogueCode code;
    WHDF_CatalogueV2Info info;
    code = whdf_catalogue_v2_info(search->catalogue, &info);
    if (code != WHDF_CAT_OK)
        return code;
    hi = info.prefix_count;
    while (lo < hi) {
        unsigned long mid = lo + (hi - lo) / 2;
        unsigned long first, past;
        unsigned int key;
        code = whdf_catalogue_v2_prefix(search->catalogue, mid, &key,
                                        &first, &past);
        if (code != WHDF_CAT_OK)
            return code;
        if (key < target)
            lo = mid + 1;
        else
            hi = mid;
    }
    *out = lo;
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode title_index_for_offset(
    const WHDF_SearchV2Session *search, unsigned long byte_offset,
    unsigned long *out)
{
    unsigned long lo = 0, hi = whdf_catalogue_v2_title_count(search->catalogue);
    WHDF_CatalogueCode code;
    while (lo < hi) {
        unsigned long mid = lo + (hi - lo) / 2;
        WHDF_CatalogueV2TitleView title;
        code = title_view(search, mid, &title);
        if (code != WHDF_CAT_OK)
            return code;
        if (title.byte_offset < byte_offset)
            lo = mid + 1;
        else
            hi = mid;
    }
    *out = lo;
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode raw_range(const WHDF_SearchV2Session *search,
                                    WHDF_SearchV2Source *source)
{
    WHDF_CatalogueV2Info info;
    WHDF_CatalogueCode code;
    unsigned long first_group, end_group;
    unsigned long first_byte, past_byte, unused_byte;
    unsigned int key, unused;
    code = whdf_catalogue_v2_info(search->catalogue, &info);
    if (code != WHDF_CAT_OK)
        return code;
    source->raw_position = source->raw_end = info.title_count;
    if (!search->query_length) {
        source->raw_position = 0;
        return WHDF_CAT_OK;
    }
    key = (unsigned int)search->query[0] << 8;
    if (search->query_length > 1)
        key |= search->query[1];
    if (search->query_length == 1) {
        code = prefix_index(search, key, &first_group);
        if (code != WHDF_CAT_OK)
            return code;
        end_group = first_group;
        if ((key >> 8) == 0xff)
            end_group = info.prefix_count;
        else {
            code = prefix_index(search, key + 0x100U, &end_group);
            if (code != WHDF_CAT_OK)
                return code;
        }
    } else {
        code = prefix_index(search, key, &first_group);
        if (code != WHDF_CAT_OK || first_group >= info.prefix_count)
            return code;
        code = whdf_catalogue_v2_prefix(
            search->catalogue, first_group, &unused, &first_byte, &past_byte);
        if (code != WHDF_CAT_OK)
            return code;
        if (unused != key)
            return WHDF_CAT_OK;
        end_group = first_group + 1;
    }
    if (first_group >= end_group || first_group >= info.prefix_count)
        return WHDF_CAT_OK;
    code = whdf_catalogue_v2_prefix(
        search->catalogue, first_group, &unused, &first_byte, &past_byte);
    if (code != WHDF_CAT_OK)
        return code;
    if (end_group < info.prefix_count) {
        code = whdf_catalogue_v2_prefix(
            search->catalogue, end_group, &unused, &past_byte, &unused_byte);
        if (code != WHDF_CAT_OK)
            return code;
    } else {
        code = whdf_catalogue_v2_prefix(
            search->catalogue, info.prefix_count - 1,
            &unused, &unused_byte, &past_byte);
        if (code != WHDF_CAT_OK)
            return code;
    }
    code = title_index_for_offset(search, first_byte, &source->raw_position);
    if (code != WHDF_CAT_OK)
        return code;
    return title_index_for_offset(search, past_byte, &source->raw_end);
}

static unsigned long next_raw(const WHDF_SearchV2Session *search,
                              WHDF_SearchV2Source *source)
{
    while (source->raw_position < source->raw_end) {
        unsigned long index = source->raw_position++;
        WHDF_CatalogueV2TitleView title;
        if ((++source->steps & 63UL) == 0 &&
            search_cancelled(search)) {
            source->error = WHDF_CAT_CANCELLED;
            return ULONG_MAX;
        }
        if (!search->query_length)
            return index;
        if (title_view(search, index, &title) != WHDF_CAT_OK) {
            source->error = WHDF_CAT_FORMAT;
            return ULONG_MAX;
        }
        if (text_matches(search, title.raw, title.raw_length))
            return index;
    }
    return ULONG_MAX;
}

static int exception_prefix_matches(
    const WHDF_SearchV2Session *search,
    const WHDF_CatalogueV2ExceptionView *exception)
{
    if (!search->query_length)
        return 0;
    if (search->query[0] != (unsigned char)(exception->prefix >> 8))
        return 0;
    return search->query_length == 1 ||
           search->query[1] == (unsigned char)exception->prefix;
}

static unsigned long next_exception(const WHDF_SearchV2Session *search,
                                    WHDF_SearchV2Source *source)
{
    while (source->exception_position < source->exception_count) {
        WHDF_CatalogueV2ExceptionView exception;
        WHDF_CatalogueV2TitleView title;
        if ((++source->steps & 63UL) == 0 &&
            search_cancelled(search)) {
            source->error = WHDF_CAT_CANCELLED;
            return ULONG_MAX;
        }
        if (whdf_catalogue_v2_exception(
                search->catalogue, source->exception_position++,
                &exception) != WHDF_CAT_OK) {
            source->error = WHDF_CAT_FORMAT;
            return ULONG_MAX;
        }
        if (!exception_prefix_matches(search, &exception))
            continue;
        if (title_view(search, exception.title_index, &title) !=
                WHDF_CAT_OK) {
            source->error = WHDF_CAT_FORMAT;
            return ULONG_MAX;
        }
        if ((exception.kind == 1 &&
             text_matches(search, title.raw, title.raw_length)) ||
            (exception.kind == 2 && title.display_kind == 3 &&
             text_matches(search, title.display_payload,
                          title.display_payload_length)))
            return exception.title_index;
    }
    return ULONG_MAX;
}

static WHDF_CatalogueCode emit_match(
    WHDF_SearchV2Session *search, unsigned long title_index,
    unsigned long skip, WHDF_SearchRow *rows, size_t capacity,
    size_t *produced, unsigned long *matched, int store)
{
    unsigned long position = *matched;
    if (*matched == ULONG_MAX)
        return WHDF_CAT_FORMAT;
    ++*matched;
    if (store && search->candidate_count < search->candidate_capacity)
        search->candidates[search->candidate_count++] = title_index;
    if (position >= skip && *produced < capacity) {
        rows[*produced].title_index = title_index;
        ++*produced;
    }
    return *produced == capacity && rows && !store ?
           WHDF_CAT_CANCELLED : WHDF_CAT_OK;
}

static WHDF_CatalogueCode scan_exhaustive(
    WHDF_SearchV2Session *search, unsigned long skip,
    WHDF_SearchRow *rows, size_t capacity, int complete,
    size_t *produced, unsigned long *matched, int store)
{
    unsigned long index, count =
        whdf_catalogue_v2_title_count(search->catalogue);
    for (index = 0; index < count; ++index) {
        WHDF_CatalogueV2TitleView title;
        WHDF_CatalogueCode code;
        if ((index & 63UL) == 0 && search_cancelled(search))
            return WHDF_CAT_CANCELLED;
        code = title_view(search, index, &title);
        if (code != WHDF_CAT_OK)
            return code;
        if (title_matches(search, &title)) {
            code = emit_match(search, index, skip, rows, capacity,
                              produced, matched, store);
            if (!complete && code == WHDF_CAT_CANCELLED)
                return WHDF_CAT_OK;
            if (code != WHDF_CAT_OK)
                return code;
        }
    }
    return WHDF_CAT_OK;
}

static unsigned long smaller_index(unsigned long left, unsigned long right)
{
    return right < left ? right : left;
}

static WHDF_CatalogueCode scan_accelerated(
    WHDF_SearchV2Session *search, unsigned long skip,
    WHDF_SearchRow *rows, size_t capacity, int complete,
    size_t *produced, unsigned long *matched, int store)
{
    WHDF_SearchV2Source source;
    WHDF_CatalogueCode code;
    unsigned long iterations = 0;
    memset(&source, 0, sizeof(source));
    source.exception_count =
        whdf_catalogue_v2_exception_count(search->catalogue);
    if (search_cancelled(search))
        return WHDF_CAT_CANCELLED;
    code = raw_range(search, &source);
    if (code != WHDF_CAT_OK)
        return code;
    source.raw_current = next_raw(search, &source);
    if (source.error != WHDF_CAT_OK)
        return source.error;
    source.exception_current = next_exception(search, &source);
    if (source.error != WHDF_CAT_OK)
        return source.error;
    for (;;) {
        unsigned long current = smaller_index(
            source.raw_current, source.exception_current);
        if (current == ULONG_MAX)
            break;
        ++iterations;
        if ((iterations == 1 || (iterations & 63UL) == 0) &&
            search_cancelled(search))
            return WHDF_CAT_CANCELLED;
        code = emit_match(search, current, skip, rows, capacity,
                          produced, matched, store);
        if (!complete && code == WHDF_CAT_CANCELLED)
            return WHDF_CAT_OK;
        if (code != WHDF_CAT_OK)
            return code;
        if (source.raw_current == current)
            source.raw_current = next_raw(search, &source);
        while (source.exception_current == current)
            source.exception_current = next_exception(search, &source);
        if (source.error != WHDF_CAT_OK)
            return source.error;
    }
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode scan(
    WHDF_SearchV2Session *search, unsigned long skip,
    WHDF_SearchRow *rows, size_t capacity, int complete,
    size_t *produced, unsigned long *matched, int store)
{
    if (search->accelerated && search->mode != WHDF_SEARCH_CONTAINS)
        return scan_accelerated(search, skip, rows, capacity, complete,
                                produced, matched, store);
    return scan_exhaustive(search, skip, rows, capacity, complete,
                           produced, matched, store);
}

static void prepare_filter_prefix(WHDF_SearchV2Session *search)
{
    size_t i, matched = 0;
    search->filter_prefix[0] = 0;
    for (i = 1; i < search->query_length; ++i) {
        while (matched && search->query[i] != search->query[matched])
            matched = (size_t)search->filter_prefix[matched - 1];
        if (search->query[i] == search->query[matched])
            ++matched;
        search->filter_prefix[i] = (int)matched;
    }
}

static void invalidate_query(WHDF_SearchV2Session *search)
{
    search->query_valid = 0;
    search->total = 0;
    search->candidate_count = 0;
    if (++search->generation == 0)
        ++search->generation;
}

WHDF_CatalogueCode whdf_search_v2_open(
    const WHDF_CatalogueV2 *catalogue, const WHDF_SearchOptions *options,
    WHDF_SearchV2Session **out)
{
    WHDF_SearchV2Session *search;
    unsigned long title_count;
    size_t candidate_bytes;
    if (!out)
        return WHDF_CAT_ARGUMENT;
    *out = NULL;
    if (!catalogue ||
        (options && options->algorithm != WHDF_SEARCH_AUTO &&
         options->algorithm != WHDF_SEARCH_EXHAUSTIVE))
        return WHDF_CAT_ARGUMENT;
    search = (WHDF_SearchV2Session *)whdf_calloc(1, sizeof(*search));
    if (!search)
        return WHDF_CAT_MEMORY;
    search->catalogue = catalogue;
    search->accelerated = !options ||
                          options->algorithm == WHDF_SEARCH_AUTO;
    if (options)
        search->control = options->control;
    title_count = whdf_catalogue_v2_title_count(catalogue);
    candidate_bytes = (size_t)title_count * sizeof(*search->candidates);
    if (options && title_count &&
        candidate_bytes / sizeof(*search->candidates) ==
            (size_t)title_count &&
        options->cache_budget >= candidate_bytes) {
        search->candidates = (unsigned long *)whdf_malloc(
            candidate_bytes);
        if (search->candidates)
            search->candidate_capacity = title_count;
    }
    search->generation = 1;
    *out = search;
    return WHDF_CAT_OK;
}

void whdf_search_v2_close(WHDF_SearchV2Session **search)
{
    if (search && *search) {
        WHDF_SearchV2Session *value = *search;
        *search = NULL;
        whdf_free(value->candidates);
        whdf_free(value);
    }
}

static int can_narrow(const WHDF_SearchV2Session *search,
                      const unsigned char *next, size_t next_length,
                      WHDF_SearchMode mode)
{
    size_t i;
    if (!search->query_valid || !search->candidates ||
        mode != search->mode || mode == WHDF_SEARCH_EXACT ||
        search->candidate_count != search->total ||
        next_length < search->query_length)
        return 0;
    for (i = 0; i < search->query_length; ++i)
        if (next[i] != search->query[i])
            return 0;
    return 1;
}

WHDF_CatalogueCode whdf_search_v2_query(
    WHDF_SearchV2Session *search, WHDF_SearchMode mode,
    const unsigned char *text, size_t length, unsigned long *total)
{
    size_t normalised, produced = 0, old_count = 0, i;
    unsigned long matched = 0;
    int blank, narrow;
    WHDF_CatalogueCode code;
    if (!search || !total || (!text && length) ||
        mode > WHDF_SEARCH_EXACT || length > WHDF_SEARCH_TEXT_CAP)
        return WHDF_CAT_ARGUMENT;
    *total = 0;
    normalised = normalise(text, length, search->next_query, &blank);
    if (normalised == (size_t)-1 || (!blank && !normalised))
        return WHDF_CAT_ARGUMENT;
    narrow = can_narrow(search, search->next_query, normalised, mode);
    old_count = (size_t)search->candidate_count;
    invalidate_query(search);
    memcpy(search->query, search->next_query, normalised);
    search->query_length = normalised;
    search->mode = mode;
    prepare_filter_prefix(search);
    if (narrow) {
        search->candidate_count = 0;
        for (i = 0; i < old_count; ++i) {
            unsigned long index = search->candidates[i];
            WHDF_CatalogueV2TitleView title;
            code = title_view(search, index, &title);
            if (code != WHDF_CAT_OK) {
                invalidate_query(search);
                return code;
            }
            if ((i & 63UL) == 0 && search_cancelled(search)) {
                invalidate_query(search);
                return WHDF_CAT_CANCELLED;
            }
            if (title_matches(search, &title))
                search->candidates[search->candidate_count++] = index;
        }
        matched = search->candidate_count;
    } else {
        search->candidate_count = 0;
        code = scan(search, 0, NULL, 0, 1, &produced, &matched, 1);
        if (code != WHDF_CAT_OK) {
            if (code == WHDF_CAT_CANCELLED)
                invalidate_query(search);
            return code;
        }
    }
    search->total = matched;
    search->query_valid = 1;
    *total = matched;
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_search_v2_continue_first(
    WHDF_SearchV2Session *search, WHDF_SearchContinuation *continuation)
{
    if (!search || !continuation || !search->query_valid)
        return WHDF_CAT_ARGUMENT;
    continuation->query_generation = search->generation;
    continuation->next_index = 0;
    continuation->guard = search->generation ^
                           (search->total * 0x01000193UL) ^
                           0x51ed270bUL;
    return WHDF_CAT_OK;
}

static unsigned long continuation_guard(
    const WHDF_SearchV2Session *search, unsigned long next_index)
{
    return search->generation ^
           (search->total * 0x01000193UL) ^
           (next_index * 0x27d4eb2dUL) ^ 0x51ed270bUL;
}

WHDF_CatalogueCode whdf_search_v2_page(
    WHDF_SearchV2Session *search,
    WHDF_SearchContinuation *continuation,
    WHDF_SearchRow *rows, size_t capacity, size_t *count)
{
    size_t produced = 0, available;
    unsigned long matched = 0;
    WHDF_CatalogueCode code;
    if (!search || !continuation || !count || !search->query_valid ||
        (capacity && !rows) ||
        continuation->query_generation != search->generation ||
        continuation->next_index > search->total ||
        continuation->guard !=
            continuation_guard(search, continuation->next_index))
        return WHDF_CAT_ARGUMENT;
    *count = 0;
    if (!capacity || continuation->next_index == search->total)
        return WHDF_CAT_OK;
    available = capacity;
    if (search->total - continuation->next_index < available)
        available = (size_t)(search->total -
                             continuation->next_index);
    if (search->candidates && search->candidate_count == search->total) {
        for (produced = 0; produced < available; ++produced)
            rows[produced].title_index =
                search->candidates[
                    (size_t)continuation->next_index + produced];
        continuation->next_index += (unsigned long)produced;
        continuation->guard =
            continuation_guard(search, continuation->next_index);
        *count = produced;
        return WHDF_CAT_OK;
    }
    code = scan(search, continuation->next_index, rows, available, 0,
                &produced, &matched, 0);
    if (code != WHDF_CAT_OK)
        return code;
    if (matched < continuation->next_index + (unsigned long)produced ||
        matched > search->total)
        return WHDF_CAT_FORMAT;
    continuation->next_index += (unsigned long)produced;
    continuation->guard =
        continuation_guard(search, continuation->next_index);
    *count = produced;
    return WHDF_CAT_OK;
}
