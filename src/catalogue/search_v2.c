/*
 * Resident format-v2 title search. AUTO narrows raw spellings through the
 * prefix directory and merges the format's sparse exception table; exhaustive
 * scanning remains the correctness oracle and fallback. All query and paging
 * paths are allocation-free and use no file I/O.
 */
#include "search_v2.h"
#include "memory.h"
#include "title_span.h"
#ifndef WHDF_SEARCH_TRIAL
#define WHDF_SEARCH_TRIAL 2
#endif
/* Only the paired diagnostic changes strategy between calls. */
#ifndef MATCH_TRIAL
#define MATCH_TRIAL WHDF_SEARCH_TRIAL
#endif
#include <limits.h>
#include <string.h>

struct WHDF_SearchV2Session {
    const WHDF_CatalogueV2 *catalogue;
    WHDF_CatalogueControl control;
    void *candidate_storage;
    struct TitleIndex *index;
    unsigned long candidate_count, candidate_capacity;
    size_t candidate_bytes;
    unsigned char query[WHDF_SEARCH_TEXT_CAP];
    unsigned char next_query[WHDF_SEARCH_TEXT_CAP];
    int filter_prefix[WHDF_SEARCH_TEXT_CAP];
    size_t query_length;
    unsigned long total, generation;
    /* One successful forward page hint. Tokens remain independently usable. */
    unsigned long resume_rank, resume_title;
    /* The saved key is always a prefix of this session's current query. */
    size_t parent_length;
    unsigned long parent_count, parent_start;
    WHDF_SearchMode mode;
    int query_valid, accelerated, candidate_type;
    WHDF_SearchV2StorageInfo storage;
};

enum {
    CANDIDATES_NONE = 0,
    CANDIDATES_LONGS,
    CANDIDATES_SHORTS,
    CANDIDATES_BITMAP
};

typedef struct WHDF_SearchV2Source {
    unsigned long raw_position, raw_end, exception_position, exception_count;
    unsigned long raw_current, exception_current;
    unsigned long steps, floor;
    const unsigned char *raw_row;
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

/* Prefix and exact verification share a bounded loop. A long run of
 * ignored separators must not delay cancellation until the next title. */
static int text_prefix(const WHDF_SearchV2Session *search,
                       const unsigned char *text, size_t length)
{
    size_t used = 0;
    while (length) {
        size_t i, chunk = length > 1024 ? 1024 : length;
        for (i = 0; i < chunk; ++i) {
            unsigned int value = text[i];
            if (ignored_byte(value))
                continue;
            if (used == search->query_length)
                return 0;
            if (folded_byte(value) != search->query[used++])
                return 0;
            if (used == search->query_length &&
                search->mode == WHDF_SEARCH_STARTS_WITH)
                return 1;
        }
        text += chunk;
        length -= chunk;
        if (length && search_cancelled(search))
            return -1;
    }
    return used == search->query_length;
}

/* Return -1 on cancellation within a large spelling. Keep KMP state
 * across chunks, including a separator run spanning a boundary. */
static int text_contains(const WHDF_SearchV2Session *search,
                         const unsigned char *text, size_t length,
                         const unsigned char *query, size_t query_length,
                         const int filter[WHDF_SEARCH_TEXT_CAP])
{
    size_t i, matched = 0;
    if (!query_length)
        return 1;
    while (length) {
        size_t chunk = length > 1024 ? 1024 : length;
        for (i = 0; i < chunk; ++i) {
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
        text += chunk;
        length -= chunk;
        if (length && search_cancelled(search))
            return -1;
    }
    return 0;
}

static int text_matches(const WHDF_SearchV2Session *search,
                        const unsigned char *text, size_t length)
{
    if (!search->query_length)
        return 1;
    if (search->mode != WHDF_SEARCH_CONTAINS)
        return text_prefix(search, text, length);
    return text_contains(search, text, length, search->query,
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
    int hit = text_matches(search, title->raw, title->raw_length);
    if (!hit && title->display_kind == 3)
        hit = text_matches(search, title->display_payload,
                           title->display_payload_length);
    return hit;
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

/* Resolve prefix boundaries without reconstructing full title views. */
static unsigned long title_index_for_offset(
    const WHDF_SearchV2Session *search, unsigned long byte_offset)
{
    unsigned long lo = 0, hi = whdf_catalogue_v2_title_count(search->catalogue);
    while (lo < hi) {
        unsigned long mid = lo + (hi - lo) / 2;
        if (whdf_v2_title_offset(search->catalogue, mid) < byte_offset)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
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
    source->raw_position = title_index_for_offset(search, first_byte);
    source->raw_end = title_index_for_offset(search, past_byte);
    if (source->raw_position < source->floor) {
        source->raw_position = source->floor;
        first_byte = whdf_v2_title_offset(search->catalogue, source->floor);
    }
    if (source->raw_position < source->raw_end) {
        unsigned long length;
        int plain;
        const unsigned char *titles =
            whdf_v2_title_span(search->catalogue, &length, &plain);
        if (first_byte >= past_byte || past_byte > length)
            return WHDF_CAT_FORMAT;
        source->raw_row = titles + first_byte;
    }
    return WHDF_CAT_OK;
}

/* The reader validated all lengths, padding and title offsets at open.
 * Keep the sequential pointer in lockstep with the bounded ordinal range. */
static unsigned long next_raw(const WHDF_SearchV2Session *search,
                              WHDF_SearchV2Source *source)
{
    while (source->raw_position < source->raw_end) {
        unsigned long index = source->raw_position++;
        const unsigned char *row = source->raw_row;
        unsigned long raw, payload;
        int hit;
        if ((++source->steps & 63UL) == 0 &&
            search_cancelled(search)) {
            source->error = WHDF_CAT_CANCELLED;
            return ULONG_MAX;
        }
        if (!search->query_length)
            return index;
        raw = ((unsigned long)row[4] << 8) | row[5];
        payload = ((unsigned long)row[10] << 8) | row[11];
        source->raw_row += (13UL + raw + payload) & ~1UL;
        hit = text_matches(search, row + 12, raw);
        if (hit < 0) {
            source->error = WHDF_CAT_CANCELLED;
            return ULONG_MAX;
        }
        if (hit)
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
        if (exception.title_index < source->floor ||
            !exception_prefix_matches(search, &exception))
            continue;
        if (title_view(search, exception.title_index, &title) !=
                WHDF_CAT_OK) {
            source->error = WHDF_CAT_FORMAT;
            return ULONG_MAX;
        }
        {
            int hit = 0;
            if (exception.kind == 1)
                hit = text_matches(search, title.raw, title.raw_length);
            else if (exception.kind == 2 && title.display_kind == 3)
                hit = text_matches(search, title.display_payload,
                                   title.display_payload_length);
            if (hit < 0) {
                source->error = WHDF_CAT_CANCELLED;
                return ULONG_MAX;
            }
            if (hit)
                return exception.title_index;
        }
    }
    return ULONG_MAX;
}

static void clear_candidates(WHDF_SearchV2Session *search)
{
    if (search->candidate_type == CANDIDATES_BITMAP)
        memset(search->candidate_storage, 0, search->candidate_bytes);
    search->candidate_count = 0;
}

static unsigned long candidate_at(const WHDF_SearchV2Session *search,
                                  unsigned long position)
{
    if (search->candidate_type == CANDIDATES_SHORTS) {
        const unsigned short *values =
            (const unsigned short *)search->candidate_storage;
        return (unsigned long)values[position];
    }
    return ((const unsigned long *)search->candidate_storage)[position];
}

static int checked_title_bytes(unsigned long title_count, size_t width,
                               size_t *out)
{
    size_t count = (size_t)title_count;
    if ((unsigned long)count != title_count ||
        count > (size_t)-1 / width)
        return 0;
    *out = count * width;
    return 1;
}

static int checked_bitmap_bytes(unsigned long title_count, size_t *out)
{
    size_t count = (size_t)title_count;
    if ((unsigned long)count != title_count || count > (size_t)-1 - 7U)
        return 0;
    *out = (count + 7U) / 8U;
    return 1;
}

/* List elements are either page ordinals or packed u16 values. */
static void list_put(WHDF_SearchV2Session *search, unsigned long slot,
                     unsigned long value)
{
    if (search->candidate_type == CANDIDATES_SHORTS)
        ((unsigned short *)search->candidate_storage)[slot] =
            (unsigned short)value;
    else
        ((unsigned long *)search->candidate_storage)[slot] = value;
}

static void store_candidate(WHDF_SearchV2Session *search,
                            unsigned long title_index)
{
    if (!search->candidate_storage)
        return;
    if (search->candidate_type == CANDIDATES_BITMAP) {
        unsigned char *bits =
            (unsigned char *)search->candidate_storage;
        bits[title_index >> 3] |=
            (unsigned char)(1U << (title_index & 7UL));
        ++search->candidate_count;
        return;
    }
    if (search->candidate_count >= search->candidate_capacity)
        return;
    list_put(search, search->candidate_count, title_index);
    ++search->candidate_count;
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
    if (store)
        store_candidate(search, title_index);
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
        {
            int hit = title_matches(search, &title);
            if (hit < 0)
                return WHDF_CAT_CANCELLED;
            if (!hit)
                continue;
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

/* Fold ASCII letters only. High bytes and punctuation index themselves. */
static const unsigned char ascii_fold[256] = {
      0,   1,   2,   3,   4,   5,   6,   7,   8,   9,  10,  11,  12,  13,  14,  15,
     16,  17,  18,  19,  20,  21,  22,  23,  24,  25,  26,  27,  28,  29,  30,  31,
     32,  33,  34,  35,  36,  37,  38,  39,  40,  41,  42,  43,  44,  45,  46,  47,
     48,  49,  50,  51,  52,  53,  54,  55,  56,  57,  58,  59,  60,  61,  62,  63,
     64,  65,  66,  67,  68,  69,  70,  71,  72,  73,  74,  75,  76,  77,  78,  79,
     80,  81,  82,  83,  84,  85,  86,  87,  88,  89,  90,  91,  92,  93,  94,  95,
     96,  65,  66,  67,  68,  69,  70,  71,  72,  73,  74,  75,  76,  77,  78,  79,
     80,  81,  82,  83,  84,  85,  86,  87,  88,  89,  90, 123, 124, 125, 126, 127,
    128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143,
    144, 145, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 159,
    160, 161, 162, 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174, 175,
    176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186, 187, 188, 189, 190, 191,
    192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 207,
    208, 209, 210, 211, 212, 213, 214, 215, 216, 217, 218, 219, 220, 221, 222, 223,
    224, 225, 226, 227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 239,
    240, 241, 242, 243, 244, 245, 246, 247, 248, 249, 250, 251, 252, 253, 254, 255,
};

#if WHDF_SEARCH_TRIAL == 3
extern int whdf_contains68k(const unsigned char *, unsigned long,
                            const unsigned char *, unsigned long,
                            const unsigned char *, const unsigned char *);
#endif

/* Bound verification work on repeated substrings. Longer needles and
 * giant records use linear streaming KMP instead. Trials 4 and 5 isolate
 * direct and Horspool scans for the short-query crossover. */
static int contiguous_hit(const unsigned char *text, unsigned long length,
                          const unsigned char *query, size_t n,
                          const unsigned char *shift)
{
    const unsigned char *last;
    if (length < n)
        return 0;
#if WHDF_SEARCH_TRIAL == 3
    if (MATCH_TRIAL == 3)
        return whdf_contains68k(text, length, query, n, ascii_fold, shift);
#endif
    last = text + (length - n);
    if (!shift) {
        do {
            if (ascii_fold[*text] == query[0] &&
                (n == 1 || ascii_fold[text[1]] == query[1]) &&
                (n == 3 ? ascii_fold[text[2]] == query[2] : 1))
                return 1;
        } while (++text <= last);
    } else {
        unsigned int tail = query[n - 1];
        do {
            unsigned int c = ascii_fold[text[n - 1]];
            if (c == tail) {
                size_t i = 0;
                while (i < n - 1 && ascii_fold[text[i]] == query[i])
                    ++i;
                if (i == n - 1)
                    return 1;
            }
            /* At most n, so even the final step stays within one-past. */
            text += shift[c];
        } while (text <= last);
    }
    return 0;
}

/* Prepare the same bounded matcher for a full scan or index survivors. */
static const unsigned char *prepare_shifts(const WHDF_SearchV2Session *s,
                                           unsigned char shifts[256])
{
    size_t n = s->query_length, i;
    if (n < (MATCH_TRIAL == 4 ? 4 : MATCH_TRIAL == 5 ? 2 : 3))
        return NULL;
    memset(shifts, (int)n, 256);
    for (i = 1; i < n; ++i)
        shifts[s->query[i - 1]] = (unsigned char)(n - i);
    return shifts;
}

/* Walk validated records in ordinal order without decoding variant data. */
static WHDF_CatalogueCode scan_titles(
    WHDF_SearchV2Session *search, unsigned long skip,
    WHDF_SearchRow *rows, size_t capacity, int complete,
    size_t *produced, unsigned long *matched, int store)
{
    unsigned long index, count =
        whdf_catalogue_v2_title_count(search->catalogue);
    unsigned long left;
    unsigned char shifts[256];
    const unsigned char *shift = NULL;
    size_t n = search->query_length;
    int plain;
    const unsigned char *row =
        whdf_v2_title_span(search->catalogue, &left, &plain);
    plain = plain && MATCH_TRIAL >= 2 && n && n <= 32;
    if (plain)
        shift = prepare_shifts(search, shifts);
    index = 0;
    if (!store && skip && skip == search->resume_rank) {
        unsigned long offset;
        index = search->resume_title;
        offset = whdf_v2_title_offset(search->catalogue, index);
        if (offset > left)
            return WHDF_CAT_FORMAT;
        row += offset;
        left -= offset;
        *matched = skip;
        if ((index & 63UL) && search_cancelled(search))
            return WHDF_CAT_CANCELLED;
    }
    for (; index < count; ++index) {
        unsigned long raw, payload, stride;
        int hit;
        WHDF_CatalogueCode code;
        if ((index & 63UL) == 0 && search_cancelled(search))
            return WHDF_CAT_CANCELLED;
        if (left < 12)
            return WHDF_CAT_FORMAT;
        raw = ((unsigned long)row[4] << 8) | row[5];
        payload = ((unsigned long)row[10] << 8) | row[11];
        /* Two u16 lengths plus header and possible pad fit in u32. */
        stride = (13UL + raw + payload) & ~1UL;
        if (!raw || stride > left)
            return WHDF_CAT_FORMAT;
        if (plain && raw <= 1024)
            hit = contiguous_hit(row + 12, raw, search->query, n, shift);
        else
            hit = text_matches(search, row + 12, raw);
        if (!hit && row[8] == 3)
            hit = text_matches(search, row + 12 + raw, payload);
        if (hit < 0)
            return WHDF_CAT_CANCELLED;
        if (hit) {
            code = emit_match(search, index, skip, rows, capacity,
                              produced, matched, store);
            if (!complete && code == WHDF_CAT_CANCELLED)
                return WHDF_CAT_OK;
            if (code != WHDF_CAT_OK)
                return code;
        }
        row += stride;
        left -= stride;
    }
    /* Section padding to four bytes was zero-checked at open. */
    return left != 0 && left != 2 ? WHDF_CAT_FORMAT : WHDF_CAT_OK;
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
    /* Rebuild both streams above the last emitted ordinal. An exception
     * matching both spellings must never appear again after a page break. */
    if (!store && skip && skip == search->resume_rank) {
        source.floor = search->resume_title;
        *matched = skip;
    }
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

/* The standalone diagnostics also compile this translation unit. */
static int candidate_hit(const WHDF_SearchV2Session *search,
                         const unsigned char *titles, unsigned long index);
#include "contains_index.h"
#include "index_file.h"

static WHDF_CatalogueCode scan(
    WHDF_SearchV2Session *search, unsigned long skip,
    WHDF_SearchRow *rows, size_t capacity, int complete,
    size_t *produced, unsigned long *matched, int store)
{
    if (search->accelerated && search->mode != WHDF_SEARCH_CONTAINS)
        return scan_accelerated(search, skip, rows, capacity, complete,
                                produced, matched, store);
    if (search->index && (search->index->kind != WHDF_INDEX_PAIRS ||
                          search->query_length > 1))
        return scan_index(search, skip, rows, capacity, produced, matched, store);
    if (MATCH_TRIAL && search->accelerated)
        return scan_titles(search, skip, rows, capacity, complete,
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
    search->resume_rank = search->resume_title = 0;
    search->query_valid = 0;
    search->total = 0;
    clear_candidates(search);
    search->parent_length = 0;
    if (++search->generation == 0)
        ++search->generation;
}

static void preserve_candidates_while_invalidating(
    WHDF_SearchV2Session *search)
{
    search->resume_rank = search->resume_title = 0;
    search->query_valid = 0;
    search->total = 0;
    if (++search->generation == 0)
        ++search->generation;
}

static WHDF_SearchV2StorageStrategy auto_storage(
    unsigned long title_count, size_t ceiling, size_t short_bytes,
    size_t bitmap_bytes, size_t *capacity, size_t *payload)
{
    if (!ceiling || !title_count)
        return WHDF_SEARCH_V2_STORAGE_DISABLED;
    if (sizeof(unsigned short) == 2 && title_count <= 65536UL &&
        ceiling >= short_bytes) {
        *capacity = (size_t)title_count;
        *payload = short_bytes;
        return WHDF_SEARCH_V2_STORAGE_PACKED;
    }
    if (ceiling >= bitmap_bytes) {
        *capacity = (size_t)title_count;
        *payload = bitmap_bytes;
        return WHDF_SEARCH_V2_STORAGE_BITMAP;
    }
    *capacity = ceiling / sizeof(unsigned long);
    if (*capacity > (size_t)title_count)
        *capacity = (size_t)title_count;
    *payload = *capacity * sizeof(unsigned long);
    return *capacity ? WHDF_SEARCH_V2_STORAGE_PAGE :
                       WHDF_SEARCH_V2_STORAGE_DISABLED;
}

static int page_storage(unsigned long title_count, size_t ceiling,
                        size_t *capacity, size_t *payload)
{
    *capacity = ceiling / sizeof(unsigned long);
    if (*capacity > 20U)
        *capacity = 20U;
    if (*capacity > (size_t)title_count)
        *capacity = (size_t)title_count;
    *payload = *capacity * sizeof(unsigned long);
    return *capacity != 0;
}

static WHDF_SearchV2StorageFallback select_storage(
    unsigned long title_count,
    const WHDF_SearchV2StoragePolicy *policy,
    WHDF_SearchV2StorageStrategy *selected,
    size_t *capacity, size_t *payload)
{
    size_t short_bytes = 0, bitmap_bytes = 0;
    WHDF_SearchV2StorageFallback fallback =
        WHDF_SEARCH_V2_STORAGE_FALLBACK_NONE;
    *capacity = *payload = 0;
    if (!title_count || policy->strategy ==
                         WHDF_SEARCH_V2_STORAGE_DISABLED) {
        *selected = WHDF_SEARCH_V2_STORAGE_DISABLED;
        return policy->optional_byte_ceiling ?
               fallback : WHDF_SEARCH_V2_STORAGE_FALLBACK_ZERO_BUDGET;
    }
    if (!checked_title_bytes(
            title_count, sizeof(unsigned short), &short_bytes) ||
        !checked_bitmap_bytes(title_count, &bitmap_bytes)) {
        *selected = WHDF_SEARCH_V2_STORAGE_DISABLED;
        return WHDF_SEARCH_V2_STORAGE_FALLBACK_UNREPRESENTABLE;
    }
    if (!policy->optional_byte_ceiling) {
        *selected = WHDF_SEARCH_V2_STORAGE_DISABLED;
        return WHDF_SEARCH_V2_STORAGE_FALLBACK_ZERO_BUDGET;
    }
    switch (policy->strategy) {
    case WHDF_SEARCH_V2_STORAGE_AUTO:
        *selected = auto_storage(title_count,
                                 policy->optional_byte_ceiling,
                                 short_bytes, bitmap_bytes,
                                 capacity, payload);
        return *selected == WHDF_SEARCH_V2_STORAGE_DISABLED ?
               WHDF_SEARCH_V2_STORAGE_FALLBACK_INSUFFICIENT_BUDGET : fallback;
    case WHDF_SEARCH_V2_STORAGE_PAGE:
        *selected = WHDF_SEARCH_V2_STORAGE_PAGE;
        if (!page_storage(title_count, policy->optional_byte_ceiling,
                          capacity, payload))
            *selected = WHDF_SEARCH_V2_STORAGE_DISABLED;
        return *payload < 20U * sizeof(unsigned long) &&
               *capacity < (size_t)title_count ?
               WHDF_SEARCH_V2_STORAGE_FALLBACK_INSUFFICIENT_BUDGET :
               fallback;
    case WHDF_SEARCH_V2_STORAGE_PACKED:
        if (sizeof(unsigned short) == 2 && title_count <= 65536UL &&
            policy->optional_byte_ceiling >= short_bytes) {
            *selected = WHDF_SEARCH_V2_STORAGE_PACKED;
            *capacity = (size_t)title_count;
            *payload = short_bytes;
            return fallback;
        }
        fallback = sizeof(unsigned short) != 2 || title_count > 65536UL ?
            WHDF_SEARCH_V2_STORAGE_FALLBACK_UNREPRESENTABLE :
            WHDF_SEARCH_V2_STORAGE_FALLBACK_INSUFFICIENT_BUDGET;
        if (page_storage(title_count, policy->optional_byte_ceiling,
                         capacity, payload))
            *selected = WHDF_SEARCH_V2_STORAGE_PAGE;
        else
            *selected = WHDF_SEARCH_V2_STORAGE_DISABLED;
        return fallback;
    case WHDF_SEARCH_V2_STORAGE_BITMAP:
        if (policy->optional_byte_ceiling >= bitmap_bytes) {
            *selected = WHDF_SEARCH_V2_STORAGE_BITMAP;
            *capacity = (size_t)title_count;
            *payload = bitmap_bytes;
            return fallback;
        }
        if (page_storage(title_count, policy->optional_byte_ceiling,
                         capacity, payload))
            *selected = WHDF_SEARCH_V2_STORAGE_PAGE;
        else
            *selected = WHDF_SEARCH_V2_STORAGE_DISABLED;
        return WHDF_SEARCH_V2_STORAGE_FALLBACK_INSUFFICIENT_BUDGET;
    default:
        *selected = WHDF_SEARCH_V2_STORAGE_DISABLED;
        return WHDF_SEARCH_V2_STORAGE_FALLBACK_UNREPRESENTABLE;
    }
}

WHDF_CatalogueCode whdf_search_v2_open_policy(
    const WHDF_CatalogueV2 *catalogue, const WHDF_SearchOptions *options,
    const WHDF_SearchV2StoragePolicy *policy,
    WHDF_SearchV2StorageInfo *storage_info, WHDF_SearchV2Session **out)
{
    WHDF_SearchV2Session *search;
    unsigned long title_count;
    size_t capacity = 0, payload = 0;
    WHDF_SearchV2StorageFallback fallback;
    WHDF_SearchV2StorageStrategy selected =
        WHDF_SEARCH_V2_STORAGE_DISABLED;
    if (!out)
        return WHDF_CAT_ARGUMENT;
    *out = NULL;
    if (!catalogue || !policy ||
        (unsigned int)policy->strategy > WHDF_SEARCH_V2_STORAGE_BITMAP ||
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
    fallback = select_storage(title_count, policy, &selected,
                              &capacity, &payload);
    search->storage.requested = policy->strategy;
    search->storage.selected = selected;
    search->storage.fallback = fallback;
    search->storage.optional_byte_ceiling = policy->optional_byte_ceiling;
    search->candidate_capacity = (unsigned long)capacity;
    search->candidate_bytes = payload;
    if (selected == WHDF_SEARCH_V2_STORAGE_PACKED)
        search->candidate_type = CANDIDATES_SHORTS;
    else if (selected == WHDF_SEARCH_V2_STORAGE_BITMAP)
        search->candidate_type = CANDIDATES_BITMAP;
    else if (selected == WHDF_SEARCH_V2_STORAGE_PAGE)
        search->candidate_type = CANDIDATES_LONGS;
    else
        search->candidate_type = CANDIDATES_NONE;
    if (payload) {
        search->candidate_storage = whdf_malloc(payload);
        if (!search->candidate_storage) {
            search->storage.selected = WHDF_SEARCH_V2_STORAGE_DISABLED;
            search->storage.fallback =
                WHDF_SEARCH_V2_STORAGE_FALLBACK_ALLOCATION;
            search->storage.capacity = search->storage.payload = 0;
            search->candidate_type = CANDIDATES_NONE;
            search->candidate_capacity = 0;
            search->candidate_bytes = 0;
        } else {
            search->storage.capacity = capacity;
            search->storage.payload = payload;
        }
    }
    search->generation = 1;
    if (storage_info)
        *storage_info = search->storage;
    *out = search;
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_search_v2_open(
    const WHDF_CatalogueV2 *catalogue, const WHDF_SearchOptions *options,
    WHDF_SearchV2Session **out)
{
    WHDF_SearchV2StoragePolicy policy;
    policy.strategy = WHDF_SEARCH_V2_STORAGE_AUTO;
    policy.optional_byte_ceiling = options ? options->cache_budget : 0;
    return whdf_search_v2_open_policy(
        catalogue, options, &policy, NULL, out);
}

WHDF_CatalogueCode whdf_search_v2_storage_info(
    const WHDF_SearchV2Session *search, WHDF_SearchV2StorageInfo *out)
{
    if (!search || !out)
        return WHDF_CAT_ARGUMENT;
    *out = search->storage;
    return WHDF_CAT_OK;
}

void whdf_search_v2_close(WHDF_SearchV2Session **search)
{
    if (search && *search) {
        WHDF_SearchV2Session *value = *search;
        *search = NULL;
        free_index(value->index);
        whdf_free(value->candidate_storage);
        whdf_free(value);
    }
}

/* Only filter complete sets. A one-byte Starts query can span many
 * prefix groups, while its extension needs at most one. For Contains,
 * prefer contiguous traversal over large numbers of random KMP probes. */
static int can_narrow(const WHDF_SearchV2Session *search,
                      size_t next_length, WHDF_SearchMode mode)
{
    if (!search->accelerated || !search->query_valid ||
        !search->query_length ||
        mode != search->mode || mode == WHDF_SEARCH_EXACT ||
        search->candidate_count != search->total ||
        next_length <= search->query_length ||
        memcmp(search->query, search->next_query, search->query_length))
        return 0;
    /* Even with storage disabled, zero matches form a complete set.
     * A longer prefix or substring cannot introduce the first match. */
    if (!search->total)
        return 1;
    if (mode == WHDF_SEARCH_STARTS_WITH)
        return search->query_length >= 2;
    if (next_length == 2 && search->index &&
        (search->index->kind == WHDF_INDEX_PAIRS ||
         search->index->kind == WHDF_INDEX_BOTH))
        return 0;
    return search->total <= whdf_catalogue_v2_title_count(search->catalogue) / 8;
}

/* Grow history backwards into spare list slots. The active set remains
 * at the front. Leave room to restore the entire new parent there. Older
 * count and prefix length occupy two slots between adjacent snapshots.
 * Packed capacity is at most 65536, so a saved half fits in a u16. */
static void remember_parent(WHDF_SearchV2Session *search)
{
    unsigned long end = search->candidate_capacity;
    unsigned long count = search->candidate_count;
    unsigned char *storage = (unsigned char *)search->candidate_storage;
    size_t width;
    if (!count || search->candidate_type == CANDIDATES_BITMAP)
        return;
    if (search->parent_length) {
        /* Equal-size subsets contain exactly the same ordinals. */
        if (count == search->parent_count || search->parent_start < 2)
            return;
        end = search->parent_start - 2;
    }
    if (count > end / 2)
        return;
    if (search->parent_length) {
        list_put(search, end, search->parent_length);
        list_put(search, end + 1, search->parent_count);
    }
    width = search->candidate_type == CANDIDATES_SHORTS ?
            sizeof(unsigned short) : sizeof(unsigned long);
    search->parent_start = end - count;
    search->parent_count = count;
    search->parent_length = search->query_length;
    memcpy(storage + (size_t)search->parent_start * width, storage,
           (size_t)count * width);
}

/* Every saved key is a prefix of the still-current query. Walk back to
 * the nearest common ancestor before replacing those query bytes. */
static int find_parent(WHDF_SearchV2Session *search, size_t length)
{
    while (search->parent_length) {
        unsigned long end = search->parent_start + search->parent_count;
        if (search->parent_length <= length &&
            !memcmp(search->query, search->next_query, search->parent_length))
            return 1;
        if (end == search->candidate_capacity)
            break;
        search->parent_length = (size_t)candidate_at(search, end);
        search->parent_count = candidate_at(search, end + 1);
        search->parent_start = end + 2;
    }
    return 0;
}

/* Recheck both spellings at the original ordinal. Only the reader owns
 * records, whose bounds and offsets were established during validation. */
static int candidate_hit(const WHDF_SearchV2Session *search,
                         const unsigned char *titles, unsigned long index)
{
    const unsigned char *row =
        titles + whdf_v2_title_offset(search->catalogue, index);
    unsigned long raw = ((unsigned long)row[4] << 8) | row[5];
    int hit = text_matches(search, row + 12, raw);
    if (!hit && row[8] == 3) {
        unsigned long payload = ((unsigned long)row[10] << 8) | row[11];
        hit = text_matches(search, row + 12 + raw, payload);
    }
    return hit;
}

/* Compact a complete list or remove bitmap bits in place. On cancellation
 * the caller discards the entire partial state, including saved history. */
static WHDF_CatalogueCode filter_candidates(WHDF_SearchV2Session *search,
                                             int from_parent)
{
    unsigned long i, length, start = 0, count = search->candidate_count;
    int plain;
    const unsigned char *titles =
        whdf_v2_title_span(search->catalogue, &length, &plain);
    unsigned char *bits = NULL;
    if (from_parent) {
        count = search->parent_count;
        start = search->parent_start;
    } else if (search->candidate_type == CANDIDATES_BITMAP) {
        bits = (unsigned char *)search->candidate_storage;
        count = whdf_catalogue_v2_title_count(search->catalogue);
    }
    search->candidate_count = 0;
    if (!count && search_cancelled(search))
        return WHDF_CAT_CANCELLED;
    for (i = 0; i < count; ++i) {
        unsigned long index;
        int hit;
        if (!(i & 63UL) && search_cancelled(search))
            return WHDF_CAT_CANCELLED;
        if (bits) {
            if (!(i & 7UL) && !bits[i >> 3]) {
                i += 7;
                continue;
            }
            if (!(bits[i >> 3] & (1U << (i & 7UL))))
                continue;
            index = i;
        } else {
            index = candidate_at(search, start + i);
        }
        hit = from_parent && search->query_length == search->parent_length ?
              1 : candidate_hit(search, titles, index);
        if (hit < 0)
            return WHDF_CAT_CANCELLED;
        if (bits) {
            if (hit)
                ++search->candidate_count;
            else
                bits[i >> 3] &= (unsigned char)~(1U << (i & 7UL));
        } else if (hit) {
            store_candidate(search, index);
        }
    }
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_search_v2_query(
    WHDF_SearchV2Session *search, WHDF_SearchMode mode,
    const unsigned char *text, size_t length, unsigned long *total)
{
    size_t normalised, produced = 0;
    unsigned long matched = 0;
    int blank, narrow, from_parent;
    WHDF_CatalogueCode code;
    if (!search || !total || (!text && length) ||
        mode > WHDF_SEARCH_EXACT || length > WHDF_SEARCH_TEXT_CAP)
        return WHDF_CAT_ARGUMENT;
    *total = 0;
    normalised = normalise(text, length, search->next_query, &blank);
    if (normalised == (size_t)-1 || (!blank && !normalised))
        return WHDF_CAT_ARGUMENT;
    /* Reissuing the same normalised query still replaces its tokens. */
    if (search->accelerated && search->query_valid && mode == search->mode &&
        normalised == search->query_length &&
        !memcmp(search->next_query, search->query, normalised)) {
        if (search_cancelled(search)) {
            invalidate_query(search);
            return WHDF_CAT_CANCELLED;
        }
        if (++search->generation == 0)
            ++search->generation;
        *total = search->total;
        return WHDF_CAT_OK;
    }
    narrow = can_narrow(search, normalised, mode);
    from_parent = !narrow && search->query_valid && mode == search->mode &&
                  find_parent(search, normalised);
    if (narrow || from_parent) {
        if (narrow)
            remember_parent(search);
        preserve_candidates_while_invalidating(search);
    } else {
        invalidate_query(search);
    }
    memcpy(search->query, search->next_query, normalised);
    search->query_length = normalised;
    search->mode = mode;
    prepare_filter_prefix(search);
    if (narrow || from_parent) {
        code = filter_candidates(search, from_parent);
        if (code != WHDF_CAT_OK) {
            invalidate_query(search);
            return code;
        }
        matched = search->candidate_count;
    } else if (search->query_length == 0) {
        if (search_cancelled(search)) {
            invalidate_query(search);
            return WHDF_CAT_CANCELLED;
        }
        matched = whdf_catalogue_v2_title_count(search->catalogue);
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

static WHDF_CatalogueCode page_blank(
    const WHDF_SearchV2Session *search,
    WHDF_SearchContinuation *continuation, WHDF_SearchRow *rows,
    size_t available, size_t *produced)
{
    size_t i;
    if (search_cancelled(search))
        return WHDF_CAT_CANCELLED;
    for (i = 0; i < available; ++i)
        rows[i].title_index =
            continuation->next_index + (unsigned long)i;
    *produced = available;
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode page_cached(
    const WHDF_SearchV2Session *search,
    WHDF_SearchContinuation *continuation, WHDF_SearchRow *rows,
    size_t available, size_t *produced)
{
    unsigned long index, position = 0;
    unsigned long end = whdf_catalogue_v2_title_count(search->catalogue);
    size_t filled = 0;
    if (search->candidate_type == CANDIDATES_LONGS ||
        search->candidate_type == CANDIDATES_SHORTS) {
        while (continuation->next_index + (unsigned long)filled <
                   search->candidate_count &&
               filled < available) {
            rows[filled].title_index =
                candidate_at(search, continuation->next_index +
                                     (unsigned long)filled);
            ++filled;
        }
        *produced = filled;
        return WHDF_CAT_OK;
    }
    if (search->candidate_type != CANDIDATES_BITMAP)
        return WHDF_CAT_OK;
    index = 0;
    if (continuation->next_index == search->resume_rank) {
        position = search->resume_rank;
        index = search->resume_title;
    }
    for (; index < end && filled < available; ++index) {
        const unsigned char *bits =
            (const unsigned char *)search->candidate_storage;
        if (((index & 63UL) == 0 || index == search->resume_title) &&
            search_cancelled(search))
            return WHDF_CAT_CANCELLED;
        if (!(index & 7UL) && !bits[index >> 3]) {
            index += 7;
            continue;
        }
        if (!(bits[index >> 3] &
              (unsigned char)(1U << (index & 7UL))))
            continue;
        if (position++ >= continuation->next_index) {
            rows[filled++].title_index = index;
        }
    }
    *produced = filled;
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_search_v2_page(
    WHDF_SearchV2Session *search,
    WHDF_SearchContinuation *continuation,
    WHDF_SearchRow *rows, size_t capacity, size_t *count)
{
    size_t produced = 0, available;
    unsigned long matched = 0;
    WHDF_CatalogueCode code;
    int scanned = 0;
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
    if (search->query_length == 0) {
        code = page_blank(search, continuation, rows, available, &produced);
        if (code != WHDF_CAT_OK)
            return code;
        continuation->next_index += (unsigned long)produced;
        continuation->guard =
            continuation_guard(search, continuation->next_index);
        *count = produced;
        return WHDF_CAT_OK;
    }
    if (search->candidate_storage &&
        (search->candidate_type == CANDIDATES_BITMAP ||
         continuation->next_index < search->candidate_count)) {
        code = page_cached(search, continuation, rows, available, &produced);
        if (code != WHDF_CAT_OK)
            return code;
        if (produced < available) {
            size_t more = 0;
            code = scan(search,
                        continuation->next_index + (unsigned long)produced,
                        rows + produced, available - produced, 0,
                        &more, &matched, 0);
            scanned = 1;
            if (code != WHDF_CAT_OK)
                return code;
            produced += more;
        }
    } else {
        code = scan(search, continuation->next_index, rows, available, 0,
                    &produced, &matched, 0);
        scanned = 1;
    }
    if (code != WHDF_CAT_OK)
        return code;
    if (scanned &&
        (matched < continuation->next_index + (unsigned long)produced ||
         matched > search->total))
        return WHDF_CAT_FORMAT;
    /* Publish only after successful recovery. A copied or restarted
     * continuation can miss this hint and safely replay from the start. */
    if (produced) {
        search->resume_rank = continuation->next_index + produced;
        search->resume_title = rows[produced - 1].title_index + 1;
    }
    continuation->next_index += (unsigned long)produced;
    continuation->guard =
        continuation_guard(search, continuation->next_index);
    *count = produced;
    return WHDF_CAT_OK;
}
