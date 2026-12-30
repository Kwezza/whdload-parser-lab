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
#define V2_DEFAULT_WORKSPACE (1024UL * 1024UL)
#define V2_MINIMUM_WORKSPACE (280UL * 1024UL)

static int catalogue_io_error, catalogue_memory_error;

static void *builder_malloc(size_t size)
{
    void *block = whdf_malloc(size);
    if (!block && size)
        catalogue_memory_error = 1;
    return block;
}

static void *builder_calloc(size_t count, size_t size)
{
    void *block = whdf_calloc(count, size);
    if (!block && count && size)
        catalogue_memory_error = 1;
    return block;
}

static void *builder_realloc(void *block, size_t size)
{
    void *next = whdf_realloc(block, size);
    if (!next && size)
        catalogue_memory_error = 1;
    return next;
}

static int builder_workspace(size_t limit, size_t bytes)
{
    return bytes <= limit;
}

typedef struct BuildItem {
    unsigned long name_offset, key_offset, version_offset, facts_offset;
    unsigned int name_length, key_length, version_length;
    unsigned long size, crc32;
    unsigned int language_mask;
    unsigned int platform_source, platform_resolved;
    unsigned int crc_present, crc_valid;
    unsigned int fact_count;
} BuildItem;

typedef struct BuildInput {
    const char *name, *key, *version;
    const WHDF_Fact *facts;
    unsigned long size, crc32;
    unsigned int language_mask;
    unsigned int platform_source, platform_resolved;
    unsigned int crc_present, crc_valid, fact_count;
} BuildInput;

typedef struct Range {
    BuildItem *items;
    unsigned char *payload;
    size_t count, capacity, payload_count, payload_capacity;
    unsigned int prefix;
} Range;

typedef struct VersionEntry {
    char spelling[64];
} VersionEntry;

typedef struct Builder {
    WHDF_Definitions *definitions;
    WHDF_Parser *parser;
    FILE *dat, *titles, *variants, *archives, *extensions, *prefix, *aliases;
    char scratch[20][512];
    Range range;
    VersionEntry *versions;
    unsigned int version_count, pack, pack_id;
    unsigned long title_count, variant_count, archive_count, prefix_count;
    unsigned long extension_count;
    unsigned long expected_archives;
    unsigned long source_crc;
    unsigned long source_v2_crc;
    unsigned long write_source_crc;
    unsigned long source_length;
    unsigned long dat_revision_id;
    WHDF_Job *job;
    const WHDF_CatalogueControl *control;
    size_t workspace_limit, workspace_peak;
    char owned_directory[512];
} Builder;

static const char *suffixes[SUFFIX_CAP] = {
    ".lha", ".lzx", "_v1.0", "_AGA", "_OCS", "_ECS",
    "_CD32", "_CDTV", "_De", "_En"
};

static void erase_file(const char *path)
{
    whdf_catalogue_io_erase(path);
}

static int formatted_path(int result, size_t capacity)
{
    return result >= 0 && (size_t)result < capacity;
}

static size_t path_directory(const char *path)
{
    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    const char *colon = strrchr(path, ':');
    const char *leaf = slash;
    if (backslash && (!leaf || backslash > leaf))
        leaf = backslash;
    if (colon && (!leaf || colon > leaf))
        leaf = colon;
    return leaf ? (size_t)(leaf - path) + 1 : 0;
}

static int owned_path(char *path, size_t capacity, const char *directory,
                      const char *leaf)
{
    size_t length = strlen(directory);
    int result;
    result = snprintf(path, capacity, "%s%s%s",
                      directory,
                      length && directory[length - 1] != '/' &&
                      directory[length - 1] != '\\' ? "/" : "",
                      leaf);
    return formatted_path(result, capacity);
}

static int reserve_owned_directory(const char *base, const char *purpose,
                                   char *path, size_t capacity)
{
    size_t directory = path_directory(base);
    unsigned long hash = whdf_catalogue_crc32(
        (const unsigned char *)base, strlen(base));
    unsigned long purpose_hash = whdf_catalogue_crc32(
        (const unsigned char *)purpose, strlen(purpose));
    unsigned int attempt;
    hash ^= purpose_hash;
    for (attempt = 0; attempt < 4096; ++attempt) {
        char component[20];
        int made;
        if (!formatted_path(
                snprintf(component, sizeof(component), "whdf%08lx-%04x",
                         hash, attempt),
                sizeof(component)))
            return 0;
        if (!formatted_path(
                snprintf(path, capacity, "%.*s%s", (int)directory, base,
                         component),
                capacity))
            return 0;
        made = whdf_catalogue_io_mkdir(path);
        if (made == 0)
            return 1;
        if (made != 1)
            return 0;
    }
    return 0;
}

static FILE *open_scratch(char *path, size_t capacity,
                          const char *base, const char *suffix)
{
    size_t directory = path_directory(base);
    unsigned long base_hash = whdf_catalogue_crc32(
        (const unsigned char *)base, strlen(base));
    unsigned long suffix_hash = whdf_catalogue_crc32(
        (const unsigned char *)suffix, strlen(suffix));
    if (!formatted_path(
            directory ?
            snprintf(path, capacity, "%.*swhdf%08lx-%08lx",
                     (int)directory, base, base_hash, suffix_hash) :
            snprintf(path, capacity, "whdf%08lx-%08lx",
                     base_hash, suffix_hash),
            capacity))
        return NULL;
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
    return (builder->job && whdf_job_cancel_requested(builder->job)) ||
           (builder->control && builder->control->cancelled &&
            builder->control->cancelled(builder->control->context));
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
    progress.counts.processed =
        phase == 2 ?
            (builder->expected_archives <= 0xffffffffUL - completed ?
             builder->expected_archives + completed : 0xffffffffUL) :
            completed;
    progress.counts.accepted = progress.counts.processed;
    whdf_job_progress(builder->job, &progress, item, "processing catalogue");
}

static unsigned long text_crc(const char *text)
{
    return whdf_catalogue_crc32((const unsigned char *)text, text ? strlen(text) : 0);
}

static unsigned long crc_update(unsigned long crc, const unsigned char *bytes,
                                size_t length)
{
    size_t i;
    unsigned int bit;
    for (i = 0; i < length; ++i) {
        crc ^= bytes[i];
        for (bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((0UL - (crc & 1UL)) & 0xedb88320UL);
    }
    return crc;
}

static int compatible_header(const char *label, const char *name)
{
    static const char *const expected[] = {
        "Commodore Amiga - WHDLoad - Games",
        "Commodore Amiga - WHDLoad - Demos",
        "Commodore Amiga - WHDLoad - Magazines",
        "Commodore Amiga - WHDLoad - Games - Beta & Unofficial",
        "Commodore Amiga - WHDLoad - Demos - Beta & Unofficial"
    };
    static const char prefix[] = "Commodore Amiga - WHDLoad - ";
    unsigned int initial = whdf_pack_id(label);
    if (initial)
        return strcmp(name, expected[initial - 1]) == 0;
    return strncmp(name, prefix, sizeof(prefix) - 1) == 0 &&
           strcmp(name + sizeof(prefix) - 1, label) == 0;
}

static int build_item(Builder *builder, const WHDF_DatArchive *archive,
                      const WHDF_ParseResult *parsed, BuildInput *item)
{
    size_t name_length = strlen(archive->name);
    size_t key_length = strlen(parsed->key);
    if (name_length >= WHDF_NAME_CAP || key_length == 0 ||
        key_length >= WHDF_NAME_CAP || parsed->fact_count > WHDF_FACT_CAP)
        return 0;
    item->name = archive->name;
    item->key = parsed->key;
    item->version = parsed->version;
    item->facts = parsed->facts;
    if (strlen(parsed->version) >= 64)
        return 0;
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

static int range_payload_grow(Builder *builder, size_t needed)
{
    Range *range = &builder->range;
    size_t capacity = range->payload_capacity;
    unsigned char *next;
    if (needed <= capacity)
        return 1;
    if (capacity == 0)
        capacity = 4096;
    while (capacity < needed) {
        if (!builder->workspace_limit ||
            capacity > builder->workspace_limit / 2)
            capacity = needed;
        else
            capacity *= 2;
        if (capacity < range->payload_capacity || capacity < needed)
            return -1;
    }
    if (builder->workspace_limit &&
        (capacity > builder->workspace_limit ||
         capacity > builder->workspace_limit - range->capacity *
                                                   sizeof(range->items[0])))
        return -1;
    next = (unsigned char *)builder_realloc(range->payload, capacity);
    if (!next)
        return -1;
    range->payload = next;
    range->payload_capacity = capacity;
    return 1;
}

static int range_append(Builder *builder, const BuildInput *item)
{
    Range *range = &builder->range;
    BuildItem stored;
    BuildItem *next;
    size_t capacity, payload, added;
    size_t name_length = strlen(item->name) + 1;
    size_t key_length = strlen(item->key) + 1;
    size_t version_length = strlen(item->version) + 1;
    size_t facts_length = item->fact_count * sizeof(item->facts[0]);
    if (name_length > 0xffffffffUL || key_length > 0xffffffffUL ||
        version_length > 0xffffffffUL || facts_length > 0xffffffffUL)
        return -1;
    if (name_length + key_length + version_length + facts_length >
        (size_t)-1 - range->payload_count)
        return -1;
    payload = range->payload_count;
    added = name_length + key_length + version_length + facts_length;
    if (range_payload_grow(builder, payload + added) != 1)
        return -1;
    if (range->count == range->capacity) {
        size_t maximum = builder->workspace_limit ?
            builder->workspace_limit / sizeof(*next) : 1024;
        capacity = range->capacity ? range->capacity * 2 : ITEM_CAP_INITIAL;
        if (capacity < range->capacity)
            return -1;
        if (capacity > maximum)
            capacity = maximum;
        if (capacity > 1024 || capacity <= range->count ||
            capacity * sizeof(*next) / sizeof(*next) != capacity ||
            (builder->workspace_limit &&
             capacity * sizeof(*next) >
                 builder->workspace_limit - range->payload_capacity))
            return -1;
        next = (BuildItem *)builder_realloc(
            range->items, capacity * sizeof(*next));
        if (!next)
            return -1;
        range->items = next;
        range->capacity = capacity;
    }
    stored.name_offset = (unsigned long)payload;
    stored.name_length = (unsigned int)(name_length - 1);
    memcpy(range->payload + payload, item->name, name_length);
    payload += name_length;
    stored.key_offset = (unsigned long)payload;
    stored.key_length = (unsigned int)(key_length - 1);
    memcpy(range->payload + payload, item->key, key_length);
    payload += key_length;
    stored.version_offset = (unsigned long)payload;
    stored.version_length = (unsigned int)(version_length - 1);
    memcpy(range->payload + payload, item->version, version_length);
    payload += version_length;
    stored.facts_offset = (unsigned long)payload;
    memcpy(range->payload + payload, item->facts, facts_length);
    payload += facts_length;
    stored.size = item->size;
    stored.crc32 = item->crc32;
    stored.language_mask = item->language_mask;
    stored.platform_source = item->platform_source;
    stored.platform_resolved = item->platform_resolved;
    stored.crc_present = item->crc_present;
    stored.crc_valid = item->crc_valid;
    stored.fact_count = item->fact_count;
    range->items[range->count++] = stored;
    range->payload_count = payload;
    return 1;
}

static Range *sorting_range;

static int item_compare(const void *left, const void *right)
{
    const BuildItem *a = (const BuildItem *)left, *b = (const BuildItem *)right;
    const unsigned char *ak =
        sorting_range->payload + a->key_offset;
    const unsigned char *bk =
        sorting_range->payload + b->key_offset;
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
        order = strcmp((const char *)sorting_range->payload + a->key_offset,
                       (const char *)sorting_range->payload + b->key_offset);
    if (order == 0)
        order = strcmp((const char *)sorting_range->payload + a->name_offset,
                       (const char *)sorting_range->payload + b->name_offset);
    return order;
}

static int write_exact(FILE *file, const void *bytes, size_t length)
{
    int ok = fwrite(bytes, 1, length, file) == length;
    if (!ok)
        catalogue_io_error = 1;
    return ok;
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
    const unsigned char *facts =
        builder->range.payload + item->facts_offset;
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
        WHDF_Fact value;
        memcpy(&value, facts + i * sizeof(value), sizeof(value));
        fact[0] = (unsigned char)value.field;
        whdf_put_be16(fact + 1, value.id);
        whdf_put_be16(fact + 3, value.qualifier);
        whdf_put_be32(fact + 5, value.number);
        fact[9] = (unsigned char)value.strength;
        fact[10] = (unsigned char)value.conflict;
        whdf_put_be16(fact + 11, value.occurrences);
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
    const char *name =
        (const char *)builder->range.payload + item->name_offset;
    const char *version =
        (const char *)builder->range.payload + item->version_offset;
    size_t key_length = strlen(group_key), name_length = strlen(name);
    size_t encoded_length;
    const char *suffix = name;
    unsigned int flags = 0;
    unsigned long position = file_position(builder->archives);
    unsigned int version_id = version_index(builder, version);
    unsigned int extension, language = item->language_mask;
    unsigned int hardware = 0;
    unsigned char variant[WHDF_CAT_VARIANT_STRIDE];

    if (item->crc_present)
        flags |= 1;
    if (item->crc_valid)
        flags |= 2;
    if (name_length >= key_length &&
        memcmp(name, group_key, key_length) == 0) {
        suffix += key_length;
        flags |= 4;
    }
    encoded_length = encode_suffix(suffix, encoded, sizeof(encoded));
    if (encoded_length == 0 && suffix[0] != 0)
        return 0;
    /* Typed facts remain in the extension. No overlapping chipset/CPU bits are
     * assigned in this reserved v1 field. */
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
    whdf_put_be16(variant + 8, version_id);
    whdf_put_be16(variant + 10, extension);
    if (!write_exact(builder->variants, variant, sizeof(variant)))
        return 0;
    {
        unsigned char source[10];
        whdf_put_be32(source, (unsigned long)name_length);
        whdf_put_be32(source + 4, item->size);
        source[8] = (unsigned char)item->crc_present;
        source[9] = (unsigned char)item->crc_valid;
        builder->source_v2_crc =
            crc_update(builder->source_v2_crc, source, sizeof(source));
        builder->source_v2_crc =
            crc_update(builder->source_v2_crc,
                       (const unsigned char *)name, name_length);
        whdf_put_be32(source, item->crc32);
        builder->source_v2_crc =
            crc_update(builder->source_v2_crc, source, 4);
    }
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
    sorting_range = &builder->range;
    qsort(builder->range.items, builder->range.count,
          sizeof(builder->range.items[0]), item_compare);
    sorting_range = NULL;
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
        const char *key = (const char *)builder->range.payload +
                          builder->range.items[i].key_offset;
        while (group_end < builder->range.count &&
               strcmp((const char *)builder->range.payload +
                          builder->range.items[group_end].key_offset,
                      key) == 0)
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
        {
            char display[WHDF_NAME_CAP];
            unsigned char alias[6];
            size_t display_length, original_length;
            if (!whdf_display_title(builder->definitions, key, display,
                                    sizeof(display)))
                return 0;
            display_length = original_length = strlen(display);
            if (strcmp(display, key) != 0) {
                unsigned char zero = 0;
                if (display_length > 65535)
                    return 0;
                whdf_put_be32(alias, builder->title_count);
                whdf_put_be16(alias + 4, (unsigned int)display_length);
                if (!write_exact(builder->aliases, alias, sizeof(alias)) ||
                    !write_exact(builder->aliases, display, display_length))
                    return 0;
                while ((original_length + 6UL) & 3UL) {
                    if (!write_exact(builder->aliases, &zero, 1))
                        return 0;
                    ++original_length;
                }
            }
        }
        ++builder->title_count;
    }
    builder->range.count = 0;
    builder->range.payload_count = 0;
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
    BuildInput item;
    int result, checked = 0;
    unsigned char encoded[10];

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
        if (!checked) {
            checked = 1;
            if (!compatible_header(whdf_defs_pack_name(builder->definitions,
                                                       builder->pack),
                                   whdf_dat_name(reader))) {
                whdf_dat_destroy(reader);
                fclose(input);
                return WHDF_CAT_FORMAT;
            }
            if (!write_sections) {
                const char *revision = whdf_dat_revision(reader);
                builder->dat_revision_id = text_crc(revision);
                builder->source_crc =
                    crc_update(builder->source_crc,
                               (const unsigned char *)revision,
                               strlen(revision));
            } else if (builder->dat_revision_id !=
                       text_crc(whdf_dat_revision(reader))) {
                whdf_dat_destroy(reader);
                fclose(input);
                return WHDF_CAT_FORMAT;
            }
            if (write_sections)
                builder->write_source_crc =
                    crc_update(0xffffffffUL,
                               (const unsigned char *)whdf_dat_revision(reader),
                               strlen(whdf_dat_revision(reader)));
        }
        if (!whdf_parse(builder->parser, builder->pack, archive.name, &parsed,
                        &error)) {
            whdf_dat_destroy(reader);
            fclose(input);
            return error.code == WHDF_PARSE_CANCELLED ?
                WHDF_CAT_CANCELLED :
                error.code == WHDF_PARSE_MEMORY ?
                WHDF_CAT_MEMORY : WHDF_CAT_FORMAT;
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
            whdf_put_be32(encoded, archive.size);
            whdf_put_be32(encoded + 4, archive.crc32);
            encoded[8] = (unsigned char)archive.crc_present;
            encoded[9] = (unsigned char)archive.crc_valid;
            builder->source_crc =
                crc_update(builder->source_crc,
                           (const unsigned char *)archive.name,
                           strlen(archive.name) + 1);
            builder->source_crc =
                crc_update(builder->source_crc, encoded, sizeof(encoded));
            builder->source_length += strlen(archive.name) + 1 + sizeof(encoded);
            build_progress(builder, 1, builder->archive_count, 0, archive.name);
        } else {
            unsigned int current = folded_prefix(parsed->key);
            if (builder->range.count && current != builder->range.prefix &&
                !flush_range(builder))
                result = -1;
            if (result < 0)
                break;
            {
                unsigned char encoded[10];
                whdf_put_be32(encoded, archive.size);
                whdf_put_be32(encoded + 4, archive.crc32);
                encoded[8] = (unsigned char)archive.crc_present;
                encoded[9] = (unsigned char)archive.crc_valid;
                builder->write_source_crc =
                    crc_update(builder->write_source_crc,
                               (const unsigned char *)archive.name,
                               strlen(archive.name) + 1);
                builder->write_source_crc =
                    crc_update(builder->write_source_crc, encoded,
                               sizeof(encoded));
            }
            builder->range.prefix = current;
            {
                int append = range_append(builder, &item);
                if (append <= 0) {
                    result = append < 0 ? -2 : -1;
                    break;
                }
            }
            build_progress(builder, 2, builder->archive_count,
                          builder->expected_archives, archive.name);
        }
    }
    if (result == 0 && !checked) {
        if (!compatible_header(whdf_defs_pack_name(builder->definitions,
                                                   builder->pack),
                               whdf_dat_name(reader))) {
            whdf_dat_destroy(reader);
            fclose(input);
            return WHDF_CAT_FORMAT;
        }
        builder->dat_revision_id = text_crc(whdf_dat_revision(reader));
        if (!write_sections)
            builder->source_crc =
                crc_update(builder->source_crc,
                           (const unsigned char *)whdf_dat_revision(reader),
                           strlen(whdf_dat_revision(reader)));
        else
            builder->write_source_crc =
                crc_update(0xffffffffUL,
                           (const unsigned char *)whdf_dat_revision(reader),
                           strlen(whdf_dat_revision(reader)));
    }
    if (result == 0 && write_sections && !flush_range(builder))
        result = -1;
    whdf_dat_destroy(reader);
    if (fclose(input) != 0)
        return WHDF_CAT_IO;
    if (result == -1 && build_cancelled(builder))
        return WHDF_CAT_CANCELLED;
    if (result == -2)
        return WHDF_CAT_MEMORY;
    if (catalogue_io_error)
        return WHDF_CAT_IO;
    if (result == 0 && write_sections &&
        (builder->write_source_crc ^ 0xffffffffUL) !=
            (builder->source_crc ^ 0xffffffffUL))
        return WHDF_CAT_FORMAT;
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

static int definition_add(FILE *out, Builder *builder,
                          unsigned int fields[2048],
                          unsigned int ids[2048], unsigned int *count,
                          unsigned int field, unsigned int id)
{
    unsigned char header[8], padding = 0;
    const char *description = "", *base = "";
    size_t description_length, base_length, size;
    unsigned int i;
    if (id == 0)
        return 1;
    for (i = 0; i < *count; ++i)
        if (fields[i] == field && ids[i] == id)
            return 1;
    if (*count == 2048 || field >= WHDF_FIELD_COUNT)
        return 0;
    description = whdf_defs_text(builder->definitions, (WHDF_Field)field, id);
    if (field == WHDF_PLATFORM)
        base = whdf_defs_base(builder->definitions, id);
    if (description[0] == 0 && base[0] == 0)
        return 0;
    fields[*count] = field;
    ids[(*count)++] = id;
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
    return (size & 1UL) == 0 || write_exact(out, &padding, 1);
}

static int write_definitions(FILE *out, Builder *builder)
{
    unsigned char count_bytes[2], padding = 0;
    unsigned int fields[2048], ids[2048], count = 0;
    unsigned char block_header[6], fact[13];
    unsigned long i, size;
    if (fseek(builder->extensions, 0, SEEK_SET) != 0)
        return 0;
    /* Reserve count space; definitions are de-duplicated in stable first use. */
    if (!write_exact(out, count_bytes, sizeof(count_bytes)))
        return 0;
    while (fread(block_header, 1, sizeof(block_header), builder->extensions) ==
           sizeof(block_header)) {
        unsigned int facts = whdf_be16(block_header);
        if (!definition_add(out, builder, fields, ids, &count,
                            WHDF_PLATFORM, whdf_be16(block_header + 2)) ||
            !definition_add(out, builder, fields, ids, &count,
                            WHDF_PLATFORM, whdf_be16(block_header + 4)))
            return 0;
        for (i = 0; i < facts; ++i) {
            unsigned int field, id;
            if (fread(fact, 1, sizeof(fact), builder->extensions) != sizeof(fact))
                return 0;
            field = fact[0];
            id = whdf_be16(fact + 1);
            if (!definition_add(out, builder, fields, ids, &count, field, id) ||
                (whdf_be16(fact + 3) &&
                 field == WHDF_PERSON &&
                 !definition_add(out, builder, fields, ids, &count,
                                 WHDF_MODIFICATION, whdf_be16(fact + 3))))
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

static unsigned long stream_crc_from(FILE *file, unsigned long crc, int *ok)
{
    unsigned char buffer[4096];
    size_t count;
    long position = ftell(file);
    if (position < 0 || fseek(file, 0, SEEK_SET) != 0) {
        *ok = 0;
        return 0;
    }
    while ((count = fread(buffer, 1, sizeof(buffer), file)) != 0)
        crc = crc_update(crc, buffer, count);
    if (ferror(file) || fseek(file, position, SEEK_SET) != 0) {
        *ok = 0;
        return 0;
    }
    return crc;
}

static unsigned long stream_crc(FILE *file, int *ok)
{
    unsigned long crc = stream_crc_from(file, 0xffffffffUL, ok);
    return *ok ? crc ^ 0xffffffffUL : 0;
}

static unsigned long release_identity(const Builder *builder)
{
    const char *pack =
        whdf_defs_pack_name(builder->definitions, builder->pack);
    return crc_update(
        crc_update(builder->dat_revision_id,
                   (const unsigned char *)pack, strlen(pack)),
        (const unsigned char *)"\0", 1);
}

typedef struct V2Definition {
    unsigned int field, id, local;
    unsigned long source_offset, length, output_offset;
} V2Definition;

typedef struct V2Extension {
    unsigned long hash, offset;
    unsigned int length;
    unsigned long next;
} V2Extension;

static WHDF_CatalogueV2Stats v2_writer_stats;
#if WHDF_MEMDEBUG
static int v2_force_hash_collision;
#endif

static int v2_definition_compare(const void *left, const void *right)
{
    const V2Definition *a = (const V2Definition *)left;
    const V2Definition *b = (const V2Definition *)right;
    if (a->field != b->field)
        return a->field < b->field ? -1 : 1;
    if (a->id != b->id)
        return a->id < b->id ? -1 : 1;
    return 0;
}

static unsigned int v2_definition_local(
    const V2Definition *rows, unsigned int count,
    unsigned int field, unsigned int id)
{
    unsigned int low = 0, high = count;
    if (!id)
        return 0;
    while (low < high) {
        unsigned int middle = low + (high - low) / 2;
        if (rows[middle].field < field ||
            (rows[middle].field == field && rows[middle].id < id))
            low = middle + 1;
        else
            high = middle;
    }
    if (low == count || rows[low].field != field || rows[low].id != id)
        return 0;
    return rows[low].local;
}

static int v2_copy_record(FILE *input, unsigned long source_offset,
                          FILE *output, unsigned long length)
{
    unsigned char buffer[4096];
    unsigned long copied = 0;
    if (fseek(input, (long)source_offset, SEEK_SET) != 0)
        return 0;
    while (copied < length) {
        size_t chunk = length - copied > sizeof(buffer) ?
            sizeof(buffer) : (size_t)(length - copied);
        if (fread(buffer, 1, chunk, input) != chunk ||
            !write_exact(output, buffer, chunk))
            return 0;
        copied += (unsigned long)chunk;
    }
    return 1;
}

static int v2_build_definitions(
    Builder *builder, V2Definition **rows_out, unsigned int *count_out,
    FILE **definitions_out, FILE **offsets_out)
{
    FILE *source = NULL, *output = NULL, *offsets = NULL;
    V2Definition *rows = NULL;
    unsigned char header[8], count_bytes[2], word[4], zero = 0;
    unsigned int count = 0, i;
    unsigned long cursor = 2, size;
    source = open_scratch(builder->scratch[9], sizeof(builder->scratch[9]),
                          builder->scratch[0], "v2-def-source");
    if (!source || !write_definitions(source, builder) ||
        fflush(source) != 0 || fseek(source, 0, SEEK_SET) != 0 ||
        fread(count_bytes, 1, 2, source) != 2)
        goto fail;
    count = whdf_be16(count_bytes);
    if (count) {
        if (!builder_workspace(builder->workspace_limit,
                               (size_t)count * sizeof(*rows)))
            goto fail;
        rows = (V2Definition *)builder_calloc(count, sizeof(*rows));
        if (!rows)
            goto fail;
    }
    for (i = 0; i < count; ++i) {
        if (build_cancelled(builder))
            goto fail;
        if (fseek(source, (long)cursor, SEEK_SET) != 0 ||
            fread(header, 1, sizeof(header), source) != sizeof(header))
            goto fail;
        size = 8UL + whdf_be16(header + 4) + whdf_be16(header + 6);
        size += size & 1UL;
        rows[i].field = header[0];
        rows[i].id = whdf_be16(header + 2);
        rows[i].source_offset = cursor;
        rows[i].length = size;
        cursor += size;
    }
    qsort(rows, count, sizeof(*rows), v2_definition_compare);
    output = open_scratch(builder->scratch[10], sizeof(builder->scratch[10]),
                          builder->scratch[0], "v2-definitions");
    offsets = open_scratch(builder->scratch[11], sizeof(builder->scratch[11]),
                           builder->scratch[0], "v2-definition-offsets");
    if (!output || !offsets || !write_exact(output, count_bytes, 2))
        goto fail;
    for (i = 0; i < count; ++i) {
        rows[i].local = i + 1;
        rows[i].output_offset = file_position(output);
        whdf_put_be32(word, rows[i].output_offset);
        if (!write_exact(offsets, word, 4) ||
            !v2_copy_record(source, rows[i].source_offset, output,
                            rows[i].length))
            goto fail;
    }
    while (file_position(output) & 3UL)
        if (!write_exact(output, &zero, 1))
            goto fail;
    if (fflush(output) != 0 || fflush(offsets) != 0)
        goto fail;
    if (fclose(source) != 0) {
        source = NULL;
        goto fail;
    }
    *rows_out = rows;
    *count_out = count;
    *definitions_out = output;
    *offsets_out = offsets;
    return 1;
fail:
    if (source) fclose(source);
    if (output) fclose(output);
    if (offsets) fclose(offsets);
    whdf_free(rows);
    return 0;
}

static unsigned long v2_hash_payload(const unsigned char *data,
                                     unsigned int length)
{
#if WHDF_MEMDEBUG
    if (v2_force_hash_collision)
        return 0;
#endif
    unsigned long hash = 2166136261UL;
    unsigned int i;
    for (i = 0; i < length; ++i) {
        hash ^= data[i];
        hash *= 16777619UL;
    }
    return hash;
}

static int v2_payload_equal(FILE *file, unsigned long offset,
                            const unsigned char *data, unsigned int length)
{
    unsigned char buffer[256];
    unsigned int position = 0;
    if (fseek(file, (long)offset, SEEK_SET) != 0)
        return -1;
    ++v2_writer_stats.payload_seeks;
    while (position < length) {
        unsigned int chunk = length - position > sizeof(buffer) ?
            (unsigned int)sizeof(buffer) : length - position;
        if (fread(buffer, 1, chunk, file) != chunk)
            return -1;
        ++v2_writer_stats.payload_reads;
        v2_writer_stats.payload_bytes += chunk;
        if (memcmp(buffer, data + position, chunk) != 0)
            return 0;
        position += chunk;
    }
    return 1;
}

static int v2_build_extensions(
    Builder *builder, const V2Definition *definitions,
    unsigned int definition_count, FILE **output_out,
    unsigned long **mapping_out)
{
    FILE *output = NULL;
    V2Extension *unique = NULL;
    unsigned long *mapping = NULL;
    unsigned long *buckets = NULL;
    unsigned char header[6], fact[13], count_bytes[4] = {0, 0, 0, 0};
    unsigned char *payload = NULL, zero = 0;
    unsigned int record, old_count = builder->extension_count, unique_count = 0;
    unsigned int facts, fact_index, local, length;
    unsigned long hash, existing, offset, bucket_count = 0, bucket_bytes = 0;
    int found, equal;
    size_t unique_bytes = 0, mapping_bytes = 0, available;
    output = open_scratch(builder->scratch[12], sizeof(builder->scratch[12]),
                          builder->scratch[0], "v2-extensions");
    if (!output || !write_exact(output, count_bytes, 4) ||
        fseek(builder->extensions, 0, SEEK_SET) != 0)
        goto fail;
    if (old_count) {
        v2_writer_stats.extension_inputs = old_count;
        unique_bytes = (size_t)old_count * sizeof(*unique);
        mapping_bytes = (size_t)old_count * sizeof(*mapping);
        if (unique_bytes / sizeof(*unique) != old_count ||
            mapping_bytes / sizeof(*mapping) != old_count ||
            unique_bytes + mapping_bytes > builder->workspace_limit ||
            (size_t)definition_count * sizeof(*definitions) >
                builder->workspace_limit - unique_bytes - mapping_bytes)
            goto fail;
        available = builder->workspace_limit - unique_bytes - mapping_bytes;
        bucket_count = 256;
        while (bucket_count < old_count &&
               bucket_count < 0x40000000UL &&
               bucket_count * 2UL * sizeof(*buckets) <= available)
            bucket_count <<= 1;
        bucket_bytes = bucket_count * sizeof(*buckets);
        if (bucket_bytes > available)
            goto fail;
        unique = (V2Extension *)builder_calloc(old_count, sizeof(*unique));
        mapping = (unsigned long *)builder_calloc(
            old_count, sizeof(*mapping));
        buckets = (unsigned long *)builder_malloc(bucket_bytes);
        if (!unique || !mapping || !buckets)
            goto fail;
        memset(buckets, 0xff, (size_t)bucket_bytes);
        {
            unsigned long i;
            for (i = 0; i < old_count; ++i)
                unique[i].next = 0xffffffffUL;
        }
    }
    for (record = 0; record < old_count; ++record) {
        if (build_cancelled(builder))
            goto fail;
        long append_position = ftell(output);
        if (fread(header, 1, sizeof(header), builder->extensions) !=
                sizeof(header))
            goto fail;
        facts = whdf_be16(header);
        length = 6 + facts * 13U;
        if ((size_t)length + unique_bytes + mapping_bytes + bucket_bytes +
                (size_t)definition_count * sizeof(*definitions) >
                builder->workspace_limit)
            goto fail;
        payload = (unsigned char *)builder_malloc(length);
        if (!payload)
            goto fail;
        memcpy(payload, header, 6);
        local = v2_definition_local(definitions, definition_count,
                                    WHDF_PLATFORM, whdf_be16(header + 2));
        if (whdf_be16(header + 2) && !local)
            goto fail;
        whdf_put_be16(payload + 2, local);
        local = v2_definition_local(definitions, definition_count,
                                    WHDF_PLATFORM, whdf_be16(header + 4));
        if (whdf_be16(header + 4) && !local)
            goto fail;
        whdf_put_be16(payload + 4, local);
        for (fact_index = 0; fact_index < facts; ++fact_index) {
            unsigned int field, external, qualifier;
            if (fread(fact, 1, sizeof(fact), builder->extensions) !=
                    sizeof(fact))
                goto fail;
            field = fact[0];
            external = whdf_be16(fact + 1);
            qualifier = whdf_be16(fact + 3);
            local = v2_definition_local(definitions, definition_count,
                                        field, external);
            if (external && !local)
                goto fail;
            if (qualifier && field == WHDF_PERSON) {
                qualifier = v2_definition_local(
                    definitions, definition_count, WHDF_MODIFICATION, qualifier);
                if (!qualifier)
                    goto fail;
            }
            memcpy(payload + 6 + fact_index * 13U, fact, sizeof(fact));
            whdf_put_be16(payload + 6 + fact_index * 13U + 1, local);
            whdf_put_be16(payload + 6 + fact_index * 13U + 3, qualifier);
        }
        if ((length & 1U) && fread(fact, 1, 1, builder->extensions) != 1)
            goto fail;
        hash = v2_hash_payload(payload, length);
        v2_writer_stats.prior_pair_checks += unique_count;
        found = 0;
        if (bucket_count) {
            existing = buckets[hash & (bucket_count - 1UL)];
            while (existing != 0xffffffffUL) {
                ++v2_writer_stats.hash_probes;
                if (unique[existing].hash == hash &&
                    unique[existing].length == length) {
                    ++v2_writer_stats.payload_comparisons;
                    equal = v2_payload_equal(output, unique[existing].offset,
                                             payload, length);
                    if (equal < 0)
                        goto fail;
                    if (equal) {
                        mapping[record] = unique[existing].offset;
                        found = 1;
                        break;
                    }
                }
                existing = unique[existing].next;
            }
        }
        if (!found) {
            if (append_position < 0 ||
                fseek(output, append_position, SEEK_SET) != 0)
                goto fail;
            offset = (unsigned long)append_position;
            unique[unique_count].hash = hash;
            unique[unique_count].offset = offset;
            unique[unique_count].length = length;
            unique[unique_count].next =
                buckets[hash & (bucket_count - 1UL)];
            buckets[hash & (bucket_count - 1UL)] = unique_count;
            mapping[record] = offset;
            ++unique_count;
            if (!write_exact(output, payload, length) ||
                ((length & 1U) && !write_exact(output, &zero, 1)))
                goto fail;
        } else if (append_position < 0 ||
                   fseek(output, append_position, SEEK_SET) != 0) {
            goto fail;
        }
        whdf_free(payload);
        payload = NULL;
    }
    while (file_position(output) & 3UL)
        if (!write_exact(output, &zero, 1))
            goto fail;
    if (fseek(output, 0, SEEK_SET) != 0)
        goto fail;
    whdf_put_be32(count_bytes, unique_count);
    if (!write_exact(output, count_bytes, 4) || fflush(output) != 0)
        goto fail;
    v2_writer_stats.extension_unique = unique_count;
    whdf_free(unique);
    whdf_free(buckets);
    *output_out = output;
    *mapping_out = mapping;
    return 1;
fail:
    whdf_free(payload);
    whdf_free(unique);
    whdf_free(mapping);
    whdf_free(buckets);
    if (output) fclose(output);
    return 0;
}

static int v2_fold_byte(unsigned char value)
{
    return value >= 'a' && value <= 'z' ? value - 32 : value;
}

static int v2_normalise_equal(const char *left, const char *right)
{
    while (*left || *right) {
        while (*left == ' ' || *left == '-' || *left == '\'') ++left;
        while (*right == ' ' || *right == '-' || *right == '\'') ++right;
        if (v2_fold_byte((unsigned char)*left) !=
            v2_fold_byte((unsigned char)*right))
            return 0;
        if (*left) ++left;
        if (*right) ++right;
    }
    return 1;
}

static unsigned int v2_search_prefix(const char *text)
{
    unsigned int result = 0, count = 0;
    for (; *text && count < 2; ++text) {
        unsigned char value = (unsigned char)*text;
        if (value == ' ' || value == '-' || value == '\'')
            continue;
        value = (unsigned char)v2_fold_byte(value);
        result = count == 0 ? (unsigned int)value << 8 : result | value;
        ++count;
    }
    return result;
}

static int v2_insertion_descriptor(const char *raw, const char *display,
                                   unsigned char **positions_out,
                                   unsigned int *count_out)
{
    unsigned int source = 0, output = 0, count = 0, i;
    size_t raw_length = strlen(raw), display_length = strlen(display);
    unsigned char *positions = NULL;
    if (display_length < raw_length)
        return 0;
    if (display_length != raw_length) {
        positions = (unsigned char *)builder_malloc(
            (display_length - raw_length) * sizeof(*positions));
        if (!positions)
            return -1;
    }
    for (i = 0; i < display_length; ++i) {
        unsigned char byte = (unsigned char)display[i];
        if (source < raw_length && byte == (unsigned char)raw[source])
            ++source;
        else if (byte == 0x20 && output <= 255)
            positions[count++] = (unsigned char)output;
        else {
            whdf_free(positions);
            return 0;
        }
        ++output;
    }
    if (source != raw_length) {
        whdf_free(positions);
        return 0;
    }
    *positions_out = positions;
    *count_out = count;
    return 1;
}

static int v2_build_titles(
    Builder *builder, FILE **titles_out, FILE **offsets_out,
    FILE **exceptions_out)
{
    FILE *titles = NULL, *offsets = NULL, *exceptions = NULL;
    unsigned char title_header[12], alias_header[6], value[4], padding = 0;
    unsigned char old_header[8], exception[8], *positions = NULL;
    char raw[WHDF_NAME_CAP], display[WHDF_NAME_CAP], *alias = NULL;
    unsigned long title_index = 0, exception_count = 0;
    unsigned long alias_index = 0xffffffffUL, alias_position;
    unsigned int alias_length = 0, kind, position_count;
    long alias_next;
    titles = open_scratch(builder->scratch[13], sizeof(builder->scratch[13]),
                          builder->scratch[0], "v2-titles");
    offsets = open_scratch(builder->scratch[14], sizeof(builder->scratch[14]),
                           builder->scratch[0], "v2-title-offsets");
    exceptions = open_scratch(builder->scratch[15],
                              sizeof(builder->scratch[15]),
                              builder->scratch[0], "v2-exceptions");
    if (!titles || !offsets || !exceptions ||
        !write_exact(exceptions, value, 4) ||
        fseek(builder->titles, 0, SEEK_SET) != 0 ||
        fseek(builder->aliases, 0, SEEK_SET) != 0)
        goto fail;
    alias_next = ftell(builder->aliases);
    for (;;) {
        if (build_cancelled(builder))
            goto fail;
        unsigned int raw_length, display_length;
        size_t got = fread(old_header, 1, sizeof(old_header), builder->titles);
        if (got == 0 && feof(builder->titles))
            break;
        if (got != sizeof(old_header))
            goto fail;
        raw_length = whdf_be16(old_header + 4);
        if (raw_length >= sizeof(raw) ||
            fread(raw, 1, raw_length, builder->titles) != raw_length)
            goto fail;
        raw[raw_length] = 0;
        if ((raw_length & 1U) &&
            fread(&padding, 1, 1, builder->titles) != 1)
            goto fail;
        if (alias_next >= 0 && alias_index == 0xffffffffUL) {
            alias_position = (unsigned long)alias_next;
            if (fseek(builder->aliases, (long)alias_position, SEEK_SET) == 0 &&
                fread(alias_header, 1, sizeof(alias_header), builder->aliases) ==
                    sizeof(alias_header)) {
                alias_index = whdf_be32(alias_header);
                alias_length = whdf_be16(alias_header + 4);
                if (alias_length >= sizeof(display))
                    goto fail;
                alias = (char *)builder_malloc(alias_length + 1);
                if (!alias ||
                    fread(alias, 1, alias_length, builder->aliases) != alias_length)
                    goto fail;
                alias[alias_length] = 0;
                {
                    unsigned long consumed = 6UL + alias_length;
                    while (consumed & 3UL) {
                        if (fread(&padding, 1, 1, builder->aliases) != 1)
                            goto fail;
                        ++consumed;
                    }
                }
                alias_next = ftell(builder->aliases);
            } else if (!feof(builder->aliases))
                goto fail;
        }
        if (alias_index == title_index) {
            strcpy(display, alias);
            alias_index = 0xffffffffUL;
            whdf_free(alias);
            alias = NULL;
        } else
            strcpy(display, raw);
        positions = NULL;
        position_count = 0;
        if (strcmp(raw, display) == 0) {
            kind = 0;
            display_length = 0;
        } else {
            int insert = v2_insertion_descriptor(raw, display, &positions,
                                                  &position_count);
            if (insert < 0)
                goto fail;
            if (insert) {
                kind = 1;
                display_length = position_count;
            } else {
                kind = v2_normalise_equal(raw, display) ? 2 : 3;
                display_length = (unsigned int)strlen(display);
            }
        }
        whdf_put_be32(value, (unsigned long)ftell(titles));
        if (!write_exact(offsets, value, 4))
            goto fail;
        memcpy(title_header, old_header, 4);
        memcpy(title_header + 4, old_header + 4, 4);
        title_header[8] = (unsigned char)kind;
        title_header[9] = 0;
        whdf_put_be16(title_header + 10, display_length);
        if (!write_exact(titles, title_header, 12) ||
            !write_exact(titles, raw, raw_length) ||
            !write_exact(titles, kind == 1 ? (const void *)positions :
                                  (const void *)(kind ? display : ""),
                         display_length) ||
            (((12UL + raw_length + display_length) & 1UL) &&
             !write_exact(titles, &padding, 1)))
            goto fail;
        whdf_free(positions);
        positions = NULL;
        {
            unsigned int raw_prefix = v2_search_prefix(raw);
            unsigned int folded_raw =
                (unsigned int)v2_fold_byte((unsigned char)raw[0]) << 8;
            if (raw[1])
                folded_raw |=
                    (unsigned int)v2_fold_byte((unsigned char)raw[1]);
            if (folded_raw != raw_prefix) {
                exception[0] = 1;
                exception[1] = 0;
                whdf_put_be16(exception + 2, raw_prefix);
                whdf_put_be32(exception + 4, title_index);
                if (!write_exact(exceptions, exception, 8))
                    goto fail;
                ++exception_count;
            }
            if (kind == 3) {
                exception[0] = 2;
                exception[1] = 0;
                whdf_put_be16(exception + 2, v2_search_prefix(display));
                whdf_put_be32(exception + 4, title_index);
                if (!write_exact(exceptions, exception, 8))
                    goto fail;
                ++exception_count;
            }
        }
        ++title_index;
    }
    while (file_position(titles) & 3UL)
        if (!write_exact(titles, &padding, 1))
            goto fail;
    while ((4UL + exception_count * 8UL) & 3UL)
        if (!write_exact(exceptions, &padding, 1))
            goto fail;
    whdf_put_be32(value, exception_count);
    if (fseek(exceptions, 0, SEEK_SET) != 0 ||
        !write_exact(exceptions, value, 4) ||
        fflush(titles) != 0 || fflush(offsets) != 0 ||
        fflush(exceptions) != 0)
        goto fail;
    if (alias_index != 0xffffffffUL)
        goto fail;
    *titles_out = titles;
    *offsets_out = offsets;
    *exceptions_out = exceptions;
    return 1;
fail:
    whdf_free(positions);
    whdf_free(alias);
    if (titles) fclose(titles);
    if (offsets) fclose(offsets);
    if (exceptions) fclose(exceptions);
    return 0;
}

static int v2_append(FILE *out, FILE *input,
                     unsigned long *offset, unsigned long *length)
{
    unsigned char buffer[4096], zero = 0;
    size_t count;
    long position = ftell(out);
    unsigned long file_length;
    if (position < 0 || fseek(input, 0, SEEK_SET) != 0)
        return 0;
    *offset = (unsigned long)position;
    while ((count = fread(buffer, 1, sizeof(buffer), input)) != 0)
        if (!write_exact(out, buffer, count))
            return 0;
    if (ferror(input))
        return 0;
    position = ftell(out);
    if (position < 0 || (unsigned long)position < *offset)
        return 0;
    file_length = (unsigned long)position;
    *length = file_length - *offset;
    while (file_length & 3UL) {
        if (!write_exact(out, &zero, 1))
            return 0;
        ++file_length;
    }
    return 1;
}

static int v2_build_prefix(Builder *builder, FILE *titles,
                           FILE *title_offsets, FILE **output_out)
{
    FILE *output = NULL;
    unsigned char row[6], value[4], zero = 0;
    unsigned long i, title, *old_offsets = NULL, *new_offsets = NULL;
    unsigned long cursor = 0, record_length, key_length;
    unsigned char title_header[8], one[4];
    output = open_scratch(builder->scratch[16], sizeof(builder->scratch[16]),
                          builder->scratch[0], "v2-prefix");
    if (!output || fseek(builder->prefix, 0, SEEK_SET) != 0)
        goto fail;
    for (i = 0; i < builder->prefix_count; ++i) {
        if (fread(row, 1, sizeof(row), builder->prefix) != sizeof(row) ||
            !write_exact(output, row, 2))
            goto fail;
    }
    while (file_position(output) & 3UL)
        if (!write_exact(output, &zero, 1))
            goto fail;
    if (fseek(builder->prefix, 0, SEEK_SET) != 0)
        goto fail;
    if (builder->title_count == 0xffffffffUL ||
        (size_t)(builder->title_count + 1) * sizeof(*old_offsets) * 2 >
            builder->workspace_limit)
        goto fail;
    old_offsets = (unsigned long *)builder_calloc(
        builder->title_count + 1, sizeof(*old_offsets));
    new_offsets = (unsigned long *)builder_calloc(
        builder->title_count + 1, sizeof(*new_offsets));
    if (!old_offsets || !new_offsets)
        goto fail;
    if (fseek(builder->titles, 0, SEEK_SET) != 0 ||
        fseek(title_offsets, 0, SEEK_SET) != 0)
        goto fail;
    for (title = 0; title < builder->title_count; ++title) {
        if (fread(title_header, 1, sizeof(title_header), builder->titles) !=
                sizeof(title_header) ||
            fread(one, 1, 4, title_offsets) != 4)
            goto fail;
        key_length = whdf_be16(title_header + 4);
        old_offsets[title] = cursor;
        new_offsets[title] = whdf_be32(one);
        record_length = (8UL + key_length + 1UL) & ~1UL;
        if (fseek(builder->titles, (long)key_length + (record_length - 8UL -
                                                      key_length),
                 SEEK_CUR) != 0)
            goto fail;
        cursor += record_length;
    }
    old_offsets[builder->title_count] =
        (file_position(builder->titles) + 3UL) & ~3UL;
    new_offsets[builder->title_count] = (file_position(titles) + 3UL) & ~3UL;
    for (i = 0; i < builder->prefix_count; ++i) {
        unsigned long boundary;
        if (fread(row, 1, sizeof(row), builder->prefix) != sizeof(row))
            goto fail;
        boundary = whdf_be32(row + 2);
        for (title = 0; title <= builder->title_count; ++title)
            if (old_offsets[title] == boundary)
                break;
        if (title > builder->title_count)
            goto fail;
        whdf_put_be32(value, new_offsets[title]);
        if (!write_exact(output, value, 4))
            goto fail;
    }
    whdf_put_be32(value, new_offsets[builder->title_count]);
    if (!write_exact(output, value, 4) || fflush(output) != 0)
        goto fail;
    whdf_free(old_offsets);
    whdf_free(new_offsets);
    *output_out = output;
    return 1;
fail:
    whdf_free(old_offsets);
    whdf_free(new_offsets);
    if (output) fclose(output);
    return 0;
}

static int v2_build_variants(Builder *builder, const unsigned long *extensions,
                             FILE **output_out)
{
    FILE *output = NULL;
    unsigned char row[12], encoded[12];
    unsigned int old_extension;
    output = open_scratch(builder->scratch[17], sizeof(builder->scratch[17]),
                          builder->scratch[0], "v2-variants");
    if (!output || fseek(builder->variants, 0, SEEK_SET) != 0)
        goto fail;
    while (fread(row, 1, sizeof(row), builder->variants) == sizeof(row)) {
        old_extension = whdf_be16(row + 10);
        memcpy(encoded, row, 6);
        memcpy(encoded + 6, row + 8, 2);
        if (old_extension == WHDF_CAT_MISSING16)
            whdf_put_be32(encoded + 8, 0xffffffffUL);
        else {
            if (old_extension >= builder->extension_count)
                goto fail;
            whdf_put_be32(encoded + 8, extensions[old_extension]);
        }
        if (!write_exact(output, encoded, 12))
            goto fail;
    }
    if (!feof(builder->variants) || fflush(output) != 0)
        goto fail;
    *output_out = output;
    return 1;
fail:
    if (output) fclose(output);
    return 0;
}

static WHDF_CatalogueCode compose_v2(Builder *builder, const char *candidate)
{
    static const unsigned char magic[8] =
        {'W','H','D','F','V','2',0,0};
    FILE *out = NULL, *prefix = NULL, *titles = NULL, *title_offsets = NULL;
    FILE *variants = NULL, *definitions = NULL, *definition_offsets = NULL;
    FILE *dictionary = NULL, *extensions = NULL, *exceptions = NULL;
    V2Definition *definition_rows = NULL;
    unsigned long *extension_mapping = NULL;
    unsigned int definition_count = 0, i;
    unsigned long offsets[10], lengths[10], total, definition_state;
    unsigned long state = 0xffffffffUL, integrity;
    unsigned char header[192] = {0}, buffer[4096];
    size_t count, index;
    int ok = 1;
    WHDF_CatalogueCode code = WHDF_CAT_OK;
    if (fflush(builder->titles) != 0 || fflush(builder->variants) != 0 ||
        fflush(builder->archives) != 0 || fflush(builder->extensions) != 0 ||
        fflush(builder->prefix) != 0 || fflush(builder->aliases) != 0)
        goto io_error;
    if (!v2_build_definitions(builder, &definition_rows, &definition_count,
                              &definitions, &definition_offsets) ||
        !v2_build_extensions(builder, definition_rows, definition_count,
                             &extensions, &extension_mapping) ||
        !v2_build_variants(builder, extension_mapping, &variants) ||
        !v2_build_titles(builder, &titles, &title_offsets, &exceptions) ||
        !v2_build_prefix(builder, titles, title_offsets, &prefix))
        goto io_error;
    dictionary = open_scratch(builder->scratch[18],
                              sizeof(builder->scratch[18]),
                              builder->scratch[0], "v2-dictionary");
    if (!dictionary || !write_dictionaries(dictionary, builder) ||
        fflush(dictionary) != 0)
        goto io_error;
    out = fopen(candidate, "wb+");
    if (!out || !write_exact(out, header, sizeof(header)))
        goto io_error;
    {
        FILE *ordered[10] = {
            prefix, titles, title_offsets, variants, builder->archives,
            definitions, definition_offsets, dictionary, extensions, exceptions
        };
        for (i = 0; i < 10; ++i)
            if (!v2_append(out, ordered[i], offsets + i, lengths + i))
                goto io_error;
    }
    total = file_position(out);
    if (total == 0xffffffffUL)
        goto io_error;
    memcpy(header, magic, 8);
    whdf_put_be16(header + 8, 2);
    whdf_put_be16(header + 10, 1);
    whdf_put_be16(header + 12, sizeof(header));
    whdf_put_be16(header + 14, 10);
    whdf_put_be32(header + 16, total);
    {
        unsigned long pack_state = 0xffffffffUL;
        const char *pack =
            whdf_defs_pack_name(builder->definitions, builder->pack);
        static const unsigned char pack_tag[] = "WHDFPACK-v2";
        pack_state = crc_update(pack_state, pack_tag, sizeof(pack_tag));
        pack_state = crc_update(pack_state, (const unsigned char *)pack,
                                strlen(pack));
        whdf_put_be32(header + 20, pack_state ^ 0xffffffffUL);
    }
    whdf_put_be32(header + 24, builder->dat_revision_id);
    whdf_put_be32(header + 28, builder->source_v2_crc ^ 0xffffffffUL);
    definition_state = stream_crc_from(definitions, 0xffffffffUL, &ok);
    if (!ok)
        goto io_error;
    definition_state = stream_crc_from(definition_offsets,
                                       definition_state, &ok);
    if (!ok)
        goto io_error;
    whdf_put_be32(header + 32, definition_state ^ 0xffffffffUL);
    whdf_put_be32(header + 36, text_crc("WHDFCAT-v2"));
    whdf_put_be32(header + 40, builder->title_count);
    whdf_put_be32(header + 44, builder->variant_count);
    whdf_put_be32(header + 48, builder->archive_count);
    whdf_put_be32(header + 52, builder->prefix_count);
    whdf_put_be32(header + 56, 1);
    whdf_put_be32(header + 60, 0);
    for (i = 0; i < 10; ++i) {
        unsigned long base = 72UL + i * 12UL;
        whdf_put_be16(header + base, i + 1);
        whdf_put_be16(header + base + 2, 1);
        whdf_put_be32(header + base + 4, offsets[i]);
        whdf_put_be32(header + base + 8, lengths[i]);
    }
    if (fseek(out, 0, SEEK_SET) != 0 ||
        !write_exact(out, header, sizeof(header)) ||
        fflush(out) != 0 || fseek(out, 0, SEEK_SET) != 0)
        goto io_error;
    while ((count = fread(buffer, 1, sizeof(buffer), out)) != 0) {
        for (index = 0; index < count; ++index) {
            state ^= buffer[index];
            for (i = 0; i < 8; ++i)
                state = (state >> 1) ^
                    ((0UL - (state & 1UL)) & 0xedb88320UL);
        }
    }
    if (ferror(out) || (unsigned long)ftell(out) != total)
        goto io_error;
    integrity = state ^ 0xffffffffUL;
    whdf_put_be32(header + 64, integrity);
    if (fseek(out, 0, SEEK_SET) != 0 ||
        !write_exact(out, header, sizeof(header)) || fflush(out) != 0)
        goto io_error;
    if (fclose(out) != 0) {
        out = NULL;
        goto io_error;
    }
    out = NULL;
    if (fclose(prefix) != 0) prefix = NULL, code = WHDF_CAT_IO;
    else prefix = NULL;
    if (fclose(titles) != 0) titles = NULL, code = WHDF_CAT_IO;
    else titles = NULL;
    if (fclose(title_offsets) != 0) title_offsets = NULL, code = WHDF_CAT_IO;
    else title_offsets = NULL;
    if (fclose(variants) != 0) variants = NULL, code = WHDF_CAT_IO;
    else variants = NULL;
    if (fclose(definitions) != 0) definitions = NULL, code = WHDF_CAT_IO;
    else definitions = NULL;
    if (fclose(definition_offsets) != 0)
        definition_offsets = NULL, code = WHDF_CAT_IO;
    else definition_offsets = NULL;
    if (fclose(dictionary) != 0) dictionary = NULL, code = WHDF_CAT_IO;
    else dictionary = NULL;
    if (fclose(extensions) != 0) extensions = NULL, code = WHDF_CAT_IO;
    else extensions = NULL;
    if (fclose(exceptions) != 0) exceptions = NULL, code = WHDF_CAT_IO;
    else exceptions = NULL;
    whdf_free(definition_rows);
    whdf_free(extension_mapping);
    if (code != WHDF_CAT_OK) {
        erase_file(candidate);
        return code;
    }
    return WHDF_CAT_OK;
io_error:
    if (out) fclose(out);
    if (prefix) fclose(prefix);
    if (titles) fclose(titles);
    if (title_offsets) fclose(title_offsets);
    if (variants) fclose(variants);
    if (definitions) fclose(definitions);
    if (definition_offsets) fclose(definition_offsets);
    if (dictionary) fclose(dictionary);
    if (extensions) fclose(extensions);
    if (exceptions) fclose(exceptions);
    whdf_free(definition_rows);
    whdf_free(extension_mapping);
    erase_file(candidate);
    return catalogue_memory_error ? WHDF_CAT_MEMORY : WHDF_CAT_IO;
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
    fflush(builder->extensions); fflush(builder->prefix); fflush(builder->aliases);

    /* Convert six-byte temporary entries into the split v1 key/range arrays. */
    prefix_range = open_scratch(builder->scratch[6], sizeof(builder->scratch[6]),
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
    if (!append_file(out, builder->aliases, offsets + 2, lengths + 2) ||
        !append_file(out, builder->variants, offsets + 3, lengths + 3) ||
        !append_file(out, builder->archives, offsets + 4, lengths + 4))
        goto io_error;
    definitions = open_scratch(builder->scratch[7], sizeof(builder->scratch[7]),
                               candidate, "definitions");
    if (!definitions || !write_definitions(definitions, builder))
        goto io_error;
    if (fflush(definitions) != 0 ||
        !append_file(out, definitions, offsets + 5, lengths + 5))
        goto io_error;
    {
        int definition_ok = 1;
        unsigned long definition_crc = stream_crc(definitions, &definition_ok);
        if (!definition_ok)
            goto io_error;
        whdf_put_be32(header + 36, definition_crc);
    }
    dictionary = open_scratch(builder->scratch[8], sizeof(builder->scratch[8]),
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
    whdf_put_be32(header + 24, release_identity(builder));
    whdf_put_be32(header + 32, builder->source_crc ^ 0xffffffffUL);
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
    erase_file(builder->scratch[6]); erase_file(builder->scratch[7]);
    erase_file(builder->scratch[8]);
    return WHDF_CAT_FORMAT;
io_error:
    if (out) fclose(out);
    if (prefix_range) fclose(prefix_range);
    if (definitions) fclose(definitions);
    if (dictionary) fclose(dictionary);
    erase_file(builder->scratch[6]); erase_file(builder->scratch[7]);
    erase_file(builder->scratch[8]);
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
    if (builder->aliases) fclose(builder->aliases);
    whdf_free(builder->range.items);
    whdf_free(builder->range.payload);
    whdf_free(builder->versions);
    for (i = 0; i < 20; ++i)
        if (builder->scratch[i][0])
            erase_file(builder->scratch[i]);
    builder->range.items = NULL;
    builder->range.payload = NULL;
}

static void builder_release_range(Builder *builder)
{
    whdf_free(builder->range.items);
    whdf_free(builder->range.payload);
    builder->range.items = NULL;
    builder->range.payload = NULL;
    builder->range.count = 0;
    builder->range.capacity = 0;
    builder->range.payload_count = 0;
    builder->range.payload_capacity = 0;
}

typedef struct PromotePlan {
    int active_exists, active_valid, backup_exists, backup_valid, version;
} PromotePlan;

static WHDF_CatalogueCode inspect_promotion_file(
    const char *path, const WHDF_CatalogueControl *control,
    int version, size_t workspace_limit, int *exists, int *valid)
{
    FILE *probe = fopen(path, "rb");
    WHDF_CatalogueCode code;
    *exists = probe != NULL;
    *valid = 0;
    if (!probe)
        return WHDF_CAT_OK;
    {
        FILE *closing = probe;
        probe = NULL;
        if (fclose(closing) != 0)
            return WHDF_CAT_IO;
    }
    code = version == 2 ?
        whdf_catalogue_v2_verify_controlled(path, control, workspace_limit) :
                          whdf_catalogue_verify_controlled(path, control);
    if (code == WHDF_CAT_OK)
        *valid = 1;
    else if (code != WHDF_CAT_FORMAT && code != WHDF_CAT_INTEGRITY &&
             code != WHDF_CAT_UNSUPPORTED)
        return code;
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode prepare_promotion(
    const char *output, const WHDF_CatalogueControl *control,
    int version, size_t workspace_limit, PromotePlan *plan)
{
    char backup[600];
    plan->active_exists = plan->active_valid = 0;
    plan->backup_exists = plan->backup_valid = 0;
    plan->version = version;
    {
        WHDF_CatalogueCode code = inspect_promotion_file(
            output, control, version, workspace_limit, &plan->active_exists,
            &plan->active_valid);
        if (code != WHDF_CAT_OK)
            return code;
    }
    if (!formatted_path(
            snprintf(backup, sizeof(backup), "%s.backup", output),
            sizeof(backup)))
        return version == 2 ? WHDF_CAT_OK : WHDF_CAT_ARGUMENT;
#if WHDF_PLATFORM_AMIGA
    if (strlen(output + path_directory(output)) + strlen(".backup") > 30)
        return version == 2 ? WHDF_CAT_OK : WHDF_CAT_ARGUMENT;
#endif
    return inspect_promotion_file(backup, control, version, workspace_limit,
                                  &plan->backup_exists, &plan->backup_valid);
}

static int discard_existing(const char *path)
{
    FILE *probe = fopen(path, "rb");
    if (!probe)
        return 1;
    {
        FILE *closing = probe;
        probe = NULL;
        if (fclose(closing) != 0)
            return 0;
    }
    return whdf_catalogue_io_erase(path) == 0;
}

static int reserve_activation_lock(const char *output, char *path,
                                   size_t capacity)
{
    size_t directory = path_directory(output);
    unsigned long hash = whdf_catalogue_crc32(
        (const unsigned char *)output, strlen(output));
    int made;
    if (!formatted_path(
            snprintf(path, capacity, "%.*swhdf%08lx-lock",
                     (int)directory, output, hash),
            capacity))
        return 0;
    made = whdf_catalogue_io_mkdir(path);
    return made == 0;
}

static WHDF_CatalogueCode promote_planned(const char *candidate,
                                          const char *output,
                                          const PromotePlan *plan)
{
    char backup[600], previous[600], archive_directory[512], lock[512];
    int moved_active = 0, moved_previous = 0;
    int keep_archive = 0, archive_reserved = 0;
    WHDF_CatalogueCode result = WHDF_CAT_OK;
    if (plan->version == 2) {
        if (!reserve_activation_lock(output, lock, sizeof(lock)))
            return WHDF_CAT_IO;
        if (plan->active_exists) {
            if (!reserve_owned_directory(
                    output, plan->active_valid ? "backup" : "previous",
                    archive_directory, sizeof(archive_directory)) ||
                !owned_path(backup, sizeof(backup), archive_directory,
                            plan->active_valid ? "previous.cat" :
                                                 "corrupt.cat")) {
                whdf_catalogue_io_rmdir(lock);
                return WHDF_CAT_IO;
            }
            if (rename(output, backup) != 0) {
                whdf_catalogue_io_rmdir(archive_directory);
                whdf_catalogue_io_rmdir(lock);
                return WHDF_CAT_IO;
            }
            archive_reserved = 1;
            moved_active = plan->active_valid;
            moved_previous = !plan->active_valid;
            keep_archive = 1;
        }
        if (rename(candidate, output) != 0) {
            result = WHDF_CAT_IO;
            if (keep_archive && rename(backup, output) != 0)
                keep_archive = 1;
            else if (keep_archive)
                keep_archive = 0;
        }
        if (archive_reserved && !keep_archive)
            whdf_catalogue_io_rmdir(archive_directory);
        whdf_catalogue_io_rmdir(lock);
        return result;
    }
    if (!formatted_path(
            snprintf(backup, sizeof(backup), "%s.backup", output),
            sizeof(backup)) ||
        !formatted_path(
            snprintf(previous, sizeof(previous), "%s.previous", output),
            sizeof(previous)))
        return WHDF_CAT_ARGUMENT;
    /*
     * A valid active image is moved intact to the backup slot. A corrupt active
     * image goes to .previous, leaving a verified backup untouched. Only the
     * candidate rename crosses the short activation barrier.
     */
    if (plan->active_valid) {
        if (!discard_existing(backup))
            return WHDF_CAT_IO;
        if (rename(output, backup) != 0)
            return WHDF_CAT_IO;
        moved_active = 1;
    } else if (plan->active_exists) {
        if (!discard_existing(previous))
            return WHDF_CAT_IO;
        if (rename(output, previous) != 0)
            return WHDF_CAT_IO;
        moved_previous = 1;
    } else if (plan->backup_exists && !plan->backup_valid) {
        if (!discard_existing(backup))
            return WHDF_CAT_IO;
    }
    if (rename(candidate, output) != 0) {
        if (moved_active && rename(backup, output) != 0)
            return WHDF_CAT_IO;
        if (moved_previous && rename(previous, output) != 0)
            return WHDF_CAT_IO;
        return WHDF_CAT_IO;
    }
    return WHDF_CAT_OK;
}

typedef struct PromoteContext {
    const char *candidate, *output;
    PromotePlan plan;
} PromoteContext;

static long activate_candidate(void *opaque)
{
    PromoteContext *context = (PromoteContext *)opaque;
    return promote_planned(context->candidate, context->output,
                           &context->plan) == WHDF_CAT_OK ? 0 : -1;
}

static WHDF_CatalogueCode build_internal(
    const WHDF_CatalogueBuildOptions *options, WHDF_Job *job,
    const WHDF_CatalogueControl *control, int version)
{
    Builder builder;
    WHDF_ParseError error;
    WHDF_CatalogueCode code;
    char candidate[512];
    memset(&builder, 0, sizeof(builder));
    catalogue_io_error = 0;
    catalogue_memory_error = 0;
    if (!options || !options->definitions_directory || !options->dat_path ||
        !options->pack || !options->output_path)
        return WHDF_CAT_ARGUMENT;
    builder.job = job;
    builder.control = control;
    builder.workspace_limit = version == 2 ?
        (options->workspace_limit ? options->workspace_limit :
         V2_DEFAULT_WORKSPACE) : 0;
    if (version == 2) {
        memset(&v2_writer_stats, 0, sizeof(v2_writer_stats));
        v2_writer_stats.workspace_limit = (unsigned long)builder.workspace_limit;
    }
    if (version == 2 && builder.workspace_limit < V2_MINIMUM_WORKSPACE)
        return WHDF_CAT_MEMORY;
#if WHDF_PLATFORM_AMIGA
    if (strlen(options->output_path + path_directory(options->output_path)) >
            30)
        return WHDF_CAT_ARGUMENT;
#endif
    builder.source_crc = 0xffffffffUL;
    builder.source_v2_crc = 0xffffffffUL;
    if (!reserve_owned_directory(options->output_path, "candidate",
                                 builder.owned_directory,
                                 sizeof(builder.owned_directory)) ||
        !owned_path(candidate, sizeof(candidate), builder.owned_directory,
                    "candidate.cat"))
        return WHDF_CAT_IO;
    builder.versions = (VersionEntry *)builder_calloc(
        VERSION_CAP, sizeof(*builder.versions));
    if (!builder.versions) {
        whdf_catalogue_io_rmdir(builder.owned_directory);
        return WHDF_CAT_MEMORY;
    }
    if (!whdf_defs_load(options->definitions_directory, &builder.definitions,
                        &error)) {
        builder_cleanup(&builder);
        whdf_catalogue_io_rmdir(builder.owned_directory);
        return error.code == WHDF_PARSE_MEMORY ? WHDF_CAT_MEMORY : WHDF_CAT_FORMAT;
    }
    builder.pack_id = whdf_defs_pack_id(builder.definitions, options->pack);
    if (!builder.pack_id) {
        builder_cleanup(&builder);
        whdf_catalogue_io_rmdir(builder.owned_directory);
        return WHDF_CAT_ARGUMENT;
    }
    builder.pack = builder.pack_id;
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
    builder.aliases = open_scratch(builder.scratch[5], sizeof(builder.scratch[5]),
                                   candidate, "aliases");
    if (!builder.parser) {
        builder_cleanup(&builder);
        whdf_catalogue_io_rmdir(builder.owned_directory);
        return WHDF_CAT_MEMORY;
    }
    if (!builder.titles || !builder.variants ||
        !builder.archives || !builder.extensions || !builder.prefix ||
        !builder.aliases) {
        builder_cleanup(&builder);
        whdf_catalogue_io_rmdir(builder.owned_directory);
        return WHDF_CAT_IO;
    }
    code = collect_pass(&builder, options->dat_path, 0);
    builder.expected_archives = builder.archive_count;
    builder.archive_count = 0;
    if (code == WHDF_CAT_OK)
        code = collect_pass(&builder, options->dat_path, 1);
    builder_release_range(&builder);
    if (code == WHDF_CAT_OK)
        code = version == 2 ? compose_v2(&builder, candidate) :
                              compose(&builder, candidate);
    if (code != WHDF_CAT_OK && build_cancelled(&builder))
        code = WHDF_CAT_CANCELLED;
    if (code == WHDF_CAT_OK)
        code = version == 2 ? whdf_catalogue_v2_verify_controlled(
                                candidate, control, builder.workspace_limit) :
                              whdf_catalogue_verify(candidate);
    if (code == WHDF_CAT_OK && build_cancelled(&builder))
        code = WHDF_CAT_CANCELLED;
    if (code == WHDF_CAT_OK) {
        PromotePlan plan;
        if (version == 2) {
            unsigned char magic[8];
            FILE *existing = fopen(options->output_path, "rb");
            if (existing) {
                size_t got = fread(magic, 1, sizeof(magic), existing);
                if (fclose(existing) != 0 || got != sizeof(magic)) {
                    erase_file(candidate);
                    builder_cleanup(&builder);
                    whdf_catalogue_io_rmdir(builder.owned_directory);
                    return WHDF_CAT_IO;
                }
                if (memcmp(magic, "WHDFCAT\0", 8) == 0) {
                    erase_file(candidate);
                    builder_cleanup(&builder);
                    whdf_catalogue_io_rmdir(builder.owned_directory);
                    return WHDF_CAT_UNSUPPORTED;
                }
            }
        }
        code = prepare_promotion(options->output_path, control, version,
                                 builder.workspace_limit, &plan);
        if (code != WHDF_CAT_OK) {
            erase_file(candidate);
            builder_cleanup(&builder);
            whdf_catalogue_io_rmdir(builder.owned_directory);
            return code;
        }
        if (job) {
            PromoteContext activation = {candidate, options->output_path, plan};
            WHDF_Result result = whdf_job_activate(job, activate_candidate,
                                                   &activation);
            code = result == WHDF_DONE || result == WHDF_DONE_WARNINGS ?
                WHDF_CAT_OK : result == WHDF_CANCELLED ?
                WHDF_CAT_CANCELLED : WHDF_CAT_IO;
        } else
            code = promote_planned(candidate, options->output_path, &plan);
    }
    if (code != WHDF_CAT_OK)
        erase_file(candidate);
    builder_cleanup(&builder);
    if (whdf_catalogue_io_rmdir(builder.owned_directory) != 0)
        code = code == WHDF_CAT_OK ? WHDF_CAT_IO : code;
    return code;
}

WHDF_CatalogueCode whdf_catalogue_build(const WHDF_CatalogueBuildOptions *options)
{
    return build_internal(options, NULL, NULL, 1);
}

WHDF_CatalogueCode whdf_catalogue_build_v2(
    const WHDF_CatalogueBuildOptions *options)
{
    return build_internal(options, NULL, NULL, 2);
}

WHDF_CatalogueCode whdf_catalogue_build_v2_controlled(
    const WHDF_CatalogueBuildOptions *options,
    const WHDF_CatalogueControl *control)
{
    return build_internal(options, NULL, control, 2);
}

void whdf_catalogue_v2_writer_stats(WHDF_CatalogueV2Stats *out)
{
    if (out)
        *out = v2_writer_stats;
}

#if WHDF_MEMDEBUG
void whdf_catalogue_v2_force_writer_hash_collision(int enabled)
{
    v2_force_hash_collision = enabled != 0;
}
#endif

typedef struct JobCompose {
    FILE *out, *prefix, *definitions, *dictionary;
    FILE *sections[WHDF_CAT_SECTION_COUNT];
    unsigned char header[WHDF_CAT_HEADER_SIZE];
    unsigned long offsets[WHDF_CAT_SECTION_COUNT];
    unsigned long lengths[WHDF_CAT_SECTION_COUNT];
    unsigned long total, crc, absolute, dictionary_payload;
    unsigned long definition_crc, definition_absolute;
    unsigned int section, prepared, final_header, section_started;
    unsigned int prepare_stage, prepare_phase, prepare_index;
    unsigned int definition_count;
    unsigned int *definition_fields, *definition_ids;
} JobCompose;

typedef struct BuildJobContext {
    WHDF_CatalogueBuildOptions options;
    char *definitions, *dat, *pack, *output;
    char candidate[512];
    Builder builder;
    FILE *input;
    WHDF_DatReader *reader;
    unsigned int stage, substage, first_archive, previous_prefix, section_index;
    WHDF_Catalogue *verification;
    PromotePlan promotion;
    unsigned int promotion_step;
    FILE *verify_file;
    unsigned long verify_size, verify_absolute, verify_crc, verify_stored;
    unsigned long verify_variant;
    unsigned long write_processed;
    JobCompose compose;
} BuildJobContext;

enum {
    BUILD_JOB_PREPARE,
    BUILD_JOB_INSPECT,
    BUILD_JOB_WRITE_OPEN,
    BUILD_JOB_WRITE,
    BUILD_JOB_COMPOSE,
    BUILD_JOB_VERIFY_OPEN,
    BUILD_JOB_VERIFY_CRC,
    BUILD_JOB_VERIFY_NAMES,
    BUILD_JOB_PROMOTION,
    BUILD_JOB_ACTIVATE
};

static void build_job_close_input(BuildJobContext *context)
{
    if (context->reader) {
        whdf_dat_destroy(context->reader);
        context->reader = NULL;
    }
    if (context->input) {
        FILE *closing = context->input;
        context->input = NULL;
        fclose(closing);
    }
}

static void job_compose_cleanup(BuildJobContext *context)
{
    unsigned int i;
    JobCompose *compose = &context->compose;
    if (compose->out) {
        FILE *closing = compose->out;
        compose->out = NULL;
        fclose(closing);
    }
    if (compose->prefix) {
        FILE *closing = compose->prefix;
        compose->prefix = NULL;
        fclose(closing);
    }
    if (compose->definitions) {
        FILE *closing = compose->definitions;
        compose->definitions = NULL;
        fclose(closing);
    }
    if (compose->dictionary) {
        FILE *closing = compose->dictionary;
        compose->dictionary = NULL;
        fclose(closing);
    }
    whdf_free(compose->definition_fields);
    whdf_free(compose->definition_ids);
    compose->definition_fields = compose->definition_ids = NULL;
    compose->prefix = compose->definitions = compose->dictionary = NULL;
    for (i = 0; i < WHDF_CAT_SECTION_COUNT; ++i)
        compose->sections[i] = NULL;
}

static int job_compose_prepare(BuildJobContext *context)
{
    Builder *builder = &context->builder;
    JobCompose *compose = &context->compose;
    unsigned char record[6];
    unsigned int i;
    if (compose->prepare_stage == 0) {
        unsigned char zero[2] = {0, 0};
        compose->out = fopen(context->candidate, "wb+");
        compose->prefix = open_scratch(builder->scratch[6],
                                       sizeof(builder->scratch[6]),
                                       context->candidate, "prefix-job");
        compose->definitions = open_scratch(builder->scratch[7],
                                            sizeof(builder->scratch[7]),
                                            context->candidate, "definitions-job");
        compose->dictionary = open_scratch(builder->scratch[8],
                                           sizeof(builder->scratch[8]),
                                           context->candidate, "dictionary-job");
        compose->definition_fields =
            (unsigned int *)whdf_malloc(2048 * sizeof(unsigned int));
        compose->definition_ids =
            (unsigned int *)whdf_malloc(2048 * sizeof(unsigned int));
        if (!compose->out || !compose->prefix || !compose->definitions ||
            !compose->dictionary || !compose->definition_fields ||
            !compose->definition_ids ||
            !write_exact(compose->out, compose->header,
                         sizeof(compose->header)) ||
            !write_exact(compose->definitions, zero, sizeof(zero)) ||
            fseek(builder->extensions, 0, SEEK_SET) != 0)
            return 0;
        compose->prepare_stage = 1;
        return 1;
    }
    if (compose->prepare_stage == 1) {
        size_t count = fread(record, 1, sizeof(record), builder->extensions);
        unsigned int facts, fact_index;
        if (count == 0) {
            unsigned char count_bytes[2];
            if (ferror(builder->extensions))
                return 0;
            whdf_put_be16(count_bytes, compose->definition_count);
            if (fseek(compose->definitions, 0, SEEK_SET) != 0 ||
                !write_exact(compose->definitions, count_bytes,
                             sizeof(count_bytes)) ||
                fseek(compose->definitions, 0, SEEK_SET) != 0)
                return 0;
            compose->definition_crc = 0xffffffffUL;
            compose->prepare_stage = 2;
            return 1;
        }
        if (count != sizeof(record))
            return 0;
        facts = whdf_be16(record);
        if (!definition_add(compose->definitions, builder,
                            compose->definition_fields,
                            compose->definition_ids,
                            &compose->definition_count, WHDF_PLATFORM,
                            whdf_be16(record + 2)) ||
            !definition_add(compose->definitions, builder,
                            compose->definition_fields,
                            compose->definition_ids,
                            &compose->definition_count, WHDF_PLATFORM,
                            whdf_be16(record + 4)))
            return 0;
        for (fact_index = 0; fact_index < facts; ++fact_index) {
            unsigned char fact[13];
            unsigned int field, qualifier;
            if (fread(fact, 1, sizeof(fact), builder->extensions) !=
                    sizeof(fact))
                return 0;
            field = fact[0];
            qualifier = whdf_be16(fact + 3);
            if (!definition_add(compose->definitions, builder,
                                compose->definition_fields,
                                compose->definition_ids,
                                &compose->definition_count, field,
                                whdf_be16(fact + 1)) ||
                (qualifier && field == WHDF_PERSON &&
                 !definition_add(compose->definitions, builder,
                                 compose->definition_fields,
                                 compose->definition_ids,
                                 &compose->definition_count,
                                 WHDF_MODIFICATION, qualifier)))
                return 0;
        }
        if ((6UL + facts * 13UL) & 1UL) {
            unsigned char padding;
            if (fread(&padding, 1, 1, builder->extensions) != 1 ||
                padding != 0)
                return 0;
        }
        return 1;
    }
    if (compose->prepare_stage == 2) {
        unsigned char block[4096];
        size_t count = fread(block, 1, sizeof(block), compose->definitions);
        if (count)
            compose->definition_crc =
                crc_update(compose->definition_crc, block, count);
        compose->definition_absolute += (unsigned long)count;
        if (ferror(compose->definitions))
            return 0;
        if (count != 0)
            return 1;
        compose->definition_crc ^= 0xffffffffUL;
        if (fseek(compose->dictionary, 0, SEEK_SET) != 0)
            return 0;
        whdf_put_be16(record, SUFFIX_CAP);
        whdf_put_be16(record + 2, (unsigned int)builder->version_count);
        if (!write_exact(compose->dictionary, record, 4))
            return 0;
        compose->prepare_stage = 3;
        return 1;
    }
    if (compose->prepare_stage == 3) {
        unsigned int entries = SUFFIX_CAP + builder->version_count;
        unsigned int limit = compose->prepare_index + 256;
        if (limit > entries)
            limit = entries;
        for (; compose->prepare_index < limit; ++compose->prepare_index) {
            const char *text = compose->prepare_index < SUFFIX_CAP ?
                suffixes[compose->prepare_index] :
                builder->versions[compose->prepare_index - SUFFIX_CAP].
                    spelling;
            unsigned char entry[6];
            whdf_put_be32(entry, compose->dictionary_payload);
            whdf_put_be16(entry + 4, (unsigned int)strlen(text));
            compose->dictionary_payload += (unsigned long)strlen(text);
            if (!write_exact(compose->dictionary, entry, sizeof(entry)))
                return 0;
        }
        if (compose->prepare_index != entries)
            return 1;
        compose->prepare_index = 0;
        compose->prepare_stage = 4;
        return 1;
    }
    if (compose->prepare_stage == 4) {
        unsigned int entries = SUFFIX_CAP + builder->version_count;
        unsigned int limit = compose->prepare_index + 64;
        if (limit > entries)
            limit = entries;
        for (; compose->prepare_index < limit; ++compose->prepare_index) {
            const char *text = compose->prepare_index < SUFFIX_CAP ?
                suffixes[compose->prepare_index] :
                builder->versions[compose->prepare_index - SUFFIX_CAP].
                    spelling;
            if (!write_exact(compose->dictionary, text, strlen(text)))
                return 0;
        }
        if (compose->prepare_index != entries)
            return 1;
        while (file_position(compose->dictionary) & 3UL) {
            unsigned char zero = 0;
            if (!write_exact(compose->dictionary, &zero, 1))
                return 0;
        }
        if (fseek(builder->prefix, 0, SEEK_SET) != 0)
            return 0;
        compose->prepare_index = 0;
        compose->prepare_stage = 5;
        return 1;
    }
    if (compose->prepare_stage == 5) {
        unsigned int limit = compose->prepare_index + 256;
        if (limit > builder->prefix_count)
            limit = builder->prefix_count;
        for (; compose->prepare_index < limit; ++compose->prepare_index) {
            if (fread(record, 1, sizeof(record), builder->prefix) !=
                    sizeof(record) ||
                !write_exact(compose->prefix, record, 2))
                return 0;
        }
        if (compose->prepare_index != builder->prefix_count)
            return 1;
        if (!feof(builder->prefix) &&
            fread(record, 1, sizeof(record), builder->prefix) != 0)
            return 0;
        while (file_position(compose->prefix) & 3UL) {
            unsigned char zero = 0;
            if (!write_exact(compose->prefix, &zero, 1))
                return 0;
        }
        if (fseek(builder->prefix, 0, SEEK_SET) != 0)
            return 0;
        compose->prepare_index = 0;
        compose->prepare_stage = 6;
        return 1;
    }
    if (compose->prepare_stage == 6) {
        unsigned int limit = compose->prepare_index + 256;
        if (limit > builder->prefix_count)
            limit = builder->prefix_count;
        for (; compose->prepare_index < limit; ++compose->prepare_index) {
            if (fread(record, 1, sizeof(record), builder->prefix) !=
                    sizeof(record) ||
                !write_exact(compose->prefix, record + 2, 4))
                return 0;
        }
        if (compose->prepare_index != builder->prefix_count)
            return 1;
        whdf_put_be32(record, (file_position(builder->titles) + 3UL) & ~3UL);
        if (!feof(builder->prefix) &&
            fread(record + 4, 1, sizeof(record) - 4, builder->prefix) != 0)
            return 0;
        if (!write_exact(compose->prefix, record, 4))
            return 0;
        compose->prepare_stage = 7;
        return 1;
    }
    compose->sections[0] = compose->prefix;
    compose->sections[1] = builder->titles;
    compose->sections[2] = builder->aliases;
    compose->sections[3] = builder->variants;
    compose->sections[4] = builder->archives;
    compose->sections[5] = compose->definitions;
    compose->sections[6] = compose->dictionary;
    compose->sections[7] = builder->extensions;
    for (i = 0; i < WHDF_CAT_SECTION_COUNT; ++i)
        if (fseek(compose->sections[i], 0, SEEK_SET) != 0)
            return 0;
    memcpy(compose->header, WHDF_CAT_MAGIC, 8);
    whdf_put_be16(compose->header + 8, WHDF_CAT_VERSION);
    whdf_put_be16(compose->header + 10, WHDF_CAT_HEADER_SIZE);
    whdf_put_be32(compose->header + 16, builder->pack_id);
    whdf_put_be32(compose->header + 24, release_identity(builder));
    whdf_put_be32(compose->header + 32,
                  builder->source_crc ^ 0xffffffffUL);
    whdf_put_be32(compose->header + 36, compose->definition_crc);
    whdf_put_be32(compose->header + 40, text_crc("WHDFCAT-v1"));
    whdf_put_be32(compose->header + 44, builder->title_count);
    whdf_put_be32(compose->header + 48, builder->variant_count);
    whdf_put_be32(compose->header + 52, builder->archive_count);
    whdf_put_be32(compose->header + 56, builder->prefix_count);
    whdf_put_be16(compose->header + 28, WHDF_CAT_SECTION_COUNT);
    compose->prepared = 1;
    compose->crc = 0xffffffffUL;
    return 1;
}

static int job_compose_step(BuildJobContext *context)
{
    JobCompose *compose = &context->compose;
    unsigned char buffer[4096];
    size_t count, index;
    if (!compose->prepared)
        return job_compose_prepare(context);
    if (compose->section < WHDF_CAT_SECTION_COUNT) {
        FILE *section = compose->sections[compose->section];
        if (!compose->section_started) {
            compose->offsets[compose->section] = file_position(compose->out);
            compose->section_started = 1;
        }
        count = fread(buffer, 1, sizeof(buffer), section);
        if (count) {
            if (!write_exact(compose->out, buffer, count))
                return 0;
            return 1;
        }
        if (ferror(section) || !pad_file(compose->out))
            return 0;
        compose->lengths[compose->section] =
            file_position(compose->out) - compose->offsets[compose->section];
        ++compose->section;
        compose->section_started = 0;
        return 1;
    }
    if (!compose->final_header) {
        unsigned int i;
        compose->total = file_position(compose->out);
        whdf_put_be32(compose->header + 20, compose->total);
        for (i = 0; i < WHDF_CAT_SECTION_COUNT; ++i) {
            whdf_put_be32(compose->header + 64 + i * 8,
                          compose->offsets[i]);
            whdf_put_be32(compose->header + 68 + i * 8,
                          compose->lengths[i]);
        }
        if (fseek(compose->out, 0, SEEK_SET) != 0 ||
            !write_exact(compose->out, compose->header,
                         sizeof(compose->header)) ||
            fflush(compose->out) != 0 ||
            fseek(compose->out, 0, SEEK_SET) != 0)
            return 0;
        compose->final_header = 1;
        return 1;
    }
    count = fread(buffer, 1, sizeof(buffer), compose->out);
    for (index = 0; index < count; ++index) {
        unsigned char byte =
            compose->absolute + index >= 60 &&
            compose->absolute + index < 64 ? 0 : buffer[index];
        compose->crc = crc_update(compose->crc, &byte, 1);
    }
    compose->absolute += (unsigned long)count;
    if (ferror(compose->out))
        return 0;
    if (compose->absolute == compose->total) {
        unsigned char integrity[4];
        whdf_put_be32(integrity, compose->crc ^ 0xffffffffUL);
        if (fseek(compose->out, 60, SEEK_SET) != 0 ||
            !write_exact(compose->out, integrity, sizeof(integrity)) ||
            fflush(compose->out) != 0)
            return 0;
        {
            FILE *closing = compose->out;
            compose->out = NULL;
            if (fclose(closing) != 0)
                return 0;
        }
        return 1;
    }
    return count != 0;
}

static void build_job_cleanup(void *opaque)
{
    BuildJobContext *context = (BuildJobContext *)opaque;
    build_job_close_input(context);
    if (context->verify_file) {
        FILE *closing = context->verify_file;
        context->verify_file = NULL;
        fclose(closing);
    }
    job_compose_cleanup(context);
    whdf_catalogue_close(&context->verification);
    builder_cleanup(&context->builder);
    if (context->candidate[0]) {
        erase_file(context->candidate);
        whdf_catalogue_io_rmdir(context->builder.owned_directory);
    }
    whdf_free(context->definitions);
    whdf_free(context->dat);
    whdf_free(context->pack);
    whdf_free(context->output);
    whdf_free(context);
}

static int job_cancel_hook(void *opaque)
{
    return whdf_job_cancel_requested((WHDF_Job *)opaque);
}

static int prepare_job_builder(BuildJobContext *context, WHDF_Job *job)
{
    WHDF_ParseError error;
    WHDF_ParseControl control;
    Builder *builder = &context->builder;
    memset(builder, 0, sizeof(*builder));
    builder->job = job;
    builder->workspace_limit = V2_DEFAULT_WORKSPACE;
    control.context = job;
    control.cancelled = job_cancel_hook;
    control.advance = NULL;
    builder->source_crc = 0xffffffffUL;
    if (!reserve_owned_directory(context->options.output_path, "candidate-job",
                                 builder->owned_directory,
                                 sizeof(builder->owned_directory)) ||
        !owned_path(context->candidate, sizeof(context->candidate),
                    builder->owned_directory, "candidate.cat"))
        return 0;
    builder->versions =
        (VersionEntry *)whdf_calloc(VERSION_CAP, sizeof(*builder->versions));
    if (!builder->versions ||
        !whdf_defs_load_controlled(context->options.definitions_directory,
                                   &builder->definitions, &control, &error))
        return 0;
    builder->pack_id =
        whdf_defs_pack_id(builder->definitions, context->options.pack);
    if (!builder->pack_id)
        return 0;
    builder->pack = builder->pack_id;
    builder->parser = whdf_parser_create(builder->definitions, NULL);
    if (builder->parser)
        whdf_parser_control(builder->parser, &control);
    builder->titles = open_scratch(builder->scratch[0],
                                   sizeof(builder->scratch[0]),
                                   context->candidate, "titles");
    builder->variants = open_scratch(builder->scratch[1],
                                     sizeof(builder->scratch[1]),
                                     context->candidate, "variants");
    builder->archives = open_scratch(builder->scratch[2],
                                     sizeof(builder->scratch[2]),
                                     context->candidate, "archives");
    builder->extensions = open_scratch(builder->scratch[3],
                                       sizeof(builder->scratch[3]),
                                       context->candidate, "extensions");
    builder->prefix = open_scratch(builder->scratch[4],
                                   sizeof(builder->scratch[4]),
                                   context->candidate, "prefix-input");
    builder->aliases = open_scratch(builder->scratch[5],
                                    sizeof(builder->scratch[5]),
                                    context->candidate, "aliases");
    return builder->parser && builder->titles && builder->variants &&
           builder->archives && builder->extensions && builder->prefix &&
           builder->aliases;
}

static int open_job_input(BuildJobContext *context, WHDF_Job *job)
{
    WHDF_ParseControl control;
    context->input = fopen(context->options.dat_path, "rb");
    if (!context->input)
        return 0;
    context->reader = whdf_dat_create(context->input);
    if (!context->reader) {
        FILE *closing = context->input;
        context->input = NULL;
        fclose(closing);
        return 0;
    }
    control.context = job;
    control.cancelled = job_cancel_hook;
    control.advance = NULL;
    whdf_dat_control(context->reader, &control);
    context->first_archive = 0;
    return 1;
}

static WHDF_Result job_error(BuildJobContext *context, WHDF_Job *job,
                             WHDF_CatalogueCode code)
{
    char message[64];
    snprintf(message, sizeof(message), "catalogue stage %u failed: %d",
             context->stage, (int)code);
    whdf_job_fail(job, code == WHDF_CAT_MEMORY ? WHDF_REASON_MEMORY :
                      code == WHDF_CAT_IO ? WHDF_REASON_WRITE :
                      WHDF_REASON_VALIDATION,
                      0, context->options.output_path,
                      message);
    return WHDF_ERROR;
}

static WHDF_Result build_job_work(void *opaque, WHDF_Job *job)
{
    BuildJobContext *context = (BuildJobContext *)opaque;
    Builder *builder = &context->builder;
    WHDF_DatArchive archive;
    WHDF_ParseError error;
    const WHDF_ParseResult *parsed;
    BuildInput item;
    int dat_result;
    WHDF_CatalogueCode code;
    context->builder.job = job;

    if (context->stage == BUILD_JOB_PREPARE) {
        if (!prepare_job_builder(context, job)) {
            if (whdf_job_cancel_requested(job))
                return WHDF_MORE;
            return job_error(context, job, WHDF_CAT_MEMORY);
        }
        if (!open_job_input(context, job))
            return job_error(context, job, WHDF_CAT_IO);
        context->stage = BUILD_JOB_INSPECT;
        return WHDF_MORE;
    }
    if (context->stage == BUILD_JOB_INSPECT) {
        dat_result = whdf_dat_next(context->reader, &archive, &error);
        if (dat_result < 0) {
            if (error.code == WHDF_PARSE_CANCELLED)
                return WHDF_MORE;
            return job_error(context, job, WHDF_CAT_FORMAT);
        }
        if (dat_result == 0) {
            if (!context->first_archive &&
                !compatible_header(whdf_defs_pack_name(
                    builder->definitions, builder->pack),
                    whdf_dat_name(context->reader)))
                return job_error(context, job, WHDF_CAT_FORMAT);
            if (!context->first_archive) {
                builder->dat_revision_id =
                    text_crc(whdf_dat_revision(context->reader));
                builder->source_crc =
                    crc_update(builder->source_crc,
                               (const unsigned char *)whdf_dat_revision(
                                   context->reader),
                               strlen(whdf_dat_revision(context->reader)));
            }
            build_job_close_input(context);
            builder->expected_archives = builder->archive_count;
            builder->archive_count = 0;
            context->stage = BUILD_JOB_WRITE_OPEN;
            return WHDF_MORE;
        }
        if (!context->first_archive++) {
            if (!compatible_header(whdf_defs_pack_name(builder->definitions,
                                                       builder->pack),
                                   whdf_dat_name(context->reader)))
                return job_error(context, job, WHDF_CAT_FORMAT);
            builder->dat_revision_id =
                text_crc(whdf_dat_revision(context->reader));
            builder->source_crc =
                crc_update(builder->source_crc,
                           (const unsigned char *)whdf_dat_revision(
                               context->reader),
                           strlen(whdf_dat_revision(context->reader)));
        }
        if (!whdf_parse(builder->parser, builder->pack, archive.name,
                        &parsed, &error)) {
            if (error.code == WHDF_PARSE_CANCELLED)
                return WHDF_MORE;
            return job_error(context, job, error.code == WHDF_PARSE_MEMORY ?
                                              WHDF_CAT_MEMORY : WHDF_CAT_FORMAT);
        }
        if (!build_item(builder, &archive, parsed, &item))
            return job_error(context, job, WHDF_CAT_FORMAT);
        {
            unsigned int current = folded_prefix(parsed->key);
            unsigned char encoded[10];
            if (builder->archive_count &&
                current < context->previous_prefix)
                return job_error(context, job, WHDF_CAT_UNSUPPORTED);
            context->previous_prefix = current;
            whdf_put_be32(encoded, archive.size);
            whdf_put_be32(encoded + 4, archive.crc32);
            encoded[8] = (unsigned char)archive.crc_present;
            encoded[9] = (unsigned char)archive.crc_valid;
            builder->source_crc =
                crc_update(builder->source_crc,
                           (const unsigned char *)archive.name,
                           strlen(archive.name) + 1);
            builder->source_crc =
                crc_update(builder->source_crc, encoded, sizeof(encoded));
            ++builder->archive_count;
            build_progress(builder, 1, builder->archive_count, 0, archive.name);
        }
        return WHDF_MORE;
    }
    if (context->stage == BUILD_JOB_WRITE_OPEN) {
        if (!open_job_input(context, job))
            return job_error(context, job, WHDF_CAT_IO);
        context->stage = BUILD_JOB_WRITE;
        return WHDF_MORE;
    }
    if (context->stage == BUILD_JOB_WRITE) {
        dat_result = whdf_dat_next(context->reader, &archive, &error);
        if (dat_result < 0) {
            if (error.code == WHDF_PARSE_CANCELLED)
                return WHDF_MORE;
            return job_error(context, job, WHDF_CAT_FORMAT);
        }
        if (dat_result == 0) {
            if (!context->first_archive) {
                if (!compatible_header(whdf_defs_pack_name(
                        builder->definitions, builder->pack),
                        whdf_dat_name(context->reader)))
                    return job_error(context, job, WHDF_CAT_FORMAT);
                builder->write_source_crc =
                    crc_update(0xffffffffUL,
                               (const unsigned char *)whdf_dat_revision(
                                   context->reader),
                               strlen(whdf_dat_revision(context->reader)));
            }
            if ((builder->write_source_crc ^ 0xffffffffUL) !=
                    (builder->source_crc ^ 0xffffffffUL))
                return job_error(context, job, WHDF_CAT_FORMAT);
            if (!flush_range(builder))
                return job_error(context, job, WHDF_CAT_FORMAT);
            build_job_close_input(context);
            context->stage = BUILD_JOB_COMPOSE;
            return WHDF_MORE;
        }
        if (!context->first_archive++) {
            if (!compatible_header(whdf_defs_pack_name(builder->definitions,
                                                       builder->pack),
                                   whdf_dat_name(context->reader)) ||
                builder->dat_revision_id !=
                    text_crc(whdf_dat_revision(context->reader)))
                return job_error(context, job, WHDF_CAT_FORMAT);
            builder->write_source_crc =
                crc_update(0xffffffffUL,
                           (const unsigned char *)whdf_dat_revision(
                               context->reader),
                           strlen(whdf_dat_revision(context->reader)));
        }
        if (!whdf_parse(builder->parser, builder->pack, archive.name,
                        &parsed, &error)) {
            if (error.code == WHDF_PARSE_CANCELLED)
                return WHDF_MORE;
            return job_error(context, job, error.code == WHDF_PARSE_MEMORY ?
                                              WHDF_CAT_MEMORY : WHDF_CAT_FORMAT);
        }
        if (!build_item(builder, &archive, parsed, &item))
            return job_error(context, job, WHDF_CAT_FORMAT);
        {
            unsigned int current = folded_prefix(parsed->key);
            if (builder->range.count &&
                current != builder->range.prefix &&
                !flush_range(builder))
                return job_error(context, job, WHDF_CAT_FORMAT);
            {
                unsigned char encoded[10];
                whdf_put_be32(encoded, archive.size);
                whdf_put_be32(encoded + 4, archive.crc32);
                encoded[8] = (unsigned char)archive.crc_present;
                encoded[9] = (unsigned char)archive.crc_valid;
                builder->write_source_crc =
                    crc_update(builder->write_source_crc,
                               (const unsigned char *)archive.name,
                               strlen(archive.name) + 1);
                builder->write_source_crc =
                    crc_update(builder->write_source_crc, encoded,
                               sizeof(encoded));
            }
            builder->range.prefix = current;
            {
                int append = range_append(builder, &item);
                if (append <= 0)
                    return job_error(context, job,
                                     append < 0 ? WHDF_CAT_MEMORY :
                                                  WHDF_CAT_FORMAT);
            }
            ++context->write_processed;
            build_progress(builder, 2, context->write_processed,
                           builder->expected_archives, archive.name);
        }
        return WHDF_MORE;
    }
    if (context->stage == BUILD_JOB_COMPOSE) {
        if (!job_compose_step(context))
            return job_error(context, job, WHDF_CAT_IO);
        if (!context->compose.out &&
            context->compose.final_header &&
            context->compose.absolute == context->compose.total)
            context->stage = BUILD_JOB_VERIFY_OPEN;
        return WHDF_MORE;
    }
    if (context->stage == BUILD_JOB_VERIFY_OPEN) {
        WHDF_CatalogueInfo info;
        WHDF_CatalogueControl control = {job, job_cancel_hook};
        code = whdf_catalogue_open_controlled(context->candidate, &control,
                                              &context->verification);
        if (code == WHDF_CAT_CANCELLED)
            return WHDF_MORE;
        if (code != WHDF_CAT_OK)
            return job_error(context, job, code);
        context->verify_file = fopen(context->candidate, "rb");
        if (!context->verify_file)
            return job_error(context, job, WHDF_CAT_IO);
        if (whdf_catalogue_info(context->verification, &info) != WHDF_CAT_OK)
            return job_error(context, job, WHDF_CAT_FORMAT);
        context->verify_size = info.total_size;
        context->verify_stored = info.integrity;
        context->verify_crc = 0xffffffffUL;
        context->verify_variant = 0;
        context->stage = BUILD_JOB_VERIFY_CRC;
        return WHDF_MORE;
    }
    if (context->stage == BUILD_JOB_VERIFY_CRC) {
        unsigned char block[4096];
        size_t count = fread(block, 1, sizeof(block), context->verify_file);
        size_t index;
        for (index = 0; index < count; ++index) {
            unsigned char byte =
                context->verify_absolute + index >= 60 &&
                context->verify_absolute + index < 64 ? 0 : block[index];
            context->verify_crc = crc_update(context->verify_crc,
                                             &byte,
                                             1);
        }
        context->verify_absolute += (unsigned long)count;
        if (ferror(context->verify_file) ||
            (count == 0 && context->verify_absolute !=
             context->verify_size))
            return job_error(context, job, WHDF_CAT_IO);
        if (context->verify_absolute == context->verify_size) {
            {
                FILE *closing = context->verify_file;
                context->verify_file = NULL;
                if (fclose(closing) != 0)
                    return job_error(context, job, WHDF_CAT_IO);
            }
            if ((context->verify_crc ^ 0xffffffffUL) !=
                    context->verify_stored)
                return job_error(context, job, WHDF_CAT_INTEGRITY);
            context->stage = BUILD_JOB_VERIFY_NAMES;
        }
        return WHDF_MORE;
    }
    if (context->stage == BUILD_JOB_VERIFY_NAMES) {
        unsigned char name[WHDF_NAME_CAP];
        size_t written;
        unsigned long variant_count =
            whdf_catalogue_variant_count(context->verification);
        if (context->verify_variant < variant_count) {
            if (!whdf_catalogue_archive_name(context->verification,
                    context->verify_variant, name, sizeof(name), &written))
                return job_error(context, job, WHDF_CAT_FORMAT);
            ++context->verify_variant;
            return WHDF_MORE;
        }
        whdf_catalogue_close(&context->verification);
        context->stage = BUILD_JOB_PROMOTION;
        return WHDF_MORE;
    }
    if (context->stage == BUILD_JOB_PROMOTION) {
        char backup[600];
        WHDF_CatalogueControl control = {job, job_cancel_hook};
        const char *path = context->options.output_path;
        int *exists = &context->promotion.active_exists;
        int *valid = &context->promotion.active_valid;
        if (context->promotion_step == 1) {
            if (snprintf(backup, sizeof(backup), "%s.backup",
                         context->options.output_path) >= (int)sizeof(backup))
                return job_error(context, job, WHDF_CAT_ARGUMENT);
            path = backup;
            exists = &context->promotion.backup_exists;
            valid = &context->promotion.backup_valid;
        }
        code = inspect_promotion_file(path, &control, 1, 0, exists, valid);
        if (code == WHDF_CAT_CANCELLED)
            return WHDF_MORE;
        if (code != WHDF_CAT_OK)
            return job_error(context, job, code);
        if (++context->promotion_step == 2)
            context->stage = BUILD_JOB_ACTIVATE;
        return WHDF_MORE;
    }
    {
        PromoteContext activation = {context->candidate,
                                     context->options.output_path,
                                     context->promotion};
        WHDF_Result result = whdf_job_activate(job, activate_candidate,
                                               &activation);
        if (result == WHDF_DONE || result == WHDF_DONE_WARNINGS)
            return WHDF_DONE;
        if (result == WHDF_CANCELLED)
            return WHDF_MORE;
        return WHDF_ERROR;
    }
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
