/*
 * Resident title search. The exhaustive scan is retained as the correctness
 * oracle and fallback; accelerated prefix search merges raw ranges, sparse
 * aliases and titles whose normalised prefix differs from their raw key.
 * Query and pagination paths use only resident catalogue data and preallocated
 * session storage. This module never opens a file or allocates per result.
 */
#include "search.h"
#include "memory.h"
#include <limits.h>
#include <string.h>

typedef struct WHDF_SearchException {
    unsigned long title_index;
    unsigned char prefix[2];
} WHDF_SearchException;

struct WHDF_SearchSession {
    const WHDF_Catalogue *catalogue;
    WHDF_SearchAlgorithm algorithm;
    WHDF_CatalogueControl control;
    WHDF_SearchException *exceptions;
    unsigned long exception_count;
    unsigned long *alias_exceptions;
    unsigned long alias_exception_count;
    unsigned long *candidates;
    unsigned long candidate_count, candidate_capacity;
    unsigned char query[WHDF_SEARCH_TEXT_CAP];
    unsigned char next_query[WHDF_SEARCH_TEXT_CAP];
    size_t query_length;
    WHDF_SearchMode mode;
    unsigned long total, generation;
    int query_valid, accelerated, filter_prefix[WHDF_SEARCH_TEXT_CAP];
};

static int search_cancelled(const WHDF_SearchSession *search)
{
    return search->control.cancelled &&
           search->control.cancelled(search->control.context);
}

static unsigned int folded_byte(unsigned int value)
{
    if (value >= 'a' && value <= 'z')
        value -= 'a' - 'A';
    return value;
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
        unsigned int value = text[i];
        if (value == 0 || used >= WHDF_SEARCH_TEXT_CAP)
            return (size_t)-1;
        if (!ignored_byte(value))
            output[used++] = (unsigned char)folded_byte(value);
    }
    return used;
}

static void raw_prefix(const unsigned char *text, size_t length,
                       unsigned char prefix[2])
{
    prefix[0] = length ? (unsigned char)folded_byte(text[0]) : 0;
    prefix[1] = length > 1 ? (unsigned char)folded_byte(text[1]) : 0;
}

static void normalised_prefix(const unsigned char *text, size_t length,
                              unsigned char prefix[2])
{
    size_t i;
    unsigned int used = 0;
    prefix[0] = prefix[1] = 0;
    for (i = 0; i < length && used < 2; ++i) {
        unsigned int value = text[i];
        if (!ignored_byte(value))
            prefix[used++] = (unsigned char)folded_byte(value);
    }
}

static WHDF_CatalogueCode prepare_exceptions(WHDF_SearchSession *search)
{
    unsigned long i, count = 0, title_count =
        whdf_catalogue_title_count(search->catalogue);
    WHDF_TitleView title;
    WHDF_CatalogueCode code;
    unsigned char raw[2], folded[2];

    for (i = 0; i < title_count; ++i) {
        code = whdf_catalogue_title(search->catalogue, i, &title);
        if (code != WHDF_CAT_OK)
            return code;
        raw_prefix(title.key, (size_t)title.key_length, raw);
        normalised_prefix(title.key, (size_t)title.key_length, folded);
        if (raw[0] != folded[0] || raw[1] != folded[1]) {
            if (count == ULONG_MAX)
                return WHDF_CAT_FORMAT;
            ++count;
        }
        if ((i & 63UL) == 63UL && search_cancelled(search))
            return WHDF_CAT_CANCELLED;
    }
    if (count == 0)
        return WHDF_CAT_OK;
    if (count > 0xffffffffUL / sizeof(*search->exceptions))
        return WHDF_CAT_FORMAT;
    search->exceptions =
        (WHDF_SearchException *)whdf_malloc(
            (size_t)count * sizeof(*search->exceptions));
    if (!search->exceptions) {
        /* Exception preparation is optional: the complete scan remains exact. */
        search->accelerated = 0;
        return WHDF_CAT_OK;
    }
    for (i = count = 0; i < title_count; ++i) {
        code = whdf_catalogue_title(search->catalogue, i, &title);
        if (code != WHDF_CAT_OK)
            goto fail;
        raw_prefix(title.key, (size_t)title.key_length, raw);
        normalised_prefix(title.key, (size_t)title.key_length, folded);
        if (raw[0] != folded[0] || raw[1] != folded[1]) {
            search->exceptions[count].title_index = i;
            search->exceptions[count].prefix[0] = folded[0];
            search->exceptions[count].prefix[1] = folded[1];
            ++count;
        }
        if ((i & 63UL) == 63UL && search_cancelled(search)) {
            code = WHDF_CAT_CANCELLED;
            goto fail;
        }
    }
    search->exception_count = count;
    return WHDF_CAT_OK;
fail:
    whdf_free(search->exceptions);
    search->exceptions = NULL;
    search->exception_count = 0;
    return code;
}

static int normalised_equal(const unsigned char *left, size_t left_length,
                            const unsigned char *right, size_t right_length)
{
    size_t li = 0, ri = 0;
    for (;;) {
        unsigned int lvalue = 0, rvalue = 0;
        while (li < left_length && ignored_byte(left[li]))
            ++li;
        while (ri < right_length && ignored_byte(right[ri]))
            ++ri;
        if (li == left_length || ri == right_length)
            return li == left_length && ri == right_length;
        lvalue = folded_byte(left[li++]);
        rvalue = folded_byte(right[ri++]);
        if (lvalue != rvalue)
            return 0;
    }
}

static WHDF_CatalogueCode prepare_alias_exceptions(WHDF_SearchSession *search)
{
    unsigned long i, count = 0, capacity = 0, alias_count =
        whdf_catalogue_alias_count(search->catalogue);
    WHDF_AliasView alias;
    WHDF_TitleView title;
    WHDF_CatalogueCode code;
    for (i = 0; i < alias_count; ++i) {
        code = whdf_catalogue_alias(search->catalogue, i, &alias);
        if (code != WHDF_CAT_OK)
            return code;
        code = whdf_catalogue_title(search->catalogue, alias.title_index, &title);
        if (code != WHDF_CAT_OK)
            goto fail;
        if (!normalised_equal(title.key, (size_t)title.key_length,
                              alias.text, alias.length)) {
            if (count == capacity) {
                unsigned long next_capacity;
                unsigned long *next;
                if (capacity == 0)
                    next_capacity = alias_count < 8UL ? alias_count : 8UL;
                else if (capacity > alias_count - capacity)
                    next_capacity = alias_count;
                else
                    next_capacity = capacity * 2UL;
                if (next_capacity <= capacity ||
                    next_capacity >
                        0xffffffffUL /
                        sizeof(*search->alias_exceptions)) {
                    code = WHDF_CAT_FORMAT;
                    goto fail;
                }
                /*
                 * The acceleration is optional. On growth failure discard
                 * partial state and retain the exhaustive resident scan.
                 */
                next = (unsigned long *)whdf_realloc(
                    search->alias_exceptions,
                    (size_t)next_capacity *
                    sizeof(*search->alias_exceptions));
                if (!next) {
                    whdf_free(search->alias_exceptions);
                    search->alias_exceptions = NULL;
                    search->alias_exception_count = 0;
                    search->accelerated = 0;
                    return WHDF_CAT_OK;
                }
                search->alias_exceptions = next;
                capacity = next_capacity;
            }
            search->alias_exceptions[count++] = i;
        }
        if ((i & 63UL) == 63UL && search_cancelled(search)) {
            code = WHDF_CAT_CANCELLED;
            goto fail;
        }
    }
    search->alias_exception_count = count;
    return WHDF_CAT_OK;
fail:
    whdf_free(search->alias_exceptions);
    search->alias_exceptions = NULL;
    search->alias_exception_count = 0;
    return code;
}

WHDF_CatalogueCode whdf_search_open(const WHDF_Catalogue *catalogue,
                                    const WHDF_SearchOptions *options,
                                    WHDF_SearchSession **out)
{
    WHDF_SearchSession *search;
    unsigned long title_count;
    WHDF_CatalogueCode code;
    if (!out)
        return WHDF_CAT_ARGUMENT;
    *out = NULL;
    if (!catalogue ||
        (options && options->algorithm != WHDF_SEARCH_AUTO &&
         options->algorithm != WHDF_SEARCH_EXHAUSTIVE))
        return WHDF_CAT_ARGUMENT;
    search = (WHDF_SearchSession *)whdf_calloc(1, sizeof(*search));
    if (!search)
        return WHDF_CAT_MEMORY;
    search->catalogue = catalogue;
    search->algorithm = options ? options->algorithm : WHDF_SEARCH_AUTO;
    if (options)
        search->control = options->control;
    search->accelerated = search->algorithm == WHDF_SEARCH_AUTO;
    if (search->accelerated) {
        code = prepare_exceptions(search);
        if (code != WHDF_CAT_OK) {
            whdf_free(search);
            return code;
        }
        code = prepare_alias_exceptions(search);
        if (code != WHDF_CAT_OK) {
            whdf_free(search->exceptions);
            whdf_free(search);
            return code;
        }
    }
    title_count = whdf_catalogue_title_count(catalogue);
    if (options &&
        title_count <= 0xffffffffUL / sizeof(*search->candidates) &&
        options->cache_budget >=
            (size_t)title_count * sizeof(*search->candidates)) {
        search->candidates =
            (unsigned long *)whdf_malloc(
                (size_t)title_count * sizeof(*search->candidates));
        if (search->candidates)
            search->candidate_capacity = title_count;
    }
    search->generation = 1;
    *out = search;
    return WHDF_CAT_OK;
}

void whdf_search_close(WHDF_SearchSession **search)
{
    if (search && *search) {
        WHDF_SearchSession *value = *search;
        *search = NULL;
        whdf_free(value->candidates);
        whdf_free(value->alias_exceptions);
        whdf_free(value->exceptions);
        whdf_free(value);
    }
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
        value = folded_byte(value);
        if (value != query[used])
            return 0;
        ++used;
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
                         const int filter_prefix[WHDF_SEARCH_TEXT_CAP])
{
    size_t i, matched = 0;
    if (query_length == 0)
        return 1;
    for (i = 0; i < length; ++i) {
        unsigned int value = text[i];
        if (ignored_byte(value))
            continue;
        value = folded_byte(value);
        while (matched && value != query[matched])
            matched = (size_t)filter_prefix[matched - 1];
        if (value == query[matched])
            ++matched;
        if (matched == query_length)
            return 1;
    }
    return 0;
}

static int text_matches(const WHDF_SearchSession *search,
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

static int group_matches(const WHDF_SearchSession *search,
                         unsigned long title_index)
{
    WHDF_TitleView title;
    const unsigned char *display;
    unsigned int display_length;
    if (whdf_catalogue_title(search->catalogue, title_index, &title) !=
            WHDF_CAT_OK)
        return 0;
    if (search->query_length == 0 ||
        text_matches(search, title.key, (size_t)title.key_length))
        return 1;
    if (whdf_catalogue_display_title(search->catalogue, title_index,
                                     &display, &display_length) !=
            WHDF_CAT_OK ||
        (display == title.key && display_length == title.key_length))
        return 0;
    return text_matches(search, display, display_length);
}

static void prepare_filter_prefix(WHDF_SearchSession *search)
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

typedef struct WHDF_SearchSource {
    unsigned long raw_position, raw_end;
    unsigned long exception_position, alias_position;
    unsigned long raw_current, exception_current, alias_current;
} WHDF_SearchSource;

static WHDF_CatalogueCode prefix_index(const WHDF_SearchSession *search,
                                       unsigned int target,
                                       unsigned long *index)
{
    unsigned long lo = 0, hi = whdf_catalogue_prefix_count(search->catalogue);
    unsigned long mid, first, count;
    unsigned int key;
    WHDF_CatalogueCode code;
    while (lo < hi) {
        mid = lo + (hi - lo) / 2;
        code = whdf_catalogue_prefix(search->catalogue, mid, &key,
                                     &first, &count);
        if (code != WHDF_CAT_OK)
            return code;
        if (key < target)
            lo = mid + 1;
        else
            hi = mid;
    }
    *index = lo;
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode raw_range(const WHDF_SearchSession *search,
                                    WHDF_SearchSource *source)
{
    unsigned long first_index, end_index, first, count, next_first;
    unsigned int key, first_key = 0;
    WHDF_CatalogueCode code;
    source->raw_position = source->raw_end =
        whdf_catalogue_title_count(search->catalogue);
    if (search->query_length == 0) {
        source->raw_position = 0;
        return WHDF_CAT_OK;
    }
    if (search->query_length == 1) {
        key = (unsigned int)search->query[0] << 8;
        code = prefix_index(search, key, &first_index);
        if (code != WHDF_CAT_OK)
            return code;
        code = prefix_index(search, key + 0x100u, &end_index);
        if (code != WHDF_CAT_OK)
            return code;
        if (search->query[0] == 0xff)
            end_index = whdf_catalogue_prefix_count(search->catalogue);
    } else {
        key = ((unsigned int)search->query[0] << 8) |
              (unsigned int)search->query[1];
        code = prefix_index(search, key, &first_index);
        if (code != WHDF_CAT_OK)
            return code;
        if (first_index >= whdf_catalogue_prefix_count(search->catalogue))
            return WHDF_CAT_OK;
        code = whdf_catalogue_prefix(search->catalogue, first_index,
                                     &first_key, &first, &count);
        if (code != WHDF_CAT_OK)
            return code;
        if (first_key != key)
            return WHDF_CAT_OK;
        end_index = first_index + 1;
    }
    if (first_index >= end_index ||
        first_index >= whdf_catalogue_prefix_count(search->catalogue))
        return WHDF_CAT_OK;
    code = whdf_catalogue_prefix(search->catalogue, first_index, &key,
                                 &first, &count);
    if (code != WHDF_CAT_OK)
        return code;
    source->raw_position = first;
    if (end_index == whdf_catalogue_prefix_count(search->catalogue))
        source->raw_end = whdf_catalogue_title_count(search->catalogue);
    else {
        code = whdf_catalogue_prefix(search->catalogue, end_index, &key,
                                     &next_first, &count);
        if (code != WHDF_CAT_OK)
            return code;
        source->raw_end = next_first;
    }
    return WHDF_CAT_OK;
}

static unsigned long next_raw(const WHDF_SearchSession *search,
                              WHDF_SearchSource *source)
{
    while (source->raw_position < source->raw_end) {
        unsigned long index = source->raw_position++;
        WHDF_TitleView title;
        if (whdf_catalogue_title(search->catalogue, index, &title) ==
                WHDF_CAT_OK &&
            text_matches(search, title.key, (size_t)title.key_length))
            return index;
    }
    return ULONG_MAX;
}

static unsigned long next_exception(const WHDF_SearchSession *search,
                                    WHDF_SearchSource *source)
{
    while (source->exception_position < search->exception_count) {
        const WHDF_SearchException *exception =
            search->exceptions + source->exception_position++;
        if (search->query_length &&
            (search->query[0] != exception->prefix[0] ||
             (search->query_length > 1 &&
              search->query[1] != exception->prefix[1])))
            continue;
        if (group_matches(search, exception->title_index))
            return exception->title_index;
    }
    return ULONG_MAX;
}

static unsigned long next_alias(const WHDF_SearchSession *search,
                                WHDF_SearchSource *source)
{
    WHDF_AliasView alias;
    while (source->alias_position < search->alias_exception_count) {
        unsigned long index =
            search->alias_exceptions[source->alias_position++];
        if (whdf_catalogue_alias(search->catalogue,
                                 index, &alias) == WHDF_CAT_OK &&
            text_matches(search, alias.text, alias.length))
            return alias.title_index;
    }
    return ULONG_MAX;
}

static unsigned long minimum_index(unsigned long a, unsigned long b,
                                   unsigned long c)
{
    if (b < a)
        a = b;
    return c < a ? c : a;
}

static WHDF_CatalogueCode emit_match(WHDF_SearchSession *search,
                                     unsigned long title_index,
                                     unsigned long skip,
                                     WHDF_SearchRow *rows,
                                     size_t capacity, size_t *produced,
                                     unsigned long *matched, int store)
{
    unsigned long position = *matched;
    ++*matched;
    if (store && search->candidate_count < search->candidate_capacity)
        search->candidates[search->candidate_count++] = title_index;
    if (position >= skip && *produced < capacity) {
        rows[*produced].title_index = title_index;
        ++*produced;
    }
    return (*produced == capacity && rows != NULL && !store) ?
           WHDF_CAT_CANCELLED : WHDF_CAT_OK;
}

static WHDF_CatalogueCode scan_exhaustive(WHDF_SearchSession *search,
                                          unsigned long skip,
                                          WHDF_SearchRow *rows,
                                          size_t capacity, int complete,
                                          size_t *produced,
                                          unsigned long *matched,
                                          int store)
{
    unsigned long i, title_count =
        whdf_catalogue_title_count(search->catalogue);
    unsigned long alias_index = 0, alias_count =
        whdf_catalogue_alias_count(search->catalogue);
    WHDF_AliasView alias;
    WHDF_TitleView title;
    int have_alias = 0, is_match;
    WHDF_CatalogueCode code;
    for (i = 0; i < title_count; ++i) {
        if ((i & 63UL) == 63UL && search_cancelled(search))
            return WHDF_CAT_CANCELLED;
        code = whdf_catalogue_title(search->catalogue, i, &title);
        if (code != WHDF_CAT_OK)
            return code;
        while (alias_index < alias_count &&
               (!have_alias || alias.title_index < i)) {
            code = whdf_catalogue_alias(search->catalogue, alias_index++,
                                        &alias);
            if (code != WHDF_CAT_OK)
                return code;
            have_alias = 1;
        }
        is_match = search->query_length == 0 ||
                   text_matches(search, title.key,
                                (size_t)title.key_length);
        if (!is_match && have_alias && alias.title_index == i)
            is_match = text_matches(search, alias.text, alias.length);
        if (is_match) {
            code = emit_match(search, i, skip, rows, capacity, produced,
                              matched, store);
            if (!complete && code == WHDF_CAT_CANCELLED)
                return WHDF_CAT_OK;
        }
    }
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode scan_accelerated(WHDF_SearchSession *search,
                                           unsigned long skip,
                                           WHDF_SearchRow *rows,
                                           size_t capacity, int complete,
                                           size_t *produced,
                                           unsigned long *matched,
                                           int store)
{
    WHDF_SearchSource source;
    WHDF_CatalogueCode code;
    unsigned long current, iterations = 0;
    memset(&source, 0, sizeof(source));
    code = raw_range(search, &source);
    if (code != WHDF_CAT_OK)
        return code;
    source.raw_current = next_raw(search, &source);
    source.exception_current = next_exception(search, &source);
    source.alias_current = next_alias(search, &source);
    for (;;) {
        current = minimum_index(source.raw_current,
                                source.exception_current,
                                source.alias_current);
        if (current == ULONG_MAX)
            break;
        if ((++iterations & 63UL) == 0 && search_cancelled(search))
            return WHDF_CAT_CANCELLED;
        code = emit_match(search, current, skip, rows, capacity, produced,
                          matched, store);
        if (!complete && code == WHDF_CAT_CANCELLED)
            return WHDF_CAT_OK;
        if (source.raw_current == current)
            source.raw_current = next_raw(search, &source);
        if (source.exception_current == current)
            source.exception_current = next_exception(search, &source);
        if (source.alias_current == current)
            source.alias_current = next_alias(search, &source);
    }
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode scan(WHDF_SearchSession *search,
                               unsigned long skip, WHDF_SearchRow *rows,
                               size_t capacity, int complete,
                               size_t *produced, unsigned long *matched,
                               int store)
{
    if (search->accelerated && search->mode != WHDF_SEARCH_CONTAINS)
        return scan_accelerated(search, skip, rows, capacity, complete,
                                produced, matched, store);
    return scan_exhaustive(search, skip, rows, capacity, complete,
                           produced, matched, store);
}

static void invalidate_query(WHDF_SearchSession *search)
{
    search->query_valid = 0;
    search->total = 0;
    search->candidate_count = 0;
    if (++search->generation == 0)
        ++search->generation;
}

static int can_narrow(const WHDF_SearchSession *search,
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

WHDF_CatalogueCode whdf_search_query(WHDF_SearchSession *search,
                                     WHDF_SearchMode mode,
                                     const unsigned char *text, size_t length,
                                     unsigned long *total)
{
    size_t normalised, produced = 0, old_count = 0, i;
    unsigned long matched = 0;
    int blank, narrow = 0;
    WHDF_CatalogueCode code = WHDF_CAT_OK;
    if (!search || !total || (!text && length != 0) ||
        mode > WHDF_SEARCH_EXACT || length > WHDF_SEARCH_TEXT_CAP)
        return WHDF_CAT_ARGUMENT;
    *total = 0;
    normalised = normalise(text, length, search->next_query, &blank);
    if (normalised == (size_t)-1 || (!blank && normalised == 0))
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
            if ((i & 63UL) == 63UL && search_cancelled(search)) {
                invalidate_query(search);
                return WHDF_CAT_CANCELLED;
            }
            if (group_matches(search, index))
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

WHDF_CatalogueCode whdf_search_continue_first(
    WHDF_SearchSession *search, WHDF_SearchContinuation *continuation)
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

static unsigned long continuation_guard(const WHDF_SearchSession *search,
                                        unsigned long next_index)
{
    return search->generation ^
           (search->total * 0x01000193UL) ^
           (next_index * 0x27d4eb2dUL) ^
           0x51ed270bUL;
}

WHDF_CatalogueCode whdf_search_page(WHDF_SearchSession *search,
                                     WHDF_SearchContinuation *continuation,
                                     WHDF_SearchRow *rows, size_t capacity,
                                     size_t *count)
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
    if (capacity == 0 ||
        continuation->next_index == search->total)
        return WHDF_CAT_OK;
    available = capacity;
    if (search->total - continuation->next_index < available)
        available = (size_t)(search->total -
                             continuation->next_index);
    if (search->candidates && search->candidate_count == search->total) {
        for (produced = 0; produced < available; ++produced)
            rows[produced].title_index =
                search->candidates[
                    (size_t)(continuation->next_index) + produced];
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
    continuation->guard = continuation_guard(search, continuation->next_index);
    *count = produced;
    return WHDF_CAT_OK;
}
