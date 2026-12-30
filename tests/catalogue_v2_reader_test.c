/* Resident v2 lifecycle, mutation and injected-failure regressions. */
#include "catalogue.h"
#include "catalogue_io.h"
#include "memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(value) do { if (!(value)) return fail(__LINE__, #value); } while (0)

unsigned long whdf_catalogue_v2_test_section_digest(
    const WHDF_CatalogueV2 *, unsigned int);

static int fail(int line, const char *expression)
{
    fprintf(stderr, "catalogue_v2_reader_test failure at line %d: %s\n",
            line, expression);
    return 20;
}

static void put16(unsigned char *bytes, unsigned int value)
{
    whdf_put_be16(bytes, value);
}

static void put32(unsigned char *bytes, unsigned long value)
{
    whdf_put_be32(bytes, value);
}

static int write_image(const char *path, unsigned char *bytes, size_t length)
{
    FILE *file = fopen(path, "wb");
    int ok;
    if (!file)
        return 0;
    ok = fwrite(bytes, 1, length, file) == length;
    if (fclose(file) != 0)
        ok = 0;
    return ok;
}

static void make_image(unsigned char image[272])
{
    unsigned int section;
    static const unsigned long lengths[10] = {
        12, 16, 4, 12, 20, 4, 0, 4, 4, 4
    };
    unsigned long offset = 192, crc;
    memset(image, 0, 272);
    memcpy(image, "WHDFV2\0\0", 8);
    put16(image + 8, 2);
    put16(image + 10, 1);
    put16(image + 12, 192);
    put16(image + 14, 10);
    put32(image + 16, 272);
    put32(image + 20, 0x10203040UL);
    put32(image + 24, 0x11111111UL);
    put32(image + 28, 0x22222222UL);
    put32(image + 32, 0x33333333UL);
    put32(image + 36, 0x44444444UL);
    put32(image + 40, 1);
    put32(image + 44, 1);
    put32(image + 48, 1);
    put32(image + 52, 1);
    put32(image + 56, 1);
    for (section = 0; section < 10; ++section) {
        unsigned char *row = image + 72 + section * 12;
        put16(row, section + 1);
        put16(row + 2, 1);
        put32(row + 4, offset);
        put32(row + 8, lengths[section]);
        offset += lengths[section];
    }
    image[192] = 'A';
    put32(image + 196, 0);
    put32(image + 200, 16);
    put32(image + 204, 0);
    put16(image + 208, 1);
    put16(image + 210, 1);
    image[216] = 'A';
    put32(image + 220, 0);
    put32(image + 224, 0);
    put16(image + 228, 0);
    put16(image + 230, 0xffffU);
    put32(image + 232, 0xffffffffUL);
    put16(image + 246, 5);
    put16(image + 248, 5);
    memcpy(image + 250, "A.lha", 5);
    crc = whdf_catalogue_crc32(image, 272);
    put32(image + 64, crc);
}

static void make_empty_image(unsigned char image[212])
{
    unsigned int section;
    static const unsigned long lengths[10] = {
        4, 0, 0, 0, 0, 4, 0, 4, 4, 4
    };
    unsigned long offset = 192, crc;
    memset(image, 0, 212);
    memcpy(image, "WHDFV2\0\0", 8);
    put16(image + 8, 2);
    put16(image + 10, 1);
    put16(image + 12, 192);
    put16(image + 14, 10);
    put32(image + 16, 212);
    put32(image + 20, 0x10203040UL);
    put32(image + 56, 1);
    for (section = 0; section < 10; ++section) {
        unsigned char *row = image + 72 + section * 12;
        put16(row, section + 1);
        put16(row + 2, 1);
        put32(row + 4, offset);
        put32(row + 8, lengths[section]);
        offset += lengths[section];
    }
    crc = whdf_catalogue_crc32(image, 212);
    put32(image + 64, crc);
}

typedef enum Mutation {
    MUT_NONE,
    MUT_MAGIC,
    MUT_VERSION,
    MUT_RULES,
    MUT_FEATURE,
    MUT_TOTAL,
    MUT_DIRECTORY_FLAG,
    MUT_DIRECTORY_OVERLAP,
    MUT_TITLE_OFFSET,
    MUT_TITLE_RESERVATION,
    MUT_TITLE_KIND,
    MUT_TITLE_ORDER_KEY,
    MUT_PREFIX_KEY,
    MUT_EXCEPTION_COUNT,
    MUT_VARIANT_SENTINEL,
    MUT_ARCHIVE_FLAGS,
    MUT_ARCHIVE_TOKEN,
    MUT_DICTIONARY_COUNT,
    MUT_DEFINITION_COUNT,
    MUT_EXTENSION_COUNT,
    MUT_CRC_ONLY
} Mutation;

static WHDF_CatalogueCode expected_code(Mutation mutation)
{
    switch (mutation) {
    case MUT_VERSION:
    case MUT_RULES:
        return WHDF_CAT_UNSUPPORTED;
    case MUT_CRC_ONLY:
    case MUT_NONE:
        return WHDF_CAT_OK;
    default:
        return WHDF_CAT_FORMAT;
    }
}

static void mutate(unsigned char image[272], Mutation mutation)
{
    switch (mutation) {
    case MUT_MAGIC: image[0] ^= 1; break;
    case MUT_VERSION: put16(image + 8, 3); break;
    case MUT_RULES: put16(image + 10, 2); break;
    case MUT_FEATURE: put32(image + 56, 2); break;
    case MUT_TOTAL: put32(image + 16, 271); break;
    case MUT_DIRECTORY_FLAG: put16(image + 74, 0); break;
    case MUT_DIRECTORY_OVERLAP: put32(image + 88, 192); break;
    case MUT_TITLE_OFFSET: put32(image + 220, 1); break;
    case MUT_TITLE_RESERVATION: image[213] = 1; break;
    case MUT_TITLE_KIND: image[212] = 2; break;
    case MUT_TITLE_ORDER_KEY: image[216] = 0; break;
    case MUT_PREFIX_KEY: image[192] = 'B'; break;
    case MUT_EXCEPTION_COUNT: put32(image + 268, 1); break;
    case MUT_VARIANT_SENTINEL: put32(image + 232, 0xfffffffeUL); break;
    case MUT_ARCHIVE_FLAGS: put16(image + 244, 8); break;
    case MUT_ARCHIVE_TOKEN: image[250] = 0xa0; break;
    case MUT_DICTIONARY_COUNT: put16(image + 256, 33); break;
    case MUT_DEFINITION_COUNT: put16(image + 252, 1); break;
    case MUT_EXTENSION_COUNT: put32(image + 264, 1); break;
    case MUT_CRC_ONLY: image[64] ^= 0x80; break;
    case MUT_NONE: break;
    }
}

static int open_expected(const char *path, Mutation mutation)
{
    unsigned char image[272];
    WHDF_CatalogueV2 *catalogue = (WHDF_CatalogueV2 *)(void *)1;
    WHDF_CatalogueCode expected = expected_code(mutation), actual;
    make_image(image);
    mutate(image, mutation);
    CHECK(write_image(path, image, sizeof(image)));
    actual = whdf_catalogue_v2_open(path, &catalogue);
    CHECK(actual == expected);
    if (actual == WHDF_CAT_OK) {
        WHDF_CatalogueV2Info info;
        CHECK(whdf_catalogue_v2_info(catalogue, &info) == WHDF_CAT_OK);
        CHECK(info.format_version == 2 && info.search_rules_version == 1);
        CHECK(info.header_size == 192 && info.directory_entries == 10);
        CHECK(info.total_size == 272 && info.pack_id == 0x10203040UL);
        CHECK(info.title_count == 1 && info.variant_count == 1);
        CHECK(info.archive_count == 1 && info.prefix_count == 1);
        CHECK(info.integrity_checked == 0);
        CHECK(whdf_catalogue_v2_test_section_digest(catalogue, 2) != 0);
    } else {
        CHECK(catalogue == NULL);
    }
    whdf_catalogue_v2_close(&catalogue);
    whdf_catalogue_v2_close(&catalogue);
    CHECK(catalogue == NULL);
    return 0;
}

typedef struct IOFault {
    const char *path;
    FILE *target;
    unsigned long reads, seeks, closes, opens;
    unsigned long fail_read, fail_seek;
    int fail_close, fail_open;
} IOFault;

static FILE *fault_open(void *context, const char *path, const char *mode)
{
    IOFault *fault = (IOFault *)context;
    if (fault->fail_open) {
        ++fault->opens;
        return NULL;
    }
    {
        FILE *file = fopen(path, mode);
        if (file && !strcmp(path, fault->path))
            fault->target = file;
        return file;
    }
}

static size_t fault_read(void *context, void *buffer, size_t size,
                         size_t count, FILE *file)
{
    IOFault *fault = (IOFault *)context;
    if (file == fault->target && ++fault->reads == fault->fail_read)
        return 0;
    return fread(buffer, size, count, file);
}

static int fault_seek(void *context, FILE *file, long offset, int origin)
{
    IOFault *fault = (IOFault *)context;
    if (file == fault->target && ++fault->seeks == fault->fail_seek)
        return -1;
    return fseek(file, offset, origin);
}

static int fault_close(void *context, FILE *file)
{
    IOFault *fault = (IOFault *)context;
    int result = fclose(file);
    if (file == fault->target) {
        ++fault->closes;
        if (fault->fail_close)
            result = EOF;
    }
    return result;
}

static int fault_noop_cancel(void *context)
{
    return context == NULL;
}

static int cancel_every_poll(void *context)
{
    unsigned long *calls = (unsigned long *)context;
    ++*calls;
    return 1;
}

static int test_io(const char *path)
{
    unsigned int mode;
    WHDF_CatalogueIO io;
    for (mode = 0; mode < 4; ++mode) {
        IOFault fault;
        WHDF_CatalogueV2 *catalogue = (WHDF_CatalogueV2 *)(void *)1;
        WHDF_CatalogueCode code;
        memset(&fault, 0, sizeof(fault));
        memset(&io, 0, sizeof(io));
        fault.path = path;
        fault.fail_open = mode == 0;
        fault.fail_read = mode == 1 ? 2 : 0;
        fault.fail_seek = mode == 2 ? 2 : 0;
        fault.fail_close = mode == 3;
        io.context = &fault;
        io.open = fault_open;
        io.read = fault_read;
        io.seek = fault_seek;
        io.close = fault_close;
        whdf_catalogue_io_set(&io);
        code = whdf_catalogue_v2_open(path, &catalogue);
        whdf_catalogue_io_reset();
        CHECK(code == WHDF_CAT_IO && catalogue == NULL);
    }
    return 0;
}

static int test_resident(const char *path)
{
    WHDF_CatalogueV2 *left = NULL, *right = NULL;
    WHDF_CatalogueV2Info first, second;
    WHDF_CatalogueIO io;
    IOFault fault;
    unsigned long one, two;
    CHECK(whdf_catalogue_v2_open(path, &left) == WHDF_CAT_OK);
    CHECK(whdf_catalogue_v2_open(path, &right) == WHDF_CAT_OK);
    one = whdf_catalogue_v2_test_section_digest(left, 1);
    memset(&fault, 0, sizeof(fault));
    memset(&io, 0, sizeof(io));
    fault.path = path;
    fault.fail_open = 1;
    io.context = &fault;
    io.open = fault_open;
    whdf_catalogue_io_set(&io);
    CHECK(whdf_catalogue_v2_info(left, &first) == WHDF_CAT_OK);
    CHECK(whdf_catalogue_v2_info(right, &second) == WHDF_CAT_OK);
    two = whdf_catalogue_v2_test_section_digest(left, 1);
    whdf_catalogue_io_reset();
    CHECK(one == two && first.total_size == second.total_size);
    CHECK(fault.opens == 0);
    whdf_catalogue_v2_close(&left);
    CHECK(remove(path) == 0);
    CHECK(whdf_catalogue_v2_info(right, &second) == WHDF_CAT_OK);
    {
        WHDF_CatalogueV2TitleView title;
        CHECK(whdf_catalogue_v2_title(right, 0, &title) == WHDF_CAT_OK);
    }
    CHECK(whdf_catalogue_v2_info(right, &second) == WHDF_CAT_OK);
    whdf_catalogue_v2_close(&right);
    CHECK(whdf_catalogue_v2_open(path, &left) == WHDF_CAT_IO);
    return 0;
}

static int test_control(const char *path)
{
    WHDF_CatalogueControl control;
    unsigned long calls = 0;
    WHDF_CatalogueV2 *catalogue = (WHDF_CatalogueV2 *)(void *)1;
    control.context = &calls;
    control.cancelled = cancel_every_poll;
    CHECK(whdf_catalogue_v2_open_controlled(path, &control, &catalogue) ==
          WHDF_CAT_CANCELLED);
    CHECK(calls && catalogue == NULL);
    control.cancelled = fault_noop_cancel;
    CHECK(whdf_catalogue_v2_open_controlled(path, &control, &catalogue) ==
          WHDF_CAT_OK);
    whdf_catalogue_v2_close(&catalogue);
    return 0;
}

static int test_access(const char *path)
{
    WHDF_CatalogueV2 *catalogue = NULL;
    WHDF_CatalogueV2Cursor cursor = {0, 0};
    WHDF_CatalogueV2Info info;
    unsigned long title_index, variant_index, prefix_index, exception_index;
    unsigned int definition_index, dictionary_index;
    unsigned char output[2050];
    CHECK(whdf_catalogue_v2_open(path, &catalogue) == WHDF_CAT_OK);
    CHECK(whdf_catalogue_v2_info(catalogue, &info) == WHDF_CAT_OK);
    CHECK(whdf_catalogue_v2_title_count(catalogue) == info.title_count);
    for (title_index = 0; title_index < info.title_count; ++title_index) {
        WHDF_CatalogueV2TitleView title, sequential;
        size_t written = 99;
        CHECK(whdf_catalogue_v2_title(catalogue, title_index, &title) ==
              WHDF_CAT_OK);
        CHECK(whdf_catalogue_v2_title_next(catalogue, &cursor, &sequential) ==
              WHDF_CAT_OK);
        CHECK(title.title_index == sequential.title_index &&
              title.byte_offset == sequential.byte_offset);
        CHECK(title.display_length < sizeof(output));
        output[0] = 0xa5;
        output[title.display_length + 2] = 0x5a;
        CHECK(whdf_catalogue_v2_display(
                  catalogue, title_index, output + 1,
                  title.display_length + 1, &written) == WHDF_CAT_OK);
        CHECK(written == title.display_length);
        CHECK(output[written + 1] == 0);
        CHECK(output[0] == 0xa5 &&
              output[title.display_length + 2] == 0x5a);
        if (title.display_length) {
            CHECK(whdf_catalogue_v2_display(
                      catalogue, title_index, output + 1,
                      title.display_length, &written) ==
                  WHDF_CAT_MEMORY);
            CHECK(written == 0);
        }
        for (variant_index = title.first_variant;
             variant_index < title.first_variant + title.variant_count;
             ++variant_index) {
            WHDF_CatalogueV2VariantView variant;
            CHECK(whdf_catalogue_v2_variant(
                      catalogue, variant_index, &variant) == WHDF_CAT_OK);
            CHECK(variant.expanded_name_length < sizeof(output) - 2);
            output[0] = 0xa5;
            output[variant.expanded_name_length + 2] = 0x5a;
            CHECK(whdf_catalogue_v2_archive_name(
                      catalogue, title_index, variant_index, output + 1,
                      variant.expanded_name_length + 1, &written) ==
                  WHDF_CAT_OK);
            CHECK(written == variant.expanded_name_length &&
                  output[written + 1] == 0);
            CHECK(output[0] == 0xa5 &&
                  output[variant.expanded_name_length + 2] == 0x5a);
            if (variant.extension_offset != 0xffffffffUL) {
                WHDF_CatalogueV2ExtensionView extension;
                CHECK(whdf_catalogue_v2_extension(
                          catalogue, variant.extension_offset,
                          &extension) == WHDF_CAT_OK);
                CHECK(whdf_catalogue_v2_extension(
                          catalogue, variant.extension_offset + 2,
                          &extension) == WHDF_CAT_ARGUMENT);
                {
                    unsigned int fact_index;
                    for (fact_index = 0;
                         fact_index < extension.fact_count; ++fact_index) {
                        WHDF_CatalogueV2FactView fact;
                        CHECK(whdf_catalogue_v2_fact(
                                  catalogue, variant.extension_offset,
                                  fact_index, &fact) == WHDF_CAT_OK);
                    }
                }
            }
        }
    }
    CHECK(cursor.title_index == info.title_count);
    for (definition_index = 1;
         definition_index <= whdf_catalogue_v2_definition_count(catalogue);
         ++definition_index) {
        WHDF_CatalogueV2DefinitionView definition, found;
        CHECK(whdf_catalogue_v2_definition(
                  catalogue, definition_index, &definition) ==
              WHDF_CAT_OK);
        CHECK(whdf_catalogue_v2_find_definition(
                  catalogue, definition.field, definition.external_id,
                  &found) == WHDF_CAT_OK);
        CHECK(found.local_reference == definition.local_reference);
    }
    for (dictionary_index = 0;
         dictionary_index < whdf_catalogue_v2_dictionary_count(catalogue, 0);
         ++dictionary_index) {
        const unsigned char *bytes;
        unsigned int length;
        CHECK(whdf_catalogue_v2_dictionary(
                  catalogue, 0, dictionary_index, &bytes, &length) ==
              WHDF_CAT_OK);
        CHECK(bytes && length);
    }
    for (dictionary_index = 0;
         dictionary_index < whdf_catalogue_v2_dictionary_count(catalogue, 1);
         ++dictionary_index) {
        const unsigned char *bytes;
        unsigned int length;
        CHECK(whdf_catalogue_v2_dictionary(
                  catalogue, 1, dictionary_index, &bytes, &length) ==
              WHDF_CAT_OK);
        CHECK(bytes && length);
    }
    for (prefix_index = 0; prefix_index < info.prefix_count; ++prefix_index) {
        unsigned int key;
        unsigned long first, past;
        CHECK(whdf_catalogue_v2_prefix(
                  catalogue, prefix_index, &key, &first, &past) ==
              WHDF_CAT_OK);
        CHECK(first <= past);
    }
    for (exception_index = 0;
         exception_index < whdf_catalogue_v2_exception_count(catalogue);
         ++exception_index) {
        WHDF_CatalogueV2ExceptionView exception;
        CHECK(whdf_catalogue_v2_exception(
                  catalogue, exception_index, &exception) == WHDF_CAT_OK);
        CHECK(exception.title_index < info.title_count);
    }
    CHECK(whdf_catalogue_v2_title(catalogue, info.title_count, NULL) ==
          WHDF_CAT_ARGUMENT);
    CHECK(whdf_catalogue_v2_variant(catalogue, info.variant_count, NULL) ==
          WHDF_CAT_ARGUMENT);
    CHECK(whdf_catalogue_v2_definition(catalogue, 0, NULL) ==
          WHDF_CAT_ARGUMENT);
    whdf_catalogue_v2_close(&catalogue);
    return 0;
}

#if WHDF_MEMDEBUG
static int test_allocations(const char *path)
{
    unsigned int attempted = 0;
    WHDF_CatalogueV2 *catalogue = NULL;
    WHDF_CatalogueCode code;
    do {
        whdf_mem_fail_after(attempted, 0);
        code = whdf_catalogue_v2_open(path, &catalogue);
        whdf_mem_clear_failure();
        CHECK(code == WHDF_CAT_OK || code == WHDF_CAT_MEMORY);
        CHECK(code != WHDF_CAT_OK || catalogue != NULL);
        CHECK(code == WHDF_CAT_OK || catalogue == NULL);
        whdf_catalogue_v2_close(&catalogue);
        CHECK(whdf_mem_stats().live_blocks == 0);
        ++attempted;
    } while (code != WHDF_CAT_OK && attempted < 128);
    CHECK(code == WHDF_CAT_OK);
    whdf_mem_fail_after(0, 1);
    CHECK(whdf_catalogue_v2_open(path, &catalogue) == WHDF_CAT_MEMORY);
    whdf_mem_clear_failure();
    whdf_mem_set_budget(sizeof(WHDF_CatalogueV2Info));
    CHECK(whdf_catalogue_v2_open(path, &catalogue) == WHDF_CAT_MEMORY);
    whdf_mem_clear_budget();
    CHECK(catalogue == NULL);
    return 0;
}

static int test_max_block(const char *path, size_t observed_largest)
{
    WHDF_CatalogueV2 *catalogue = NULL;
    void *block = whdf_malloc(4096);
    CHECK(block != NULL);
    whdf_mem_set_max_block(observed_largest - 1);
    CHECK(whdf_catalogue_v2_open(path, &catalogue) == WHDF_CAT_MEMORY);
    CHECK(catalogue == NULL);
    whdf_mem_clear_max_block();
    whdf_mem_set_max_block(observed_largest);
    CHECK(whdf_catalogue_v2_open(path, &catalogue) == WHDF_CAT_OK);
    whdf_catalogue_v2_close(&catalogue);
    whdf_mem_clear_max_block();
    whdf_mem_set_max_block(observed_largest + 1);
    CHECK(whdf_catalogue_v2_open(path, &catalogue) == WHDF_CAT_OK);
    whdf_catalogue_v2_close(&catalogue);
    whdf_mem_clear_max_block();
    whdf_free(block);
    CHECK(whdf_mem_stats().live_blocks == 0);
    return 0;
}
#endif

int main(int argc, char **argv)
{
#if WHDF_PLATFORM_AMIGA
    const char *path = "RAM:catalogue-v2-reader-regression.cat";
#else
    const char *path = "build/catalogue-v2-reader-regression.cat";
#endif
    unsigned char image[272];
    unsigned char empty[212];
    unsigned int mutation, argument;
    make_image(image);
    CHECK(write_image(path, image, sizeof(image)));
    CHECK(whdf_catalogue_v2_verify(path) == WHDF_CAT_OK);
    for (mutation = MUT_NONE; mutation <= MUT_CRC_ONLY; ++mutation) {
        CHECK(open_expected(path, (Mutation)mutation) == 0);
        if (mutation == MUT_CRC_ONLY) {
            CHECK(whdf_catalogue_v2_verify(path) == WHDF_CAT_INTEGRITY);
            break;
        }
    }
    make_image(image);
    CHECK(write_image(path, image, sizeof(image)));
    make_empty_image(empty);
    {
        WHDF_CatalogueV2 *catalogue = NULL;
        WHDF_CatalogueV2Info info;
        CHECK(write_image(path, empty, sizeof(empty)));
        CHECK(whdf_catalogue_v2_open(path, &catalogue) == WHDF_CAT_OK);
        CHECK(whdf_catalogue_v2_verify(path) == WHDF_CAT_OK);
        CHECK(whdf_catalogue_v2_info(catalogue, &info) == WHDF_CAT_OK);
        CHECK(!info.title_count && !info.variant_count &&
              !info.archive_count && !info.prefix_count);
        whdf_catalogue_v2_close(&catalogue);
    }
    CHECK(write_image(path, image, sizeof(image)));
    CHECK(test_io(path) == 0);
    CHECK(test_control(path) == 0);
    CHECK(test_access(path) == 0);
#if WHDF_MEMDEBUG
    CHECK(test_allocations(path) == 0);
#endif
    CHECK(test_resident(path) == 0);
    for (argument = 1; argument < (unsigned int)argc; ++argument) {
        WHDF_CatalogueV2 *catalogue = NULL;
        WHDF_CatalogueV2Info info;
        CHECK(whdf_catalogue_v2_open(argv[argument], &catalogue) ==
              WHDF_CAT_OK);
        CHECK(whdf_catalogue_v2_info(catalogue, &info) == WHDF_CAT_OK);
        CHECK(info.total_size > 0 && info.stored_integrity != 0);
        whdf_catalogue_v2_close(&catalogue);
        CHECK(test_access(argv[argument]) == 0);
#if WHDF_MEMDEBUG
        if (strstr(argv[argument], "Games.v2.cat"))
            CHECK(test_max_block(argv[argument], 94242) == 0);
        else if (strstr(argv[argument], "Demos.v2.cat"))
            CHECK(test_max_block(argv[argument], 24332) == 0);
#endif
    }
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    CHECK(whdf_mem_stats().live_blocks == 0);
#endif
    remove(path);
    return 0;
}
