/*
 * Versioned catalogue writer and resident-reader boundary. Every on-disk value
 * is explicitly encoded; native structures in this header are API state only.
 * Reader strings and records are borrowed from an open resident catalogue.
 */
#ifndef WHDF_CATALOGUE_H
#define WHDF_CATALOGUE_H
#include <stddef.h>
#include <stdio.h>
#include "job.h"

#define WHDF_CAT_MAGIC "WHDFCAT\0"
#define WHDF_CAT_VERSION 1u
#define WHDF_CAT_HEADER_SIZE 128u
#define WHDF_CAT_SECTION_COUNT 8u
#define WHDF_CAT_ARCHIVE_HEADER 14u
#define WHDF_CAT_VARIANT_STRIDE 12u
#define WHDF_CAT_TITLE_HEADER 8u
#define WHDF_CAT_MISSING16 0xffffu

typedef enum WHDF_CatalogueSection {
    WHDF_SECTION_PREFIX = 0,
    WHDF_SECTION_TITLES,
    WHDF_SECTION_ALIASES,
    WHDF_SECTION_VARIANTS,
    WHDF_SECTION_ARCHIVES,
    WHDF_SECTION_DEFINITIONS,
    WHDF_SECTION_DICTIONARIES,
    WHDF_SECTION_EXTENSIONS
} WHDF_CatalogueSection;

typedef enum WHDF_CatalogueCode {
    WHDF_CAT_OK = 0,
    WHDF_CAT_ARGUMENT,
    WHDF_CAT_IO,
    WHDF_CAT_MEMORY,
    WHDF_CAT_FORMAT,
    WHDF_CAT_UNSUPPORTED,
    WHDF_CAT_INTEGRITY,
    WHDF_CAT_CANCELLED
} WHDF_CatalogueCode;

typedef struct WHDF_Catalogue WHDF_Catalogue;
typedef struct WHDF_CatalogueSectionView {
    const unsigned char *data;
    unsigned long size;
} WHDF_CatalogueSectionView;

typedef struct WHDF_TitleView {
    const unsigned char *key;
    unsigned long key_length, variant_index, variant_count;
} WHDF_TitleView;

typedef struct WHDF_VariantView {
    unsigned long archive_offset, version_index, extension_index;
    unsigned int language_mask, hardware_flags;
} WHDF_VariantView;

typedef struct WHDF_ArchiveView {
    unsigned long size, crc32, expanded_length;
    const unsigned char *encoded;
    unsigned int encoded_length, crc_present, crc_valid, title_stripped;
} WHDF_ArchiveView;

typedef struct WHDF_AliasView {
    const unsigned char *text;
    unsigned long title_index;
    unsigned int length;
} WHDF_AliasView;

typedef struct WHDF_FactView {
    unsigned int field, id, qualifier, strength, conflict, occurrences;
    unsigned long number;
} WHDF_FactView;

typedef struct WHDF_DefinitionView {
    const unsigned char *description, *base;
    unsigned int description_length, base_length, arcade;
} WHDF_DefinitionView;

typedef struct WHDF_CatalogueControl {
    void *context;
    int (*cancelled)(void *context);
} WHDF_CatalogueControl;

typedef struct WHDF_CatalogueInfo {
    unsigned long pack_id, total_size, release_id, source_id;
    unsigned long definition_id, build_id, title_count, variant_count;
    unsigned long archive_count, prefix_count;
    unsigned long integrity;
} WHDF_CatalogueInfo;

typedef struct WHDF_CatalogueV2 WHDF_CatalogueV2;

typedef struct WHDF_CatalogueV2Info {
    unsigned int format_version, search_rules_version;
    unsigned int header_size, directory_entries;
    unsigned long pack_id, total_size, release_id, source_id;
    unsigned long definition_id, build_id, title_count, variant_count;
    unsigned long archive_count, prefix_count, stored_integrity;
    unsigned int integrity_checked;
} WHDF_CatalogueV2Info;

typedef struct WHDF_CatalogueV2TitleView {
    const unsigned char *raw, *display_payload;
    unsigned long title_index, first_variant, variant_count, byte_offset;
    unsigned int raw_length, display_kind, display_payload_length;
    unsigned int display_length;
} WHDF_CatalogueV2TitleView;

typedef struct WHDF_CatalogueV2VariantView {
    unsigned long archive_offset, extension_offset;
    unsigned int language_mask, version_index, crc_present, crc_valid;
    unsigned int title_stripped, flags, expanded_name_length;
    unsigned long size, crc32;
} WHDF_CatalogueV2VariantView;

typedef struct WHDF_CatalogueV2DefinitionView {
    const unsigned char *description, *base;
    unsigned int local_reference, external_id, field, arcade;
    unsigned int description_length, base_length;
} WHDF_CatalogueV2DefinitionView;

typedef struct WHDF_CatalogueV2FactView {
    unsigned int field, local_definition, qualifier, strength, conflict;
    unsigned int occurrences;
    unsigned long number;
} WHDF_CatalogueV2FactView;

typedef struct WHDF_CatalogueV2ExtensionView {
    unsigned long byte_offset;
    unsigned int source_platform, resolved_platform, fact_count;
} WHDF_CatalogueV2ExtensionView;

typedef struct WHDF_CatalogueV2ExceptionView {
    unsigned long title_index;
    unsigned int kind, prefix;
} WHDF_CatalogueV2ExceptionView;

typedef struct WHDF_CatalogueV2Cursor {
    unsigned long title_index, byte_offset;
} WHDF_CatalogueV2Cursor;

typedef struct WHDF_CatalogueBuildOptions {
    const char *definitions_directory;
    const char *dat_path;
    const char *pack;
    const char *output_path;
    size_t workspace_limit;
} WHDF_CatalogueBuildOptions;

typedef struct WHDF_CatalogueV2Stats {
    unsigned long extension_inputs, extension_unique;
    unsigned long hash_probes, payload_comparisons, payload_bytes;
    unsigned long payload_reads, payload_seeks, workspace_limit;
    unsigned long prior_pair_checks;
} WHDF_CatalogueV2Stats;

/* Build, fully verify and atomically install a sibling candidate with backup. */
WHDF_CatalogueCode whdf_catalogue_build(const WHDF_CatalogueBuildOptions *options);
WHDF_CatalogueCode whdf_catalogue_build_v2(const WHDF_CatalogueBuildOptions *options);
WHDF_CatalogueCode whdf_catalogue_build_v2_controlled(
    const WHDF_CatalogueBuildOptions *options,
    const WHDF_CatalogueControl *control);
WHDF_CatalogueCode whdf_catalogue_v2_verify(const char *path);
WHDF_CatalogueCode whdf_catalogue_v2_verify_controlled(
    const char *path, const WHDF_CatalogueControl *control,
    size_t workspace_limit);
void whdf_catalogue_v2_writer_stats(WHDF_CatalogueV2Stats *out);
void whdf_catalogue_v2_verifier_stats(WHDF_CatalogueV2Stats *out);
#if WHDF_MEMDEBUG
void whdf_catalogue_v2_force_writer_hash_collision(int enabled);
void whdf_catalogue_v2_force_verifier_hash_collision(int enabled);
#endif
WHDF_Result whdf_catalogue_build_begin(const WHDF_CatalogueBuildOptions *options,
                                       const WHDF_Observer *observer,
                                       WHDF_Job **job);

/* Ordinary open performs structural validation but does not recompute integrity. */
WHDF_CatalogueCode whdf_catalogue_open(const char *path, WHDF_Catalogue **out);
WHDF_CatalogueCode whdf_catalogue_open_controlled(
    const char *path, const WHDF_CatalogueControl *control,
    WHDF_Catalogue **out);
WHDF_CatalogueCode whdf_catalogue_verify(const char *path);
WHDF_CatalogueCode whdf_catalogue_verify_controlled(
    const char *path, const WHDF_CatalogueControl *control);
void whdf_catalogue_close(WHDF_Catalogue **catalogue);
WHDF_CatalogueCode whdf_catalogue_info(const WHDF_Catalogue *catalogue,
                                       WHDF_CatalogueInfo *out);

/*
 * Open a resident, structurally validated v2 catalogue. The stored image
 * integrity value is metadata; ordinary open deliberately does not check it.
 * Section bytes remain owned by the opaque catalogue until close.
 */
WHDF_CatalogueCode whdf_catalogue_v2_open(
    const char *path, WHDF_CatalogueV2 **out);
WHDF_CatalogueCode whdf_catalogue_v2_open_controlled(
    const char *path, const WHDF_CatalogueControl *control,
    WHDF_CatalogueV2 **out);
void whdf_catalogue_v2_close(WHDF_CatalogueV2 **catalogue);
WHDF_CatalogueCode whdf_catalogue_v2_info(
    const WHDF_CatalogueV2 *catalogue, WHDF_CatalogueV2Info *out);

unsigned long whdf_catalogue_v2_title_count(
    const WHDF_CatalogueV2 *catalogue);
WHDF_CatalogueCode whdf_catalogue_v2_title(
    const WHDF_CatalogueV2 *catalogue, unsigned long index,
    WHDF_CatalogueV2TitleView *out);
WHDF_CatalogueCode whdf_catalogue_v2_title_next(
    const WHDF_CatalogueV2 *catalogue, WHDF_CatalogueV2Cursor *cursor,
    WHDF_CatalogueV2TitleView *out);
WHDF_CatalogueCode whdf_catalogue_v2_display(
    const WHDF_CatalogueV2 *catalogue, unsigned long index,
    unsigned char *output, size_t capacity, size_t *written);
WHDF_CatalogueCode whdf_catalogue_v2_variant(
    const WHDF_CatalogueV2 *catalogue, unsigned long index,
    WHDF_CatalogueV2VariantView *out);
WHDF_CatalogueCode whdf_catalogue_v2_archive_name(
    const WHDF_CatalogueV2 *catalogue, unsigned long title_index,
    unsigned long variant_index, unsigned char *output,
    size_t capacity, size_t *written);
unsigned long whdf_catalogue_v2_definition_count(
    const WHDF_CatalogueV2 *catalogue);
WHDF_CatalogueCode whdf_catalogue_v2_definition(
    const WHDF_CatalogueV2 *catalogue, unsigned int local_reference,
    WHDF_CatalogueV2DefinitionView *out);
WHDF_CatalogueCode whdf_catalogue_v2_find_definition(
    const WHDF_CatalogueV2 *catalogue, unsigned int field,
    unsigned int external_id, WHDF_CatalogueV2DefinitionView *out);
WHDF_CatalogueCode whdf_catalogue_v2_extension(
    const WHDF_CatalogueV2 *catalogue, unsigned long byte_offset,
    WHDF_CatalogueV2ExtensionView *out);
WHDF_CatalogueCode whdf_catalogue_v2_fact(
    const WHDF_CatalogueV2 *catalogue, unsigned long byte_offset,
    unsigned int fact_index, WHDF_CatalogueV2FactView *out);
unsigned long whdf_catalogue_v2_dictionary_count(
    const WHDF_CatalogueV2 *catalogue, int versions);
WHDF_CatalogueCode whdf_catalogue_v2_dictionary(
    const WHDF_CatalogueV2 *catalogue, int versions, unsigned int index,
    const unsigned char **bytes, unsigned int *length);
WHDF_CatalogueCode whdf_catalogue_v2_prefix(
    const WHDF_CatalogueV2 *catalogue, unsigned long index,
    unsigned int *key, unsigned long *first_byte,
    unsigned long *past_byte);
unsigned long whdf_catalogue_v2_exception_count(
    const WHDF_CatalogueV2 *catalogue);
WHDF_CatalogueCode whdf_catalogue_v2_exception(
    const WHDF_CatalogueV2 *catalogue, unsigned long index,
    WHDF_CatalogueV2ExceptionView *out);

/* All iteration is bounded, resident-only and allocation-free. */
unsigned long whdf_catalogue_prefix_count(const WHDF_Catalogue *catalogue);
WHDF_CatalogueCode whdf_catalogue_prefix(const WHDF_Catalogue *catalogue,
                                         unsigned long index,
                                         unsigned int *key,
                                         unsigned long *first_title,
                                         unsigned long *title_count);
unsigned long whdf_catalogue_title_count(const WHDF_Catalogue *catalogue);
WHDF_CatalogueCode whdf_catalogue_title(const WHDF_Catalogue *catalogue,
                                       unsigned long index,
                                       WHDF_TitleView *out);
unsigned long whdf_catalogue_alias_count(const WHDF_Catalogue *catalogue);
WHDF_CatalogueCode whdf_catalogue_alias(const WHDF_Catalogue *catalogue,
                                        unsigned long index,
                                        WHDF_AliasView *out);
WHDF_CatalogueCode whdf_catalogue_display_title(
    const WHDF_Catalogue *catalogue, unsigned long index,
    const unsigned char **text, unsigned int *length);
unsigned long whdf_catalogue_variant_count(const WHDF_Catalogue *catalogue);
WHDF_CatalogueCode whdf_catalogue_variant(const WHDF_Catalogue *catalogue,
                                         unsigned long index,
                                         WHDF_VariantView *out);
WHDF_CatalogueCode whdf_catalogue_archive(const WHDF_Catalogue *catalogue,
                                         unsigned long variant_index,
                                         WHDF_ArchiveView *out);
WHDF_CatalogueCode whdf_catalogue_platforms(const WHDF_Catalogue *catalogue,
                                            unsigned long variant_index,
                                            unsigned int *source,
                                            unsigned int *resolved);
unsigned long whdf_catalogue_fact_count(const WHDF_Catalogue *catalogue,
                                        unsigned long variant_index);
WHDF_CatalogueCode whdf_catalogue_fact(const WHDF_Catalogue *catalogue,
                                       unsigned long variant_index,
                                       unsigned long fact_index,
                                       WHDF_FactView *out);
WHDF_CatalogueCode whdf_catalogue_definition(
    const WHDF_Catalogue *catalogue, unsigned int field, unsigned int id,
    WHDF_DefinitionView *out);

/*
 * Recover an exact XML-decoded archive name. The caller owns output. Success
 * returns bytes written excluding the terminator. No I/O or allocation occurs.
 */
int whdf_catalogue_archive_name(const WHDF_Catalogue *catalogue,
                                unsigned long variant_index,
                                unsigned char *output, size_t capacity,
                                size_t *written);

/* Internal format helpers remain public to let tests avoid native packed structs. */
unsigned int whdf_be16(const unsigned char *bytes);
unsigned long whdf_be32(const unsigned char *bytes);
void whdf_put_be16(unsigned char *bytes, unsigned int value);
void whdf_put_be32(unsigned char *bytes, unsigned long value);
unsigned long whdf_catalogue_crc32(const unsigned char *bytes, size_t length);

#endif
