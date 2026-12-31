/*
 * Resident catalogue v2 loader. Ordinary open validates every core record but
 * intentionally does not calculate the whole-image CRC or compare source data.
 * Required sections are owned independently by the opaque catalogue object.
 */
#include "title_span.h"
#include "memory.h"
#if WHDF_CATALOGUE_OPEN_DIAG
#include "catalogue_open_diag.h"
#endif
#define WHDF_CATALOGUE_IO_SCOPE
#include "catalogue_io.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if WHDF_CATALOGUE_OPEN_DIAG
static const WHDF_CatalogueOpenObserver *v2_open_observer;
static void v2_diag_event(WHDF_CatalogueOpenPhase phase,
                          WHDF_CatalogueOpenCounter counter,
                          WHDF_CatalogueOpenEventKind kind,
                          unsigned int section, unsigned long amount)
{
    WHDF_CatalogueOpenEvent event;
    if (!v2_open_observer || !v2_open_observer->event)
        return;
    event.phase = phase;
    event.counter = counter;
    event.kind = kind;
    event.section = section;
    event.amount = amount;
    v2_open_observer->event(v2_open_observer->context, &event);
}
#define V2_DIAG_BEGIN(p, s) \
    v2_diag_event((p), WHDF_OPEN_ATTEMPTS, WHDF_OPEN_EVENT_BEGIN, (s), 0)
#define V2_DIAG_END(p, s) \
    v2_diag_event((p), WHDF_OPEN_ATTEMPTS, WHDF_OPEN_EVENT_END, (s), 0)
#define V2_DIAG_COUNT(p, c, s, n) \
    v2_diag_event((p), (c), WHDF_OPEN_EVENT_COUNT, (s), (n))
#else
#define V2_DIAG_BEGIN(p, s)
#define V2_DIAG_END(p, s)
#define V2_DIAG_COUNT(p, c, s, n)
#endif

#define V2_FIXED_HEADER 72UL
#define V2_DIRECTORY_ENTRY 12UL
#define V2_CORE_SECTION_COUNT 10U
#define V2_MISSING32 0xffffffffUL

typedef struct V2Entry {
    unsigned int id, flags;
    unsigned long offset, length;
} V2Entry;

struct WHDF_CatalogueV2 {
    WHDF_CatalogueV2Info info;
    unsigned char *section[V2_CORE_SECTION_COUNT];
    unsigned long length[V2_CORE_SECTION_COUNT];
    int plain_raw;
};

/* Only search borrows this validated range. No ownership transfer. */
const unsigned char *whdf_v2_title_span(const WHDF_CatalogueV2 *cat,
                                        unsigned long *bytes, int *plain)
{
    *bytes = cat->length[1];
    *plain = cat->plain_raw;
    return cat->section[1];
}

/* Use only after validation. The terminal ordinal maps past the section. */
unsigned long whdf_v2_title_offset(const WHDF_CatalogueV2 *cat,
                                   unsigned long index)
{
    return index < cat->info.title_count ?
        whdf_be32(cat->section[2] + index * 4UL) : cat->length[1];
}

static int v2_cancelled(const WHDF_CatalogueControl *control)
{
    return control && control->cancelled &&
           control->cancelled(control->context);
}

static WHDF_CatalogueCode v2_poll(const WHDF_CatalogueControl *control)
{
    return v2_cancelled(control) ? WHDF_CAT_CANCELLED : WHDF_CAT_OK;
}

static int v2_add32(unsigned long left, unsigned long right,
                    unsigned long *out)
{
    if (right > 0xffffffffUL - left)
        return 0;
    *out = left + right;
    return 1;
}

static int v2_multiply32(unsigned long left, unsigned long right,
                         unsigned long *out)
{
    if (left && right > 0xffffffffUL / left)
        return 0;
    *out = left * right;
    return 1;
}

static int v2_align4(unsigned long value, unsigned long *out)
{
    unsigned long sum;
    if (!v2_add32(value, 3, &sum))
        return 0;
    *out = sum & ~3UL;
    return 1;
}

static int v2_zero(const unsigned char *bytes, unsigned long length)
{
    unsigned long index;
    for (index = 0; index < length; ++index)
        if (bytes[index])
            return 0;
    return 1;
}

static WHDF_CatalogueCode v2_seek(FILE *file, unsigned long offset)
{
    if (offset > LONG_MAX || fseek(file, (long)offset, SEEK_SET) != 0)
        return WHDF_CAT_IO;
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode v2_read(FILE *file, unsigned char *bytes,
                                  size_t length)
{
    return fread(bytes, 1, length, file) == length ?
           WHDF_CAT_OK : WHDF_CAT_IO;
}

static int v2_entry_offset_compare(const void *left, const void *right)
{
    const V2Entry *a = (const V2Entry *)left;
    const V2Entry *b = (const V2Entry *)right;
    if (a->offset != b->offset)
        return a->offset < b->offset ? -1 : 1;
    if (a->id != b->id)
        return a->id < b->id ? -1 : 1;
    return 0;
}

static void v2_release(WHDF_CatalogueV2 *catalogue)
{
    unsigned int index;
    if (!catalogue)
        return;
    for (index = 0; index < V2_CORE_SECTION_COUNT; ++index) {
        whdf_free(catalogue->section[index]);
        catalogue->section[index] = NULL;
    }
    whdf_free(catalogue);
}

static unsigned int v2_fold(unsigned int value)
{
    return value >= 'a' && value <= 'z' ? value - ('a' - 'A') : value;
}

static unsigned int v2_raw_prefix(const unsigned char *raw, size_t length)
{
    unsigned int first = length ? v2_fold(raw[0]) : 0;
    unsigned int second = length > 1 ? v2_fold(raw[1]) : 0;
    return (first << 8) | second;
}

static unsigned int v2_search_prefix(const unsigned char *text, size_t length)
{
    unsigned int result = 0, found = 0;
    size_t index;
    for (index = 0; index < length && found < 2; ++index) {
        unsigned int value = text[index];
        if (value == ' ' || value == '-' || value == '\'')
            continue;
        value = v2_fold(value);
        if (!found)
            result = value << 8;
        else
            result |= value;
        ++found;
    }
    return result;
}

static int v2_normalise_equal(const unsigned char *left, size_t left_length,
                              const unsigned char *right, size_t right_length)
{
    size_t li = 0, ri = 0;
    while (li < left_length || ri < right_length) {
        while (li < left_length &&
               (left[li] == ' ' || left[li] == '-' || left[li] == '\''))
            ++li;
        while (ri < right_length &&
               (right[ri] == ' ' || right[ri] == '-' || right[ri] == '\''))
            ++ri;
        if ((li == left_length) != (ri == right_length))
            return 0;
        if (li == left_length)
            return 1;
        if (v2_fold(left[li]) != v2_fold(right[ri]))
            return 0;
        ++li;
        ++ri;
    }
    return 1;
}

static int v2_insert_only(const unsigned char *raw, size_t raw_length,
                          const unsigned char *display, size_t display_length)
{
    size_t source = 0, target = 0;
    while (target < display_length) {
        if (source < raw_length && display[target] == raw[source])
            ++source;
        else if (display[target] != ' ' || target > 255)
            return 0;
        ++target;
    }
    return source == raw_length;
}

static int v2_raw_compare(const unsigned char *left, size_t left_length,
                          const unsigned char *right, size_t right_length)
{
    size_t common = left_length < right_length ? left_length : right_length;
    size_t index;
    for (index = 0; index < common; ++index) {
        unsigned int a = v2_fold(left[index]), b = v2_fold(right[index]);
        if (a != b)
            return a < b ? -1 : 1;
    }
    if (left_length != right_length)
        return left_length < right_length ? -1 : 1;
    return memcmp(left, right, left_length);
}

static const unsigned char *v2_title_at(
    const unsigned char *titles, unsigned long length, unsigned long cursor,
    unsigned int *raw_length, unsigned int *payload_length,
    unsigned int *kind, unsigned long *first_variant,
    unsigned int *variant_count)
{
    const unsigned char *row;
    unsigned long raw_size;
    if (cursor > length || length - cursor < 12)
        return NULL;
    row = titles + cursor;
    *raw_length = whdf_be16(row + 4);
    *payload_length = whdf_be16(row + 10);
    *kind = row[8];
    *first_variant = whdf_be32(row);
    *variant_count = whdf_be16(row + 6);
    if (!v2_add32(12UL, *raw_length, &raw_size) ||
        !v2_add32(raw_size, *payload_length, &raw_size) ||
        raw_size > length - cursor)
        return NULL;
    return row;
}

static WHDF_CatalogueCode v2_validate_prefixes(const WHDF_CatalogueV2 *cat,
                                               const WHDF_CatalogueControl *control)
{
    const unsigned char *bytes = cat->section[0];
    unsigned long raw_keys, key_area, boundary_bytes, expected;
    unsigned long prefix = 0;
    unsigned int previous = 0;
    WHDF_CatalogueCode code;
    V2_DIAG_BEGIN(WHDF_OPEN_PREFIXES, WHDF_OPEN_NO_SECTION);
    if (cat->info.prefix_count == 0xffffffffUL ||
        !v2_multiply32(cat->info.prefix_count, 2, &raw_keys) ||
        !v2_align4(raw_keys, &key_area) ||
        !v2_multiply32(cat->info.prefix_count + 1UL, 4, &boundary_bytes) ||
        !v2_add32(key_area, boundary_bytes, &expected) ||
        expected != cat->length[0] || !v2_zero(bytes + raw_keys,
                                                 key_area - raw_keys))
        return WHDF_CAT_FORMAT;
    for (prefix = 0; prefix < cat->info.prefix_count; ++prefix) {
        unsigned int key = whdf_be16(bytes + prefix * 2UL);
        if (prefix && key <= previous)
            return WHDF_CAT_FORMAT;
        previous = key;
        if ((code = v2_poll(control)) != WHDF_CAT_OK)
            return code;
    }
    if (!cat->info.prefix_count) {
        return cat->info.title_count == 0 &&
               whdf_be32(bytes + key_area) == 0 &&
               cat->length[1] == 0 ? WHDF_CAT_OK : WHDF_CAT_FORMAT;
    }
    V2_DIAG_COUNT(WHDF_OPEN_PREFIXES, WHDF_OPEN_RECORDS, 0,
                  cat->info.prefix_count);
    V2_DIAG_END(WHDF_OPEN_PREFIXES, WHDF_OPEN_NO_SECTION);
    return WHDF_CAT_OK;
}

static int v2_exception_row(const unsigned char *bytes, unsigned long count,
                            unsigned long *cursor, unsigned long title,
                            unsigned int kind, unsigned int prefix)
{
    const unsigned char *row;
    if (*cursor >= count)
        return 0;
    row = bytes + 4UL + (*cursor)++ * 8UL;
    return row[0] == kind && !row[1] &&
           whdf_be16(row + 2) == prefix &&
           whdf_be32(row + 4) == title;
}

static WHDF_CatalogueCode v2_validate_titles(
    WHDF_CatalogueV2 *cat, const WHDF_CatalogueControl *control)
{
    const unsigned char *titles = cat->section[1];
    const unsigned char *offsets = cat->section[2];
    const unsigned char *exceptions = cat->section[9];
    const unsigned char *prefixes = cat->section[0];
    unsigned long offsets_size, exception_raw, exception_aligned;
    unsigned long cursor = 0, variant_cursor = 0, exception_cursor = 0;
    unsigned long index, exception_count, previous_title = 0;
    unsigned long previous_start = 0, prefix_group = 0;
    unsigned long prefix_key_area;
    size_t previous_length = 0;
    unsigned int previous_exception_kind = 0;
    unsigned int current_prefix = 0;
    int have_previous = 0, have_prefix = 0;
    WHDF_CatalogueCode code;
    V2_DIAG_BEGIN(WHDF_OPEN_TITLES, WHDF_OPEN_NO_SECTION);
    V2_DIAG_BEGIN(WHDF_OPEN_EXCEPTIONS, 9);
    prefix_key_area = ((unsigned long)cat->info.prefix_count * 2UL + 3UL) &
                      ~3UL;
    if (!v2_multiply32(cat->info.title_count, 4, &offsets_size) ||
        offsets_size != cat->length[2] || (cat->length[1] & 1UL) ||
        cat->length[9] < 4)
        return WHDF_CAT_FORMAT;
    exception_count = whdf_be32(exceptions);
    if (!v2_multiply32(exception_count, 8, &exception_raw) ||
        !v2_add32(4, exception_raw, &exception_raw) ||
        !v2_align4(exception_raw, &exception_aligned) ||
        exception_aligned != cat->length[9] ||
        (cat->info.title_count <= 0x7fffffffUL &&
         exception_count > cat->info.title_count * 2UL) ||
        !v2_zero(exceptions + exception_raw,
                 cat->length[9] - exception_raw))
        return WHDF_CAT_FORMAT;
    for (index = 0; index < exception_count; ++index) {
        const unsigned char *row = exceptions + 4UL + index * 8UL;
        unsigned long title = whdf_be32(row + 4);
        unsigned int kind = row[0];
        if (row[1] || (kind != 1 && kind != 2) ||
            title >= cat->info.title_count ||
            (index && (title < previous_title ||
             (title == previous_title && kind <= previous_exception_kind))))
            return WHDF_CAT_FORMAT;
        previous_title = title;
        previous_exception_kind = kind;
    }
    for (index = 0; index < cat->info.title_count; ++index) {
        const unsigned char *row, *raw, *payload;
        unsigned int raw_length, payload_length, kind, variants;
        unsigned long first_variant, raw_size, record_size, display_length;
        if ((index & 255UL) == 0 &&
            (code = v2_poll(control)) != WHDF_CAT_OK)
            return code;
        row = v2_title_at(titles, cat->length[1], cursor,
                          &raw_length, &payload_length, &kind,
                          &first_variant, &variants);
        if (!row || !raw_length || row[9] || kind > 3 || !variants ||
            first_variant != variant_cursor ||
            variants > cat->info.variant_count - variant_cursor ||
            whdf_be32(offsets + index * 4UL) != cursor)
            return WHDF_CAT_FORMAT;
        raw = row + 12;
        payload = raw + raw_length;
        {
            unsigned int raw_key = v2_raw_prefix(raw, raw_length);
            if (!have_prefix || raw_key != current_prefix) {
                if (prefix_group >= cat->info.prefix_count ||
                    raw_key != whdf_be16(
                        prefixes + prefix_group * 2UL) ||
                    whdf_be32(prefixes + prefix_key_area +
                              prefix_group * 4UL) != cursor)
                    return WHDF_CAT_FORMAT;
                current_prefix = raw_key;
                have_prefix = 1;
                ++prefix_group;
            }
        }
        /* Certify fixed-offset matching during the required NUL check. */
        {
            unsigned int i;
            for (i = 0; i < raw_length; ++i) {
                unsigned char c = raw[i];
                if (!c)
                    return WHDF_CAT_FORMAT;
                if (c == ' ' || c == '-' || c == '\'')
                    cat->plain_raw = 0;
            }
        }
        variant_cursor += variants;
        if (kind == 0) {
            if (payload_length)
                return WHDF_CAT_FORMAT;
            display_length = raw_length;
        } else if (kind == 1) {
            unsigned int position, prior = 0;
            unsigned long output_index = 0, raw_index = 0, insertion = 0;
            if (!payload_length)
                return WHDF_CAT_FORMAT;
            for (position = 0; position < payload_length; ++position) {
                if (position && payload[position] <= prior)
                    return WHDF_CAT_FORMAT;
                prior = payload[position];
            }
            display_length = (unsigned long)raw_length + payload_length;
            while (output_index < display_length) {
                int inserted = insertion < payload_length &&
                               payload[insertion] == output_index;
                if (inserted) {
                    if (raw_index < raw_length && raw[raw_index] == ' ')
                        return WHDF_CAT_FORMAT;
                    ++insertion;
                } else {
                    if (raw_index >= raw_length)
                        return WHDF_CAT_FORMAT;
                    ++raw_index;
                }
                ++output_index;
            }
            if (raw_index != raw_length || insertion != payload_length)
                return WHDF_CAT_FORMAT;
        } else {
            if (!payload_length || memchr(payload, 0, payload_length) ||
                v2_insert_only(raw, raw_length, payload, payload_length) ||
                (kind == 2) != v2_normalise_equal(
                    raw, raw_length, payload, payload_length))
                return WHDF_CAT_FORMAT;
            display_length = payload_length;
        }
        if (have_previous &&
            v2_raw_compare(titles + previous_start, previous_length,
                           raw, raw_length) >= 0)
            return WHDF_CAT_FORMAT;
        previous_start = cursor + 12UL;
        previous_length = raw_length;
        have_previous = 1;
        {
            unsigned int raw_key = v2_raw_prefix(raw, raw_length);
            unsigned int search_key = v2_search_prefix(raw, raw_length);
            if (raw_key != search_key &&
                !v2_exception_row(exceptions, exception_count,
                                  &exception_cursor, index, 1, search_key))
                return WHDF_CAT_FORMAT;
            if (kind == 3 &&
                !v2_exception_row(exceptions, exception_count,
                                  &exception_cursor, index, 2,
                                  v2_search_prefix(payload, payload_length)))
                return WHDF_CAT_FORMAT;
        }
        if (!v2_add32(12UL, raw_length, &raw_size) ||
            !v2_add32(raw_size, payload_length, &raw_size) ||
            !v2_add32(raw_size, 1, &record_size))
            return WHDF_CAT_FORMAT;
        record_size &= ~1UL;
        if (record_size > cat->length[1] - cursor ||
            (record_size > raw_size && row[raw_size]))
            return WHDF_CAT_FORMAT;
        cursor += record_size;
    }
    {
        unsigned long aligned;
        if (variant_cursor != cat->info.variant_count ||
            exception_cursor != exception_count ||
            prefix_group != cat->info.prefix_count ||
            (cat->info.prefix_count &&
             whdf_be32(prefixes + prefix_key_area +
                       prefix_group * 4UL) != cat->length[1]) ||
            !v2_align4(cursor, &aligned) ||
            aligned != cat->length[1] ||
            (cat->length[1] != cursor &&
             !v2_zero(titles + cursor, cat->length[1] - cursor)))
            return WHDF_CAT_FORMAT;
    }
    V2_DIAG_COUNT(WHDF_OPEN_TITLES, WHDF_OPEN_RECORDS, 1,
                  cat->info.title_count);
    V2_DIAG_COUNT(WHDF_OPEN_EXCEPTIONS, WHDF_OPEN_RECORDS, 9,
                  exception_count);
    V2_DIAG_END(WHDF_OPEN_EXCEPTIONS, 9);
    V2_DIAG_END(WHDF_OPEN_TITLES, WHDF_OPEN_NO_SECTION);
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode v2_validate_dictionary(
    const WHDF_CatalogueV2 *cat, unsigned int *suffix_out,
    unsigned int *entries_out)
{
    const unsigned char *bytes = cat->section[7];
    unsigned long entries, table, payload = 0, expected;
    unsigned int index, suffix_count, version_count;
    V2_DIAG_BEGIN(WHDF_OPEN_DICTIONARY, WHDF_OPEN_NO_SECTION);
    if (cat->length[7] < 4)
        return WHDF_CAT_FORMAT;
    suffix_count = whdf_be16(bytes);
    version_count = whdf_be16(bytes + 2);
    if (suffix_count > 32 ||
        !v2_add32(suffix_count, version_count, &entries) ||
        !v2_multiply32(entries, 6, &table) ||
        !v2_add32(4, table, &table) || table > cat->length[7])
        return WHDF_CAT_FORMAT;
    for (index = 0; index < entries; ++index) {
        unsigned long offset = whdf_be32(bytes + 4UL + index * 6UL);
        unsigned int length = whdf_be16(bytes + 8UL + index * 6UL);
        if (offset != payload || !length ||
            !v2_add32(payload, length, &payload) ||
            payload > cat->length[7] - table)
            return WHDF_CAT_FORMAT;
    }
    if (!v2_add32(table, payload, &expected) ||
        !v2_align4(expected, &table) || table != cat->length[7] ||
        !v2_zero(bytes + expected, cat->length[7] - expected))
        return WHDF_CAT_FORMAT;
    *suffix_out = suffix_count;
    *entries_out = (unsigned int)entries;
    V2_DIAG_COUNT(WHDF_OPEN_DICTIONARY, WHDF_OPEN_RECORDS, 7, entries);
    V2_DIAG_END(WHDF_OPEN_DICTIONARY, WHDF_OPEN_NO_SECTION);
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode v2_validate_definitions(
    const WHDF_CatalogueV2 *cat, const WHDF_CatalogueControl *control,
    unsigned int *count_out)
{
    const unsigned char *bytes = cat->section[5], *offsets = cat->section[6];
    unsigned long cursor = 2, offsets_size, aligned;
    unsigned int count, index, previous_field = 0, previous_id = 0;
    WHDF_CatalogueCode code;
    V2_DIAG_BEGIN(WHDF_OPEN_DEFINITIONS, WHDF_OPEN_NO_SECTION);
    if (cat->length[5] < 2)
        return WHDF_CAT_FORMAT;
    count = whdf_be16(bytes);
    if (!v2_multiply32(count, 4, &offsets_size) ||
        offsets_size != cat->length[6])
        return WHDF_CAT_FORMAT;
    for (index = 0; index < count; ++index) {
        const unsigned char *row;
        unsigned int field, id, description, base;
        unsigned long raw, end;
        if ((index & 255U) == 0 &&
            (code = v2_poll(control)) != WHDF_CAT_OK)
            return code;
        if (cursor > cat->length[5] ||
            cat->length[5] - cursor < 8 ||
            whdf_be32(offsets + index * 4UL) != cursor)
            return WHDF_CAT_FORMAT;
        row = bytes + cursor;
        field = row[0];
        id = whdf_be16(row + 2);
        description = whdf_be16(row + 4);
        base = whdf_be16(row + 6);
        if (field >= 24 || row[1] > 1 || !id ||
            (index && (field < previous_field ||
             (field == previous_field && id <= previous_id))) ||
            !v2_add32(8UL, description, &raw) ||
            !v2_add32(raw, base, &raw) ||
            raw > cat->length[5] - cursor ||
            memchr(row + 8, 0, description) ||
            memchr(row + 8 + description, 0, base) ||
            !v2_add32(raw, 1, &end))
            return WHDF_CAT_FORMAT;
        end &= ~1UL;
        if (end > cat->length[5] - cursor ||
            (end > raw && row[raw]))
            return WHDF_CAT_FORMAT;
        previous_field = field;
        previous_id = id;
        cursor += end;
    }
    if (!v2_align4(cursor, &aligned) || aligned != cat->length[5] ||
        !v2_zero(bytes + cursor, cat->length[5] - cursor))
        return WHDF_CAT_FORMAT;
    *count_out = count;
    V2_DIAG_COUNT(WHDF_OPEN_DEFINITIONS, WHDF_OPEN_RECORDS, 5, count);
    V2_DIAG_END(WHDF_OPEN_DEFINITIONS, WHDF_OPEN_NO_SECTION);
    return WHDF_CAT_OK;
}

static int v2_definition_field(const WHDF_CatalogueV2 *cat,
                               unsigned int count, unsigned int reference,
                               unsigned int field)
{
    const unsigned char *offsets = cat->section[6];
    unsigned long offset;
    if (!reference)
        return 1;
    if (reference > count)
        return 0;
    offset = whdf_be32(offsets + (reference - 1U) * 4U);
    return cat->section[5][offset] == field;
}

static int v2_bit_get(const unsigned char *bits, unsigned long offset)
{
    unsigned long index = offset >> 1;
    return (bits[index >> 3] & (1U << (index & 7U))) != 0;
}

static void v2_bit_set(unsigned char *bits, unsigned long offset)
{
    unsigned long index = offset >> 1;
    bits[index >> 3] |= (unsigned char)(1U << (index & 7U));
}

static WHDF_CatalogueCode v2_validate_extensions(
    const WHDF_CatalogueV2 *cat, unsigned int definition_count,
    const WHDF_CatalogueControl *control)
{
    const unsigned char *bytes = cat->section[8], *variants = cat->section[3];
    unsigned char *starts = NULL;
    unsigned long count, bitmap_bytes, cursor = 4, index, next_start = 4;
#if WHDF_CATALOGUE_OPEN_DIAG
    unsigned long fact_total = 0;
#endif
    WHDF_CatalogueCode code = WHDF_CAT_OK;
    V2_DIAG_BEGIN(WHDF_OPEN_EXTENSIONS, WHDF_OPEN_NO_SECTION);
    V2_DIAG_BEGIN(WHDF_OPEN_FACTS, 8);
    if (cat->length[8] < 4 || (cat->length[8] & 3UL))
        return WHDF_CAT_FORMAT;
    count = whdf_be32(bytes);
    {
        unsigned long positions = (cat->length[8] >> 1) + 1UL;
        if (positions < 8)
            bitmap_bytes = 1;
        else if (positions > 0xfffffff8UL)
            return WHDF_CAT_FORMAT;
        else
            bitmap_bytes = (positions + 7UL) >> 3;
    }
    if (bitmap_bytes > (unsigned long)(size_t)-1)
        return WHDF_CAT_MEMORY;
    starts = (unsigned char *)whdf_calloc((size_t)bitmap_bytes, 1);
    if (!starts)
        return WHDF_CAT_MEMORY;
    for (index = 0; index < count; ++index) {
        const unsigned char *record;
        unsigned int facts, fact_index;
        unsigned long raw, end;
        if ((index & 255UL) == 0 &&
            (code = v2_poll(control)) != WHDF_CAT_OK)
            goto done;
        if ((cursor & 1UL) || cursor > cat->length[8] ||
            cat->length[8] - cursor < 6) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        record = bytes + cursor;
        facts = whdf_be16(record);
        if (!v2_multiply32(facts, 13, &raw) ||
            !v2_add32(6, raw, &raw) ||
            raw > cat->length[8] - cursor ||
            !v2_definition_field(cat, definition_count,
                                 whdf_be16(record + 2), 2) ||
            !v2_definition_field(cat, definition_count,
                                 whdf_be16(record + 4), 2)) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        for (fact_index = 0; fact_index < facts; ++fact_index) {
            const unsigned char *fact = record + 6UL + fact_index * 13UL;
            unsigned int field = fact[0], reference = whdf_be16(fact + 1);
            unsigned int qualifier = whdf_be16(fact + 3);
            if (field >= 24 || fact[9] > 2 ||
                !v2_definition_field(cat, definition_count, reference, field) ||
                (qualifier &&
                 !((field == 4 &&
                    v2_definition_field(cat, definition_count,
                                        qualifier, 5)) ||
                   (field == 8 && qualifier <= 3)))) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
#if WHDF_CATALOGUE_OPEN_DIAG
            ++fact_total;
#endif
        }
        if (!v2_add32(raw, 1, &end)) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        end &= ~1UL;
        if (end > cat->length[8] - cursor ||
            (end > raw && record[raw])) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        v2_bit_set(starts, cursor);
        cursor += end;
    }
    {
        unsigned long aligned;
        if (!v2_align4(cursor, &aligned) || aligned != cat->length[8] ||
            !v2_zero(bytes + cursor, cat->length[8] - cursor)) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
    }
    for (index = 0; index < cat->info.variant_count; ++index) {
        unsigned long reference = whdf_be32(variants + index * 12UL + 8);
        if (reference == V2_MISSING32)
            continue;
        if ((reference & 1UL) || reference >= cat->length[8] ||
            !v2_bit_get(starts, reference)) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        if (reference >= next_start) {
            if (reference != next_start) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
            {
                unsigned int facts = whdf_be16(bytes + reference);
                unsigned long raw = 6UL + facts * 13UL;
                next_start = (reference + raw + 1UL) & ~1UL;
            }
        }
        if ((index & 255UL) == 0 &&
            (code = v2_poll(control)) != WHDF_CAT_OK)
            goto done;
    }
    if (next_start != cursor)
        code = WHDF_CAT_FORMAT;
done:
    whdf_free(starts);
    V2_DIAG_COUNT(WHDF_OPEN_FACTS, WHDF_OPEN_RECORDS, 8, fact_total);
    V2_DIAG_END(WHDF_OPEN_FACTS, 8);
    V2_DIAG_COUNT(WHDF_OPEN_EXTENSIONS, WHDF_OPEN_RECORDS, 8, count);
    V2_DIAG_END(WHDF_OPEN_EXTENSIONS, WHDF_OPEN_NO_SECTION);
    return code;
}

static const unsigned char *v2_dictionary_entry(
    const unsigned char *bytes, unsigned int entries, unsigned int index,
    unsigned int *length)
{
    unsigned long table;
    if (index >= entries)
        return NULL;
    table = 4UL + (unsigned long)entries * 6UL;
    *length = whdf_be16(bytes + 8UL + index * 6UL);
    return bytes + table + whdf_be32(bytes + 4UL + index * 6UL);
}

static WHDF_CatalogueCode v2_validate_variants_archives(
    const WHDF_CatalogueV2 *cat, unsigned int suffix_count,
    unsigned int dictionary_entries, unsigned int definition_count,
    const WHDF_CatalogueControl *control)
{
    const unsigned char *titles = cat->section[1];
    const unsigned char *variants = cat->section[3];
    const unsigned char *archives = cat->section[4];
    const unsigned char *dictionary = cat->section[7];
    unsigned long expected, archive_cursor = 0, title_cursor = 0;
    unsigned long owner_start = 0, owner_end = 0, title_index = 0, index;
    unsigned int owner_raw_length = 0, version_count;
    WHDF_CatalogueCode code;
    version_count = dictionary_entries - suffix_count;
    if (!v2_multiply32(cat->info.variant_count, 12, &expected) ||
        expected != cat->length[3])
        return WHDF_CAT_FORMAT;
    code = v2_validate_extensions(cat, definition_count, control);
    if (code != WHDF_CAT_OK)
        return code;
    V2_DIAG_BEGIN(WHDF_OPEN_VARIANTS, 3);
    V2_DIAG_BEGIN(WHDF_OPEN_ARCHIVES, 4);
    for (index = 0; index < cat->info.variant_count; ++index) {
        const unsigned char *archive, *encoded, *variant;
        unsigned int flags, encoded_length, expanded, token;
        unsigned int token_index;
        unsigned long raw, record_length, output_length = 0;
        if ((index & 255UL) == 0 &&
            (code = v2_poll(control)) != WHDF_CAT_OK)
            return code;
        while (index >= owner_end) {
            unsigned int raw_length, payload_length, kind, variants_in_title;
            unsigned long first_variant;
            const unsigned char *row = v2_title_at(
                titles, cat->length[1], title_cursor, &raw_length,
                &payload_length, &kind, &first_variant, &variants_in_title);
            unsigned long advance;
            if (!row || first_variant != owner_start ||
                title_index >= cat->info.title_count)
                return WHDF_CAT_FORMAT;
            owner_raw_length = raw_length;
            owner_start += variants_in_title;
            owner_end = owner_start;
            if (!v2_add32(12UL, raw_length, &advance) ||
                !v2_add32(advance, payload_length, &advance) ||
                !v2_add32(advance, 1, &advance))
                return WHDF_CAT_FORMAT;
            title_cursor += advance & ~1UL;
            ++title_index;
        }
        variant = variants + index * 12UL;
        if (whdf_be32(variant) != archive_cursor ||
            (whdf_be16(variant + 6) != 0xffffU &&
             whdf_be16(variant + 6) >= version_count) ||
            archive_cursor > cat->length[4] ||
            cat->length[4] - archive_cursor < 14)
            return WHDF_CAT_FORMAT;
        archive = archives + archive_cursor;
        flags = whdf_be16(archive + 8);
        encoded_length = whdf_be16(archive + 10);
        expanded = whdf_be16(archive + 12);
        if (flags > 7 || ((flags & 2) && !(flags & 1)) ||
            (!(flags & 1) && whdf_be32(archive + 4) != 0))
            return WHDF_CAT_FORMAT;
        if (!v2_add32(14UL, encoded_length, &raw) ||
            !v2_add32(raw, 1, &record_length))
            return WHDF_CAT_FORMAT;
        record_length &= ~1UL;
        if (record_length > cat->length[4] - archive_cursor ||
            (record_length > raw && archive[raw]))
            return WHDF_CAT_FORMAT;
        if (flags & 4)
            output_length = owner_raw_length;
        encoded = archive + 14;
        for (token_index = 0; token_index < encoded_length; ++token_index) {
            token = encoded[token_index];
            if (token >= 0x80 && token <= 0x9f) {
                unsigned int suffix_length;
                if (token - 0x80 >= suffix_count ||
                    !v2_dictionary_entry(dictionary, dictionary_entries,
                                         token - 0x80, &suffix_length) ||
                    !v2_add32(output_length, suffix_length, &output_length))
                    return WHDF_CAT_FORMAT;
            } else if (token == 0xfe) {
                if (++token_index >= encoded_length ||
                    output_length == 0xffffffffUL)
                    return WHDF_CAT_FORMAT;
                ++output_length;
            } else if (token >= 0xa0 || output_length == 0xffffffffUL) {
                return WHDF_CAT_FORMAT;
            } else {
                if (!token)
                    return WHDF_CAT_FORMAT;
                ++output_length;
            }
        }
        if (output_length != expanded)
            return WHDF_CAT_FORMAT;
        archive_cursor += record_length;
    }
    V2_DIAG_COUNT(WHDF_OPEN_VARIANTS, WHDF_OPEN_RECORDS, 3,
                  cat->info.variant_count);
    V2_DIAG_COUNT(WHDF_OPEN_ARCHIVES, WHDF_OPEN_RECORDS, 4,
                  cat->info.variant_count);
    V2_DIAG_END(WHDF_OPEN_ARCHIVES, 4);
    V2_DIAG_END(WHDF_OPEN_VARIANTS, 3);
    return archive_cursor == cat->length[4] &&
           owner_end == cat->info.variant_count &&
           title_index == cat->info.title_count ?
           WHDF_CAT_OK : WHDF_CAT_FORMAT;
}

static WHDF_CatalogueCode v2_validate_resident(
    WHDF_CatalogueV2 *cat,
    const WHDF_CatalogueControl *control)
{
    unsigned int suffix_count, dictionary_entries, definition_count;
    WHDF_CatalogueCode code;
    V2_DIAG_BEGIN(WHDF_OPEN_FINALISE, WHDF_OPEN_NO_SECTION);
    code = v2_validate_prefixes(cat, control);
    if (code != WHDF_CAT_OK)
        return code;
    cat->plain_raw = 1;
    code = v2_validate_titles(cat, control);
    if (code != WHDF_CAT_OK)
        return code;
    code = v2_validate_dictionary(cat, &suffix_count, &dictionary_entries);
    if (code != WHDF_CAT_OK)
        return code;
    code = v2_validate_definitions(cat, control, &definition_count);
    if (code != WHDF_CAT_OK)
        return code;
    code = v2_validate_variants_archives(
        cat, suffix_count, dictionary_entries, definition_count, control);
    V2_DIAG_END(WHDF_OPEN_FINALISE, WHDF_OPEN_NO_SECTION);
    return code;
}

static WHDF_CatalogueCode v2_open_once(
    const char *path, const WHDF_CatalogueControl *control,
    WHDF_CatalogueV2 **out)
{
    unsigned char fixed[V2_FIXED_HEADER], *directory = NULL;
    V2Entry *entries = NULL;
    unsigned int *allocation_order = NULL;
    WHDF_CatalogueV2 *cat = NULL;
    FILE *file = NULL;
    long position;
    unsigned long file_size, directory_bytes, header_size, expected;
    unsigned long index, count, entry_storage;
    unsigned int previous_id = 0, allocation_order_index;
    int close_result;
    WHDF_CatalogueCode code = v2_poll(control);
#if WHDF_CATALOGUE_OPEN_DIAG
    unsigned long directory_seeks = 0, directory_reads = 1;
    unsigned long directory_bytes_read = 0, directory_chunks = 1;
    unsigned long directory_allocations = 0, section_allocations = 0;
#endif
    if (code != WHDF_CAT_OK)
        return code;
    if (!path || !out)
        return WHDF_CAT_ARGUMENT;
    *out = NULL;
    V2_DIAG_BEGIN(WHDF_OPEN_FILE_OPEN, WHDF_OPEN_NO_SECTION);
    file = fopen(path, "rb");
    V2_DIAG_END(WHDF_OPEN_FILE_OPEN, WHDF_OPEN_NO_SECTION);
    if (!file)
        return WHDF_CAT_IO;
    V2_DIAG_BEGIN(WHDF_OPEN_HEADER, WHDF_OPEN_NO_SECTION);
    if (fseek(file, 0, SEEK_END) != 0 ||
        (position = ftell(file)) < 0) {
        code = WHDF_CAT_IO;
        goto done;
    }
    file_size = (unsigned long)position;
    if (file_size < V2_FIXED_HEADER) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    code = v2_seek(file, 0);
    if (code == WHDF_CAT_OK)
        code = v2_read(file, fixed, sizeof(fixed));
    if (code != WHDF_CAT_OK)
        goto done;
    V2_DIAG_COUNT(WHDF_OPEN_HEADER, WHDF_OPEN_READS,
                  WHDF_OPEN_NO_SECTION, 1);
    V2_DIAG_COUNT(WHDF_OPEN_HEADER, WHDF_OPEN_BYTES,
                  WHDF_OPEN_NO_SECTION, V2_FIXED_HEADER);
    V2_DIAG_COUNT(WHDF_OPEN_HEADER, WHDF_OPEN_SEEKS,
                  WHDF_OPEN_NO_SECTION, 2);
    V2_DIAG_END(WHDF_OPEN_HEADER, WHDF_OPEN_NO_SECTION);
    V2_DIAG_BEGIN(WHDF_OPEN_DIRECTORY, WHDF_OPEN_NO_SECTION);
    if (memcmp(fixed, "WHDFV2\0\0", 8) != 0)
        code = WHDF_CAT_FORMAT;
    else if (whdf_be16(fixed + 8) != 2 ||
             whdf_be16(fixed + 10) != 1)
        code = WHDF_CAT_UNSUPPORTED;
    if (code != WHDF_CAT_OK)
        goto done;
    count = whdf_be16(fixed + 14);
    if (count < V2_CORE_SECTION_COUNT ||
        !v2_multiply32(count, V2_DIRECTORY_ENTRY, &directory_bytes) ||
        !v2_add32(V2_FIXED_HEADER, directory_bytes, &header_size) ||
        header_size > 65535UL || whdf_be16(fixed + 12) != header_size ||
        header_size > file_size || whdf_be32(fixed + 16) != file_size ||
        whdf_be32(fixed + 56) != 1 || whdf_be32(fixed + 60) != 0 ||
        whdf_be32(fixed + 68) != 0) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    if (!v2_multiply32(count, sizeof(*entries), &entry_storage) ||
        count > (unsigned long)(size_t)-1 ||
        entry_storage > (unsigned long)(size_t)-1 ||
        directory_bytes > (unsigned long)(size_t)-1) {
        code = WHDF_CAT_MEMORY;
        goto done;
    }
    directory = (unsigned char *)whdf_malloc((size_t)directory_bytes);
    entries = (V2Entry *)whdf_malloc((size_t)entry_storage);
#if WHDF_CATALOGUE_OPEN_DIAG
    directory_allocations +=
        (directory ? 1UL : 0UL) + (entries ? 1UL : 0UL);
#endif
    if (!directory || !entries) {
        code = WHDF_CAT_MEMORY;
        goto done;
    }
    code = v2_read(file, directory, (size_t)directory_bytes);
    if (code != WHDF_CAT_OK)
        goto done;
#if WHDF_CATALOGUE_OPEN_DIAG
    directory_bytes_read = directory_bytes;
#endif
    cat = (WHDF_CatalogueV2 *)whdf_calloc(1, sizeof(*cat));
    if (!cat) {
        code = WHDF_CAT_MEMORY;
        goto done;
    }
#if WHDF_CATALOGUE_OPEN_DIAG
    ++directory_allocations;
#endif
    cat->info.format_version = whdf_be16(fixed + 8);
    cat->info.search_rules_version = whdf_be16(fixed + 10);
    cat->info.header_size = (unsigned int)header_size;
    cat->info.directory_entries = (unsigned int)count;
    cat->info.total_size = whdf_be32(fixed + 16);
    cat->info.pack_id = whdf_be32(fixed + 20);
    cat->info.release_id = whdf_be32(fixed + 24);
    cat->info.source_id = whdf_be32(fixed + 28);
    cat->info.definition_id = whdf_be32(fixed + 32);
    cat->info.build_id = whdf_be32(fixed + 36);
    cat->info.title_count = whdf_be32(fixed + 40);
    cat->info.variant_count = whdf_be32(fixed + 44);
    cat->info.archive_count = whdf_be32(fixed + 48);
    cat->info.prefix_count = whdf_be32(fixed + 52);
    cat->info.stored_integrity = whdf_be32(fixed + 64);
    cat->info.integrity_checked = 0;
    if (cat->info.variant_count != cat->info.archive_count) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    for (index = 0; index < count; ++index) {
        const unsigned char *row = directory + index * V2_DIRECTORY_ENTRY;
        V2Entry *entry = entries + index;
        if ((index & 255UL) == 0 &&
            (code = v2_poll(control)) != WHDF_CAT_OK)
            goto done;
        entry->id = whdf_be16(row);
        entry->flags = whdf_be16(row + 2);
        entry->offset = whdf_be32(row + 4);
        entry->length = whdf_be32(row + 8);
        if (!entry->id || entry->id <= previous_id ||
            (entry->flags & ~1U)) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        previous_id = entry->id;
        if (entry->id <= V2_CORE_SECTION_COUNT) {
            if (entry->flags != 1) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
            cat->length[entry->id - 1] = entry->length;
        } else if (entry->flags & 1U) {
            code = WHDF_CAT_UNSUPPORTED;
            goto done;
        }
    }
    for (index = 0; index < V2_CORE_SECTION_COUNT; ++index) {
        if (!index) {
            unsigned long found = 0;
            for (allocation_order_index = 0;
                 allocation_order_index < count; ++allocation_order_index)
                if (entries[allocation_order_index].id == index + 1) {
                    found = 1;
                    break;
                }
            if (!found) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
        } else {
            unsigned long found = 0;
            for (allocation_order_index = 0;
                 allocation_order_index < count; ++allocation_order_index)
                if (entries[allocation_order_index].id == index + 1) {
                    found = 1;
                    break;
                }
            if (!found) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
        }
    }
    qsort(entries, (size_t)count, sizeof(*entries), v2_entry_offset_compare);
    expected = header_size;
    for (index = 0; index < count; ++index) {
        V2Entry *entry = entries + index;
        unsigned long aligned, end, padding;
        unsigned char gap[3];
        if (!v2_align4(expected, &aligned) || entry->offset != aligned ||
            !v2_add32(entry->offset, entry->length, &end) ||
            end > file_size) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        padding = entry->offset - expected;
        if (padding) {
            code = v2_seek(file, expected);
            if (code == WHDF_CAT_OK)
                code = v2_read(file, gap, (size_t)padding);
            if (code != WHDF_CAT_OK)
                goto done;
#if WHDF_CATALOGUE_OPEN_DIAG
            ++directory_seeks;
            ++directory_reads;
            ++directory_chunks;
            directory_bytes_read += padding;
#endif
            if (!v2_zero(gap, padding)) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
        }
        expected = end;
    }
    if (expected != file_size) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    V2_DIAG_COUNT(WHDF_OPEN_DIRECTORY, WHDF_OPEN_SEEKS,
                  WHDF_OPEN_NO_SECTION, directory_seeks);
    V2_DIAG_COUNT(WHDF_OPEN_DIRECTORY, WHDF_OPEN_READS,
                  WHDF_OPEN_NO_SECTION, directory_reads);
    V2_DIAG_COUNT(WHDF_OPEN_DIRECTORY, WHDF_OPEN_CHUNKS,
                  WHDF_OPEN_NO_SECTION, directory_chunks);
    V2_DIAG_COUNT(WHDF_OPEN_DIRECTORY, WHDF_OPEN_BYTES,
                  WHDF_OPEN_NO_SECTION, directory_bytes_read);
    V2_DIAG_COUNT(WHDF_OPEN_DIRECTORY, WHDF_OPEN_RECORDS,
                  WHDF_OPEN_NO_SECTION, count);
    V2_DIAG_COUNT(WHDF_OPEN_DIRECTORY, WHDF_OPEN_ALLOCATIONS,
                  WHDF_OPEN_NO_SECTION, directory_allocations);
    V2_DIAG_END(WHDF_OPEN_DIRECTORY, WHDF_OPEN_NO_SECTION);
    V2_DIAG_BEGIN(WHDF_OPEN_SECTION_ALLOC, WHDF_OPEN_NO_SECTION);
    allocation_order = (unsigned int *)whdf_malloc(
        V2_CORE_SECTION_COUNT * sizeof(*allocation_order));
    if (!allocation_order) {
        code = WHDF_CAT_MEMORY;
        goto done;
    }
#if WHDF_CATALOGUE_OPEN_DIAG
    ++section_allocations;
#endif
    for (allocation_order_index = 0;
         allocation_order_index < V2_CORE_SECTION_COUNT;
         ++allocation_order_index)
        allocation_order[allocation_order_index] = allocation_order_index;
    for (allocation_order_index = 0;
         allocation_order_index < V2_CORE_SECTION_COUNT;
         ++allocation_order_index) {
        unsigned int best = allocation_order_index, candidate;
        for (candidate = allocation_order_index + 1;
             candidate < V2_CORE_SECTION_COUNT; ++candidate)
            if (cat->length[allocation_order[candidate]] >
                cat->length[allocation_order[best]])
                best = candidate;
        if (best != allocation_order_index) {
            unsigned int swap = allocation_order[allocation_order_index];
            allocation_order[allocation_order_index] = allocation_order[best];
            allocation_order[best] = swap;
        }
    }
    for (allocation_order_index = 0;
         allocation_order_index < V2_CORE_SECTION_COUNT;
         ++allocation_order_index) {
        unsigned int section_index =
            allocation_order[allocation_order_index];
        if (cat->length[section_index] >
            (unsigned long)(size_t)-1) {
            code = WHDF_CAT_MEMORY;
            goto done;
        }
        if (cat->length[section_index]) {
            cat->section[section_index] = (unsigned char *)whdf_malloc(
                (size_t)cat->length[section_index]);
            if (!cat->section[section_index]) {
                code = WHDF_CAT_MEMORY;
                goto done;
            }
#if WHDF_CATALOGUE_OPEN_DIAG
            ++section_allocations;
#endif
        }
        if ((code = v2_poll(control)) != WHDF_CAT_OK)
            goto done;
    }
    V2_DIAG_COUNT(WHDF_OPEN_SECTION_ALLOC, WHDF_OPEN_ALLOCATIONS,
                  WHDF_OPEN_NO_SECTION, section_allocations);
    V2_DIAG_END(WHDF_OPEN_SECTION_ALLOC, WHDF_OPEN_NO_SECTION);
    for (index = 0; index < count; ++index) {
        V2Entry *entry = entries + index;
        unsigned long read_offset = 0;
#if WHDF_CATALOGUE_OPEN_DIAG
        unsigned long chunks = 0;
#endif
        unsigned int section_index;
        if (entry->id > V2_CORE_SECTION_COUNT || !entry->length)
            continue;
        section_index = entry->id - 1;
        V2_DIAG_BEGIN(WHDF_OPEN_SECTION_READ, section_index);
        code = v2_seek(file, entry->offset);
        if (code != WHDF_CAT_OK)
            goto done;
        while (read_offset < entry->length) {
            size_t chunk = entry->length - read_offset > 4096UL ?
                           4096U : (size_t)(entry->length - read_offset);
            code = v2_read(file, cat->section[section_index] + read_offset,
                           chunk);
            if (code != WHDF_CAT_OK)
                goto done;
#if WHDF_CATALOGUE_OPEN_DIAG
            ++chunks;
#endif
            read_offset += (unsigned long)chunk;
            if ((code = v2_poll(control)) != WHDF_CAT_OK)
                goto done;
        }
        V2_DIAG_COUNT(WHDF_OPEN_SECTION_READ, WHDF_OPEN_SEEKS,
                      section_index, 1);
        V2_DIAG_COUNT(WHDF_OPEN_SECTION_READ, WHDF_OPEN_READS,
                      section_index, chunks);
        V2_DIAG_COUNT(WHDF_OPEN_SECTION_READ, WHDF_OPEN_CHUNKS,
                      section_index, chunks);
        V2_DIAG_COUNT(WHDF_OPEN_SECTION_READ, WHDF_OPEN_BYTES,
                      section_index, entry->length);
        V2_DIAG_END(WHDF_OPEN_SECTION_READ, section_index);
    }
    code = v2_validate_resident(cat, control);
done:
    V2_DIAG_BEGIN(WHDF_OPEN_FILE_CLOSE, WHDF_OPEN_NO_SECTION);
    close_result = file ? fclose(file) : 0;
    V2_DIAG_END(WHDF_OPEN_FILE_CLOSE, WHDF_OPEN_NO_SECTION);
    if (close_result != 0 && code == WHDF_CAT_OK)
        code = WHDF_CAT_IO;
    whdf_free(allocation_order);
    whdf_free(entries);
    whdf_free(directory);
    if (code != WHDF_CAT_OK) {
        v2_release(cat);
        return code;
    }
    *out = cat;
    return WHDF_CAT_OK;
}

#if WHDF_CATALOGUE_OPEN_DIAG
static WHDF_CatalogueCode v2_open_controlled_impl(
    const char *path, const WHDF_CatalogueControl *control,
    const WHDF_CatalogueOpenObserver *observer, WHDF_CatalogueV2 **out)
#else
static WHDF_CatalogueCode v2_open_controlled_impl(
    const char *path, const WHDF_CatalogueControl *control,
    WHDF_CatalogueV2 **out)
#endif
{
    WHDF_CatalogueCode code;
#if WHDF_CATALOGUE_OPEN_DIAG
    const WHDF_CatalogueOpenObserver *previous_observer =
        v2_open_observer;
    v2_open_observer = observer;
#endif
    V2_DIAG_BEGIN(WHDF_OPEN_PUBLIC, WHDF_OPEN_NO_SECTION);
    if (!out)
        code = WHDF_CAT_ARGUMENT;
    else {
        *out = NULL;
        code = !path ? WHDF_CAT_ARGUMENT :
               v2_open_once(path, control, out);
    }
    V2_DIAG_COUNT(WHDF_OPEN_PUBLIC, WHDF_OPEN_ATTEMPTS,
                  WHDF_OPEN_NO_SECTION, 1);
    V2_DIAG_END(WHDF_OPEN_PUBLIC, WHDF_OPEN_NO_SECTION);
#if WHDF_CATALOGUE_OPEN_DIAG
    v2_open_observer = previous_observer;
#endif
    return code;
}

WHDF_CatalogueCode whdf_catalogue_v2_open_controlled(
    const char *path, const WHDF_CatalogueControl *control,
    WHDF_CatalogueV2 **out)
{
#if WHDF_CATALOGUE_OPEN_DIAG
    return v2_open_controlled_impl(path, control, NULL, out);
#else
    return v2_open_controlled_impl(path, control, out);
#endif
}

#if WHDF_CATALOGUE_OPEN_DIAG
WHDF_CatalogueCode whdf_catalogue_v2_open_diagnosed(
    const char *path, const WHDF_CatalogueControl *control,
    const WHDF_CatalogueOpenObserver *observer, WHDF_CatalogueV2 **out)
{
    return v2_open_controlled_impl(path, control, observer, out);
}
#endif

WHDF_CatalogueCode whdf_catalogue_v2_open(
    const char *path, WHDF_CatalogueV2 **out)
{
    return whdf_catalogue_v2_open_controlled(path, NULL, out);
}

void whdf_catalogue_v2_close(WHDF_CatalogueV2 **catalogue)
{
    WHDF_CatalogueV2 *value;
    if (!catalogue || !*catalogue)
        return;
    value = *catalogue;
    *catalogue = NULL;
    v2_release(value);
}

#if WHDF_CATALOGUE_OPEN_DIAG
void whdf_catalogue_v2_close_diagnosed(
    WHDF_CatalogueV2 **catalogue,
    const WHDF_CatalogueOpenObserver *observer)
{
    const WHDF_CatalogueOpenObserver *previous_observer =
        v2_open_observer;
    v2_open_observer = observer;
    V2_DIAG_BEGIN(WHDF_OPEN_RELEASE, WHDF_OPEN_NO_SECTION);
    whdf_catalogue_v2_close(catalogue);
    V2_DIAG_END(WHDF_OPEN_RELEASE, WHDF_OPEN_NO_SECTION);
    v2_open_observer = previous_observer;
}
#endif

WHDF_CatalogueCode whdf_catalogue_v2_info(
    const WHDF_CatalogueV2 *catalogue, WHDF_CatalogueV2Info *out)
{
    if (!catalogue || !out)
        return WHDF_CAT_ARGUMENT;
    *out = catalogue->info;
    return WHDF_CAT_OK;
}

static const unsigned char *v2_title_row(
    const WHDF_CatalogueV2 *catalogue, unsigned long index,
    unsigned long *offset)
{
    const unsigned char *titles;
    if (!catalogue || index >= catalogue->info.title_count)
        return NULL;
    *offset = whdf_be32(catalogue->section[2] + index * 4UL);
    titles = catalogue->section[1];
    if (*offset > catalogue->length[1] ||
        catalogue->length[1] - *offset < 12)
        return NULL;
    return titles + *offset;
}

unsigned long whdf_catalogue_v2_title_count(
    const WHDF_CatalogueV2 *catalogue)
{
    return catalogue ? catalogue->info.title_count : 0;
}

WHDF_CatalogueCode whdf_catalogue_v2_title(
    const WHDF_CatalogueV2 *catalogue, unsigned long index,
    WHDF_CatalogueV2TitleView *out)
{
    const unsigned char *row;
    unsigned long offset, display_length;
    if (out)
        memset(out, 0, sizeof(*out));
    row = v2_title_row(catalogue, index, &offset);
    if (!out || !row)
        return WHDF_CAT_ARGUMENT;
    out->title_index = index;
    out->byte_offset = offset;
    out->first_variant = whdf_be32(row);
    out->raw_length = whdf_be16(row + 4);
    out->variant_count = whdf_be16(row + 6);
    out->display_kind = row[8];
    out->display_payload_length = whdf_be16(row + 10);
    out->raw = row + 12;
    out->display_payload = out->raw + out->raw_length;
    if (out->display_kind == 0)
        display_length = out->raw_length;
    else if (out->display_kind == 1)
        display_length = (unsigned long)out->raw_length +
                         out->display_payload_length;
    else
        display_length = out->display_payload_length;
    if (display_length > 0xffffUL)
        return WHDF_CAT_FORMAT;
    out->display_length = (unsigned int)display_length;
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_catalogue_v2_title_next(
    const WHDF_CatalogueV2 *catalogue, WHDF_CatalogueV2Cursor *cursor,
    WHDF_CatalogueV2TitleView *out)
{
    WHDF_CatalogueCode code;
    unsigned long advance;
    if (!catalogue || !cursor || !out)
        return WHDF_CAT_ARGUMENT;
    if (cursor->title_index >= catalogue->info.title_count)
        return WHDF_CAT_ARGUMENT;
    if (cursor->byte_offset !=
        whdf_be32(catalogue->section[2] + cursor->title_index * 4UL))
        return WHDF_CAT_ARGUMENT;
    code = whdf_catalogue_v2_title(
        catalogue, cursor->title_index, out);
    if (code != WHDF_CAT_OK)
        return code;
    if (!v2_add32(12UL, out->raw_length, &advance) ||
        !v2_add32(advance, out->display_payload_length, &advance) ||
        !v2_add32(advance, 1, &advance))
        return WHDF_CAT_FORMAT;
    cursor->byte_offset += advance & ~1UL;
    ++cursor->title_index;
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_catalogue_v2_display(
    const WHDF_CatalogueV2 *catalogue, unsigned long index,
    unsigned char *output, size_t capacity, size_t *written)
{
    WHDF_CatalogueV2TitleView title;
    unsigned long raw_index = 0, insert_index = 0, output_index;
    WHDF_CatalogueCode code;
    if (written)
        *written = 0;
    code = whdf_catalogue_v2_title(catalogue, index, &title);
    if (code != WHDF_CAT_OK || !output)
        return code != WHDF_CAT_OK ? code : WHDF_CAT_ARGUMENT;
    if ((size_t)title.display_length + 1UL > capacity)
        return WHDF_CAT_MEMORY;
    if (title.display_kind == 0) {
        if (title.raw_length)
            memcpy(output, title.raw, title.raw_length);
    } else if (title.display_kind == 1) {
        for (output_index = 0; output_index < title.display_length;
             ++output_index) {
            if (insert_index < title.display_payload_length &&
                title.display_payload[insert_index] == output_index) {
                output[output_index] = ' ';
                ++insert_index;
            } else {
                output[output_index] = title.raw[raw_index++];
            }
        }
    } else if (title.display_payload_length) {
        memcpy(output, title.display_payload, title.display_payload_length);
    }
    output[title.display_length] = 0;
    if (written)
        *written = title.display_length;
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_catalogue_v2_variant(
    const WHDF_CatalogueV2 *catalogue, unsigned long index,
    WHDF_CatalogueV2VariantView *out)
{
    const unsigned char *variant, *archive;
    if (out)
        memset(out, 0, sizeof(*out));
    if (!catalogue || !out || index >= catalogue->info.variant_count)
        return WHDF_CAT_ARGUMENT;
    variant = catalogue->section[3] + index * 12UL;
    out->archive_offset = whdf_be32(variant);
    out->language_mask = whdf_be16(variant + 4);
    out->version_index = whdf_be16(variant + 6);
    out->extension_offset = whdf_be32(variant + 8);
    archive = catalogue->section[4] + out->archive_offset;
    out->size = whdf_be32(archive);
    out->crc32 = whdf_be32(archive + 4);
    out->flags = whdf_be16(archive + 8);
    out->crc_present = (out->flags & 1U) != 0;
    out->crc_valid = (out->flags & 2U) != 0;
    out->title_stripped = (out->flags & 4U) != 0;
    out->expanded_name_length = whdf_be16(archive + 12);
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_catalogue_v2_archive_name(
    const WHDF_CatalogueV2 *catalogue, unsigned long title_index,
    unsigned long variant_index, unsigned char *output,
    size_t capacity, size_t *written)
{
    WHDF_CatalogueV2TitleView title;
    WHDF_CatalogueV2VariantView variant;
    const unsigned char *archive, *encoded, *dictionary;
    unsigned int encoded_length, suffix_count, entries, token_index, copied = 0;
    unsigned long table, suffix_length = 0;
    WHDF_CatalogueCode code;
    if (written)
        *written = 0;
    code = whdf_catalogue_v2_title(catalogue, title_index, &title);
    if (code != WHDF_CAT_OK)
        return code;
    if (variant_index < title.first_variant ||
        variant_index >= title.first_variant + title.variant_count)
        return WHDF_CAT_ARGUMENT;
    code = whdf_catalogue_v2_variant(catalogue, variant_index, &variant);
    if (code != WHDF_CAT_OK)
        return code;
    if (!output ||
        (size_t)variant.expanded_name_length + 1UL > capacity)
        return WHDF_CAT_MEMORY;
    archive = catalogue->section[4] + variant.archive_offset;
    encoded_length = whdf_be16(archive + 10);
    encoded = archive + 14;
    dictionary = catalogue->section[7];
    suffix_count = whdf_be16(dictionary);
    entries = suffix_count + whdf_be16(dictionary + 2);
    table = 4UL + (unsigned long)entries * 6UL;
    if (variant.title_stripped) {
        memcpy(output, title.raw, title.raw_length);
        copied += title.raw_length;
    }
    for (token_index = 0; token_index < encoded_length; ++token_index) {
        unsigned int token = encoded[token_index];
        if (token >= 0x80 && token <= 0x9f) {
            const unsigned char *entry = dictionary + table;
            suffix_length =
                whdf_be16(dictionary + 8UL + (token - 0x80) * 6UL);
            entry += whdf_be32(dictionary + 4UL + (token - 0x80) * 6UL);
            memcpy(output + copied, entry, suffix_length);
            copied += (unsigned int)suffix_length;
        } else if (token == 0xfe) {
            output[copied++] = encoded[++token_index];
        } else {
            output[copied++] = (unsigned char)token;
        }
    }
    if (copied != variant.expanded_name_length)
        return WHDF_CAT_FORMAT;
    output[copied] = 0;
    if (written)
        *written = copied;
    return WHDF_CAT_OK;
}

unsigned long whdf_catalogue_v2_definition_count(
    const WHDF_CatalogueV2 *catalogue)
{
    return catalogue ? (unsigned long)whdf_be16(catalogue->section[5]) : 0;
}

WHDF_CatalogueCode whdf_catalogue_v2_definition(
    const WHDF_CatalogueV2 *catalogue, unsigned int local_reference,
    WHDF_CatalogueV2DefinitionView *out)
{
    const unsigned char *row;
    unsigned long offset;
    if (out)
        memset(out, 0, sizeof(*out));
    if (!catalogue || !out || !local_reference ||
        local_reference > whdf_be16(catalogue->section[5]))
        return WHDF_CAT_ARGUMENT;
    offset = whdf_be32(catalogue->section[6] +
                       (local_reference - 1UL) * 4UL);
    row = catalogue->section[5] + offset;
    out->local_reference = local_reference;
    out->field = row[0];
    out->arcade = row[1];
    out->external_id = whdf_be16(row + 2);
    out->description_length = whdf_be16(row + 4);
    out->base_length = whdf_be16(row + 6);
    out->description = row + 8;
    out->base = out->description + out->description_length;
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_catalogue_v2_find_definition(
    const WHDF_CatalogueV2 *catalogue, unsigned int field,
    unsigned int external_id, WHDF_CatalogueV2DefinitionView *out)
{
    unsigned int count, index;
    if (out)
        memset(out, 0, sizeof(*out));
    if (!catalogue || !out || field >= 24 || !external_id)
        return WHDF_CAT_ARGUMENT;
    count = whdf_be16(catalogue->section[5]);
    for (index = 1; index <= count; ++index) {
        WHDF_CatalogueV2DefinitionView definition;
        if (whdf_catalogue_v2_definition(catalogue, index, &definition) !=
            WHDF_CAT_OK)
            return WHDF_CAT_FORMAT;
        if (definition.field == field &&
            definition.external_id == external_id) {
            *out = definition;
            return WHDF_CAT_OK;
        }
    }
    return WHDF_CAT_ARGUMENT;
}

WHDF_CatalogueCode whdf_catalogue_v2_extension(
    const WHDF_CatalogueV2 *catalogue, unsigned long byte_offset,
    WHDF_CatalogueV2ExtensionView *out)
{
    const unsigned char *row;
    unsigned int facts;
    unsigned long raw, cursor = 4, count, index = 0;
    if (out)
        memset(out, 0, sizeof(*out));
    if (!catalogue || !out || byte_offset == V2_MISSING32 ||
        byte_offset < 4 || (byte_offset & 1UL) ||
        byte_offset > catalogue->length[8] ||
        catalogue->length[8] - byte_offset < 6)
        return WHDF_CAT_ARGUMENT;
    count = whdf_be32(catalogue->section[8]);
    while (cursor < byte_offset && index < count) {
        facts = whdf_be16(catalogue->section[8] + cursor);
        if (!v2_multiply32(facts, 13, &raw) ||
            !v2_add32(6, raw, &raw) ||
            !v2_add32(raw, 1, &raw))
            return WHDF_CAT_FORMAT;
        cursor += raw & ~1UL;
        ++index;
    }
    if (cursor != byte_offset || index >= count)
        return WHDF_CAT_ARGUMENT;
    row = catalogue->section[8] + byte_offset;
    facts = whdf_be16(row);
    if (!v2_multiply32(facts, 13, &raw) ||
        !v2_add32(6, raw, &raw) ||
        raw > catalogue->length[8] - byte_offset)
        return WHDF_CAT_FORMAT;
    out->byte_offset = byte_offset;
    out->fact_count = facts;
    out->source_platform = whdf_be16(row + 2);
    out->resolved_platform = whdf_be16(row + 4);
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_catalogue_v2_fact(
    const WHDF_CatalogueV2 *catalogue, unsigned long byte_offset,
    unsigned int fact_index, WHDF_CatalogueV2FactView *out)
{
    WHDF_CatalogueV2ExtensionView extension;
    const unsigned char *fact;
    WHDF_CatalogueCode code = whdf_catalogue_v2_extension(
        catalogue, byte_offset, &extension);
    if (out)
        memset(out, 0, sizeof(*out));
    if (code != WHDF_CAT_OK || !out ||
        fact_index >= extension.fact_count)
        return code != WHDF_CAT_OK ? code : WHDF_CAT_ARGUMENT;
    fact = catalogue->section[8] + byte_offset + 6UL +
           (unsigned long)fact_index * 13UL;
    out->field = fact[0];
    out->local_definition = whdf_be16(fact + 1);
    out->qualifier = whdf_be16(fact + 3);
    out->number = whdf_be32(fact + 5);
    out->strength = fact[9];
    out->conflict = fact[10];
    out->occurrences = whdf_be16(fact + 11);
    return WHDF_CAT_OK;
}

unsigned long whdf_catalogue_v2_dictionary_count(
    const WHDF_CatalogueV2 *catalogue, int versions)
{
    if (!catalogue)
        return 0;
    return whdf_be16(catalogue->section[7] + (versions ? 2 : 0));
}

WHDF_CatalogueCode whdf_catalogue_v2_dictionary(
    const WHDF_CatalogueV2 *catalogue, int versions, unsigned int index,
    const unsigned char **bytes, unsigned int *length)
{
    const unsigned char *section;
    unsigned int suffixes, versions_count, entries, actual;
    unsigned long table;
    if (bytes)
        *bytes = NULL;
    if (length)
        *length = 0;
    if (!catalogue || !bytes || !length)
        return WHDF_CAT_ARGUMENT;
    section = catalogue->section[7];
    suffixes = whdf_be16(section);
    versions_count = whdf_be16(section + 2);
    if (index >= (versions ? versions_count : suffixes))
        return WHDF_CAT_ARGUMENT;
    entries = suffixes + versions_count;
    actual = (versions ? suffixes : 0) + index;
    table = 4UL + (unsigned long)entries * 6UL;
    *length = whdf_be16(section + 8UL + actual * 6UL);
    *bytes = section + table +
             whdf_be32(section + 4UL + actual * 6UL);
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_catalogue_v2_prefix(
    const WHDF_CatalogueV2 *catalogue, unsigned long index,
    unsigned int *key, unsigned long *first_byte,
    unsigned long *past_byte)
{
    unsigned long key_bytes, ranges;
    if (key)
        *key = 0;
    if (first_byte)
        *first_byte = 0;
    if (past_byte)
        *past_byte = 0;
    if (!catalogue || !key || !first_byte || !past_byte ||
        index >= catalogue->info.prefix_count)
        return WHDF_CAT_ARGUMENT;
    key_bytes = catalogue->info.prefix_count * 2UL;
    ranges = (key_bytes + 3UL) & ~3UL;
    *key = whdf_be16(catalogue->section[0] + index * 2UL);
    *first_byte = whdf_be32(catalogue->section[0] + ranges + index * 4UL);
    *past_byte = whdf_be32(
        catalogue->section[0] + ranges + (index + 1UL) * 4UL);
    return WHDF_CAT_OK;
}

unsigned long whdf_catalogue_v2_exception_count(
    const WHDF_CatalogueV2 *catalogue)
{
    return catalogue ? whdf_be32(catalogue->section[9]) : 0;
}

WHDF_CatalogueCode whdf_catalogue_v2_exception(
    const WHDF_CatalogueV2 *catalogue, unsigned long index,
    WHDF_CatalogueV2ExceptionView *out)
{
    const unsigned char *row;
    if (out)
        memset(out, 0, sizeof(*out));
    if (!catalogue || !out ||
        index >= whdf_be32(catalogue->section[9]))
        return WHDF_CAT_ARGUMENT;
    row = catalogue->section[9] + 4UL + index * 8UL;
    out->kind = row[0];
    out->prefix = whdf_be16(row + 2);
    out->title_index = whdf_be32(row + 4);
    return WHDF_CAT_OK;
}

/*
 * Private test seam: compare resident bytes without returning writable data.
 * The reader test declares this function locally.
 */
unsigned long whdf_catalogue_v2_test_section_digest(
    const WHDF_CatalogueV2 *catalogue, unsigned int section_id)
{
    unsigned long hash = 2166136261UL, index;
    const unsigned char *bytes;
    if (!catalogue || !section_id ||
        section_id > V2_CORE_SECTION_COUNT)
        return 0;
    bytes = catalogue->section[section_id - 1];
    for (index = 0; index < catalogue->length[section_id - 1]; ++index) {
        hash ^= bytes[index];
        hash *= 16777619UL;
    }
    return hash;
}
