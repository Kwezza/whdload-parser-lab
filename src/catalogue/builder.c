/*
 * Bounded catalogue author/import path. The DAT is streamed twice: the first
 * pass validates identity, source ordering and byte facts; the second keeps one
 * sorted folded-prefix range, writes independent section streams and discards
 * its borrowed parser results after copying. All heap is project-owned.
 */
#include "catalogue.h"
#include "dat.h"
#include "memory.h"
#include "parser.h"
#define WHDF_CATALOGUE_IO_SCOPE
#include "catalogue_io.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ITEM_CAP_INITIAL 16
#define VERSION_CAP 1024
#define SUFFIX_CAP 10

typedef struct BuildItem {
    char name[WHDF_NAME_CAP], key[WHDF_NAME_CAP];
    char version[64];
    unsigned long size, crc32;
    unsigned int language_mask;
    unsigned int platform_source, platform_resolved;
    int crc_present, crc_valid;
    WHDF_Fact facts[WHDF_FACT_CAP];
    unsigned int fact_count;
} BuildItem;

typedef struct Range {
    BuildItem *items;
    size_t count, capacity;
    unsigned int prefix;
} Range;

typedef struct VersionEntry {
    char spelling[64];
} VersionEntry;

typedef struct Builder {
    WHDF_Definitions *definitions;
    WHDF_Parser *parser;
    FILE *dat, *titles, *variants, *archives, *extensions, *prefix;
    char scratch[8][512];
    Range range;
    VersionEntry *versions;
    unsigned int version_count, pack, pack_id;
    unsigned long title_count, variant_count, archive_count, prefix_count;
    unsigned long extension_count;
    unsigned long expected_archives;
    unsigned long source_crc;
    WHDF_Job *job;
} Builder;

static const char *suffixes[SUFFIX_CAP] = {
    ".lha", ".lzx", "_v1.0", "_AGA", "_OCS", "_ECS",
    "_CD32", "_CDTV", "_De", "_En"
};

static void erase_file(const char *path)
{
    whdf_catalogue_io_erase(path);
}

static FILE *open_scratch(char *path, size_t capacity,
                          const char *base, const char *suffix)
{
    if (snprintf(path, capacity, "%s.%s", base, suffix) >= (int)capacity)
        return NULL;
    erase_file(path);
    return fopen(path, "w+b");
}

static unsigned int folded_prefix(const char *text)
{
    unsigned int a = (unsigned char)text[0], b = 0;
    if (text[0] == 0)
        return 0;
    if (a >= 'a' && a <= 'z')
        a -= 'a' - 'A';
    if (text[1]) {
        b = (unsigned char)text[1];
        if (b >= 'a' && b <= 'z')
            b -= 'a' - 'A';
    }

    return (a << 8) | b;
}

static int build_cancelled(Builder *builder)
{
    return builder->job && whdf_job_cancel_requested(builder->job);
}

static void build_progress(Builder *builder, unsigned long phase,
                           unsigned long completed, unsigned long total,
                           const char *item)
{
    WHDF_Progress progress;
    if (!builder->job)
        return;
    memset(&progress, 0, sizeof(progress));
    progress.phase = phase;
    progress.unit = WHDF_UNIT_ARCHIVES;
    progress.completed = completed;
    progress.total = total;
    progress.total_known = total != 0;
    progress.counts.processed = completed;
    progress.counts.accepted = completed;
    whdf_job_progress(builder->job, &progress, item, "processing catalogue");
}

static unsigned long text_crc(const char *text)
{
    return whdf_catalogue_crc32((const unsigned char *)text, text ? strlen(text) : 0);
}

static int build_item(Builder *builder, const WHDF_DatArchive *archive,
                      const WHDF_ParseResult *parsed, BuildItem *item)
{
    size_t name_length = strlen(archive->name);
    size_t key_length = strlen(parsed->key);
    if (name_length >= sizeof(item->name) || key_length == 0 ||
        key_length >= sizeof(item->key) || parsed->fact_count > WHDF_FACT_CAP)
        return 0;
    memcpy(item->name, archive->name, name_length + 1);
    memcpy(item->key, parsed->key, key_length + 1);
    if (strlen(parsed->version) >= sizeof(item->version))
        return 0;
    strcpy(item->version, parsed->version);
    memcpy(item->facts, parsed->facts, parsed->fact_count * sizeof(parsed->facts[0]));
    item->fact_count = parsed->fact_count;
    item->language_mask = parsed->language_mask;
    item->platform_source = parsed->platform_source;
    item->platform_resolved = parsed->platform_resolved;
    item->size = archive->size;
    item->crc32 = archive->crc32;
    item->crc_present = archive->crc_present;
    item->crc_valid = archive->crc_valid;
    (void)builder;
    return 1;
}

static int range_append(Range *range, const BuildItem *item)
{
    BuildItem *next;
    size_t capacity;
    if (range->count == range->capacity) {
        capacity = range->capacity ? range->capacity * 2 : ITEM_CAP_INITIAL;
        if (capacity > 1024 || capacity < range->capacity)
            return 0;
        next = (BuildItem *)whdf_realloc(range->items, capacity * sizeof(*next));
        if (!next)
            return 0;
        range->items = next;
        range->capacity = capacity;
    }
    range->items[range->count++] = *item;
    return 1;
}

static int item_compare(const void *left, const void *right)
{
    const BuildItem *a = (const BuildItem *)left, *b = (const BuildItem *)right;
    const unsigned char *ak = (const unsigned char *)a->key;
    const unsigned char *bk = (const unsigned char *)b->key;
    int order = 0;
    while (*ak && *bk) {
        unsigned int av = *ak++, bv = *bk++;
        if (av >= 'a' && av <= 'z') av -= 'a' - 'A';
        if (bv >= 'a' && bv <= 'z') bv -= 'a' - 'A';
        if (av != bv) {
            order = av < bv ? -1 : 1;
            break;
        }
    }
    if (!order && *ak != *bk)
        order = *ak < *bk ? -1 : 1;
    if (order == 0)
        order = strcmp(a->key, b->key);
    if (order == 0)
        order = strcmp(a->name, b->name);
    return order;
}

static int write_exact(FILE *file, const void *bytes, size_t length)
{
    return fwrite(bytes, 1, length, file) == length;
}

static unsigned long file_position(FILE *file)
{
    long position = ftell(file);
    return position < 0 ? 0xffffffffUL : (unsigned long)position;
}

static unsigned int version_index(Builder *builder, const char *version)
{
    unsigned int i;
    if (version[0] == 0)
        return WHDF_CAT_MISSING16;
    for (i = 0; i < builder->version_count; ++i)
        if (strcmp(builder->versions[i].spelling, version) == 0)
            return i;
    if (builder->version_count >= VERSION_CAP ||
        strlen(version) >= sizeof(builder->versions[0].spelling))
        return WHDF_CAT_MISSING16;
    strcpy(builder->versions[builder->version_count].spelling, version);
    return builder->version_count++;
}

static size_t encode_suffix(const char *suffix, unsigned char *output, size_t capacity)
{
    size_t used = 0, i, token, length;
    while (*suffix) {
        int matched = -1;
        for (token = 0; token < SUFFIX_CAP; ++token) {
            length = strlen(suffixes[token]);
            if (strncmp(suffix, suffixes[token], length) == 0) {
                matched = (int)token;
                break;
            }
        }
        if (matched >= 0) {
            if (used >= capacity)
                return 0;
            output[used++] = (unsigned char)(0x80 + matched);
            suffix += strlen(suffixes[matched]);
        } else {
            unsigned int byte = (unsigned char)*suffix++;
            if (byte >= 0x80) {
                if (capacity - used < 2)
                    return 0;
                output[used++] = 0xfe;
                output[used++] = (unsigned char)byte;
            } else {
                if (used >= capacity)
                    return 0;
                output[used++] = (unsigned char)byte;
            }
        }
    }
    (void)i;
    return used;
}

static int write_extension(Builder *builder, const BuildItem *item,
                           unsigned int *extension_index)
{
    unsigned char header[6], fact[13], padding = 0;
    unsigned int i;
    if (item->fact_count == 0 && item->platform_source == 0 &&
        item->platform_resolved == 0) {
        *extension_index = WHDF_CAT_MISSING16;
        return 1;
    }
    if (builder->extension_count >= 0xfffeUL)
        return 0;
    *extension_index = (unsigned int)builder->extension_count++;
    whdf_put_be16(header, (unsigned int)item->fact_count);
    whdf_put_be16(header + 2, item->platform_source);
    whdf_put_be16(header + 4, item->platform_resolved);
    if (!write_exact(builder->extensions, header, sizeof(header)))
        return 0;
    for (i = 0; i < item->fact_count; ++i) {
        const WHDF_Fact *value = item->facts + i;
        fact[0] = (unsigned char)value->field;
        whdf_put_be16(fact + 1, value->id);
        whdf_put_be16(fact + 3, value->qualifier);
        whdf_put_be32(fact + 5, value->number);
        fact[9] = (unsigned char)value->strength;
        fact[10] = (unsigned char)value->conflict;
        whdf_put_be16(fact + 11, value->occurrences);
        if (!write_exact(builder->extensions, fact, sizeof(fact)))
            return 0;
    }
    if (((sizeof(header) + item->fact_count * 13UL) & 1UL) &&
        !write_exact(builder->extensions, &padding, 1))
        return 0;
    return 1;
}

static int write_archive(Builder *builder, const BuildItem *item,
                         const char *group_key)
{
    unsigned char header[WHDF_CAT_ARCHIVE_HEADER], encoded[2048];
    size_t key_length = strlen(group_key), name_length = strlen(item->name);
    size_t encoded_length;
    const char *suffix = item->name;
    unsigned int flags = 0;
    unsigned long position = file_position(builder->archives);
    unsigned int version = version_index(builder, item->version);
    unsigned int extension, language = item->language_mask;
    unsigned int hardware = 0, i;
    unsigned char variant[WHDF_CAT_VARIANT_STRIDE];

    if (item->crc_present)
        flags |= 1;
    if (item->crc_valid)
        flags |= 2;
    if (name_length >= key_length &&
        memcmp(item->name, group_key, key_length) == 0) {
        suffix += key_length;
        flags |= 4;
    }
    encoded_length = encode_suffix(suffix, encoded, sizeof(encoded));
    if (encoded_length == 0 && suffix[0] != 0)
        return 0;
    for (i = 0; i < item->fact_count; ++i) {
        if (item->facts[i].field == WHDF_CHIPSET &&
            item->facts[i].id < 16)
            hardware |= 1u << item->facts[i].id;
        if (item->facts[i].field == WHDF_CPU && item->facts[i].id < 16)
            hardware |= 1u << item->facts[i].id;
    }
    if (!write_extension(builder, item, &extension))
        return 0;
    whdf_put_be32(header, item->size);
    whdf_put_be32(header + 4, item->crc32);
    whdf_put_be16(header + 8, flags);
    whdf_put_be16(header + 10, (unsigned int)encoded_length);
    whdf_put_be16(header + 12, (unsigned int)name_length);
    if (!write_exact(builder->archives, header, sizeof(header)) ||
        !write_exact(builder->archives, encoded, encoded_length))
        return 0;
    if ((sizeof(header) + encoded_length) & 1) {
        unsigned char zero = 0;
        if (!write_exact(builder->archives, &zero, 1))
            return 0;
    }
    whdf_put_be32(variant, position);
    whdf_put_be16(variant + 4, language);
    whdf_put_be16(variant + 6, hardware);
    whdf_put_be16(variant + 8, version);
    whdf_put_be16(variant + 10, extension);
    if (!write_exact(builder->variants, variant, sizeof(variant)))
        return 0;
    ++builder->variant_count;
    ++builder->archive_count;
    return 1;
}

static int flush_range(Builder *builder)
{
    size_t i = 0;
    unsigned char prefix[10];
    if (builder->range.count == 0)
        return 1;
    qsort(builder->range.items, builder->range.count, sizeof(builder->range.items[0]),
          item_compare);
    whdf_put_be16(prefix, builder->range.prefix);
    whdf_put_be32(prefix + 2, file_position(builder->titles));
    if (!write_exact(builder->prefix, prefix, 6))
        return 0;
    ++builder->prefix_count;
    while (i < builder->range.count) {
        size_t group_end = i + 1, key_length;
        unsigned char title[8], padding = 0;
        unsigned int count;
        unsigned long first_variant = builder->variant_count;
        const char *key = builder->range.items[i].key;
        while (group_end < builder->range.count &&
               strcmp(builder->range.items[group_end].key, key) == 0)
            ++group_end;
        key_length = strlen(key);
        count = (unsigned int)(group_end - i);
        if (key_length > 65535 || count > 65535)
            return 0;
        whdf_put_be32(title, first_variant);
        whdf_put_be16(title + 4, (unsigned int)key_length);
        whdf_put_be16(title + 6, count);
        if (!write_exact(builder->titles, title, sizeof(title)) ||
            !write_exact(builder->titles, key, key_length) ||
            (key_length & 1 && !write_exact(builder->titles, &padding, 1)))
            return 0;
        while (i < group_end) {
            /* Versions are already present in copied parser facts only as the
             * exact version spelling is also recoverable from the archive.
             * Keep a missing reference explicit; future ranking can add a
             * compact spelling table without changing archive identity. */
            if (!write_archive(builder, builder->range.items + i, key))
                return 0;
            ++i;
        }
        ++builder->title_count;
    }
    builder->range.count = 0;
    return 1;
}

static WHDF_CatalogueCode collect_pass(Builder *builder, const char *dat_path,
                                       int write_sections)
{
    WHDF_DatReader *reader = NULL;
    WHDF_DatArchive archive;
    WHDF_ParseError error;
    const WHDF_ParseResult *parsed = NULL;
    FILE *input = fopen(dat_path, "rb");
    unsigned int previous = 0;
    BuildItem item;
    int result;

    if (!input)
        return WHDF_CAT_IO;
    reader = whdf_dat_create(input);
    if (!reader) {
        fclose(input);
        return WHDF_CAT_MEMORY;
    }
    while ((result = whdf_dat_next(reader, &archive, &error)) == 1) {
        if (build_cancelled(builder)) {
            result = -1;
            break;
        }
        if (!whdf_parse(builder->parser, builder->pack, archive.name, &parsed,
                        &error)) {
            whdf_dat_destroy(reader);
            fclose(input);
            return error.code == WHDF_PARSE_CANCELLED ?
                WHDF_CAT_CANCELLED : WHDF_CAT_FORMAT;
        }
        if (!build_item(builder, &archive, parsed, &item)) {
            whdf_dat_destroy(reader);
            fclose(input);
            return WHDF_CAT_FORMAT;
        }
        if (!write_sections) {
            unsigned int current = folded_prefix(parsed->key);
            if (builder->archive_count && current < previous) {
                whdf_dat_destroy(reader);
                fclose(input);
                return WHDF_CAT_UNSUPPORTED;
            }
            previous = current;
            ++builder->archive_count;
            builder->source_crc ^= text_crc(archive.name);
            build_progress(builder, 1, builder->archive_count, 0, archive.name);
        } else {
            unsigned int current = folded_prefix(parsed->key);
            if (builder->range.count && current != builder->range.prefix &&
                !flush_range(builder))
                result = -1;
            if (result < 0)
                break;
            builder->range.prefix = current;
            if (!range_append(&builder->range, &item)) {
                result = -1;
                break;
            }
            build_progress(builder, 2, builder->archive_count,
                          builder->expected_archives, archive.name);
        }
    }
    if (result == 0 && write_sections && !flush_range(builder))
        result = -1;
    whdf_dat_destroy(reader);
    if (fclose(input) != 0)
        return WHDF_CAT_IO;
    if (result == -1 && build_cancelled(builder))
        return WHDF_CAT_CANCELLED;
    return result == 0 ? WHDF_CAT_OK : WHDF_CAT_FORMAT;
}

static int pad_file(FILE *out)
{
    long position = ftell(out);
    unsigned char zero = 0;
    if (position < 0)
        return 0;
    while ((position++ & 3L) != 0)
        if (!write_exact(out, &zero, 1))
            return 0;
    return 1;
}

static int append_file(FILE *out, FILE *in, unsigned long *offset,
                       unsigned long *length)
{
    unsigned char buffer[4096];
    size_t count;
    *offset = file_position(out);
    if (fseek(in, 0, SEEK_SET) != 0)
        return 0;
    while ((count = fread(buffer, 1, sizeof(buffer), in)) != 0)
        if (!write_exact(out, buffer, count))
            return 0;
    if (ferror(in))
        return 0;
    if (!pad_file(out))
        return 0;
    *length = file_position(out) - *offset;
    return 1;
}

static int write_dictionaries(FILE *out, Builder *builder)
{
    unsigned char header[4], entry[6], zero[3] = {0, 0, 0};
    unsigned long payload = 0;
    unsigned int i;
    whdf_put_be16(header, SUFFIX_CAP);
    whdf_put_be16(header + 2, (unsigned int)builder->version_count);
    if (!write_exact(out, header, 4))
        return 0;
    for (i = 0; i < SUFFIX_CAP; ++i) {
        whdf_put_be32(entry, payload);
        whdf_put_be16(entry + 4, (unsigned int)strlen(suffixes[i]));
        payload += (unsigned long)strlen(suffixes[i]);
        if (!write_exact(out, entry, 6))
            return 0;
    }
    for (i = 0; i < builder->version_count; ++i) {
        whdf_put_be32(entry, payload);
        whdf_put_be16(entry + 4, (unsigned int)strlen(builder->versions[i].spelling));
        payload += (unsigned long)strlen(builder->versions[i].spelling);
        if (!write_exact(out, entry, 6))
            return 0;
    }
    for (i = 0; i < SUFFIX_CAP; ++i)
        if (!write_exact(out, suffixes[i], strlen(suffixes[i])))
            return 0;
    for (i = 0; i < builder->version_count; ++i)
        if (!write_exact(out, builder->versions[i].spelling,
                         strlen(builder->versions[i].spelling)))
            return 0;
    while ((4UL + (SUFFIX_CAP + builder->version_count) * 6UL + payload) & 3UL) {
        if (!write_exact(out, zero, 1))
            return 0;
        ++payload;
    }
    return 1;
}

static int write_definitions(FILE *out, Builder *builder)
{
    unsigned char count_bytes[2], header[8], padding = 0;
    unsigned int fields[2048], ids[2048], count = 0;
    unsigned char block_header[6], fact[13];
    unsigned long i, j, size;
    if (fseek(builder->extensions, 0, SEEK_SET) != 0)
        return 0;
    /* Reserve count space; definitions are de-duplicated in stable first use. */
    if (!write_exact(out, count_bytes, sizeof(count_bytes)))
        return 0;
    while (fread(block_header, 1, sizeof(block_header), builder->extensions) ==
           sizeof(block_header)) {
        unsigned int facts = whdf_be16(block_header);
        for (i = 0; i < facts; ++i) {
            const char *description, *base = "";
            unsigned int field, id;
            size_t description_length, base_length;
            if (fread(fact, 1, sizeof(fact), builder->extensions) != sizeof(fact))
                return 0;
            field = fact[0];
            id = whdf_be16(fact + 1);
            for (j = 0; j < count; ++j)
                if (fields[j] == field && ids[j] == id)
                    break;
            if (j != count)
                continue;
            if (count == 2048)
                return 0;
            description = whdf_defs_text(builder->definitions,
                                         (WHDF_Field)field, id);
            if (field == WHDF_PLATFORM)
                base = whdf_defs_base(builder->definitions, id);
            if (id == 0 || (description[0] == 0 && base[0] == 0))
                continue;
            fields[count] = field;
            ids[count++] = id;
            description_length = strlen(description);
            base_length = strlen(base);
            if (description_length > 65535 || base_length > 65535)
                return 0;
            header[0] = (unsigned char)field;
            header[1] = (unsigned char)(field == WHDF_PLATFORM &&
                                       whdf_defs_arcade(builder->definitions, id));
            whdf_put_be16(header + 2, id);
            whdf_put_be16(header + 4, (unsigned int)description_length);
            whdf_put_be16(header + 6, (unsigned int)base_length);
            if (!write_exact(out, header, sizeof(header)) ||
                !write_exact(out, description, description_length) ||
                !write_exact(out, base, base_length))
                return 0;
            size = sizeof(header) + description_length + base_length;
            if ((size & 1UL) && !write_exact(out, &padding, 1))
                return 0;
        }
        size = 6UL + facts * 13UL;
        if ((size & 1UL) &&
            fread(&padding, 1, 1, builder->extensions) != 1)
            return 0;
    }
    if (!feof(builder->extensions) || fseek(out, 0, SEEK_SET) != 0)
        return 0;
    whdf_put_be16(count_bytes, count);
    return write_exact(out, count_bytes, sizeof(count_bytes));
}

static WHDF_CatalogueCode compose(Builder *builder, const char *candidate)
{
    FILE *out = NULL, *prefix_range = NULL, *definitions = NULL, *dictionary = NULL;
    unsigned char header[WHDF_CAT_HEADER_SIZE] = {0};
    unsigned long offsets[WHDF_CAT_SECTION_COUNT], lengths[WHDF_CAT_SECTION_COUNT];
    unsigned long total, integrity;
    unsigned char buffer[4096];
    size_t read_count, read_index;
    unsigned int crc_bit, crc_byte;
    unsigned long crc_state = 0xffffffffUL, crc_absolute = 0;
    unsigned int i;

    out = fopen(candidate, "wb+");
    if (!out || !write_exact(out, header, sizeof(header)))
        goto io_error;
    fflush(builder->titles); fflush(builder->variants); fflush(builder->archives);
    fflush(builder->extensions); fflush(builder->prefix);

    /* Convert six-byte temporary entries into the split v1 key/range arrays. */
    prefix_range = open_scratch(builder->scratch[5], sizeof(builder->scratch[5]),
                                candidate, "prefix");
    if (!prefix_range)
        goto io_error;
    if (fseek(builder->prefix, 0, SEEK_SET) != 0)
        goto io_error;
    i = 0;
    while (fread(header, 1, 6, builder->prefix) == 6) {
        if (!write_exact(prefix_range, header, 2))
            goto io_error;
        ++i;
    }
    if (!feof(builder->prefix) || i != builder->prefix_count)
        goto io_error;
    while (file_position(prefix_range) & 3UL) {
        unsigned char zero = 0;
        if (!write_exact(prefix_range, &zero, 1))
            goto io_error;
    }
    if (builder->prefix_count + 1UL > 0xffffffffUL / 4UL)
        goto format_error;
    if (fseek(builder->prefix, 0, SEEK_SET) != 0)
        goto io_error;
    while (fread(header, 1, 6, builder->prefix) == 6) {
        if (!write_exact(prefix_range, header + 2, 4))
            goto io_error;
    }
    whdf_put_be32(header, (file_position(builder->titles) + 3UL) & ~3UL);
    if (!feof(builder->prefix) || !write_exact(prefix_range, header, 4))
        goto io_error;
    if (fflush(prefix_range) != 0)
        goto io_error;
    if (!append_file(out, prefix_range, offsets, lengths))
        goto io_error;
    if (!pad_file(out) ||
        !append_file(out, builder->titles, offsets + 1, lengths + 1) ||
        !pad_file(out))
        goto io_error;
    offsets[2] = file_position(out); lengths[2] = 0;
    if (!append_file(out, builder->variants, offsets + 3, lengths + 3) ||
        !append_file(out, builder->archives, offsets + 4, lengths + 4))
        goto io_error;
    definitions = open_scratch(builder->scratch[6], sizeof(builder->scratch[6]),
                               candidate, "definitions");
    if (!definitions || !write_definitions(definitions, builder))
        goto io_error;
    if (fflush(definitions) != 0 ||
        !append_file(out, definitions, offsets + 5, lengths + 5))
        goto io_error;
    dictionary = open_scratch(builder->scratch[7], sizeof(builder->scratch[7]),
                              candidate, "dictionaries");
    if (!dictionary || !write_dictionaries(dictionary, builder) ||
        !append_file(out, dictionary, offsets + 6, lengths + 6) ||
        !append_file(out, builder->extensions, offsets + 7, lengths + 7))
        goto io_error;
    total = file_position(out);
    if (total == 0xffffffffUL)
        goto format_error;
    memcpy(header, WHDF_CAT_MAGIC, 8);
    whdf_put_be16(header + 8, WHDF_CAT_VERSION);
    whdf_put_be16(header + 10, WHDF_CAT_HEADER_SIZE);
    whdf_put_be32(header + 16, builder->pack_id);
    whdf_put_be32(header + 20, total);
    whdf_put_be32(header + 24, builder->source_crc);
    whdf_put_be32(header + 32, builder->source_crc);
    whdf_put_be32(header + 36, text_crc(whdf_defs_text(builder->definitions,
                                                       WHDF_CHIPSET, 1)));
    whdf_put_be32(header + 40, text_crc("WHDFCAT-v1"));
    whdf_put_be32(header + 44, builder->title_count);
    whdf_put_be32(header + 48, builder->variant_count);
    whdf_put_be32(header + 52, builder->archive_count);
    whdf_put_be32(header + 56, builder->prefix_count);
    whdf_put_be16(header + 28, WHDF_CAT_SECTION_COUNT);
    for (i = 0; i < WHDF_CAT_SECTION_COUNT; ++i) {
        whdf_put_be32(header + 64 + i * 8, offsets[i]);
        whdf_put_be32(header + 68 + i * 8, lengths[i]);
    }
    if (fseek(out, 0, SEEK_SET) != 0 ||
        !write_exact(out, header, sizeof(header)) || fflush(out) != 0 ||
        fseek(out, 0, SEEK_SET) != 0)
        goto io_error;
    while ((read_count = fread(buffer, 1, sizeof(buffer), out)) != 0) {
        for (read_index = 0; read_index < read_count; ++read_index) {
            crc_byte = buffer[read_index];
            crc_state ^= crc_byte;
            for (crc_bit = 0; crc_bit < 8; ++crc_bit)
                crc_state = (crc_state >> 1) ^
                    ((0UL - (crc_state & 1UL)) & 0xedb88320UL);
            ++crc_absolute;
        }
    }
    if (ferror(out) || crc_absolute != total)
        goto io_error;
    integrity = crc_state ^ 0xffffffffUL;
    whdf_put_be32(header + 60, integrity);
    if (fseek(out, 0, SEEK_SET) != 0 ||
        !write_exact(out, header, sizeof(header)) || fflush(out) != 0)
        goto io_error;
    fclose(prefix_range);
    fclose(definitions);
    fclose(dictionary);
    if (fclose(out) != 0)
        return WHDF_CAT_IO;
    return WHDF_CAT_OK;
format_error:
    if (out) fclose(out);
    if (prefix_range) fclose(prefix_range);
    if (definitions) fclose(definitions);
    if (dictionary) fclose(dictionary);
    erase_file(builder->scratch[5]); erase_file(builder->scratch[6]);
    erase_file(builder->scratch[7]);
    return WHDF_CAT_FORMAT;
io_error:
    if (out) fclose(out);
    if (prefix_range) fclose(prefix_range);
    if (definitions) fclose(definitions);
    if (dictionary) fclose(dictionary);
    erase_file(builder->scratch[5]); erase_file(builder->scratch[6]);
    erase_file(builder->scratch[7]);
    return WHDF_CAT_IO;
}

static void builder_cleanup(Builder *builder)
{
    unsigned int i;
    if (!builder)
        return;
    whdf_parser_destroy(builder->parser);
    whdf_defs_destroy(builder->definitions);
    if (builder->dat) fclose(builder->dat);
    if (builder->titles) fclose(builder->titles);
    if (builder->variants) fclose(builder->variants);
    if (builder->archives) fclose(builder->archives);
    if (builder->extensions) fclose(builder->extensions);
    if (builder->prefix) fclose(builder->prefix);
    whdf_free(builder->range.items);
    whdf_free(builder->versions);
    for (i = 0; i < 8; ++i)
        if (builder->scratch[i][0])
            erase_file(builder->scratch[i]);
    builder->range.items = NULL;
}

static WHDF_CatalogueCode promote(const char *candidate, const char *output)
{
    char backup[600], previous[600];
    FILE *probe;
    int had_old = 0;
    if (snprintf(backup, sizeof(backup), "%s.backup", output) >= (int)sizeof(backup) ||
        snprintf(previous, sizeof(previous), "%s.previous", output) >=
            (int)sizeof(previous))
        return WHDF_CAT_ARGUMENT;
    probe = fopen(output, "rb");
    if (!probe) {
        FILE *backup_file = fopen(backup, "rb");
        if (backup_file) {
            fclose(backup_file);
            if (rename(backup, output) != 0)
                return WHDF_CAT_IO;
            probe = fopen(output, "rb");
        }
    }
    if (probe) {
        fclose(probe);
        erase_file(previous);
        {
            FILE *backup_file = fopen(backup, "rb");
            if (backup_file) {
                fclose(backup_file);
                /* A completed candidate plus its backup is an interrupted
                 * post-switch state: retain the new output and retire the old. */
                erase_file(backup);
            }
        }
        if (rename(output, backup) != 0)
            return WHDF_CAT_IO;
        had_old = 1;
    }

    if (rename(candidate, output) != 0) {
        if (had_old)
            rename(backup, output);
        return WHDF_CAT_IO;
    }
    if (had_old)
        rename(backup, previous);
    return WHDF_CAT_OK;
}

typedef struct PromoteContext {
    const char *candidate, *output;
} PromoteContext;

static long activate_candidate(void *opaque)
{
    PromoteContext *context = (PromoteContext *)opaque;
    return promote(context->candidate, context->output) == WHDF_CAT_OK ? 0 : -1;
}

static WHDF_CatalogueCode build_internal(const WHDF_CatalogueBuildOptions *options,
                                         WHDF_Job *job)
{
    Builder builder;
    WHDF_ParseError error;
    WHDF_CatalogueCode code;
    char candidate[512];
    memset(&builder, 0, sizeof(builder));
    if (!options || !options->definitions_directory || !options->dat_path ||
        !options->pack || !options->output_path)
        return WHDF_CAT_ARGUMENT;
    builder.pack_id = whdf_pack_id(options->pack);
    if (!builder.pack_id)
        return WHDF_CAT_ARGUMENT;
    builder.pack = builder.pack_id;
    builder.job = job;
    if (snprintf(candidate, sizeof(candidate), "%s.candidate",
                 options->output_path) >= (int)sizeof(candidate))
        return WHDF_CAT_ARGUMENT;
    erase_file(candidate);
    builder.versions = (VersionEntry *)whdf_calloc(VERSION_CAP,
                                                    sizeof(*builder.versions));
    if (!builder.versions)
        return WHDF_CAT_MEMORY;
    if (!whdf_defs_load(options->definitions_directory, &builder.definitions,
                        &error)) {
        builder_cleanup(&builder);
        return error.code == WHDF_PARSE_MEMORY ? WHDF_CAT_MEMORY : WHDF_CAT_FORMAT;
    }
    builder.parser = whdf_parser_create(builder.definitions, NULL);
    builder.titles = open_scratch(builder.scratch[0], sizeof(builder.scratch[0]),
                                  candidate, "titles");
    builder.variants = open_scratch(builder.scratch[1], sizeof(builder.scratch[1]),
                                    candidate, "variants");
    builder.archives = open_scratch(builder.scratch[2], sizeof(builder.scratch[2]),
                                    candidate, "archives");
    builder.extensions = open_scratch(builder.scratch[3], sizeof(builder.scratch[3]),
                                      candidate, "extensions");
    builder.prefix = open_scratch(builder.scratch[4], sizeof(builder.scratch[4]),
                                  candidate, "prefix-input");
    if (!builder.parser || !builder.titles || !builder.variants ||
        !builder.archives || !builder.extensions || !builder.prefix) {
        builder_cleanup(&builder);
        return WHDF_CAT_MEMORY;
    }
    code = collect_pass(&builder, options->dat_path, 0);
    builder.expected_archives = builder.archive_count;
    builder.archive_count = 0;
    if (code == WHDF_CAT_OK)
        code = collect_pass(&builder, options->dat_path, 1);
    if (code == WHDF_CAT_OK)
        code = compose(&builder, candidate);
    if (code == WHDF_CAT_OK)
        code = whdf_catalogue_verify(candidate);
    if (code == WHDF_CAT_OK && build_cancelled(&builder))
        code = WHDF_CAT_CANCELLED;
    if (code == WHDF_CAT_OK) {
        if (job) {
            PromoteContext activation = {candidate, options->output_path};
            WHDF_Result result = whdf_job_activate(job, activate_candidate,
                                                   &activation);
            code = result == WHDF_DONE || result == WHDF_DONE_WARNINGS ?
                WHDF_CAT_OK : result == WHDF_CANCELLED ?
                WHDF_CAT_CANCELLED : WHDF_CAT_IO;
        } else
            code = promote(candidate, options->output_path);
    }
    if (code != WHDF_CAT_OK)
        erase_file(candidate);
    builder_cleanup(&builder);
    return code;
}

WHDF_CatalogueCode whdf_catalogue_build(const WHDF_CatalogueBuildOptions *options)
{
    return build_internal(options, NULL);
}

typedef struct BuildJobContext {
    WHDF_CatalogueBuildOptions options;
    char *definitions, *dat, *pack, *output;
} BuildJobContext;

static void build_job_cleanup(void *opaque)
{
    BuildJobContext *context = (BuildJobContext *)opaque;
    whdf_free(context->definitions);
    whdf_free(context->dat);
    whdf_free(context->pack);
    whdf_free(context->output);
    whdf_free(context);
}

static WHDF_Result build_job_work(void *opaque, WHDF_Job *job)
{
    BuildJobContext *context = (BuildJobContext *)opaque;
    WHDF_CatalogueCode code = build_internal(&context->options, job);
    if (code == WHDF_CAT_OK)
        return WHDF_DONE;
    if (code == WHDF_CAT_CANCELLED)
        return WHDF_MORE;
    whdf_job_fail(job, code == WHDF_CAT_MEMORY ? WHDF_REASON_MEMORY :
                      code == WHDF_CAT_IO ? WHDF_REASON_WRITE :
                      WHDF_REASON_VALIDATION,
                      0, context->options.output_path,
                      "catalogue build failed");
    return WHDF_ERROR;
}

WHDF_Result whdf_catalogue_build_begin(const WHDF_CatalogueBuildOptions *options,
                                       const WHDF_Observer *observer,
                                       WHDF_Job **job)
{
    BuildJobContext *context;
    WHDF_JobOptions job_options;
    WHDF_Result result;
    if (!options || !options->definitions_directory || !options->dat_path ||
        !options->pack || !options->output_path || !job)
        return WHDF_ERROR;
    context = (BuildJobContext *)whdf_calloc(1, sizeof(*context));
    if (!context)
        return WHDF_ERROR;
    context->definitions = whdf_strdup(options->definitions_directory);
    context->dat = whdf_strdup(options->dat_path);
    context->pack = whdf_strdup(options->pack);
    context->output = whdf_strdup(options->output_path);
    if (!context->definitions || !context->dat || !context->pack ||
        !context->output) {
        build_job_cleanup(context);
        return WHDF_ERROR;
    }
    context->options.definitions_directory = context->definitions;
    context->options.dat_path = context->dat;
    context->options.pack = context->pack;
    context->options.output_path = context->output;
    job_options.operation = "catalogue-build";
    job_options.pack = context->pack;
    job_options.work = build_job_work;
    job_options.cleanup = build_job_cleanup;
    job_options.context = context;
    job_options.observer = observer;
    job_options.logger = NULL;
    result = whdf_job_begin(&job_options, job, NULL);
    if (result != WHDF_MORE)
        build_job_cleanup(context);
    return result;
}
