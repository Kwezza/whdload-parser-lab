/* Private compiled definition storage. Offsets survive arena reallocations. */
#ifndef WHDF_PARSER_INTERNAL_H
#define WHDF_PARSER_INTERNAL_H
#include "memory.h"
#include "parser.h"
#define WHDF_NO_OFFSET ((size_t)-1)
typedef struct WHDF_Origin
{
    size_t file;
    unsigned long line;
} WHDF_Origin;
typedef struct WHDF_Value
{
    WHDF_Origin origin;
    WHDF_Field field;
    unsigned short id, qualifier;
    unsigned long number;
    WHDF_Strength strength;
    size_t token, description, extra;
} WHDF_Value;
typedef struct WHDF_Rule
{
    WHDF_Origin origin;
    unsigned long id, packs;
    unsigned short priority, value, qualifier, words;
    WHDF_Field field;
    size_t token;
    int next;
} WHDF_Rule;
typedef struct WHDF_Ignore
{
    WHDF_Origin origin;
    unsigned int pack, words;
    size_t token, reason;
} WHDF_Ignore;
typedef struct WHDF_Override
{
    WHDF_Origin origin;
    unsigned int pack, from, to;
    size_t key, archive, reason, source;
} WHDF_Override;
typedef struct WHDF_Title
{
    WHDF_Origin origin;
    size_t key, title;
} WHDF_Title;
struct WHDF_Definitions
{
    WHDF_Origin origin;
    WHDF_ParseControl control;
    char *arena;
    size_t used, arena_capacity;
    WHDF_Value *values;
    size_t value_count, value_capacity;
    WHDF_Rule *rules;
    size_t rule_count, rule_capacity;
    WHDF_Ignore *ignores;
    size_t ignore_count, ignore_capacity;
    WHDF_Override *overrides;
    size_t override_count, override_capacity;
    WHDF_Title *titles;
    size_t title_count, title_capacity;
    size_t pack_names[WHDF_PACK_COUNT];
    unsigned long fields[WHDF_PACK_COUNT];
    unsigned int title_components[WHDF_PACK_COUNT];
    unsigned int max_words;
    unsigned long review_count;
    int buckets[256];
    int memory_failure;
};
int whdf_ascii(int c);
int whdf_equal(const char *a, const char *b);
int whdf_span_equal(const char *a, size_t n, const char *b);
int whdf_error(WHDF_ParseError *e, WHDF_ParseCode code, const char *file, unsigned long line,
               const char *message);
int whdf_reserve(void **data, size_t *capacity, size_t need, size_t element, size_t limit);
size_t whdf_store(WHDF_Definitions *d, const char *text);
const WHDF_Value *whdf_value(const WHDF_Definitions *d, WHDF_Field field, unsigned int id);
unsigned int whdf_words(const char *text);
#endif
