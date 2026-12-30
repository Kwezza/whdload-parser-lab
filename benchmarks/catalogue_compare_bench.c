/* Paired v1/v2 open timings and complete resident semantic comparison. */
#include "catalogue.h"
#include "memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if WHDF_PLATFORM_AMIGA
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/timer.h>
#else
#include <time.h>
#endif

#if WHDF_PLATFORM_AMIGA
struct Device *TimerBase;
typedef struct EClockVal BenchTime;
#else
typedef clock_t BenchTime;
#endif

static unsigned long frequency, semantic_checksum;

static BenchTime now(void)
{
#if WHDF_PLATFORM_AMIGA
    BenchTime value;
    ReadEClock(&value);
    return value;
#else
    return clock();
#endif
}

static unsigned long ticks(BenchTime start, BenchTime end)
{
#if WHDF_PLATFORM_AMIGA
    return end.ev_lo - start.ev_lo;
#else
    return (unsigned long)(end - start);
#endif
}

static void checksum_bytes(const unsigned char *bytes, size_t length)
{
    size_t index;
    for (index = 0; index < length; ++index)
        semantic_checksum =
            semantic_checksum * 33UL + bytes[index] + 1UL;
}

static int bytes_equal(const unsigned char *left, size_t left_length,
                       const unsigned char *right, size_t right_length)
{
    return left_length == right_length &&
           (!left_length || memcmp(left, right, left_length) == 0);
}

static int compare(const char *v1_path, const char *v2_path)
{
    WHDF_Catalogue *v1 = NULL;
    WHDF_CatalogueV2 *v2 = NULL;
    WHDF_CatalogueInfo a;
    WHDF_CatalogueV2Info b;
    unsigned char display[4098], archive1[4098], archive2[4098];
    unsigned long title_index, owner = 0, variant_index;
    WHDF_CatalogueCode code1, code2;
    code1 = whdf_catalogue_open(v1_path, &v1);
    code2 = whdf_catalogue_v2_open(v2_path, &v2);
    if (code1 != WHDF_CAT_OK || code2 != WHDF_CAT_OK ||
        whdf_catalogue_info(v1, &a) != WHDF_CAT_OK ||
        whdf_catalogue_v2_info(v2, &b) != WHDF_CAT_OK ||
        a.title_count != b.title_count ||
        a.variant_count != b.variant_count ||
        a.archive_count != b.archive_count ||
        a.prefix_count != b.prefix_count) {
        fprintf(stderr, "comparison metadata mismatch\n");
        return 0;
    }
    for (title_index = 0; title_index < a.title_count; ++title_index) {
        WHDF_TitleView title1;
        WHDF_CatalogueV2TitleView title2;
        const unsigned char *shown1;
        unsigned int shown1_length;
        size_t shown2_length;
        if (whdf_catalogue_title(v1, title_index, &title1) != WHDF_CAT_OK ||
            whdf_catalogue_v2_title(v2, title_index, &title2) != WHDF_CAT_OK ||
            title1.key_length != title2.raw_length ||
            !bytes_equal(title1.key, title1.key_length,
                         title2.raw, title2.raw_length) ||
            title1.variant_index != title2.first_variant ||
            title1.variant_count != title2.variant_count ||
            whdf_catalogue_display_title(
                v1, title_index, &shown1, &shown1_length) != WHDF_CAT_OK ||
            title2.display_length > sizeof(display) ||
            whdf_catalogue_v2_display(
                v2, title_index, display, sizeof(display),
                &shown2_length) != WHDF_CAT_OK ||
            !bytes_equal(shown1, shown1_length, display, shown2_length)) {
            fprintf(stderr, "comparison title mismatch index=%lu\n",
                    title_index);
            return 0;
        }
        checksum_bytes(title2.raw, title2.raw_length);
        checksum_bytes(display, shown2_length);
    }
    for (variant_index = 0; variant_index < a.variant_count; ++variant_index) {
        WHDF_VariantView variant1;
        WHDF_CatalogueV2VariantView variant2;
        WHDF_ArchiveView archive;
        unsigned int source1, resolved1;
        size_t name1, name2;
        unsigned long fact_count = whdf_catalogue_fact_count(v1, variant_index);
        unsigned int fact_index;
        WHDF_TitleView owner1;
        while (owner < a.title_count &&
               (whdf_catalogue_title(v1, owner, &owner1) != WHDF_CAT_OK ||
                variant_index >=
                    owner1.variant_index + owner1.variant_count))
            ++owner;
        if (owner >= a.title_count)
            return 0;
        if (whdf_catalogue_variant(v1, variant_index, &variant1) != WHDF_CAT_OK ||
            whdf_catalogue_v2_variant(v2, variant_index, &variant2) != WHDF_CAT_OK ||
            whdf_catalogue_archive(v1, variant_index, &archive) != WHDF_CAT_OK ||
            variant1.language_mask != variant2.language_mask ||
            variant1.version_index != variant2.version_index ||
            archive.size != variant2.size || archive.crc32 != variant2.crc32 ||
            archive.crc_present != variant2.crc_present ||
            archive.crc_valid != variant2.crc_valid ||
            archive.title_stripped != variant2.title_stripped ||
            !whdf_catalogue_archive_name(
                v1, variant_index, archive1, sizeof(archive1), &name1) ||
            whdf_catalogue_v2_archive_name(
                v2, owner,
                variant_index, archive2, sizeof(archive2), &name2) !=
                    WHDF_CAT_OK) {
            fprintf(stderr, "comparison variant mismatch index=%lu\n",
                    variant_index);
            return 0;
        }
        (void)archive;
        if (!bytes_equal(archive1, name1, archive2, name2)) {
            fprintf(stderr, "comparison archive mismatch index=%lu\n",
                    variant_index);
            return 0;
        }
        if (whdf_catalogue_platforms(
                v1, variant_index, &source1, &resolved1) != WHDF_CAT_OK)
            return 0;
        if (variant2.extension_offset == 0xffffffffUL) {
            if (fact_count || source1 || resolved1)
                return 0;
        } else {
            WHDF_CatalogueV2ExtensionView extension;
            WHDF_CatalogueV2DefinitionView definition;
            if (whdf_catalogue_v2_extension(
                    v2, variant2.extension_offset, &extension) != WHDF_CAT_OK ||
                extension.fact_count != fact_count)
                return 0;
            if (source1) {
                if (whdf_catalogue_v2_definition(
                        v2, extension.source_platform, &definition) != WHDF_CAT_OK ||
                    definition.external_id != source1)
                    return 0;
            } else if (extension.source_platform)
                return 0;
            if (resolved1) {
                if (whdf_catalogue_v2_definition(
                        v2, extension.resolved_platform, &definition) != WHDF_CAT_OK ||
                    definition.external_id != resolved1)
                    return 0;
            } else if (extension.resolved_platform)
                return 0;
        }
        for (fact_index = 0; fact_index < fact_count; ++fact_index) {
            WHDF_FactView fact1;
            WHDF_CatalogueV2FactView fact2;
            WHDF_CatalogueV2DefinitionView definition;
            if (whdf_catalogue_fact(
                    v1, variant_index, fact_index, &fact1) != WHDF_CAT_OK ||
                whdf_catalogue_v2_fact(
                    v2, variant2.extension_offset, fact_index, &fact2) !=
                    WHDF_CAT_OK ||
                fact1.field != fact2.field ||
                fact1.number != fact2.number ||
                fact1.strength != fact2.strength ||
                fact1.conflict != fact2.conflict ||
                fact1.occurrences != fact2.occurrences ||
                (fact1.id &&
                 (whdf_catalogue_v2_definition(
                      v2, fact2.local_definition, &definition) != WHDF_CAT_OK ||
                  definition.external_id != fact1.id)))
                return 0;
            if (fact1.qualifier && fact1.field == 4) {
                if (whdf_catalogue_v2_definition(
                        v2, fact2.qualifier, &definition) != WHDF_CAT_OK ||
                    definition.external_id != fact1.qualifier)
                    return 0;
            } else if (fact1.qualifier != fact2.qualifier)
                return 0;
            semantic_checksum = semantic_checksum * 33UL +
                                fact1.field + fact1.id + fact1.qualifier + 1UL;
        }
        checksum_bytes(archive2, name2);
    }
    whdf_catalogue_close(&v1);
    whdf_catalogue_v2_close(&v2);
    return 1;
}

static int open_pair(const char *v1_path, const char *v2_path,
                     int v1_first, unsigned long pass)
{
    WHDF_Catalogue *v1 = NULL;
    WHDF_CatalogueV2 *v2 = NULL;
    BenchTime start;
    unsigned long t1, t2;
    if (v1_first) {
        start = now();
        if (whdf_catalogue_open(v1_path, &v1) != WHDF_CAT_OK)
            return 0;
        t1 = ticks(start, now());
        start = now();
        if (whdf_catalogue_v2_open(v2_path, &v2) != WHDF_CAT_OK)
            return 0;
        t2 = ticks(start, now());
    } else {
        start = now();
        if (whdf_catalogue_v2_open(v2_path, &v2) != WHDF_CAT_OK)
            return 0;
        t2 = ticks(start, now());
        start = now();
        if (whdf_catalogue_open(v1_path, &v1) != WHDF_CAT_OK)
            return 0;
        t1 = ticks(start, now());
    }
    whdf_catalogue_close(&v1);
    whdf_catalogue_v2_close(&v2);
    printf("pair pass=%lu order=%s v1=%lu v2=%lu ratio_v1_over_v2=%lu.%03lu\n",
           pass, v1_first ? "v1-v2" : "v2-v1", t1, t2,
           t1 / (t2 ? t2 : 1), (t1 % (t2 ? t2 : 1)) * 1000UL /
                              (t2 ? t2 : 1));
    return 1;
}

int main(int argc, char **argv)
{
    unsigned long pass;
#if WHDF_PLATFORM_AMIGA
    struct MsgPort *port = CreateMsgPort();
    struct timerequest request;
    struct EClockVal value;
    if (!port)
        return 20;
    memset(&request, 0, sizeof(request));
    request.tr_node.io_Message.mn_ReplyPort = port;
    if (OpenDevice((STRPTR)"timer.device", UNIT_ECLOCK,
                   (struct IORequest *)&request, 0)) {
        DeleteMsgPort(port);
        return 20;
    }
    TimerBase = request.tr_node.io_Device;
    frequency = ReadEClock(&value);
#else
    frequency = (unsigned long)CLOCKS_PER_SEC;
#endif
    if (argc != 3) {
        fprintf(stderr, "usage: catalogue_compare_bench v1.cat v2.cat\n");
        return 20;
    }
    if (!compare(argv[1], argv[2])) {
        fprintf(stderr, "catalogue semantic comparison failed\n");
        return 20;
    }
    printf("semantic frequency=%lu checksum=%lu result=ok\n",
           frequency, semantic_checksum);
    for (pass = 1; pass <= 6; ++pass)
        if (!open_pair(argv[1], argv[2], pass & 1, pass))
            return 20;
#if WHDF_PLATFORM_AMIGA
    CloseDevice((struct IORequest *)&request);
    TimerBase = NULL;
    DeleteMsgPort(port);
#endif
    return 0;
}
