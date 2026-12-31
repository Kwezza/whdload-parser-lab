/*
 * Resident catalogue loader and bounded iterators. Required sections are
 * allocated before reading, largest first for fragmented Amiga heaps, then
 * read in physical file order. The file is closed on every exit path.
 */
#include "catalogue.h"
#include "memory.h"
#include "parser.h"
#if WHDF_CATALOGUE_OPEN_DIAG
#include "catalogue_open_diag.h"
#endif
#define WHDF_CATALOGUE_IO_SCOPE
#include "catalogue_io.h"
#include <stdlib.h>
#include <string.h>

#if WHDF_CATALOGUE_OPEN_DIAG
static void open_diag_event(const WHDF_CatalogueOpenObserver *observer,
                            WHDF_CatalogueOpenPhase phase,
                            WHDF_CatalogueOpenCounter counter,
                            WHDF_CatalogueOpenEventKind kind,
                            unsigned int section, unsigned long amount)
{
    WHDF_CatalogueOpenEvent event;
    if (!observer || !observer->event)
        return;
    event.phase = phase;
    event.counter = counter;
    event.kind = kind;
    event.section = section;
    event.amount = amount;
    observer->event(observer->context, &event);
}
#define DIAG_BEGIN(o, p, s) \
    open_diag_event((o), (p), WHDF_OPEN_ATTEMPTS, WHDF_OPEN_EVENT_BEGIN, \
                    (s), 0)
#define DIAG_END(o, p, s) \
    open_diag_event((o), (p), WHDF_OPEN_ATTEMPTS, WHDF_OPEN_EVENT_END, \
                    (s), 0)
#define DIAG_COUNT(o, p, c, s, n) \
    open_diag_event((o), (p), (c), WHDF_OPEN_EVENT_COUNT, (s), (n))
#else
#define DIAG_BEGIN(o, p, s)
#define DIAG_END(o, p, s)
#define DIAG_COUNT(o, p, c, s, n)
#endif

struct WHDF_Catalogue {
    WHDF_CatalogueInfo info;
    unsigned char *section[WHDF_CAT_SECTION_COUNT];
    unsigned long length[WHDF_CAT_SECTION_COUNT];
    unsigned long offset[WHDF_CAT_SECTION_COUNT];
    unsigned long alias_count;
    unsigned long *title_offsets, *variant_titles, *alias_offsets;
};

static int catalogue_cancelled(const WHDF_CatalogueControl *control)
{
    return control && control->cancelled &&
           control->cancelled(control->context);
}

static unsigned int folded_key(const unsigned char *text)
{
    unsigned int a = text[0], b = 0;
    if (a >= 'a' && a <= 'z')
        a -= 'a' - 'A';
    if (text[1]) {
        b = text[1];
        if (b >= 'a' && b <= 'z')
            b -= 'a' - 'A';
    }

    return (a << 8) | b;
}

static int title_compare(const unsigned char *a, unsigned int alen,
                         const unsigned char *b, unsigned int blen)
{
    unsigned int i, length = alen < blen ? alen : blen, av, bv;
    for (i = 0; i < length; ++i) {
        av = a[i]; bv = b[i];
        if (av >= 'a' && av <= 'z') av -= 'a' - 'A';
        if (bv >= 'a' && bv <= 'z') bv -= 'a' - 'A';
        if (av != bv)
            return av < bv ? -1 : 1;
    }
    if (alen != blen)
        return alen < blen ? -1 : 1;
    return memcmp(a, b, alen);
}

static WHDF_CatalogueCode extension_record(const WHDF_Catalogue *catalogue,
                                          unsigned int wanted,
                                          const unsigned char **record,
                                          unsigned int *fact_count)
{
    unsigned long offset = 0, size;
    unsigned int index = 0, count;
    const unsigned char *data = catalogue->section[WHDF_SECTION_EXTENSIONS];
    while (offset < catalogue->length[WHDF_SECTION_EXTENSIONS]) {
        if (catalogue->length[WHDF_SECTION_EXTENSIONS] - offset < 6)
            return WHDF_CAT_FORMAT;
        count = whdf_be16(data + offset);
        if (count > (0xffffffffUL - 6UL) / 13UL)
            return WHDF_CAT_FORMAT;
        size = 6UL + count * 13UL;
        if ((size & 1UL) != 0)
            ++size;
        if (size > catalogue->length[WHDF_SECTION_EXTENSIONS] - offset)
            return WHDF_CAT_FORMAT;
        if (index == wanted) {
            if (record)
                *record = data + offset;
            if (fact_count)
                *fact_count = count;
            return WHDF_CAT_OK;
        }
        offset += size;
        ++index;
    }
    return WHDF_CAT_FORMAT;
}

static int bytes_zero(const unsigned char *bytes, size_t length)
{
    size_t i;
    for (i = 0; i < length; ++i)
        if (bytes[i] != 0)
            return 0;
    return 1;
}

static WHDF_CatalogueCode parse_header(WHDF_Catalogue *catalogue,
                                       const unsigned char *header,
                                       unsigned long file_size)
{
    unsigned long expected = WHDF_CAT_HEADER_SIZE;
    unsigned int i, version;

    if (memcmp(header, WHDF_CAT_MAGIC, 8) != 0)
        return WHDF_CAT_FORMAT;
    version = whdf_be16(header + 8);
    if (version != WHDF_CAT_VERSION)
        return WHDF_CAT_UNSUPPORTED;
    if (whdf_be16(header + 10) != WHDF_CAT_HEADER_SIZE ||
        whdf_be32(header + 12) != 0 ||
        whdf_be16(header + 28) != WHDF_CAT_SECTION_COUNT ||
        !bytes_zero(header + 30, 2))
        return WHDF_CAT_FORMAT;

    catalogue->info.pack_id = whdf_be32(header + 16);
    catalogue->info.total_size = whdf_be32(header + 20);
    catalogue->info.release_id = whdf_be32(header + 24);
    catalogue->info.source_id = whdf_be32(header + 32);
    catalogue->info.definition_id = whdf_be32(header + 36);
    catalogue->info.build_id = whdf_be32(header + 40);
    catalogue->info.title_count = whdf_be32(header + 44);
    catalogue->info.variant_count = whdf_be32(header + 48);
    catalogue->info.archive_count = whdf_be32(header + 52);
    catalogue->info.prefix_count = whdf_be32(header + 56);
    catalogue->info.integrity = whdf_be32(header + 60);
    if (catalogue->info.total_size != file_size ||
        catalogue->info.variant_count != catalogue->info.archive_count ||
        catalogue->info.pack_id == 0)
        return WHDF_CAT_FORMAT;

    for (i = 0; i < WHDF_CAT_SECTION_COUNT; ++i) {
        catalogue->offset[i] = whdf_be32(header + 64 + i * 8);
        catalogue->length[i] = whdf_be32(header + 68 + i * 8);
        if ((catalogue->offset[i] & 3UL) != 0 ||
            catalogue->offset[i] > file_size ||
            catalogue->length[i] > file_size - catalogue->offset[i])
            return WHDF_CAT_FORMAT;
        if (catalogue->offset[i] < expected)
            return WHDF_CAT_FORMAT;
        expected = catalogue->offset[i] + catalogue->length[i];
        if (expected > file_size)
            return WHDF_CAT_FORMAT;
    }
    if (expected != file_size)
        return WHDF_CAT_FORMAT;
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode find_definition(const WHDF_Catalogue *catalogue,
                                          unsigned int field, unsigned int id,
                                          const unsigned char **record)
{
    const unsigned char *data, *p;
    unsigned int count, i;
    unsigned long offset = 2, length;
    if (!catalogue || !id || field >= WHDF_FIELD_COUNT)
        return WHDF_CAT_FORMAT;
    data = catalogue->section[WHDF_SECTION_DEFINITIONS];
    count = whdf_be16(data);
    for (i = 0; i < count; ++i) {
        if (offset > catalogue->length[WHDF_SECTION_DEFINITIONS] ||
            catalogue->length[WHDF_SECTION_DEFINITIONS] - offset < 8)
            return WHDF_CAT_FORMAT;
        p = data + offset;
        length = 8UL + whdf_be16(p + 4) + whdf_be16(p + 6);
        length += length & 1UL;
        if (length > catalogue->length[WHDF_SECTION_DEFINITIONS] - offset)
            return WHDF_CAT_FORMAT;
        if (p[0] == field && whdf_be16(p + 2) == id) {
            if (record)
                *record = p;
            return WHDF_CAT_OK;
        }
        offset += length;
    }
    return WHDF_CAT_FORMAT;
}

static WHDF_CatalogueCode validate_structure(
    WHDF_Catalogue *catalogue, const WHDF_CatalogueControl *control
#if WHDF_CATALOGUE_OPEN_DIAG
    , const WHDF_CatalogueOpenObserver *observer
#endif
)
{
    unsigned long i, offset, expected, keys_bytes, ranges_bytes;
    const unsigned char *p, *keys, *ranges;
    unsigned int previous = 0;
    unsigned long variant_offset, archive_end = 0, dict_offset;
    unsigned int suffix_count, version_count;
    unsigned long expected_variant = 0, expected_extension = 0;
    const unsigned char *previous_title = NULL;
    unsigned int previous_title_length = 0;
    unsigned long previous_first = 0, prefix_index = 0;
    unsigned long title_count_limit, prefix_count_limit;

    DIAG_BEGIN(observer, WHDF_OPEN_FINALISE, WHDF_OPEN_NO_SECTION);
    if (catalogue->info.prefix_count >
            0xffffffffUL / 2UL ||
        catalogue->info.variant_count >
            0xffffffffUL / WHDF_CAT_VARIANT_STRIDE)
        return WHDF_CAT_FORMAT;
    keys_bytes = catalogue->info.prefix_count * 2UL;
    if (catalogue->info.prefix_count > 0x7fffffffUL ||
        (catalogue->length[WHDF_SECTION_PREFIX] & 3UL) != 0)
        return WHDF_CAT_FORMAT;
    DIAG_BEGIN(observer, WHDF_OPEN_PREFIXES, WHDF_OPEN_NO_SECTION);
    expected = (keys_bytes + 3UL) & ~3UL;
    if (catalogue->length[WHDF_SECTION_PREFIX] < expected ||
        catalogue->info.prefix_count > (0xffffffffUL - 4UL) / 4UL)
        return WHDF_CAT_FORMAT;
    ranges_bytes = (catalogue->info.prefix_count + 1UL) * 4UL;
    if (ranges_bytes != catalogue->length[WHDF_SECTION_PREFIX] - expected)
        return WHDF_CAT_FORMAT;
    keys = catalogue->section[WHDF_SECTION_PREFIX];
    ranges = keys + expected;
    if (!bytes_zero(keys + keys_bytes, expected - keys_bytes))
        return WHDF_CAT_FORMAT;
    for (i = 0; i < catalogue->info.prefix_count; ++i) {
        unsigned int key = whdf_be16(keys + i * 2);
        unsigned long first = whdf_be32(ranges + i * 4);
        unsigned long next = whdf_be32(ranges + (i + 1) * 4);
        if ((i != 0 && key <= previous) || next < first ||
            next > catalogue->length[WHDF_SECTION_TITLES] ||
            (i == 0 ? first != 0 : first != previous_first) ||
            whdf_be32(ranges + catalogue->info.prefix_count * 4) !=
                catalogue->length[WHDF_SECTION_TITLES])
            return WHDF_CAT_FORMAT;
        previous = key;
        previous_first = next;
        if (catalogue_cancelled(control))
            return WHDF_CAT_CANCELLED;
    }
    DIAG_COUNT(observer, WHDF_OPEN_PREFIXES, WHDF_OPEN_RECORDS,
               WHDF_SECTION_PREFIX, catalogue->info.prefix_count);
    DIAG_END(observer, WHDF_OPEN_PREFIXES, WHDF_OPEN_NO_SECTION);

    DIAG_BEGIN(observer, WHDF_OPEN_TITLES, WHDF_OPEN_NO_SECTION);
    offset = 0;
    for (i = 0; i < catalogue->info.title_count; ++i) {
        unsigned int length, count;
        unsigned long variant, padded;
        if (offset > catalogue->length[WHDF_SECTION_TITLES] ||
            catalogue->length[WHDF_SECTION_TITLES] - offset < 8)
            return WHDF_CAT_FORMAT;
        p = catalogue->section[WHDF_SECTION_TITLES] + offset;
        catalogue->title_offsets[i] = offset;
        variant = whdf_be32(p);
        length = whdf_be16(p + 4);
        count = whdf_be16(p + 6);
        if ((offset & 1UL) != 0 || length == 0 || count == 0 ||
            length > catalogue->length[WHDF_SECTION_TITLES] - offset - 8 ||
            variant > catalogue->info.variant_count ||
            count > catalogue->info.variant_count - variant)
            return WHDF_CAT_FORMAT;
        if (variant != expected_variant)
            return WHDF_CAT_FORMAT;
        if (memchr(p + 8, 0, length) != NULL)
            return WHDF_CAT_FORMAT;
        if (previous_title &&
            title_compare(previous_title, previous_title_length,
                          p + 8, length) >= 0)
            return WHDF_CAT_FORMAT;
        while (prefix_index + 1 < catalogue->info.prefix_count &&
               offset >= whdf_be32(ranges + (prefix_index + 1) * 4))
            ++prefix_index;
        if (offset < whdf_be32(ranges + prefix_index * 4) ||
            offset >= whdf_be32(ranges + (prefix_index + 1) * 4) ||
            folded_key(p + 8) !=
                whdf_be16(keys + prefix_index * 2))
            return WHDF_CAT_FORMAT;
        for (title_count_limit = variant;
             title_count_limit < variant + count; ++title_count_limit)
            catalogue->variant_titles[title_count_limit] = i;
        expected_variant += count;
        previous_title = p + 8;
        previous_title_length = length;
        padded = (8UL + length + 1UL) & ~1UL;
        if (padded > catalogue->length[WHDF_SECTION_TITLES] - offset ||
            !bytes_zero(p + 8 + length, padded - 8 - length))
            return WHDF_CAT_FORMAT;
        offset += padded;
        if (catalogue_cancelled(control))
            return WHDF_CAT_CANCELLED;
    }
    if (offset > catalogue->length[WHDF_SECTION_TITLES] ||
        catalogue->length[WHDF_SECTION_TITLES] - offset > 3 ||
        !bytes_zero(catalogue->section[WHDF_SECTION_TITLES] + offset,
                    catalogue->length[WHDF_SECTION_TITLES] - offset))
        return WHDF_CAT_FORMAT;
    if (expected_variant != catalogue->info.variant_count)
        return WHDF_CAT_FORMAT;
    for (prefix_count_limit = 0;
         prefix_count_limit < catalogue->info.prefix_count;
         ++prefix_count_limit)
        if (whdf_be32(ranges + prefix_count_limit * 4) >=
                catalogue->length[WHDF_SECTION_TITLES] ||
            whdf_be32(ranges + (prefix_count_limit + 1) * 4) <=
                whdf_be32(ranges + prefix_count_limit * 4))
            return WHDF_CAT_FORMAT;
    if (whdf_be32(ranges + catalogue->info.prefix_count * 4) !=
            catalogue->length[WHDF_SECTION_TITLES])
        return WHDF_CAT_FORMAT;
    DIAG_COUNT(observer, WHDF_OPEN_TITLES, WHDF_OPEN_RECORDS,
               WHDF_SECTION_TITLES, catalogue->info.title_count);
    DIAG_END(observer, WHDF_OPEN_TITLES, WHDF_OPEN_NO_SECTION);

    expected = catalogue->info.variant_count * WHDF_CAT_VARIANT_STRIDE;
    if (expected != catalogue->length[WHDF_SECTION_VARIANTS])
        return WHDF_CAT_FORMAT;
    if (catalogue->length[WHDF_SECTION_DICTIONARIES] < 4)
        return WHDF_CAT_FORMAT;
    {
        DIAG_BEGIN(observer, WHDF_OPEN_ALIASES, WHDF_OPEN_NO_SECTION);
        unsigned long alias_offset = 0, alias_index = 0, previous_title = 0;
        const unsigned char *aliases =
            catalogue->section[WHDF_SECTION_ALIASES];
        while (alias_offset < catalogue->length[WHDF_SECTION_ALIASES]) {
            unsigned int length;
            unsigned long title_index, record_length;
            if (catalogue->length[WHDF_SECTION_ALIASES] - alias_offset < 6)
                return WHDF_CAT_FORMAT;
            title_index = whdf_be32(aliases + alias_offset);
            length = whdf_be16(aliases + alias_offset + 4);
            if (title_index >= catalogue->info.title_count || length == 0 ||
                title_index < previous_title ||
                length > catalogue->length[WHDF_SECTION_ALIASES] -
                         alias_offset - 6 ||
                memchr(aliases + alias_offset + 6, 0, length) != NULL)
                return WHDF_CAT_FORMAT;
            record_length = (6UL + length + 3UL) & ~3UL;
            if (record_length >
                    catalogue->length[WHDF_SECTION_ALIASES] - alias_offset ||
                !bytes_zero(aliases + alias_offset + 6 + length,
                            record_length - 6 - length))
                return WHDF_CAT_FORMAT;
            catalogue->alias_offsets[alias_index++] = alias_offset;
            previous_title = title_index + 1;
            alias_offset += record_length;
            if (catalogue_cancelled(control))
                return WHDF_CAT_CANCELLED;
        }
        if (alias_index != catalogue->alias_count)
            return WHDF_CAT_FORMAT;
        DIAG_COUNT(observer, WHDF_OPEN_ALIASES, WHDF_OPEN_RECORDS,
                   WHDF_SECTION_ALIASES, alias_index);
        DIAG_END(observer, WHDF_OPEN_ALIASES, WHDF_OPEN_NO_SECTION);
    }
    suffix_count = whdf_be16(catalogue->section[WHDF_SECTION_DICTIONARIES]);
    version_count = whdf_be16(catalogue->section[WHDF_SECTION_DICTIONARIES] + 2);
    if (suffix_count > 32)
        return WHDF_CAT_FORMAT;
    DIAG_BEGIN(observer, WHDF_OPEN_VARIANTS, WHDF_SECTION_VARIANTS);
    DIAG_BEGIN(observer, WHDF_OPEN_ARCHIVES, WHDF_SECTION_ARCHIVES);
    for (i = 0; i < catalogue->info.variant_count; ++i) {
        unsigned int encoded_length, j, token;
        p = catalogue->section[WHDF_SECTION_VARIANTS] + i * WHDF_CAT_VARIANT_STRIDE;
        variant_offset = whdf_be32(p);
        if (variant_offset != archive_end || whdf_be16(p + 6) != 0)
            return WHDF_CAT_FORMAT;
        if (whdf_be16(p + 8) != WHDF_CAT_MISSING16 &&
            whdf_be16(p + 8) >= version_count)
            return WHDF_CAT_FORMAT;
        if (whdf_be16(p + 10) != WHDF_CAT_MISSING16) {
            if (whdf_be16(p + 10) != expected_extension)
                return WHDF_CAT_FORMAT;
            ++expected_extension;
        }
        if (catalogue->length[WHDF_SECTION_ARCHIVES] - archive_end <
                WHDF_CAT_ARCHIVE_HEADER)
            return WHDF_CAT_FORMAT;
        p = catalogue->section[WHDF_SECTION_ARCHIVES] + archive_end;
        encoded_length = whdf_be16(p + 10);
        if (encoded_length >
                catalogue->length[WHDF_SECTION_ARCHIVES] - archive_end -
                    WHDF_CAT_ARCHIVE_HEADER)
            return WHDF_CAT_FORMAT;
        if (whdf_be16(p + 8) > 7u ||
            ((whdf_be16(p + 8) & 2u) && !(whdf_be16(p + 8) & 1u)) ||
            whdf_be16(p + 12) == 0 || whdf_be16(p + 12) > 1023u)
            return WHDF_CAT_FORMAT;
        for (j = 0; j < encoded_length; ++j) {
            token = p[WHDF_CAT_ARCHIVE_HEADER + j];
            if (token >= 0x80 && token <= 0x9f && token - 0x80 >= suffix_count)
                return WHDF_CAT_FORMAT;
            if (token == 0xfe && ++j >= encoded_length)
                return WHDF_CAT_FORMAT;
            else if (token >= 0xa0 && token != 0xfe)
                return WHDF_CAT_FORMAT;
        }
        archive_end += WHDF_CAT_ARCHIVE_HEADER + whdf_be16(p + 10);
        if (archive_end > catalogue->length[WHDF_SECTION_ARCHIVES])
            return WHDF_CAT_FORMAT;
        if (archive_end & 1UL) {
            if (archive_end >= catalogue->length[WHDF_SECTION_ARCHIVES] ||
                catalogue->section[WHDF_SECTION_ARCHIVES][archive_end] != 0)
                return WHDF_CAT_FORMAT;
            ++archive_end;
        }
        if (catalogue_cancelled(control))
            return WHDF_CAT_CANCELLED;
    }
    if (archive_end > catalogue->length[WHDF_SECTION_ARCHIVES] ||
        !bytes_zero(catalogue->section[WHDF_SECTION_ARCHIVES] + archive_end,
                    catalogue->length[WHDF_SECTION_ARCHIVES] - archive_end))
        return WHDF_CAT_FORMAT;
    DIAG_COUNT(observer, WHDF_OPEN_VARIANTS, WHDF_OPEN_RECORDS,
               WHDF_SECTION_VARIANTS, catalogue->info.variant_count);
    DIAG_COUNT(observer, WHDF_OPEN_ARCHIVES, WHDF_OPEN_RECORDS,
               WHDF_SECTION_ARCHIVES, catalogue->info.variant_count);
    DIAG_END(observer, WHDF_OPEN_ARCHIVES, WHDF_SECTION_ARCHIVES);
    DIAG_END(observer, WHDF_OPEN_VARIANTS, WHDF_SECTION_VARIANTS);
    DIAG_BEGIN(observer, WHDF_OPEN_DICTIONARY, WHDF_OPEN_NO_SECTION);
    p = catalogue->section[WHDF_SECTION_DICTIONARIES];
    if (catalogue->length[WHDF_SECTION_DICTIONARIES] < 4)
        return WHDF_CAT_FORMAT;
    suffix_count = whdf_be16(p);
    version_count = whdf_be16(p + 2);
    if (suffix_count > 32 ||
        suffix_count + version_count >
            (catalogue->length[WHDF_SECTION_DICTIONARIES] - 4) / 6)
        return WHDF_CAT_FORMAT;
    dict_offset = 4UL + (suffix_count + version_count) * 6UL;
    for (i = 0; i < suffix_count + version_count; ++i) {
        unsigned long start = whdf_be32(p + 4 + i * 6);
        unsigned long length = whdf_be16(p + 8 + i * 6);
        if (length == 0 || start > catalogue->length[WHDF_SECTION_DICTIONARIES] -
                                   dict_offset ||
            length > catalogue->length[WHDF_SECTION_DICTIONARIES] -
                     dict_offset - start)
            return WHDF_CAT_FORMAT;
        if (catalogue_cancelled(control))
            return WHDF_CAT_CANCELLED;
    }
    DIAG_COUNT(observer, WHDF_OPEN_DICTIONARY, WHDF_OPEN_RECORDS,
               WHDF_SECTION_DICTIONARIES, suffix_count + version_count);
    DIAG_END(observer, WHDF_OPEN_DICTIONARY, WHDF_OPEN_NO_SECTION);
    DIAG_BEGIN(observer, WHDF_OPEN_DEFINITIONS, WHDF_OPEN_NO_SECTION);
    p = catalogue->section[WHDF_SECTION_DEFINITIONS];
    if (catalogue->length[WHDF_SECTION_DEFINITIONS] < 2)
        return WHDF_CAT_FORMAT;
    expected = 2;
    version_count = whdf_be16(p);
    for (i = 0; i < version_count; ++i) {
        unsigned long length, previous_offset;
        unsigned int prior;
        if (expected > catalogue->length[WHDF_SECTION_DEFINITIONS] ||
            catalogue->length[WHDF_SECTION_DEFINITIONS] - expected < 8 ||
            p[expected] >= 25 || whdf_be16(p + expected + 2) == 0)
            return WHDF_CAT_FORMAT;
        length = 8UL + whdf_be16(p + expected + 4) +
                 whdf_be16(p + expected + 6);
        length += length & 1UL;
        if (length > catalogue->length[WHDF_SECTION_DEFINITIONS] - expected)
            return WHDF_CAT_FORMAT;
        if ((length & 1UL) == 0 &&
            p[expected + length - 1] != 0 &&
            (whdf_be16(p + expected + 4) + whdf_be16(p + expected + 6)) &
                1UL)
            return WHDF_CAT_FORMAT;
        if (memchr(p + expected + 8, 0, whdf_be16(p + expected + 4)) ||
            memchr(p + expected + 8 + whdf_be16(p + expected + 4), 0,
                   whdf_be16(p + expected + 6)) ||
            (p[expected] == WHDF_PLATFORM ?
                (p[expected + 1] > 1 ||
                 whdf_be16(p + expected + 6) == 0) :
                (p[expected + 1] != 0 ||
                 whdf_be16(p + expected + 6) != 0)))
            return WHDF_CAT_FORMAT;
        previous_offset = 2;
        for (prior = 0; prior < i; ++prior) {
            unsigned long prior_length;
            const unsigned char *prior_record = p + previous_offset;
            if (prior_record[0] == p[expected] &&
                whdf_be16(prior_record + 2) ==
                    whdf_be16(p + expected + 2))
                return WHDF_CAT_FORMAT;
            prior_length = 8UL + whdf_be16(prior_record + 4) +
                           whdf_be16(prior_record + 6);
            prior_length += prior_length & 1UL;
            previous_offset += prior_length;
        }
        expected += length;
        if (catalogue_cancelled(control))
            return WHDF_CAT_CANCELLED;
    }
    if (expected > catalogue->length[WHDF_SECTION_DEFINITIONS] ||
        catalogue->length[WHDF_SECTION_DEFINITIONS] - expected > 3 ||
        !bytes_zero(p + expected,
                    catalogue->length[WHDF_SECTION_DEFINITIONS] - expected))
        return WHDF_CAT_FORMAT;
    DIAG_COUNT(observer, WHDF_OPEN_DEFINITIONS, WHDF_OPEN_RECORDS,
               WHDF_SECTION_DEFINITIONS, version_count);
    DIAG_END(observer, WHDF_OPEN_DEFINITIONS, WHDF_OPEN_NO_SECTION);
    /*
     * The variant pass above requires extension references to be consecutive
     * from zero. The complete extension pass below verifies every block and
     * compares its count with that validated total. Re-scanning the extension
     * stream once per variant was redundant and quadratic on 68000.
     */
    {
        DIAG_BEGIN(observer, WHDF_OPEN_EXTENSIONS, WHDF_OPEN_NO_SECTION);
        DIAG_BEGIN(observer, WHDF_OPEN_FACTS, WHDF_SECTION_EXTENSIONS);
        unsigned long extension_offset = 0, extension_count = 0, block_length;
#if WHDF_CATALOGUE_OPEN_DIAG
        unsigned long fact_total = 0;
#endif
        while (extension_offset <
               catalogue->length[WHDF_SECTION_EXTENSIONS]) {
            const unsigned char *extension;
            unsigned int fact_count, fact_index, field, id, qualifier;
            if (catalogue->length[WHDF_SECTION_EXTENSIONS] -
                    extension_offset <= 3) {
                if (bytes_zero(
                        catalogue->section[WHDF_SECTION_EXTENSIONS] +
                            extension_offset,
                        catalogue->length[WHDF_SECTION_EXTENSIONS] -
                            extension_offset))
                    break;
                return WHDF_CAT_FORMAT;
            }
            if (catalogue->length[WHDF_SECTION_EXTENSIONS] -
                    extension_offset < 6)
                return WHDF_CAT_FORMAT;
            fact_count = whdf_be16(
                catalogue->section[WHDF_SECTION_EXTENSIONS] +
                extension_offset);
            block_length = 6UL + fact_count * 13UL;
            {
                unsigned long unpadded_length = block_length;
                block_length += block_length & 1UL;
                if (block_length > unpadded_length &&
                    (catalogue->length[WHDF_SECTION_EXTENSIONS] -
                     extension_offset <= unpadded_length ||
                     catalogue->section[WHDF_SECTION_EXTENSIONS]
                         [extension_offset + unpadded_length] != 0))
                    return WHDF_CAT_FORMAT;
            }
            if (block_length >
                catalogue->length[WHDF_SECTION_EXTENSIONS] - extension_offset)
                return WHDF_CAT_FORMAT;
            extension_offset += block_length;
            extension = catalogue->section[WHDF_SECTION_EXTENSIONS] +
                        extension_offset - block_length;
            if ((whdf_be16(extension + 2) &&
                 find_definition(catalogue, WHDF_PLATFORM,
                                 whdf_be16(extension + 2), NULL) != WHDF_CAT_OK) ||
                (whdf_be16(extension + 4) &&
                 find_definition(catalogue, WHDF_PLATFORM,
                                 whdf_be16(extension + 4), NULL) != WHDF_CAT_OK))
                return WHDF_CAT_FORMAT;
            for (fact_index = 0; fact_index < fact_count; ++fact_index) {
                const unsigned char *fact = extension + 6 + fact_index * 13UL;
                field = fact[0];
                id = whdf_be16(fact + 1);
                qualifier = whdf_be16(fact + 3);
                if (field >= WHDF_FIELD_COUNT ||
                    (id == 0 && field != WHDF_VERSION && field != WHDF_SPS) ||
                    fact[9] > WHDF_REQUIRED || fact[10] > 1 ||
                    whdf_be16(fact + 11) == 0 ||
                    (id &&
                     find_definition(catalogue, field, id, NULL) != WHDF_CAT_OK) ||
                    (qualifier &&
                     (field == WHDF_PERSON ?
                          find_definition(catalogue, WHDF_MODIFICATION,
                                          qualifier, NULL) != WHDF_CAT_OK :
                      field == WHDF_MEMORY ? qualifier > 3 : 1)))
                    return WHDF_CAT_FORMAT;
                if (catalogue_cancelled(control))
                    return WHDF_CAT_CANCELLED;
#if WHDF_CATALOGUE_OPEN_DIAG
                ++fact_total;
#endif
            }
            ++extension_count;
        }
        if (extension_count != expected_extension)
            return WHDF_CAT_FORMAT;
        DIAG_COUNT(observer, WHDF_OPEN_FACTS, WHDF_OPEN_RECORDS,
                   WHDF_SECTION_EXTENSIONS, fact_total);
        DIAG_END(observer, WHDF_OPEN_FACTS, WHDF_SECTION_EXTENSIONS);
        DIAG_COUNT(observer, WHDF_OPEN_EXTENSIONS, WHDF_OPEN_RECORDS,
                   WHDF_SECTION_EXTENSIONS, extension_count);
        DIAG_END(observer, WHDF_OPEN_EXTENSIONS, WHDF_OPEN_NO_SECTION);
    }
    DIAG_END(observer, WHDF_OPEN_FINALISE, WHDF_OPEN_NO_SECTION);
    return WHDF_CAT_OK;
}

static void release_partial(WHDF_Catalogue *catalogue)
{
    unsigned int i;
    for (i = 0; i < WHDF_CAT_SECTION_COUNT; ++i) {
        whdf_free(catalogue->section[i]);
        catalogue->section[i] = NULL;
    }
    whdf_free(catalogue->title_offsets);
    whdf_free(catalogue->variant_titles);
    whdf_free(catalogue->alias_offsets);
    whdf_free(catalogue);
}

static WHDF_CatalogueCode alias_count(const WHDF_Catalogue *catalogue,
                                      unsigned long *out
#if WHDF_CATALOGUE_OPEN_DIAG
                                      , const WHDF_CatalogueOpenObserver *observer
#endif
                                      )
{
    const unsigned char *aliases = catalogue->section[WHDF_SECTION_ALIASES];
    unsigned long offset = 0, count = 0, title_index, record_length;
    unsigned int length;
    DIAG_BEGIN(observer, WHDF_OPEN_ALIASES, WHDF_OPEN_NO_SECTION);
    while (offset < catalogue->length[WHDF_SECTION_ALIASES]) {
        if (catalogue->length[WHDF_SECTION_ALIASES] - offset < 6)
            return WHDF_CAT_FORMAT;
        title_index = whdf_be32(aliases + offset);
        length = whdf_be16(aliases + offset + 4);
        if (title_index >= catalogue->info.title_count || length == 0 ||
            length > catalogue->length[WHDF_SECTION_ALIASES] - offset - 6)
            return WHDF_CAT_FORMAT;
        record_length = (6UL + length + 3UL) & ~3UL;
        if (record_length >
            catalogue->length[WHDF_SECTION_ALIASES] - offset)
            return WHDF_CAT_FORMAT;
        offset += record_length;
        ++count;
    }
    *out = count;
    DIAG_COUNT(observer, WHDF_OPEN_ALIASES, WHDF_OPEN_RECORDS,
               WHDF_SECTION_ALIASES, count);
    DIAG_END(observer, WHDF_OPEN_ALIASES, WHDF_OPEN_NO_SECTION);
    return WHDF_CAT_OK;
}

static WHDF_CatalogueCode open_once(
    const char *path, const WHDF_CatalogueControl *control,
    WHDF_Catalogue **out
#if WHDF_CATALOGUE_OPEN_DIAG
    , const WHDF_CatalogueOpenObserver *observer
#endif
    )
{
    unsigned char header[WHDF_CAT_HEADER_SIZE];
    unsigned char *blocks[WHDF_CAT_SECTION_COUNT];
    unsigned long file_size, value, count = 0;
    unsigned int order[WHDF_CAT_SECTION_COUNT], i, j, best;
    FILE *file = NULL;
    WHDF_Catalogue *catalogue;
    WHDF_CatalogueCode code = WHDF_CAT_FORMAT;
#if WHDF_CATALOGUE_OPEN_DIAG
    unsigned long allocation_count = 0;
#endif

    if (!path || !out)
        return WHDF_CAT_ARGUMENT;
    *out = NULL;
    DIAG_BEGIN(observer, WHDF_OPEN_FILE_OPEN, WHDF_OPEN_NO_SECTION);
    file = fopen(path, "rb");
    DIAG_END(observer, WHDF_OPEN_FILE_OPEN, WHDF_OPEN_NO_SECTION);
    if (!file)
        return WHDF_CAT_IO;
    DIAG_BEGIN(observer, WHDF_OPEN_HEADER, WHDF_OPEN_NO_SECTION);
    catalogue = (WHDF_Catalogue *)whdf_calloc(1, sizeof(*catalogue));
    if (!catalogue) {
        fclose(file);
        return WHDF_CAT_MEMORY;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        code = WHDF_CAT_IO;
        goto done;
    }
    {
        long position = ftell(file);
        if (position < 0) {
            code = WHDF_CAT_IO;
            goto done;
        }
        file_size = (unsigned long)position;
    }
    if (file_size < sizeof(header)) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    if (fseek(file, 0, SEEK_SET) != 0) {
        code = WHDF_CAT_IO;
        goto done;
    }
    if (fread(header, 1, sizeof(header), file) != sizeof(header)) {
        code = WHDF_CAT_IO;
        goto done;
    }
    code = parse_header(catalogue, header, file_size);
    if (code != WHDF_CAT_OK) {
        DIAG_END(observer, WHDF_OPEN_HEADER, WHDF_OPEN_NO_SECTION);
        goto done;
    }
    DIAG_COUNT(observer, WHDF_OPEN_HEADER, WHDF_OPEN_READS,
               WHDF_OPEN_NO_SECTION, 1);
    DIAG_COUNT(observer, WHDF_OPEN_HEADER, WHDF_OPEN_BYTES,
               WHDF_OPEN_NO_SECTION, sizeof(header));
    DIAG_COUNT(observer, WHDF_OPEN_HEADER, WHDF_OPEN_CHUNKS,
               WHDF_OPEN_NO_SECTION, 1);
    DIAG_COUNT(observer, WHDF_OPEN_HEADER, WHDF_OPEN_SEEKS,
               WHDF_OPEN_NO_SECTION, 2);
    DIAG_END(observer, WHDF_OPEN_HEADER, WHDF_OPEN_NO_SECTION);
    DIAG_BEGIN(observer, WHDF_OPEN_SECTION_ALLOC, WHDF_OPEN_NO_SECTION);
    for (i = 0; i < WHDF_CAT_SECTION_COUNT; ++i) {
        order[i] = i;
        blocks[i] = NULL;
    }
    for (i = 0; i < WHDF_CAT_SECTION_COUNT; ++i) {
        best = i;
        for (j = i + 1; j < WHDF_CAT_SECTION_COUNT; ++j)
            if (catalogue->length[order[j]] > catalogue->length[order[best]])
                best = j;
        if (best != i) {
            unsigned int swap = order[i];
            order[i] = order[best];
            order[best] = swap;
        }
    }
    for (i = 0; i < WHDF_CAT_SECTION_COUNT; ++i) {
        unsigned int index = order[i];
        value = catalogue->length[index];
        if (value != 0) {
            blocks[index] = (unsigned char *)whdf_malloc(value);
            if (!blocks[index]) {
                code = WHDF_CAT_MEMORY;
                goto done;
            }
            catalogue->section[index] = blocks[index];
#if WHDF_CATALOGUE_OPEN_DIAG
            ++allocation_count;
#endif
        }
        if (catalogue_cancelled(control)) {
            code = WHDF_CAT_CANCELLED;
            goto done;
        }
        ++count;
    }
    for (i = 0; i < WHDF_CAT_SECTION_COUNT; ++i) {
        unsigned long length = catalogue->length[i];
        unsigned long position = 0;
#if WHDF_CATALOGUE_OPEN_DIAG
        unsigned long chunks = 0;
#endif
        if (length != 0) {
            DIAG_BEGIN(observer, WHDF_OPEN_SECTION_READ, i);
            if (fseek(file, (long)catalogue->offset[i], SEEK_SET) != 0) {
                code = WHDF_CAT_IO;
                goto done;
            }
            while (position < length) {
                size_t chunk = length - position > 4096UL ?
                    4096UL : (size_t)(length - position);
                if (fread(catalogue->section[i] + position, 1, chunk,
                          file) != chunk) {
                    code = WHDF_CAT_IO;
                    goto done;
                }
#if WHDF_CATALOGUE_OPEN_DIAG
                ++chunks;
#endif
                position += (unsigned long)chunk;
                if (catalogue_cancelled(control)) {
                    code = WHDF_CAT_CANCELLED;
                    goto done;
                }
            }
            DIAG_COUNT(observer, WHDF_OPEN_SECTION_READ, WHDF_OPEN_SEEKS,
                       i, 1);
            DIAG_COUNT(observer, WHDF_OPEN_SECTION_READ, WHDF_OPEN_READS,
                       i, chunks);
            DIAG_COUNT(observer, WHDF_OPEN_SECTION_READ, WHDF_OPEN_CHUNKS,
                       i, chunks);
            DIAG_COUNT(observer, WHDF_OPEN_SECTION_READ, WHDF_OPEN_BYTES,
                       i, length);
            DIAG_END(observer, WHDF_OPEN_SECTION_READ, i);
        }
        if (catalogue_cancelled(control)) {
            code = WHDF_CAT_CANCELLED;
            goto done;
        }
    }
    if (catalogue->info.title_count >
            0xffffffffUL / (sizeof(*catalogue->title_offsets)) ||
        catalogue->info.variant_count >
            0xffffffffUL / (sizeof(*catalogue->variant_titles)) ||
        catalogue->info.title_count * 8UL >
            catalogue->length[WHDF_SECTION_TITLES]) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    catalogue->title_offsets =
        (unsigned long *)whdf_malloc(catalogue->info.title_count *
                                     sizeof(*catalogue->title_offsets));
    catalogue->variant_titles =
        (unsigned long *)whdf_malloc(catalogue->info.variant_count *
                                     sizeof(*catalogue->variant_titles));
    if ((catalogue->info.title_count && !catalogue->title_offsets) ||
        (catalogue->info.variant_count && !catalogue->variant_titles)) {
        code = WHDF_CAT_MEMORY;
        goto done;
    }
#if WHDF_CATALOGUE_OPEN_DIAG
    if (catalogue->info.title_count)
        ++allocation_count;
    if (catalogue->info.variant_count)
        ++allocation_count;
#endif
#if WHDF_CATALOGUE_OPEN_DIAG
    code = alias_count(catalogue, &catalogue->alias_count, observer);
#else
    code = alias_count(catalogue, &catalogue->alias_count);
#endif
    if (code != WHDF_CAT_OK)
        goto done;
    if (catalogue->alias_count >
            0xffffffffUL / sizeof(*catalogue->alias_offsets)) {
        code = WHDF_CAT_FORMAT;
        goto done;
    }
    catalogue->alias_offsets =
        (unsigned long *)whdf_malloc(catalogue->alias_count *
                                     sizeof(*catalogue->alias_offsets));
    if (catalogue->alias_count && !catalogue->alias_offsets) {
        code = WHDF_CAT_MEMORY;
        goto done;
    }
#if WHDF_CATALOGUE_OPEN_DIAG
    if (catalogue->alias_count)
        ++allocation_count;
    DIAG_COUNT(observer, WHDF_OPEN_SECTION_ALLOC, WHDF_OPEN_ALLOCATIONS,
               WHDF_OPEN_NO_SECTION, allocation_count);
#endif
    DIAG_END(observer, WHDF_OPEN_SECTION_ALLOC, WHDF_OPEN_NO_SECTION);
#if WHDF_CATALOGUE_OPEN_DIAG
    code = validate_structure(catalogue, control, observer);
#else
    code = validate_structure(catalogue, control);
#endif
done:
    {
        FILE *closing = file;
        file = NULL;
        DIAG_BEGIN(observer, WHDF_OPEN_FILE_CLOSE, WHDF_OPEN_NO_SECTION);
        if (closing && fclose(closing) != 0 && code == WHDF_CAT_OK)
            code = WHDF_CAT_IO;
        DIAG_END(observer, WHDF_OPEN_FILE_CLOSE, WHDF_OPEN_NO_SECTION);
    }
    if (code != WHDF_CAT_OK)
        release_partial(catalogue);
    else
        *out = catalogue;
    (void)count;
    return code;
}

#if WHDF_CATALOGUE_OPEN_DIAG
static WHDF_CatalogueCode open_controlled_impl(
    const char *path, const WHDF_CatalogueControl *control,
    const WHDF_CatalogueOpenObserver *observer, WHDF_Catalogue **out)
#else
static WHDF_CatalogueCode open_controlled_impl(
    const char *path, const WHDF_CatalogueControl *control,
    WHDF_Catalogue **out)
#endif
{
    char backup[600], previous[600];
    FILE *probe;
    int moved_active = 0;
    WHDF_CatalogueCode code;
#if WHDF_CATALOGUE_OPEN_DIAG
    unsigned long open_attempts = 1;
#endif
    DIAG_BEGIN(observer, WHDF_OPEN_PUBLIC, WHDF_OPEN_NO_SECTION);
    if (!path || !out)
        code = WHDF_CAT_ARGUMENT;
    else {
        *out = NULL;
#if WHDF_CATALOGUE_OPEN_DIAG
        code = open_once(path, control, out, observer);
#else
        code = open_once(path, control, out);
#endif
    }
    if (code == WHDF_CAT_OK || code == WHDF_CAT_CANCELLED ||
        code == WHDF_CAT_MEMORY ||
        !path || strlen(path) > sizeof(backup) - 10)
        goto public_done;
    snprintf(backup, sizeof(backup), "%s.backup", path);
    snprintf(previous, sizeof(previous), "%s.previous", path);
    probe = fopen(backup, "rb");
    if (!probe)
        goto public_done;
    if (fclose(probe) != 0) {
        code = WHDF_CAT_IO;
        goto public_done;
    }
    code = whdf_catalogue_verify_controlled(backup, control);
    if (code != WHDF_CAT_OK)
        goto public_done;
    probe = fopen(path, "rb");
    if (probe) {
        if (fclose(probe) != 0)
        {
            code = WHDF_CAT_IO;
            goto public_done;
        }
        remove(previous);
        if (rename(path, previous) != 0)
        {
            code = WHDF_CAT_IO;
            goto public_done;
        }
        moved_active = 1;
    }
    if (rename(backup, path) != 0) {
        if (moved_active)
            rename(previous, path);
        code = WHDF_CAT_IO;
        goto public_done;
    }
#if WHDF_CATALOGUE_OPEN_DIAG
    ++open_attempts;
#endif
#if WHDF_CATALOGUE_OPEN_DIAG
    code = open_once(path, control, out, observer);
#else
    code = open_once(path, control, out);
#endif
public_done:
    DIAG_COUNT(observer, WHDF_OPEN_PUBLIC, WHDF_OPEN_ATTEMPTS,
               WHDF_OPEN_NO_SECTION, open_attempts);
    DIAG_END(observer, WHDF_OPEN_PUBLIC, WHDF_OPEN_NO_SECTION);
    return code;
}

WHDF_CatalogueCode whdf_catalogue_open_controlled(
    const char *path, const WHDF_CatalogueControl *control,
    WHDF_Catalogue **out)
{
#if WHDF_CATALOGUE_OPEN_DIAG
    return open_controlled_impl(path, control, NULL, out);
#else
    return open_controlled_impl(path, control, out);
#endif
}

#if WHDF_CATALOGUE_OPEN_DIAG
WHDF_CatalogueCode whdf_catalogue_open_diagnosed(
    const char *path, const WHDF_CatalogueControl *control,
    const WHDF_CatalogueOpenObserver *observer, WHDF_Catalogue **out)
{
    return open_controlled_impl(path, control, observer, out);
}
#endif

WHDF_CatalogueCode whdf_catalogue_open(const char *path, WHDF_Catalogue **out)
{
    return whdf_catalogue_open_controlled(path, NULL, out);
}

void whdf_catalogue_close(WHDF_Catalogue **catalogue)
{
    if (catalogue && *catalogue) {
        WHDF_Catalogue *value = *catalogue;
        *catalogue = NULL;
        release_partial(value);
    }
}

#if WHDF_CATALOGUE_OPEN_DIAG
void whdf_catalogue_close_diagnosed(
    WHDF_Catalogue **catalogue,
    const WHDF_CatalogueOpenObserver *observer)
{
    DIAG_BEGIN(observer, WHDF_OPEN_RELEASE, WHDF_OPEN_NO_SECTION);
    whdf_catalogue_close(catalogue);
    DIAG_END(observer, WHDF_OPEN_RELEASE, WHDF_OPEN_NO_SECTION);
}
#endif

WHDF_CatalogueCode whdf_catalogue_info(const WHDF_Catalogue *catalogue,
                                       WHDF_CatalogueInfo *out)
{
    if (!catalogue || !out)
        return WHDF_CAT_ARGUMENT;
    *out = catalogue->info;
    return WHDF_CAT_OK;
}

unsigned long whdf_catalogue_prefix_count(const WHDF_Catalogue *catalogue)
{
    return catalogue ? catalogue->info.prefix_count : 0;
}

WHDF_CatalogueCode whdf_catalogue_prefix(const WHDF_Catalogue *catalogue,
                                         unsigned long index,
                                         unsigned int *key,
                                         unsigned long *first_title,
                                         unsigned long *title_count)
{
    unsigned long key_bytes, offsets, first, next, lo, hi, mid;
    if (!catalogue || !key || !first_title || !title_count ||
        index >= catalogue->info.prefix_count)
        return WHDF_CAT_ARGUMENT;
    key_bytes = (catalogue->info.prefix_count * 2UL + 3UL) & ~3UL;
    offsets = key_bytes;
    *key = whdf_be16(catalogue->section[WHDF_SECTION_PREFIX] + index * 2);
    first = whdf_be32(catalogue->section[WHDF_SECTION_PREFIX] + offsets + index * 4);
    next = whdf_be32(catalogue->section[WHDF_SECTION_PREFIX] + offsets + (index + 1) * 4);
    lo = 0;
    hi = catalogue->info.title_count;
    while (lo < hi) {
        mid = lo + (hi - lo) / 2;
        if (catalogue->title_offsets[mid] < first)
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo >= catalogue->info.title_count ||
        catalogue->title_offsets[lo] != first)
        return WHDF_CAT_FORMAT;
    *first_title = lo;
    hi = lo;
    while (hi < catalogue->info.title_count &&
           catalogue->title_offsets[hi] < next)
        ++hi;
    *title_count = hi - lo;
    return WHDF_CAT_OK;
}

unsigned long whdf_catalogue_title_count(const WHDF_Catalogue *catalogue)
{
    return catalogue ? catalogue->info.title_count : 0;
}

WHDF_CatalogueCode whdf_catalogue_title(const WHDF_Catalogue *catalogue,
                                       unsigned long index,
                                       WHDF_TitleView *out)
{
    unsigned long offset;
    const unsigned char *p;
    if (!catalogue || !out || index >= catalogue->info.title_count)
        return WHDF_CAT_ARGUMENT;
    offset = catalogue->title_offsets[index];
    p = catalogue->section[WHDF_SECTION_TITLES] + offset;
    out->key = p + 8;
    out->key_length = whdf_be16(p + 4);
    out->variant_index = whdf_be32(p);
    out->variant_count = whdf_be16(p + 6);
    return WHDF_CAT_OK;
}

unsigned long whdf_catalogue_variant_count(const WHDF_Catalogue *catalogue)
{
    return catalogue ? catalogue->info.variant_count : 0;
}

WHDF_CatalogueCode whdf_catalogue_variant(const WHDF_Catalogue *catalogue,
                                         unsigned long index,
                                         WHDF_VariantView *out)
{
    const unsigned char *p;
    if (!catalogue || !out || index >= catalogue->info.variant_count)
        return WHDF_CAT_ARGUMENT;
    p = catalogue->section[WHDF_SECTION_VARIANTS] + index * WHDF_CAT_VARIANT_STRIDE;
    out->archive_offset = whdf_be32(p);
    out->language_mask = whdf_be16(p + 4);
    out->hardware_flags = whdf_be16(p + 6);
    out->version_index = whdf_be16(p + 8);
    out->extension_index = whdf_be16(p + 10);
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_catalogue_archive(const WHDF_Catalogue *catalogue,
                                         unsigned long variant_index,
                                         WHDF_ArchiveView *out)
{
    const unsigned char *p;
    WHDF_VariantView variant;
    unsigned int flags;
    if (whdf_catalogue_variant(catalogue, variant_index, &variant) != WHDF_CAT_OK ||
        !out ||
        variant.archive_offset > catalogue->length[WHDF_SECTION_ARCHIVES] ||
        catalogue->length[WHDF_SECTION_ARCHIVES] - variant.archive_offset <
            WHDF_CAT_ARCHIVE_HEADER)
        return WHDF_CAT_ARGUMENT;
    p = catalogue->section[WHDF_SECTION_ARCHIVES] + variant.archive_offset;
    flags = whdf_be16(p + 8);
    if (whdf_be16(p + 10) > catalogue->length[WHDF_SECTION_ARCHIVES] -
                               variant.archive_offset - WHDF_CAT_ARCHIVE_HEADER)
        return WHDF_CAT_FORMAT;
    out->size = whdf_be32(p);
    out->crc32 = whdf_be32(p + 4);
    out->encoded_length = whdf_be16(p + 10);
    out->expanded_length = whdf_be16(p + 12);
    out->encoded = p + WHDF_CAT_ARCHIVE_HEADER;
    out->crc_present = (flags & 1u) != 0;
    out->crc_valid = (flags & 2u) != 0;
    out->title_stripped = (flags & 4u) != 0;
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_catalogue_platforms(const WHDF_Catalogue *catalogue,
                                            unsigned long variant_index,
                                            unsigned int *source,
                                            unsigned int *resolved)
{
    const unsigned char *record;
    WHDF_VariantView variant;
    if (!source || !resolved ||
        whdf_catalogue_variant(catalogue, variant_index, &variant) != WHDF_CAT_OK)
        return WHDF_CAT_ARGUMENT;
    *source = *resolved = 0;
    if (variant.extension_index == WHDF_CAT_MISSING16)
        return WHDF_CAT_OK;
    if (extension_record(catalogue, variant.extension_index, &record, NULL) !=
        WHDF_CAT_OK)
        return WHDF_CAT_FORMAT;
    *source = whdf_be16(record + 2);
    *resolved = whdf_be16(record + 4);
    return WHDF_CAT_OK;
}

unsigned long whdf_catalogue_fact_count(const WHDF_Catalogue *catalogue,
                                        unsigned long variant_index)
{
    const unsigned char *record;
    unsigned int count = 0;
    WHDF_VariantView variant;
    if (!catalogue ||
        whdf_catalogue_variant(catalogue, variant_index, &variant) != WHDF_CAT_OK ||
        variant.extension_index == WHDF_CAT_MISSING16 ||
        extension_record(catalogue, variant.extension_index, &record, &count) !=
            WHDF_CAT_OK)
        return 0;
    (void)record;
    return count;
}

WHDF_CatalogueCode whdf_catalogue_fact(const WHDF_Catalogue *catalogue,
                                       unsigned long variant_index,
                                       unsigned long fact_index,
                                       WHDF_FactView *out)
{
    const unsigned char *record, *fact;
    unsigned int count;
    WHDF_VariantView variant;
    if (!out ||
        whdf_catalogue_variant(catalogue, variant_index, &variant) != WHDF_CAT_OK ||
        variant.extension_index == WHDF_CAT_MISSING16 ||
        extension_record(catalogue, variant.extension_index, &record, &count) !=
            WHDF_CAT_OK || fact_index >= count)
        return WHDF_CAT_ARGUMENT;
    fact = record + 6 + fact_index * 13;
    out->field = fact[0];
    out->id = whdf_be16(fact + 1);
    out->qualifier = whdf_be16(fact + 3);
    out->number = whdf_be32(fact + 5);
    out->strength = fact[9];
    out->conflict = fact[10];
    out->occurrences = whdf_be16(fact + 11);
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_catalogue_definition(
    const WHDF_Catalogue *catalogue, unsigned int field, unsigned int id,
    WHDF_DefinitionView *out)
{
    const unsigned char *record;
    WHDF_CatalogueCode code = find_definition(catalogue, field, id, &record);
    if (code != WHDF_CAT_OK || !out)
        return code == WHDF_CAT_OK ? WHDF_CAT_ARGUMENT : code;
    out->description = record + 8;
    out->description_length = whdf_be16(record + 4);
    out->base = out->description + out->description_length;
    out->base_length = whdf_be16(record + 6);
    out->arcade = record[1];
    return WHDF_CAT_OK;
}

WHDF_CatalogueCode whdf_catalogue_display_title(
    const WHDF_Catalogue *catalogue, unsigned long index,
    const unsigned char **text, unsigned int *length)
{
    unsigned long lo = 0, hi, mid;
    WHDF_AliasView alias;
    WHDF_TitleView title;
    WHDF_CatalogueCode code;
    if (!catalogue || !text || !length)
        return WHDF_CAT_ARGUMENT;
    code = whdf_catalogue_title(catalogue, index, &title);
    if (code != WHDF_CAT_OK)
        return code;
    hi = catalogue->alias_count;
    while (lo < hi) {
        mid = lo + (hi - lo) / 2;
        code = whdf_catalogue_alias(catalogue, mid, &alias);
        if (code != WHDF_CAT_OK)
            return code;
        if (alias.title_index < index)
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo < catalogue->alias_count) {
        code = whdf_catalogue_alias(catalogue, lo, &alias);
        if (code != WHDF_CAT_OK)
            return code;
        if (alias.title_index == index) {
            *text = alias.text;
            *length = alias.length;
            return WHDF_CAT_OK;
        }
    }
    *text = title.key;
    *length = (unsigned int)title.key_length;
    return WHDF_CAT_OK;
}

unsigned long whdf_catalogue_alias_count(const WHDF_Catalogue *catalogue)
{
    return catalogue ? catalogue->alias_count : 0;
}

WHDF_CatalogueCode whdf_catalogue_alias(const WHDF_Catalogue *catalogue,
                                        unsigned long index,
                                        WHDF_AliasView *out)
{
    const unsigned char *record;
    if (!catalogue || !out || index >= catalogue->alias_count)
        return WHDF_CAT_ARGUMENT;
    record = catalogue->section[WHDF_SECTION_ALIASES] +
             catalogue->alias_offsets[index];
    out->title_index = whdf_be32(record);
    out->length = whdf_be16(record + 4);
    out->text = record + 6;
    return WHDF_CAT_OK;
}

int whdf_catalogue_archive_name(const WHDF_Catalogue *catalogue,
                                unsigned long variant_index,
                                unsigned char *output, size_t capacity,
                                size_t *written)
{
    WHDF_ArchiveView archive;
    WHDF_VariantView variant;
    WHDF_TitleView title;
    unsigned long i, title_index;
    size_t used = 0, length;
    const unsigned char *dictionary = catalogue ?
        catalogue->section[WHDF_SECTION_DICTIONARIES] : NULL;
    if (written)
        *written = 0;
    if (!catalogue || !output || capacity == 0 ||
        whdf_catalogue_archive(catalogue, variant_index, &archive) != WHDF_CAT_OK ||
        whdf_catalogue_variant(catalogue, variant_index, &variant) != WHDF_CAT_OK)
        return 0;

    title_index = catalogue->variant_titles[variant_index];
    if (whdf_catalogue_title(catalogue, title_index, &title) != WHDF_CAT_OK)
        return 0;
    if (archive.title_stripped) {
        if (title.key_length >= capacity)
            return 0;
        memcpy(output, title.key, title.key_length);
        used = title.key_length;
    }
    for (i = 0; i < archive.encoded_length; ++i) {
        unsigned int byte = archive.encoded[i];
        const unsigned char *literal;
        if (byte >= 0x80 && byte <= 0x9f) {
            unsigned int dict_index = byte & 0x1f;
            unsigned int suffix_count;
            unsigned long entry;
            if (catalogue->length[WHDF_SECTION_DICTIONARIES] < 4)
                return 0;
            suffix_count = whdf_be16(dictionary);
            if (dict_index >= suffix_count)
                return 0;
            entry = 4UL + dict_index * 6UL;
            if (entry > catalogue->length[WHDF_SECTION_DICTIONARIES] - 6)
                return 0;
            length = whdf_be16(dictionary + entry + 4);
            entry = 4UL + suffix_count * 6UL +
                    whdf_be16(dictionary + 2) * 6UL +
                    whdf_be32(dictionary + 4 + dict_index * 6);
            if (entry > catalogue->length[WHDF_SECTION_DICTIONARIES] ||
                length > catalogue->length[WHDF_SECTION_DICTIONARIES] - entry)
                return 0;
            literal = dictionary + entry;
            if (length > capacity - 1 - used)
                return 0;
            memcpy(output + used, literal, length);
            used += length;
        } else if (byte == 0xfe) {
            if (++i >= archive.encoded_length || used >= capacity - 1)
                return 0;
            output[used++] = archive.encoded[i];
        } else {
            if (used >= capacity - 1)
                return 0;
            output[used++] = (unsigned char)byte;
        }
    }
    if (used != archive.expanded_length)
        return 0;
    output[used] = 0;
    if (written)
        *written = used;
    return 1;
}

WHDF_CatalogueCode whdf_catalogue_verify_controlled(
    const char *path, const WHDF_CatalogueControl *control)
{
    WHDF_Catalogue *catalogue = NULL;
    FILE *file = NULL;
    unsigned char block[4096];
    unsigned long size, stored, crc = 0xffffffffUL;
    size_t count, absolute = 0, i;
    unsigned int bit, byte;
#if WHDF_CATALOGUE_OPEN_DIAG
    WHDF_CatalogueCode code = open_once(path, control, &catalogue, NULL);
#else
    WHDF_CatalogueCode code = open_once(path, control, &catalogue);
#endif
    if (code != WHDF_CAT_OK)
        return code;
    stored = catalogue->info.integrity;
    size = catalogue->info.total_size;
    file = fopen(path, "rb");
    if (!file) {
        whdf_catalogue_close(&catalogue);
        return WHDF_CAT_IO;
    }
    while ((count = fread(block, 1, sizeof(block), file)) != 0) {
        for (i = 0; i < count; ++i) {
            byte = absolute >= 60 && absolute < 64 ? 0 : block[i];
            crc ^= byte;
            for (bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ ((0UL - (crc & 1UL)) & 0xedb88320UL);
            ++absolute;
        }
        if (catalogue_cancelled(control)) {
            FILE *closing = file;
            file = NULL;
            fclose(closing);
            whdf_catalogue_close(&catalogue);
            return WHDF_CAT_CANCELLED;
        }
    }
    if (ferror(file) || absolute != size) {
        if (file)
            fclose(file);
        whdf_catalogue_close(&catalogue);
        return WHDF_CAT_IO;
    }
    {
        FILE *closing = file;
        int close_error;
        file = NULL;
        close_error = fclose(closing);
        if (close_error != 0) {
            whdf_catalogue_close(&catalogue);
            return WHDF_CAT_IO;
        }
    }
    crc ^= 0xffffffffUL;
    code = crc == stored ? WHDF_CAT_OK : WHDF_CAT_INTEGRITY;
    if (code == WHDF_CAT_OK) {
        /* Verification also performs all remaining exact-name expansions. */
        unsigned long i;
        unsigned char name[1024];
        size_t written;
        for (i = 0; i < catalogue->info.variant_count && code == WHDF_CAT_OK; ++i)
        {
            if (catalogue_cancelled(control)) {
                code = WHDF_CAT_CANCELLED;
                break;
            }
            if (!whdf_catalogue_archive_name(catalogue, i, name, sizeof(name),
                                             &written))
                code = WHDF_CAT_FORMAT;
        }
    }
    whdf_catalogue_close(&catalogue);
    return code;
}

WHDF_CatalogueCode whdf_catalogue_verify(const char *path)
{
    return whdf_catalogue_verify_controlled(path, NULL);
}
