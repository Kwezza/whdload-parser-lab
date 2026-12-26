/*
 * Portable filename/definition contracts. No catalogue bytes or IDs are frozen
 * here. Definitions own their arena and tables. Parser results are borrowed
 * until the next parse or parser destruction; exact input is never rewritten.
 * Programmatic builders must validate before production use. The scanner also
 * blocks equal-rank ambiguity defensively instead of choosing CSV row order.
 */
#ifndef WHDF_PARSER_H
#define WHDF_PARSER_H
#include <stddef.h>
#include <stdio.h>
#define WHDF_NAME_CAP 1024
#define WHDF_TOKEN_CAP 64
#define WHDF_FACT_CAP 128
#define WHDF_DIAG_CAP 128
#define WHDF_PACK_COUNT 32
#define WHDF_ALL_PACKS 0xffffffffUL
typedef enum WHDF_Field
{
    WHDF_LANGUAGE,
    WHDF_CHIPSET,
    WHDF_PLATFORM,
    WHDF_MEDIA,
    WHDF_PERSON,
    WHDF_MODIFICATION,
    WHDF_VARIANT,
    WHDF_CPU,
    WHDF_MEMORY,
    WHDF_VIDEO,
    WHDF_DISKS,
    WHDF_DISPLAY,
    WHDF_AUDIO,
    WHDF_COMPILATION,
    WHDF_COVER,
    WHDF_CRACK,
    WHDF_DEMOGROUP,
    WHDF_PUBLISHER,
    WHDF_LAYOUT,
    WHDF_FORM,
    WHDF_MAGAZINE,
    WHDF_EDITION,
    WHDF_VERSION,
    WHDF_SPS,
    WHDF_FIELD_COUNT
} WHDF_Field;
typedef enum WHDF_Strength
{
    WHDF_UNKNOWN,
    WHDF_HINT,
    WHDF_REQUIRED
} WHDF_Strength;
typedef enum WHDF_TokenState
{
    WHDF_AVAILABLE,
    WHDF_TITLE,
    WHDF_CONSUMED,
    WHDF_RECOGNISED,
    WHDF_IGNORED,
    WHDF_UNRESOLVED,
    WHDF_BLOCKED,
    WHDF_EMPTY,
    WHDF_CONFLICT
} WHDF_TokenState;
typedef enum WHDF_ParseCode
{
    WHDF_PARSE_OK,
    WHDF_PARSE_ARGUMENT,
    WHDF_PARSE_LIMIT,
    WHDF_PARSE_MEMORY,
    WHDF_PARSE_DEFINITION,
    WHDF_PARSE_MALFORMED,
    WHDF_PARSE_AMBIGUITY,
    WHDF_PARSE_CONFLICT,
    WHDF_PARSE_OVERRIDE_STALE,
    WHDF_PARSE_IGNORE_REDUNDANT,
    WHDF_PARSE_CANCELLED
} WHDF_ParseCode;
typedef struct WHDF_ParseError
{
    WHDF_ParseCode code;
    unsigned long line;
    char file[192], message[192];
} WHDF_ParseError;
typedef struct WHDF_Token
{
    unsigned short offset, length, anchor, span, fact;
    WHDF_TokenState state;
    unsigned long rule;
    const char *reason; /* Borrowed definition text for ignored anchors. */
} WHDF_Token;
typedef struct WHDF_Fact
{
    WHDF_Field field;
    unsigned short id, qualifier, first, last, occurrences;
    unsigned long number, rule;
    WHDF_Strength strength;
    int conflict;
} WHDF_Fact;
typedef struct WHDF_ParseDiagnostic
{
    WHDF_ParseCode code;
    unsigned short first, last;
    unsigned long rule;
} WHDF_ParseDiagnostic;
typedef struct WHDF_ParseResult
{
    unsigned int pack;
    char archive[WHDF_NAME_CAP], key[WHDF_NAME_CAP], version[64];
    WHDF_Token tokens[WHDF_TOKEN_CAP];
    WHDF_Fact facts[WHDF_FACT_CAP];
    WHDF_ParseDiagnostic diagnostics[WHDF_DIAG_CAP];
    unsigned int token_count, fact_count, diagnostic_count;
    unsigned int unresolved, ignored;
    unsigned short language_mask, platform_source, platform_resolved;
    unsigned long override_rule;
    int review;
} WHDF_ParseResult;
typedef struct WHDF_ParserLimits
{
    unsigned int name_bytes, token_bytes, tokens, facts;
} WHDF_ParserLimits;
typedef struct WHDF_Definitions WHDF_Definitions;
typedef struct WHDF_Parser WHDF_Parser;

const char *whdf_pack_name(unsigned int pack);
unsigned int whdf_pack_id(const char *name);
const char *whdf_field_name(WHDF_Field field);
WHDF_Field whdf_field_id(const char *name);
const char *whdf_defs_pack_name(const WHDF_Definitions *defs, unsigned int pack);
unsigned int whdf_defs_pack_id(const WHDF_Definitions *defs, const char *name);
int whdf_defs_register_pack(WHDF_Definitions *defs, unsigned int id, const char *name,
                            unsigned long fields, unsigned int title_components);
WHDF_Definitions *whdf_defs_create(void);
void whdf_defs_destroy(WHDF_Definitions *defs);
typedef struct WHDF_ParseControl
{
    void *context;
    int (*cancelled)(void *context);
    void (*advance)(void *context, const char *file, unsigned long line);
} WHDF_ParseControl;
int whdf_defs_load_controlled(const char *directory, WHDF_Definitions **out,
                              const WHDF_ParseControl *control, WHDF_ParseError *error);
int whdf_defs_load(const char *directory, WHDF_Definitions **out, WHDF_ParseError *error);
int whdf_defs_validate(WHDF_Definitions *defs, WHDF_ParseError *error);
/* Builder strings are copied. Stable positive IDs are table-local and <=65535. */
int whdf_defs_value(WHDF_Definitions *d, WHDF_Field field, unsigned int id, const char *token,
                    const char *description, unsigned long number, unsigned int qualifier,
                    WHDF_Strength strength);
int whdf_defs_platform(WHDF_Definitions *d, unsigned int id, const char *token,
                       const char *description, const char *base, int arcade);
int whdf_defs_rule(WHDF_Definitions *d, unsigned long id, unsigned long packs,
                   unsigned int priority, WHDF_Field field, unsigned int value,
                   unsigned int qualifier, const char *token);
int whdf_defs_ignore(WHDF_Definitions *d, unsigned int pack, const char *token, const char *reason);
int whdf_defs_override(WHDF_Definitions *d, unsigned int pack, const char *key, unsigned int from,
                       unsigned int to, const char *archive, const char *reason,
                       const char *source);
int whdf_defs_pack(WHDF_Definitions *d, unsigned int pack, unsigned long fields,
                   unsigned int title_components);
const char *whdf_defs_text(const WHDF_Definitions *d, WHDF_Field field, unsigned int id);
const char *whdf_defs_base(const WHDF_Definitions *d, unsigned int platform);
int whdf_defs_arcade(const WHDF_Definitions *d, unsigned int platform);
unsigned long whdf_defs_review_count(const WHDF_Definitions *d);

WHDF_Parser *whdf_parser_create(const WHDF_Definitions *defs, const WHDF_ParserLimits *limits);
void whdf_parser_destroy(WHDF_Parser *parser);
/* Optional copied cancellation hook; contexts outlive parser use. */
int whdf_parser_control(WHDF_Parser *parser, const WHDF_ParseControl *control);
/* Output is NULL on failure: no partially classified record escapes. */
int whdf_parse(WHDF_Parser *parser, unsigned int pack, const char *archive,
               const WHDF_ParseResult **out, WHDF_ParseError *error);
unsigned int whdf_parse_value(const WHDF_ParseResult *result, WHDF_Field field);
/* Pure, bounded display formatter. It never changes the grouping key. */
int whdf_display_title(const WHDF_Definitions *defs, const char *key, char *out, size_t capacity);

typedef struct WHDF_Hardware
{
    unsigned long cpu, chip_kib, fast_kib, total_kib, chipsets;
} WHDF_Hardware;
/* Typed requirement check only, not ranking. Platform tags impose no limits. */
unsigned int whdf_parser_incompatible(const WHDF_ParseResult *result,
                                      const WHDF_Hardware *hardware);

typedef struct WHDF_Audit WHDF_Audit;
WHDF_Audit *whdf_audit_create(unsigned int pack, const char *revision, unsigned long max_archives,
                              unsigned int max_keys);
void whdf_audit_destroy(WHDF_Audit *audit);
/* Archive ordinals are stable and zero-based. Repeated passes are idempotent. */
int whdf_audit_record(WHDF_Audit *audit, unsigned long ordinal, const WHDF_ParseResult *result);
unsigned long whdf_audit_occurrences(const WHDF_Audit *audit, WHDF_TokenState state);
unsigned long whdf_audit_archives(const WHDF_Audit *audit);
unsigned int whdf_audit_keys(const WHDF_Audit *audit);
int whdf_audit_write(const WHDF_Audit *audit, FILE *out);
/* Optional usage tracking; bind before recording. Definitions outlive audit. */
int whdf_audit_bind_definitions(WHDF_Audit *audit, const WHDF_Definitions *defs);
int whdf_audit_write_rules(const WHDF_Audit *audit, FILE *out);
int whdf_audit_write_controlled(const WHDF_Audit *audit, FILE *out,
                                const WHDF_ParseControl *control);
int whdf_audit_write_rules_controlled(const WHDF_Audit *audit, FILE *out,
                                      const WHDF_ParseControl *control);
#endif
