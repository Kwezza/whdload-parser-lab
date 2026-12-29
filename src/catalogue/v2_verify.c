/*
 * Complete bounded verification for catalogue v2 installation candidates.
 * Sections are checked independently and no whole-image copy is retained.
 */
#include "catalogue.h"
#include "memory.h"
#define WHDF_CATALOGUE_IO_SCOPE
#include "catalogue_io.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define V2_FIXED_HEADER 72UL
#define V2_DIRECTORY_ENTRY 12UL
#define V2_SECTION_COUNT 10U
#define V2_DEFAULT_WORKSPACE (1024UL * 1024UL)
#define V2_MISSING32 0xffffffffUL

typedef struct V2Entry {
    unsigned int id, flags;
    unsigned long offset, length;
} V2Entry;

typedef struct V2Image {
    unsigned long title_count, variant_count, archive_count, prefix_count;
    V2Entry sections[V2_SECTION_COUNT];
} V2Image;

typedef struct V2Workspace {
    size_t limit, used, peak;
} V2Workspace;

static WHDF_CatalogueV2Stats v2_verifier_stats;
#if WHDF_MEMDEBUG
static int v2_force_hash_collision;
#endif

static int v2_add(unsigned long left, unsigned long right, unsigned long *out)
{
    if (right > 0xffffffffUL - left)
        return 0;
    *out = left + right;
    return 1;
}

static int v2_multiply(unsigned long left, unsigned long right,
                       unsigned long *out)
{
    if (left && right > 0xffffffffUL / left)
        return 0;
    *out = left * right;
    return 1;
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

static void *v2_alloc(V2Workspace *workspace, size_t size, int zero)
{
    void *block;
    if (size > workspace->limit - workspace->used)
        return NULL;
    block = zero ? whdf_calloc(size, 1) : whdf_malloc(size);
    if (block) {
        workspace->used += size;
        if (workspace->used > workspace->peak)
            workspace->peak = workspace->used;
    }
    return block;
}

static void v2_free(V2Workspace *workspace, void *block, size_t size)
{
    if (block) {
        whdf_free(block);
        workspace->used -= size;
    }
}

static WHDF_CatalogueCode v2_seek(FILE *file, unsigned long offset)
{
    if (offset > LONG_MAX || fseek(file, (long)offset, SEEK_SET) != 0)
        return WHDF_CAT_IO;
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode v2_read(FILE *file, void *bytes, size_t length)
{
    return fread(bytes, 1, length, file) == length ?
        WHDF_CAT_OK : WHDF_CAT_IO;
}

static WHDF_CatalogueCode v2_load(FILE *file, V2Workspace *workspace,
                                  const V2Entry *section,
                                  unsigned char **bytes_out)
{
    unsigned char *bytes = NULL;
    WHDF_CatalogueCode code;
    if (section->length > (unsigned long)(size_t)-1)
        return WHDF_CAT_MEMORY;
    if (section->length) {
        bytes = (unsigned char *)v2_alloc(workspace, (size_t)section->length, 0);
        if (!bytes)
            return WHDF_CAT_MEMORY;
        code = v2_seek(file, section->offset);
        if (code == WHDF_CAT_OK)
            code = v2_read(file, bytes, (size_t)section->length);
        if (code != WHDF_CAT_OK) {
            v2_free(workspace, bytes, (size_t)section->length);
            return code;
        }
    }
    *bytes_out = bytes;
    return WHDF_CAT_OK;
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

static int v2_literal_is_insert_only(
    const unsigned char *raw, size_t raw_length,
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
    int compared;
    for (index = 0; index < common; ++index) {
        unsigned int a = v2_fold(left[index]);
        unsigned int b = v2_fold(right[index]);
        if (a != b)
            return a < b ? -1 : 1;
    }
    if (left_length != right_length)
        return left_length < right_length ? -1 : 1;
    compared = memcmp(left, right, left_length);
    return compared < 0 ? -1 : compared > 0 ? 1 : 0;
}

static int v2_entry_compare_offset(const void *left, const void *right)
{
    const V2Entry *a = (const V2Entry *)left, *b = (const V2Entry *)right;
    if (a->offset != b->offset)
        return a->offset < b->offset ? -1 : 1;
    if (a->id != b->id)
        return a->id < b->id ? -1 : 1;
    return 0;
}

static unsigned long v2_align4(unsigned long value)
{
    return (value + 3UL) & ~3UL;
}

static WHDF_CatalogueCode v2_directory(
    FILE *file, unsigned long file_size, V2Workspace *workspace,
    const WHDF_CatalogueControl *control, V2Image *image)
{
    unsigned char fixed[V2_FIXED_HEADER];
    unsigned char *directory = NULL;
    V2Entry *entries = NULL;
    unsigned long header_size, directory_bytes, expected, count_bytes;
    unsigned int count, index, previous_id = 0;
    size_t entry_storage;
    WHDF_CatalogueCode code = v2_poll(control);
    if (code != WHDF_CAT_OK)
        return code;
    if (file_size < V2_FIXED_HEADER)
        return WHDF_CAT_FORMAT;
    code = v2_seek(file, 0);
    if (code == WHDF_CAT_OK)
        code = v2_read(file, fixed, sizeof(fixed));
    if (code != WHDF_CAT_OK)
        return code;
    if (memcmp(fixed, "WHDFV2\0\0", 8) != 0)
        return WHDF_CAT_FORMAT;
    if (whdf_be16(fixed + 8) != 2 || whdf_be16(fixed + 10) != 1)
        return WHDF_CAT_UNSUPPORTED;
    count = whdf_be16(fixed + 14);
    if (count < V2_SECTION_COUNT ||
        !v2_multiply(count, V2_DIRECTORY_ENTRY, &directory_bytes) ||
        !v2_add(V2_FIXED_HEADER, directory_bytes, &header_size) ||
        whdf_be16(fixed + 12) != header_size ||
        header_size > file_size ||
        whdf_be32(fixed + 16) != file_size ||
        whdf_be32(fixed + 56) != 1 || whdf_be32(fixed + 60) != 0 ||
        whdf_be32(fixed + 68) != 0)
        return WHDF_CAT_FORMAT;
    image->title_count = whdf_be32(fixed + 40);
    image->variant_count = whdf_be32(fixed + 44);
    image->archive_count = whdf_be32(fixed + 48);
    image->prefix_count = whdf_be32(fixed + 52);
    if (image->variant_count != image->archive_count)
        return WHDF_CAT_FORMAT;
    entry_storage = (size_t)count * sizeof(*entries);
    if (entry_storage / sizeof(*entries) != count)
        return WHDF_CAT_FORMAT;
    entries = (V2Entry *)v2_alloc(workspace, entry_storage, 0);
    directory = (unsigned char *)v2_alloc(
        workspace, (size_t)directory_bytes, 0);
    if ((count && !entries) || (directory_bytes && !directory))
        code = WHDF_CAT_MEMORY;
    if (code == WHDF_CAT_OK)
        code = v2_read(file, directory, (size_t)directory_bytes);
    if (code != WHDF_CAT_OK)
        goto done;
    memset(image->sections, 0, sizeof(image->sections));
    for (index = 0; index < count; ++index) {
        const unsigned char *row = directory + index * V2_DIRECTORY_ENTRY;
        V2Entry *entry = entries + index;
        if ((index & 255U) == 0 &&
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
        if (entry->id <= V2_SECTION_COUNT) {
            if (entry->flags != 1) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
            image->sections[entry->id - 1] = *entry;
        } else if (entry->flags & 1U) {
            code = WHDF_CAT_UNSUPPORTED;
            goto done;
        }
    }
    for (index = 0; index < V2_SECTION_COUNT; ++index) {
        if (!image->sections[index].id) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
    }
    qsort(entries, count, sizeof(*entries), v2_entry_compare_offset);
    expected = header_size;
    for (index = 0; index < count; ++index) {
        V2Entry *entry = entries + index;
        unsigned long canonical;
        unsigned long end;
        if (expected > 0xfffffffcUL) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        canonical = v2_align4(expected);
        if (entry->offset != canonical || !v2_add(entry->offset,
                                                  entry->length, &end) ||
            end > file_size) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        if (entry->offset > expected) {
            unsigned char padding[3];
            unsigned long padding_length = entry->offset - expected;
            unsigned long cursor;
            code = v2_seek(file, expected);
            if (code != WHDF_CAT_OK)
                goto done;
            code = v2_read(file, padding, (size_t)padding_length);
            if (code != WHDF_CAT_OK)
                goto done;
            for (cursor = 0; cursor < padding_length; ++cursor)
                if (padding[cursor]) {
                    code = WHDF_CAT_FORMAT;
                    goto done;
                }
        }
        expected = end;
    }
    if (expected != file_size)
        code = WHDF_CAT_FORMAT;
    count_bytes = expected;
    (void)count_bytes;
done:
    v2_free(workspace, directory, (size_t)directory_bytes);
    v2_free(workspace, entries, entry_storage);
    return code;
}

static WHDF_CatalogueCode v2_crc(FILE *file, unsigned long file_size,
                                 const WHDF_CatalogueControl *control)
{
    unsigned char buffer[4096];
    unsigned char stored[4];
    unsigned long absolute = 0, crc = 0xffffffffUL, expected;
    size_t count, index;
    unsigned int bit;
    WHDF_CatalogueCode code = v2_seek(file, 64);
    if (code == WHDF_CAT_OK)
        code = v2_read(file, stored, sizeof(stored));
    if (code != WHDF_CAT_OK)
        return code;
    expected = whdf_be32(stored);
    code = v2_seek(file, 0);
    if (code != WHDF_CAT_OK)
        return code;
    while (absolute < file_size) {
        if ((absolute & 16383UL) == 0 &&
            (code = v2_poll(control)) != WHDF_CAT_OK)
            return code;
        count = (size_t)(file_size - absolute > sizeof(buffer) ?
                         sizeof(buffer) : file_size - absolute);
        code = v2_read(file, buffer, count);
        if (code != WHDF_CAT_OK)
            return code;
        for (index = 0; index < count; ++index) {
            unsigned int byte = absolute + index >= 64 &&
                absolute + index <= 67 ? 0 : buffer[index];
            crc ^= byte;
            for (bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^
                    ((0UL - (crc & 1UL)) & 0xedb88320UL);
        }
        absolute += (unsigned long)count;
    }
    return (crc ^ 0xffffffffUL) == expected ?
        WHDF_CAT_OK : WHDF_CAT_INTEGRITY;
}

typedef struct V2Exceptions {
    unsigned char *bytes;
    unsigned long count;
} V2Exceptions;

static WHDF_CatalogueCode v2_exception(
    FILE *file, V2Workspace *workspace, const V2Image *image,
    V2Exceptions *out)
{
    unsigned char *bytes = NULL;
    const V2Entry *section = image->sections + 9;
    unsigned long count, raw, aligned, previous_title = 0;
    unsigned int previous_kind = 0;
    WHDF_CatalogueCode code;
    if (section->length < 4)
        return WHDF_CAT_FORMAT;
    code = v2_load(file, workspace, section, &bytes);
    if (code != WHDF_CAT_OK)
        return code;
    count = whdf_be32(bytes);
    if (!v2_multiply(count, 8, &raw) || !v2_add(4, raw, &raw) ||
        !v2_add(raw, 3, &aligned)) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    aligned &= ~3UL;
    if (aligned != section->length ||
        (image->title_count <= 0x7fffffffUL &&
         count > image->title_count * 2UL)) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    {
        unsigned long index;
        for (index = 0; index < count; ++index) {
            const unsigned char *row = bytes + 4 + index * 8;
            unsigned long title = whdf_be32(row + 4);
            unsigned int kind = row[0];
            if ((kind != 1 && kind != 2) || row[1] ||
                title >= image->title_count ||
                (index && (title < previous_title ||
                 (title == previous_title && kind <= previous_kind)))) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
            previous_title = title;
            previous_kind = kind;
        }
    }
    while (raw < section->length) {
        if (bytes[raw++]) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
    }
    out->bytes = bytes;
    out->count = count;
    return WHDF_CAT_OK;
done:
    v2_free(workspace, bytes, (size_t)section->length);
    return code;
}

static int v2_exception_expected(const V2Exceptions *exceptions,
                                 unsigned long *cursor,
                                 unsigned long title, unsigned int kind,
                                 unsigned int prefix)
{
    const unsigned char *row;
    if (*cursor >= exceptions->count)
        return 0;
    row = exceptions->bytes + 4 + (*cursor)++ * 8;
    return row[0] == kind && whdf_be16(row + 2) == prefix &&
           whdf_be32(row + 4) == title;
}

static const unsigned char *v2_title_at(const unsigned char *titles,
                                        unsigned long length,
                                        unsigned long *cursor,
                                        unsigned int *raw_length,
                                        unsigned int *display_length,
                                        unsigned int *kind,
                                        unsigned long *first_variant,
                                        unsigned int *variant_count)
{
    const unsigned char *row;
    unsigned long raw_size;
    if (*cursor > length || length - *cursor < 12)
        return NULL;
    row = titles + *cursor;
    *raw_length = whdf_be16(row + 4);
    *display_length = whdf_be16(row + 10);
    *kind = row[8];
    *first_variant = whdf_be32(row);
    *variant_count = whdf_be16(row + 6);
    if (*raw_length == 0)
        return NULL;
    raw_size = 12UL + *raw_length + *display_length;
    if (raw_size > length - *cursor)
        return NULL;
    return row;
}

static WHDF_CatalogueCode v2_titles(
    FILE *file, V2Workspace *workspace, const V2Image *image,
    const WHDF_CatalogueControl *control, const V2Exceptions *exceptions,
    unsigned char **titles_out, unsigned char **offsets_out)
{
    const V2Entry *title_section = image->sections + 1;
    const V2Entry *offset_section = image->sections + 2;
    unsigned char *titles = NULL, *offsets = NULL;
    unsigned long expected_offsets, cursor = 0, exception_cursor = 0;
    unsigned long variant_cursor = 0, previous_start = 0;
    size_t previous_length = 0;
    int have_previous = 0;
    unsigned long index;
    WHDF_CatalogueCode code;
    if (!v2_multiply(image->title_count, 4, &expected_offsets) ||
        expected_offsets != offset_section->length ||
        (title_section->length & 1UL)) {
        return WHDF_CAT_FORMAT;
    }
    code = v2_load(file, workspace, title_section, &titles);
    if (code != WHDF_CAT_OK)
        return code;
    code = v2_load(file, workspace, offset_section, &offsets);
    if (code != WHDF_CAT_OK)
        goto done;
    for (index = 0; index < image->title_count; ++index) {
        const unsigned char *row, *raw, *payload;
        unsigned int raw_length, payload_length, kind, variants;
        unsigned long first_variant, raw_end, record_end, display_length;
        if ((index & 255UL) == 0 &&
            (code = v2_poll(control)) != WHDF_CAT_OK)
            goto done;
        row = v2_title_at(titles, title_section->length, &cursor,
                          &raw_length, &payload_length, &kind,
                          &first_variant, &variants);
        if (!row || row[9] || kind > 3 || variants == 0 ||
            first_variant != variant_cursor ||
            variants > image->variant_count - variant_cursor ||
            whdf_be32(offsets + index * 4) != cursor) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        variant_cursor += variants;
        raw = row + 12;
        payload = raw + raw_length;
        if (memchr(raw, 0, raw_length)) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        if (kind == 0) {
            if (payload_length) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
            display_length = raw_length;
        } else if (kind == 1) {
            unsigned int position, previous = 0;
            if (!payload_length) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
            for (position = 0; position < payload_length; ++position) {
                if (position && payload[position] <= previous) {
                    code = WHDF_CAT_FORMAT;
                    goto done;
                }
                previous = payload[position];
            }
            display_length = raw_length + payload_length;
            {
                unsigned long output_index = 0, raw_index = 0;
                unsigned int insertion = 0;
                while (output_index < display_length) {
                    unsigned int expected_space =
                        insertion < payload_length &&
                        payload[insertion] == output_index;
                    if (!expected_space) {
                        if (raw_index >= raw_length) {
                            code = WHDF_CAT_FORMAT;
                            goto done;
                        }
                        ++raw_index;
                    } else {
                        if (raw_index < raw_length &&
                            raw[raw_index] == ' ') {
                            code = WHDF_CAT_FORMAT;
                            goto done;
                        }
                        ++insertion;
                    }
                    ++output_index;
                }
                if (raw_index != raw_length || insertion != payload_length) {
                    code = WHDF_CAT_FORMAT;
                    goto done;
                }
            }
        } else {
            if (!payload_length ||
                v2_literal_is_insert_only(raw, raw_length,
                                          payload, payload_length) ||
                (kind == 2) !=
                    v2_normalise_equal(raw, raw_length,
                                       payload, payload_length)) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
            display_length = payload_length;
        }
        if (have_previous &&
            v2_raw_compare(titles + previous_start, previous_length,
                           raw, raw_length) >= 0) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        previous_start = cursor + 12;
        previous_length = raw_length;
        have_previous = 1;
        {
            unsigned int raw_prefix = v2_raw_prefix(raw, raw_length);
            unsigned int significant = v2_search_prefix(raw, raw_length);
            if (raw_prefix != significant &&
                !v2_exception_expected(exceptions, &exception_cursor,
                                        index, 1, significant)) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
            if (kind == 3 &&
                !v2_exception_expected(exceptions, &exception_cursor,
                                        index, 2,
                                        v2_search_prefix(payload,
                                                         payload_length))) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
        }
        raw_end = 12UL + raw_length + payload_length;
        record_end = (raw_end + 1UL) & ~1UL;
        if (record_end > title_section->length - cursor)
            record_end = 0;
        if (!record_end ||
            (record_end > raw_end && row[raw_end] != 0)) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        cursor += record_end;
    }
    if (variant_cursor != image->variant_count ||
        exception_cursor != exceptions->count ||
        cursor > title_section->length ||
        v2_align4(cursor) != title_section->length) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    while (cursor < title_section->length) {
        if (titles[cursor++]) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
    }
    *titles_out = titles;
    *offsets_out = offsets;
    return WHDF_CAT_OK;
done:
    v2_free(workspace, offsets, (size_t)offset_section->length);
    v2_free(workspace, titles, (size_t)title_section->length);
    return code;
}

static WHDF_CatalogueCode v2_prefixes(
    FILE *file, V2Workspace *workspace, const V2Image *image,
    const unsigned char *titles, unsigned long title_length)
{
    const V2Entry *section = image->sections;
    unsigned char *bytes = NULL;
    unsigned long key_bytes, expected, boundaries, title_cursor = 0;
    unsigned long prefix_index = 0;
    unsigned int previous = 0;
    WHDF_CatalogueCode code;
    if (image->prefix_count == 0xffffffffUL ||
        !v2_multiply(image->prefix_count, 2, &key_bytes) ||
        !v2_add(key_bytes, 3, &key_bytes) ||
        !v2_multiply(image->prefix_count + 1UL, 4, &boundaries) ||
        !v2_add(key_bytes & ~3UL, boundaries, &expected) ||
        expected != section->length)
        return WHDF_CAT_FORMAT;
    key_bytes &= ~3UL;
    code = v2_load(file, workspace, section, &bytes);
    if (code != WHDF_CAT_OK)
        return code;
    for (prefix_index = 0; prefix_index < image->prefix_count; ++prefix_index) {
        unsigned int key = whdf_be16(bytes + prefix_index * 2);
        if (prefix_index && key <= previous) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        previous = key;
    }
    prefix_index = image->prefix_count * 2UL;
    while (prefix_index < key_bytes)
        if (bytes[prefix_index++]) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
    if (image->prefix_count == 0) {
        if (image->title_count || whdf_be32(bytes + key_bytes) != 0) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        code = WHDF_CAT_OK;
        goto done;
    }
    {
        unsigned long group = 0, title = 0;
        unsigned int current_key = 0;
        int have_key = 0;
        while (title < image->title_count) {
            unsigned int raw_length, display_length, kind, variants;
            unsigned long first_variant;
            const unsigned char *row = v2_title_at(
                titles, title_length, &title_cursor, &raw_length,
                &display_length, &kind, &first_variant, &variants);
            unsigned int key;
            unsigned long raw_record;
            if (!row) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
            key = v2_raw_prefix(row + 12, raw_length);
            if (!have_key || key != current_key) {
                if (group >= image->prefix_count ||
                    key != whdf_be16(bytes + group * 2) ||
                    whdf_be32(bytes + key_bytes + group * 4) !=
                        title_cursor) {
                    code = WHDF_CAT_FORMAT;
                    goto done;
                }
                current_key = key;
                have_key = 1;
                ++group;
            }
            raw_record = (12UL + raw_length + display_length + 1UL) & ~1UL;
            title_cursor += raw_record;
            ++title;
        }
        if (group != image->prefix_count ||
            whdf_be32(bytes + key_bytes + group * 4) != title_length) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
    }
done:
    v2_free(workspace, bytes, (size_t)section->length);
    return code;
}

static WHDF_CatalogueCode v2_dictionaries(
    FILE *file, V2Workspace *workspace, const V2Image *image,
    unsigned char **bytes_out, unsigned int *suffix_count_out,
    unsigned int *version_count_out)
{
    const V2Entry *section = image->sections + 7;
    unsigned char *bytes = NULL;
    unsigned long entries, table, payload = 0, expected;
    unsigned int index, suffix_count, version_count;
    WHDF_CatalogueCode code;
    if (section->length < 4)
        return WHDF_CAT_FORMAT;
    code = v2_load(file, workspace, section, &bytes);
    if (code != WHDF_CAT_OK)
        return code;
    suffix_count = whdf_be16(bytes);
    version_count = whdf_be16(bytes + 2);
    if (suffix_count > 32 ||
        !v2_add(suffix_count, version_count, &entries) ||
        !v2_multiply(entries, 6, &table) || !v2_add(4, table, &table) ||
        table > section->length) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    for (index = 0; index < entries; ++index) {
        unsigned long offset = whdf_be32(bytes + 4 + index * 6);
        unsigned int length = whdf_be16(bytes + 8 + index * 6);
        if (offset != payload || !length || !v2_add(payload, length, &payload) ||
            payload > section->length - table) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
    }
    if (!v2_add(table, payload, &expected) ||
        v2_align4(expected) != section->length) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    while (expected < section->length)
        if (bytes[expected++]) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
    *bytes_out = bytes;
    *suffix_count_out = suffix_count;
    *version_count_out = version_count;
    return WHDF_CAT_OK;
done:
    v2_free(workspace, bytes, (size_t)section->length);
    return code;
}

static WHDF_CatalogueCode v2_definitions(
    FILE *file, V2Workspace *workspace, const V2Image *image,
    unsigned char **bytes_out, unsigned char **offsets_out,
    unsigned int *count_out)
{
    const V2Entry *definition_section = image->sections + 5;
    const V2Entry *offset_section = image->sections + 6;
    unsigned char *bytes = NULL, *offsets = NULL;
    unsigned long cursor = 2, expected_offsets;
    unsigned int count, previous_field = 0, previous_id = 0, index;
    WHDF_CatalogueCode code;
    if (definition_section->length < 2)
        return WHDF_CAT_FORMAT;
    code = v2_load(file, workspace, definition_section, &bytes);
    if (code != WHDF_CAT_OK)
        return code;
    count = whdf_be16(bytes);
    if (!v2_multiply(count, 4, &expected_offsets) ||
        expected_offsets != offset_section->length) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    code = v2_load(file, workspace, offset_section, &offsets);
    if (code != WHDF_CAT_OK)
        goto done;
    for (index = 0; index < count; ++index) {
        const unsigned char *row;
        unsigned int field, id, description, base;
        unsigned long raw, end;
        if (cursor > definition_section->length ||
            definition_section->length - cursor < 8 ||
            whdf_be32(offsets + index * 4) != cursor) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        row = bytes + cursor;
        field = row[0];
        id = whdf_be16(row + 2);
        description = whdf_be16(row + 4);
        base = whdf_be16(row + 6);
        if (field >= 24 || row[1] > 1 || !id ||
            (index && (field < previous_field ||
             (field == previous_field && id <= previous_id))) ||
            !v2_add(8UL, description, &raw) ||
            !v2_add(raw, base, &raw) ||
            raw > definition_section->length - cursor) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        if (memchr(row + 8, 0, description) ||
            memchr(row + 8 + description, 0, base)) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        end = (raw + 1UL) & ~1UL;
        if (end > definition_section->length - cursor ||
            (end > raw && row[raw])) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        previous_field = field;
        previous_id = id;
        cursor += end;
    }
    if (v2_align4(cursor) != definition_section->length) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    while (cursor < definition_section->length)
        if (bytes[cursor++]) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
    *bytes_out = bytes;
    *offsets_out = offsets;
    *count_out = count;
    return WHDF_CAT_OK;
done:
    v2_free(workspace, offsets, (size_t)offset_section->length);
    v2_free(workspace, bytes, (size_t)definition_section->length);
    return code;
}

static int v2_definition_field(const unsigned char *bytes,
                                const unsigned char *offsets,
                                unsigned int count, unsigned int reference,
                                unsigned int expected)
{
    unsigned long offset;
    if (!reference)
        return 1;
    if (reference > count)
        return 0;
    offset = whdf_be32(offsets + (reference - 1U) * 4U);
    return bytes[offset] == expected;
}

static unsigned long v2_payload_hash(const unsigned char *bytes,
                                     unsigned long length)
{
#if WHDF_MEMDEBUG
    if (v2_force_hash_collision)
        return 0;
#endif
    unsigned long hash = 2166136261UL, index;
    for (index = 0; index < length; ++index) {
        hash ^= bytes[index];
        hash *= 16777619UL;
    }
    return hash;
}

static unsigned long v2_bucket_power(unsigned long count)
{
    unsigned long result = 16;
    while (count > result / 2UL && result < 0x40000000UL)
        result <<= 1;
    return result;
}

static unsigned long v2_find_start(const unsigned long *starts,
                                   unsigned long count,
                                   unsigned long reference)
{
    unsigned long low = 0, high = count;
    while (low < high) {
        unsigned long middle = low + (high - low) / 2;
        if (starts[middle] < reference)
            low = middle + 1;
        else
            high = middle;
    }
    return low;
}

static WHDF_CatalogueCode v2_extensions(
    FILE *file, V2Workspace *workspace, const V2Image *image,
    const unsigned char *definitions, const unsigned char *definition_offsets,
    unsigned int definition_count, const unsigned char *variants,
    const WHDF_CatalogueControl *control)
{
    const V2Entry *section = image->sections + 8;
    unsigned char *extensions = NULL, *seen = NULL;
    unsigned long *starts = NULL, *next = NULL, *buckets = NULL;
    unsigned long count, cursor = 4, index, bucket_count = 0, unique_cursor = 0;
    unsigned long starts_bytes, next_bytes, bucket_bytes;
    WHDF_CatalogueCode code;
    if (section->length < 4)
        return WHDF_CAT_FORMAT;
    code = v2_load(file, workspace, section, &extensions);
    if (code != WHDF_CAT_OK)
        return code;
    count = whdf_be32(extensions);
    v2_verifier_stats.extension_inputs = count;
    v2_verifier_stats.prior_pair_checks =
        count > 0 && count - 1UL <= 0xffffffffUL / count ?
            count * (count - 1UL) / 2UL : 0;
    if (!v2_multiply(count, sizeof(*starts), &starts_bytes) ||
        !v2_multiply(count, sizeof(*next), &next_bytes) ||
        starts_bytes > workspace->limit - workspace->used ||
        next_bytes > workspace->limit - workspace->used - starts_bytes)
        code = WHDF_CAT_MEMORY;
    else {
        bucket_count = v2_bucket_power(count);
        if (!v2_multiply(bucket_count, sizeof(*buckets), &bucket_bytes) ||
            count > workspace->limit - workspace->used - starts_bytes -
                    next_bytes ||
            bucket_bytes > workspace->limit - workspace->used - starts_bytes -
                           next_bytes - count) {
            code = WHDF_CAT_MEMORY;
        }
    }
    if (code != WHDF_CAT_OK)
        goto done;
    if (count) {
        starts = (unsigned long *)v2_alloc(workspace, (size_t)starts_bytes, 0);
        next = (unsigned long *)v2_alloc(workspace, (size_t)next_bytes, 0);
        seen = (unsigned char *)v2_alloc(workspace, (size_t)count, 1);
    }
    if (bucket_count)
        buckets = (unsigned long *)v2_alloc(
            workspace, (size_t)bucket_bytes, 0);
    if ((count && (!starts || !next || !seen)) || !buckets) {
        code = WHDF_CAT_MEMORY;
        goto done;
    }
    memset(buckets, 0xff, (size_t)bucket_bytes);
    memset(next, 0xff, (size_t)next_bytes);
    for (index = 0; index < count; ++index) {
        const unsigned char *payload;
        unsigned int facts, fact_index;
        unsigned long raw_length, record_length, hash, chain;
        if ((index & 255UL) == 0 &&
            (code = v2_poll(control)) != WHDF_CAT_OK)
            goto done;
        if (cursor & 1UL ||
            cursor > section->length ||
            section->length - cursor < 6) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        payload = extensions + cursor;
        facts = whdf_be16(payload);
        if (!v2_multiply(facts, 13, &raw_length) ||
            !v2_add(6, raw_length, &raw_length) ||
            raw_length > section->length - cursor) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        if (!v2_definition_field(definitions, definition_offsets,
                                 definition_count, whdf_be16(payload + 2), 2) ||
            !v2_definition_field(definitions, definition_offsets,
                                 definition_count, whdf_be16(payload + 4), 2)) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        for (fact_index = 0; fact_index < facts; ++fact_index) {
            const unsigned char *fact = payload + 6 + fact_index * 13;
            unsigned int field = fact[0], reference = whdf_be16(fact + 1);
            unsigned int qualifier = whdf_be16(fact + 3);
            if (field >= 24 || fact[9] > 2 ||
                !v2_definition_field(definitions, definition_offsets,
                                     definition_count, reference, field) ||
                (qualifier && !(
                    (field == 4 &&
                     v2_definition_field(definitions, definition_offsets,
                                         definition_count, qualifier, 5)) ||
                    (field == 8 && qualifier <= 3)))) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
        }
        record_length = (raw_length + 1UL) & ~1UL;
        if (record_length > section->length - cursor ||
            (record_length > raw_length && payload[raw_length])) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        starts[index] = cursor;
        hash = v2_payload_hash(payload, raw_length);
        chain = buckets[hash & (bucket_count - 1UL)];
        while (chain != V2_MISSING32) {
            unsigned long prior_start = starts[chain];
            unsigned int prior_facts = whdf_be16(extensions + prior_start);
            unsigned long prior_length = 6UL + prior_facts * 13UL;
            ++v2_verifier_stats.hash_probes;
            if (prior_length == raw_length &&
                v2_payload_hash(extensions + prior_start, prior_length) == hash &&
                (++v2_verifier_stats.payload_comparisons,
                 v2_verifier_stats.payload_bytes += raw_length,
                 memcmp(extensions + prior_start, payload,
                        (size_t)raw_length) == 0)) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
            chain = next[chain];
        }
        next[index] = buckets[hash & (bucket_count - 1UL)];
        buckets[hash & (bucket_count - 1UL)] = index;
        cursor += record_length;
    }
    if (v2_align4(cursor) != section->length) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    while (cursor < section->length)
        if (extensions[cursor++]) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
    for (index = 0; index < image->variant_count; ++index) {
        unsigned long reference = whdf_be32(variants + index * 12 + 8);
        unsigned long found;
        if (reference == V2_MISSING32)
            continue;
        found = v2_find_start(starts, count, reference);
        if ((reference & 1UL) || found >= count || starts[found] != reference) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        if (!seen[found]) {
            if (found != unique_cursor) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
            seen[found] = 1;
            ++unique_cursor;
        }
    }
    if (unique_cursor != count) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    v2_verifier_stats.extension_unique = count;
    code = WHDF_CAT_OK;
done:
    v2_free(workspace, buckets, (size_t)bucket_bytes);
    v2_free(workspace, seen, (size_t)count);
    v2_free(workspace, next, (size_t)next_bytes);
    v2_free(workspace, starts, (size_t)starts_bytes);
    v2_free(workspace, extensions, (size_t)section->length);
    return code;
}

static WHDF_CatalogueCode v2_variants_and_extensions(
    FILE *file, V2Workspace *workspace, const V2Image *image,
    const WHDF_CatalogueControl *control,
    unsigned int version_count,
    const unsigned char *definitions,
    const unsigned char *definition_offsets,
    unsigned int definition_count,
    unsigned char **variants_out)
{
    const V2Entry *section = image->sections + 3;
    unsigned char *variants = NULL;
    unsigned long expected, index;
    WHDF_CatalogueCode code;
    if (!v2_multiply(image->variant_count, 12, &expected) ||
        expected != section->length)
        return WHDF_CAT_FORMAT;
    code = v2_load(file, workspace, section, &variants);
    if (code != WHDF_CAT_OK)
        return code;
    for (index = 0; index < image->variant_count; ++index) {
        unsigned int version = whdf_be16(variants + index * 12 + 6);
        if ((index & 255UL) == 0 &&
            (code = v2_poll(control)) != WHDF_CAT_OK)
            goto done;
        if (version != 0xffffU && version >= version_count) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
    }
    code = v2_extensions(file, workspace, image, definitions,
                         definition_offsets, definition_count, variants, control);
    if (code != WHDF_CAT_OK)
        goto done;
    *variants_out = variants;
    return WHDF_CAT_OK;
done:
    v2_free(workspace, variants, (size_t)section->length);
    return code;
}

static const unsigned char *v2_dictionary_text(
    const unsigned char *bytes, unsigned int entries, unsigned int index,
    unsigned int *length)
{
    const unsigned char *row;
    unsigned int suffix_and_version;
    unsigned long offset, table;
    suffix_and_version = entries;
    (void)suffix_and_version;
    if (index >= entries)
        return NULL;
    row = bytes + 4 + index * 6;
    offset = whdf_be32(row);
    *length = whdf_be16(row + 4);
    table = 4UL + entries * 6UL;
    return bytes + table + offset;
}

static WHDF_CatalogueCode v2_archives(
    FILE *file, V2Workspace *workspace, const V2Image *image,
    const unsigned char *titles, unsigned long title_length,
    const unsigned char *variants, const unsigned char *dictionary,
    unsigned int suffix_count, unsigned int dictionary_entries,
    const WHDF_CatalogueControl *control)
{
    const V2Entry *section = image->sections + 4;
    unsigned char *archives = NULL;
    unsigned long cursor = 0, title_cursor = 0, title_index = 0;
    unsigned long owner_end = 0, owner_start = 0, variant_index;
    unsigned int owner_raw_length = 0;
    WHDF_CatalogueCode code = v2_load(file, workspace, section, &archives);
    if (code != WHDF_CAT_OK)
        return code;
    for (variant_index = 0; variant_index < image->variant_count;
         ++variant_index) {
        const unsigned char *archive, *encoded;
        unsigned int flags, encoded_length, expanded, token_index;
        unsigned long raw_length, record_length, output_length = 0;
        if ((variant_index & 255UL) == 0 &&
            (code = v2_poll(control)) != WHDF_CAT_OK)
            goto done;
        while (variant_index >= owner_end) {
            unsigned int raw_length_value, display_length, kind, count;
            unsigned long first;
            const unsigned char *row = v2_title_at(
                titles, title_length, &title_cursor,
                &raw_length_value, &display_length, &kind, &first, &count);
            unsigned long title_raw;
            if (!row || first != owner_start || title_index >=
                image->title_count) {
                code = WHDF_CAT_FORMAT;
                goto done;
            }
            owner_raw_length = raw_length_value;
            owner_start += count;
            owner_end = owner_start;
            title_raw = title_cursor + 12UL;
            title_cursor += (12UL + raw_length_value + display_length + 1UL) &
                            ~1UL;
            (void)title_raw;
            ++title_index;
        }
        if (whdf_be32(variants + variant_index * 12) != cursor ||
            cursor > section->length ||
            section->length - cursor < 14) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        archive = archives + cursor;
        flags = whdf_be16(archive + 8);
        encoded_length = whdf_be16(archive + 10);
        expanded = whdf_be16(archive + 12);
        if (flags > 7 || ((flags & 2) && !(flags & 1)) ||
            (!(flags & 1) && whdf_be32(archive + 4) != 0)) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        raw_length = 14UL + encoded_length;
        record_length = (raw_length + 1UL) & ~1UL;
        if (record_length > section->length - cursor) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        if (record_length > raw_length && archive[raw_length]) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        if (flags & 4)
            output_length = owner_raw_length;
        encoded = archive + 14;
        for (token_index = 0; token_index < encoded_length; ++token_index) {
            unsigned int token = encoded[token_index], suffix_length = 0;
            if (token >= 0x80 && token <= 0x9f) {
                if (token - 0x80 >= suffix_count ||
                    !v2_dictionary_text(dictionary, dictionary_entries,
                                         token - 0x80, &suffix_length)) {
                    code = WHDF_CAT_FORMAT;
                    goto done;
                }
                if (!v2_add(output_length, suffix_length, &output_length)) {
                    code = WHDF_CAT_FORMAT;
                    goto done;
                }
            } else if (token == 0xfe) {
                if (++token_index >= encoded_length ||
                    output_length == 0xffffffffUL) {
                    code = WHDF_CAT_FORMAT;
                    goto done;
                }
                ++output_length;
            } else if (token >= 0xa0) {
                code = WHDF_CAT_FORMAT;
                goto done;
            } else if (output_length == 0xffffffffUL) {
                code = WHDF_CAT_FORMAT;
                goto done;
            } else {
                ++output_length;
            }
        }
        if (output_length != expanded) {
            code = WHDF_CAT_FORMAT;
            goto done;
        }
        cursor += record_length;
    }
    if (cursor != section->length || owner_end != image->variant_count ||
        title_index != image->title_count) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    code = WHDF_CAT_OK;
done:
    v2_free(workspace, archives, (size_t)section->length);
    return code;
}

WHDF_CatalogueCode whdf_catalogue_v2_verify_controlled(
    const char *path, const WHDF_CatalogueControl *control,
    size_t workspace_limit)
{
    FILE *file = NULL;
    V2Workspace workspace;
    V2Image image;
    V2Exceptions exceptions;
    long position;
    unsigned char *titles = NULL, *title_offsets = NULL;
    unsigned char *dictionary = NULL, *definitions = NULL;
    unsigned char *definition_offsets = NULL, *variants = NULL;
    unsigned int suffix_count = 0, version_count = 0, definition_count = 0;
    WHDF_CatalogueCode code;
    memset(&workspace, 0, sizeof(workspace));
    memset(&image, 0, sizeof(image));
    memset(&exceptions, 0, sizeof(exceptions));
    memset(&v2_verifier_stats, 0, sizeof(v2_verifier_stats));
    workspace.limit = workspace_limit ? workspace_limit :
        V2_DEFAULT_WORKSPACE;
    v2_verifier_stats.workspace_limit = (unsigned long)workspace.limit;
    if (!path)
        return WHDF_CAT_ARGUMENT;
    if ((code = v2_poll(control)) != WHDF_CAT_OK)
        return code;
    file = fopen(path, "rb");
    if (!file)
        return WHDF_CAT_IO;
    if (fseek(file, 0, SEEK_END) != 0 || (position = ftell(file)) < 0) {
        code = WHDF_CAT_IO;
        goto done;
    }
    code = v2_directory(file, (unsigned long)position, &workspace,
                        control, &image);
    if (code != WHDF_CAT_OK)
        goto done;
    code = v2_crc(file, (unsigned long)position, control);
    if (code != WHDF_CAT_OK)
        goto done;
    code = v2_exception(file, &workspace, &image, &exceptions);
    if (code != WHDF_CAT_OK)
        goto done;
    code = v2_titles(file, &workspace, &image, control, &exceptions,
                     &titles, &title_offsets);
    if (code != WHDF_CAT_OK)
        goto done;
    code = v2_prefixes(file, &workspace, &image, titles,
                       image.sections[1].length);
    if (code != WHDF_CAT_OK)
        goto done;
    code = v2_dictionaries(file, &workspace, &image, &dictionary,
                           &suffix_count, &version_count);
    if (code != WHDF_CAT_OK)
        goto done;
    code = v2_definitions(file, &workspace, &image, &definitions,
                          &definition_offsets, &definition_count);
    if (code != WHDF_CAT_OK)
        goto done;
    code = v2_variants_and_extensions(
        file, &workspace, &image, control, version_count,
        definitions, definition_offsets, definition_count, &variants);
    if (code != WHDF_CAT_OK)
        goto done;
    code = v2_archives(file, &workspace, &image, titles,
                       image.sections[1].length, variants, dictionary,
                       suffix_count, suffix_count + version_count, control);
done:
    v2_free(&workspace, variants, (size_t)image.sections[3].length);
    v2_free(&workspace, definition_offsets,
            (size_t)image.sections[6].length);
    v2_free(&workspace, definitions, (size_t)image.sections[5].length);
    v2_free(&workspace, dictionary, (size_t)image.sections[7].length);
    v2_free(&workspace, title_offsets, (size_t)image.sections[2].length);
    v2_free(&workspace, titles, (size_t)image.sections[1].length);
    v2_free(&workspace, exceptions.bytes, (size_t)image.sections[9].length);
    if (fclose(file) != 0 && code == WHDF_CAT_OK)
        code = WHDF_CAT_IO;
    return code;
}

WHDF_CatalogueCode whdf_catalogue_v2_verify(const char *path)
{
    return whdf_catalogue_v2_verify_controlled(path, NULL, 0);
}

void whdf_catalogue_v2_verifier_stats(WHDF_CatalogueV2Stats *out)
{
    if (out)
        *out = v2_verifier_stats;
}

#if WHDF_MEMDEBUG
void whdf_catalogue_v2_force_verifier_hash_collision(int enabled)
{
    v2_force_hash_collision = enabled != 0;
}
#endif
