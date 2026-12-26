/* Appendix A regressions with independent expected facts and original spans.
 * Tests operate on editable production definitions and small synthetic tables;
 * no catalogue encoder/decoder is linked. Outputs are checked before hashes. */
#include "csv.h"
#include "dat.h"
#include "job.h"
#include "memory.h"
#include "parser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static unsigned long checks, failures;
static WHDF_Definitions *defs;
static WHDF_Parser *parser;
static WHDF_ParseResult *saved;
static const char *directory, *fixtures, *scratch;
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        checks++;                                                                                  \
        if (!(x))                                                                                  \
        {                                                                                          \
            failures++;                                                                            \
            fprintf(stderr, "FAIL %lu: %s\n", (unsigned long)__LINE__, #x);                        \
        }                                                                                          \
    } while (0)
static const WHDF_ParseResult *parse(const char *name, unsigned int pack)
{
    const WHDF_ParseResult *r;
    WHDF_ParseError e;
    if (!whdf_parse(parser, pack, name, &r, &e))
    {
        fprintf(stderr, "parse failed: %s: %s\n", name, e.message);
        exit(20);
    }
    return r;
}
static const WHDF_Fact *find(const WHDF_ParseResult *r, WHDF_Field f, unsigned int id)
{
    unsigned int i;
    for (i = 0; i < r->fact_count; i++)
        if (r->facts[i].field == f && r->facts[i].id == id)
            return &r->facts[i];
    return NULL;
}
static unsigned int count(const WHDF_ParseResult *r, WHDF_Field f)
{
    unsigned int i, n = 0;
    for (i = 0; i < r->fact_count; i++)
        if (r->facts[i].field == f)
            n++;
    return n;
}
static int has_diag(const WHDF_ParseResult *r, WHDF_ParseCode code)
{
    unsigned int i;
    for (i = 0; i < r->diagnostic_count; i++)
        if (r->diagnostics[i].code == code)
            return 1;
    return 0;
}
static WHDF_Definitions *small(void)
{
    WHDF_Definitions *d = whdf_defs_create();
    CHECK(d != NULL);
    if (!d)
        exit(20);
    CHECK(whdf_defs_value(d, WHDF_PERSON, 1, "One", "One", 0, 0, WHDF_UNKNOWN));
    CHECK(whdf_defs_value(d, WHDF_VARIANT, 300, "Long", "Long", 0, 0, WHDF_UNKNOWN));
    return d;
}
static void t01(void)
{
    const WHDF_ParseResult *r = parse("Acid_v1.0_AGA.lha", 1);
    CHECK(!strcmp(r->key, "Acid"));
    CHECK(!strcmp(r->version, "v1.0"));
    CHECK(whdf_parse_value(r, WHDF_CHIPSET) == 3);
    CHECK(count(r, WHDF_PERSON) == 0);
}
static void t02(void)
{
    const char *names[] = {"Lemon", "Ross", "Nomad", "MadElks", "Earok"};
    unsigned int i;
    char name[80];
    for (i = 0; i < 5; i++)
    {
        strcpy(name, names[i]);
        strcat(name, "_v1.0.lha");
        CHECK(count(parse(name, 1), WHDF_PERSON) == 0);
    }
}
static void t03(void)
{
    const WHDF_ParseResult *r = parse("Game_v1.0_Acid.lha", 1);
    CHECK(count(r, WHDF_PERSON) == 1);
    CHECK(find(r, WHDF_PERSON, 5) != NULL);
}
static void t04(void)
{
    const WHDF_ParseResult *r = parse("Acid_v1.0_Acid.lha", 1);
    CHECK(!strcmp(r->key, "Acid"));
    CHECK(find(r, WHDF_PERSON, 5)->first == 2);
}
static void t05(void)
{
    const WHDF_ParseResult *r = parse("Game_v1.0_Hack_by_Earok.lha", 1);
    CHECK(count(r, WHDF_PERSON) == 1);
    CHECK(find(r, WHDF_PERSON, 12)->qualifier == 2);
    CHECK(r->tokens[2].span == 3 && r->tokens[4].anchor == 2);
}
static void t06(void)
{
    const WHDF_ParseResult *r = parse("Game_German_fix_by_Earok_v1.0.lha", 1);
    CHECK(find(r, WHDF_PERSON, 12)->qualifier == 1);
    CHECK(r->language_mask == 0);
    CHECK(!strcmp(r->version, "v1.0"));
}
static void t07(void)
{
    const WHDF_ParseResult *r = parse("Game_v1.0_De_German_fix_by_Viddi.lha", 1);
    CHECK(r->language_mask == (1U << 6));
    CHECK(find(r, WHDF_PERSON, 2)->qualifier == 1);
    r = parse("Game_v1.0_1MBChip.lha", 1);
    CHECK(find(r, WHDF_MEMORY, 6)->qualifier == 1);
    r = parse("Game_v1.0_Fast.lha", 1);
    CHECK(find(r, WHDF_MEMORY, 2)->qualifier == 2);
}
static void t08(void)
{
    const WHDF_ParseResult *r = parse("Game_v1.0_Kernal_Version.lha", 1);
    CHECK(count(r, WHDF_PERSON) == 0);
    CHECK(find(r, WHDF_VARIANT, 13) != NULL);
}
static void t09(void)
{
    const WHDF_ParseResult *r = parse("Game_v1.0_Ross_Lemon.lha", 1);
    CHECK(count(r, WHDF_PERSON) == 2);
    CHECK(find(r, WHDF_PERSON, 1) && find(r, WHDF_PERSON, 3));
}
static void t10(void)
{
    const WHDF_ParseResult *r = parse("Game_v1.0_UnknownThing.lha", 1);
    CHECK(r->unresolved == 1);
    CHECK(r->tokens[2].state == WHDF_UNRESOLVED);
    CHECK(r->tokens[2].length == 12);
    CHECK(!memcmp(r->archive + r->tokens[2].offset, "UnknownThing", 12));
}
static void t11(void)
{
    const WHDF_ParseResult *r = parse("Acid.lha", 1);
    CHECK(!strcmp(r->key, "Acid"));
    CHECK(r->token_count == 1 && r->fact_count == 0);
}
static void t12(void)
{
    const WHDF_ParseResult *r = parse("Elvira_v1.3_De_German_fix_by_Torti-the-Smurf_AGA.lha", 1);
    const WHDF_Fact *f = find(r, WHDF_PERSON, 8);
    CHECK(f && f->rule == 8 && f->first == 3 && f->last == 6 && f->qualifier == 1);
    CHECK(r->tokens[7].state == WHDF_RECOGNISED);
    CHECK(r->language_mask == (1U << 6));
}
static void t13(void)
{
    const WHDF_ParseResult *r = parse("Example_v1.0_German_Ross_fix_by_Earok.lha", 1);
    CHECK(count(r, WHDF_PERSON) == 2);
    CHECK(find(r, WHDF_PERSON, 12)->qualifier == 0);
    CHECK(r->tokens[2].state == WHDF_UNRESOLVED && r->tokens[4].state == WHDF_UNRESOLVED);
}
static void t14(void)
{
    const WHDF_ParseResult *r = parse("Game_AGA_De.lha", 1);
    *saved = *r;
    r = parse("Game_De_AGA.lha", 1);
    CHECK(r->language_mask == saved->language_mask);
    CHECK(whdf_parse_value(r, WHDF_CHIPSET) == whdf_parse_value(saved, WHDF_CHIPSET));
}
static void t15(void)
{
    const WHDF_ParseResult *r = parse("Game_Hack_by_Earok_German_fix_by_Viddi.lha", 1);
    CHECK(count(r, WHDF_PERSON) == 2);
    CHECK(find(r, WHDF_PERSON, 12)->qualifier == 2);
    CHECK(find(r, WHDF_PERSON, 2)->qualifier == 1);
}
static void t16(void)
{
    const WHDF_ParseResult *r = parse("Game_Ross_Ross_AcidRain.lha", 1);
    CHECK(count(r, WHDF_PERSON) == 1);
    CHECK(find(r, WHDF_PERSON, 1)->occurrences == 2);
    CHECK(r->tokens[1].fact == r->tokens[2].fact);
    CHECK(r->tokens[3].state == WHDF_UNRESOLVED);
}
static void t17(void)
{
    const WHDF_ParseResult *r = parse("Game_German__fix_by_Earok.lha", 1);
    CHECK(r->tokens[2].state == WHDF_EMPTY);
    CHECK(find(r, WHDF_PERSON, 12)->qualifier == 0);
    CHECK(has_diag(r, WHDF_PARSE_MALFORMED));
}
static void t18(void)
{
    const WHDF_ParseResult *r = (const WHDF_ParseResult *)saved;
    WHDF_ParseError e;
    CHECK(!whdf_parse(parser, 1, "_v1.0_AGA.lha", &r, &e));
    CHECK(r == NULL && e.code == WHDF_PARSE_MALFORMED);
}
static void t19(void)
{
    WHDF_Definitions *d = small();
    WHDF_Parser *p;
    const WHDF_ParseResult *r;
    WHDF_ParseError e;
    CHECK(whdf_defs_rule(d, 1, 1, 1, WHDF_PERSON, 1, 0, "A_B"));
    CHECK(whdf_defs_rule(d, 2, 1, 100, WHDF_VARIANT, 300, 0, "A_B_C"));
    CHECK(whdf_defs_validate(d, &e));
    p = whdf_parser_create(d, NULL);
    CHECK(p != NULL);
    CHECK(whdf_parse(p, 1, "Game_A_B_C.lha", &r, &e));
    CHECK(count(r, WHDF_PERSON) == 0 && find(r, WHDF_VARIANT, 300));
    CHECK(r->tokens[1].span == 3);
    whdf_parser_destroy(p);
    whdf_defs_destroy(d);
}
static void t20(void)
{
    WHDF_Definitions *d = small();
    WHDF_Parser *p;
    const WHDF_ParseResult *r;
    WHDF_ParseError e;
    CHECK(whdf_defs_rule(d, 1, 1, 10, WHDF_PERSON, 1, 0, "A_B_C"));
    CHECK(whdf_defs_rule(d, 2, 1, 10, WHDF_VARIANT, 300, 0, "A_B_C"));
    CHECK(whdf_defs_rule(d, 3, 1, 20, WHDF_PERSON, 1, 0, "B_C"));
    CHECK(whdf_defs_ignore(d, 1, "A_B_C", "must not hide ambiguity"));
    CHECK(!whdf_defs_validate(
        d, &e)); /* Deliberately bypass builder validation to exercise runtime defence. */
    p = whdf_parser_create(d, NULL);
    CHECK(p != NULL);
    CHECK(whdf_parse(p, 1, "Game_A_B_C.lha", &r, &e));
    CHECK(r->tokens[1].state == WHDF_BLOCKED && r->tokens[3].state == WHDF_BLOCKED);
    CHECK(r->fact_count == 0 && r->ignored == 0 && has_diag(r, WHDF_PARSE_AMBIGUITY));
    whdf_parser_destroy(p);
    whdf_defs_destroy(d);
}
static void t21(void)
{
    const char *name = "Game_hAcK_By_EAROK.lha";
    const WHDF_ParseResult *r = parse(name, 1);
    CHECK(find(r, WHDF_PERSON, 12)->qualifier == 2);
    CHECK(!strcmp(r->archive, name));
}
static void t22(void)
{
    WHDF_ParserLimits l;
    WHDF_Parser *p;
    const WHDF_ParseResult *r;
    WHDF_ParseError e;
    char token[40];
    l.name_bytes = 32;
    l.token_bytes = 24;
    l.tokens = 3;
    l.facts = 2;
    p = whdf_parser_create(defs, &l);
    CHECK(p != NULL);
    CHECK(whdf_parse(p, 1, "Game_AGA_De.lha", &r, &e));
    CHECK(!whdf_parse(p, 1, "Game_AGA_De_Ross.lha", &r, &e) && r == NULL);
    memset(token, 'X', 24);
    strcpy(token + 24, ".lha");
    CHECK(whdf_parse(p, 1, token, &r, &e));
    token[24] = 'X';
    strcpy(token + 25, ".lha");
    CHECK(!whdf_parse(p, 1, token, &r, &e) && r == NULL);
    whdf_parser_destroy(p);
}
static void t23(void)
{
    const WHDF_ParseResult *r = parse("Lotus_v1.1_CD32.lha", 1);
    CHECK(r->platform_source == 3 && r->platform_resolved == 3);
    CHECK(count(r, WHDF_CHIPSET) == 0 && count(r, WHDF_MEDIA) == 0 && count(r, WHDF_CPU) == 0);
}
static void t24(void)
{
    const WHDF_ParseResult *r = parse("Game_v1.0_CDTV_CD.lha", 1);
    CHECK(r->platform_resolved == 2 && whdf_parse_value(r, WHDF_MEDIA) == 2);
    CHECK(count(r, WHDF_CHIPSET) == 0);
}
static void t25(void)
{
    const WHDF_ParseResult *r = parse("Xenon_v0.2_Arcadia.lha", 1);
    CHECK(r->platform_resolved == 4);
    CHECK(!strcmp(whdf_defs_base(defs, 4), "A500"));
    CHECK(whdf_defs_arcade(defs, 4));
    CHECK(count(r, WHDF_CHIPSET) == 0);
}
static void t26(void)
{
    const WHDF_ParseResult *r = parse("Classic&BabyArcadia_v1.1_1017.lha", 1);
    CHECK(!strcmp(r->key, "Classic&BabyArcadia"));
    CHECK(!r->platform_resolved);
    CHECK(count(r, WHDF_SPS) == 1);
}
static void t27(void)
{
    const WHDF_ParseResult *r = parse("CandyPuzzle_v1.0_CD32.lha", 1);
    WHDF_Hardware h;
    CHECK(r->platform_source == 3 && r->platform_resolved == 5 && r->override_rule);
    CHECK(whdf_defs_arcade(defs, 5) && !strcmp(whdf_defs_base(defs, 5), "CD32"));
    CHECK(!strcmp(r->archive, "CandyPuzzle_v1.0_CD32.lha"));
    memset(&h, 0, sizeof h);
    h.cpu = 68000;
    h.chipsets = (1UL << 1) | (1UL << 2);
    h.chip_kib = 2048;
    h.total_kib = 2048;
    CHECK(!whdf_parser_incompatible(r, &h));
    *saved = *r;
    CHECK(saved->fact_count + 2 < WHDF_FACT_CAP);
    {
        WHDF_Fact *f = &saved->facts[saved->fact_count++];
        memset(f, 0, sizeof *f);
        f->field = WHDF_CHIPSET;
        f->id = 3;
        f->strength = WHDF_REQUIRED;
        f = &saved->facts[saved->fact_count++];
        memset(f, 0, sizeof *f);
        f->field = WHDF_CPU;
        f->number = 68020;
        f->strength = WHDF_REQUIRED;
    }
    CHECK((whdf_parser_incompatible(saved, &h) & 3) == 3);
}
static void t28(void)
{
    const WHDF_ParseResult *r = parse("UpScope_v1.01_Arcadia.lha", 1);
    CHECK(r->platform_source == 4 && r->platform_resolved == 6 && r->override_rule);
    r = parse("UpScope_v0.1.lha", 1);
    CHECK(!r->platform_source && !r->platform_resolved && !r->override_rule);
    CHECK(has_diag(r, WHDF_PARSE_OVERRIDE_STALE));
}
static void t29(void)
{
    const WHDF_ParseResult *r = parse("CandyPuzzle_v1.1_CD32.lha", 1);
    CHECK(r->platform_resolved == 3 && !r->override_rule && has_diag(r, WHDF_PARSE_OVERRIDE_STALE));
    r = parse("CandyPuzzle_v1.0.lha", 1);
    CHECK(!r->platform_resolved && has_diag(r, WHDF_PARSE_OVERRIDE_STALE));
    r = parse("CandyPuzzle_v1.0_CD32.lha", 4);
    CHECK(r->platform_resolved == 3 && !r->override_rule);
}
static void t30(void)
{
    WHDF_Definitions *d = small();
    WHDF_ParseError e;
    CHECK(whdf_defs_platform(d, 3, "CD32", "CD32", "CD32", 0));
    CHECK(whdf_defs_override(d, 1, "Game", 3, 99, "Game_CD32.lha", "reason", "source"));
    CHECK(!whdf_defs_validate(d, &e));
    whdf_defs_destroy(d);
    d = NULL;
    CHECK(whdf_defs_load(directory, &d, &e));
    CHECK(whdf_defs_override(d, 1, "CandyPuzzle", 3, 5, "", "overlap", "source"));
    CHECK(!whdf_defs_validate(d, &e));
    CHECK(!whdf_defs_override(d, 1, "Game", 3, 5, "name", "", "source"));
    whdf_defs_destroy(d);
}
static unsigned long hash_bytes(unsigned long h, const char *s)
{
    while (*s)
        h = ((h << 5) + h + (unsigned char)*s++) & 0xffffffffUL;
    return h;
}
static unsigned long fingerprint(const WHDF_ParseResult *r)
{
    unsigned long h = hash_bytes(hash_bytes(1, r->archive), r->key);
    unsigned int i;
    char text[160];
    for (i = 0; i < r->fact_count; i++)
    {
        const WHDF_Fact *f = &r->facts[i];
        sprintf(text, "%u/%u/%u/%lu/%u/%u/%u/%lu/%u/%d;", (unsigned int)f->field, f->id,
                f->qualifier, f->number, f->first, f->last, f->occurrences, f->rule,
                (unsigned int)f->strength, f->conflict);
        h = hash_bytes(h, text);
    }
    for (i = 0; i < r->token_count; i++)
    {
        const WHDF_Token *t = &r->tokens[i];
        sprintf(text, "%u/%u/%u/%u/%lu;", (unsigned int)t->state, t->anchor, t->span, t->fact,
                t->rule);
        h = hash_bytes(h, text);
    }
    sprintf(text, "%u/%u/%u/%lu", r->language_mask, r->platform_source, r->platform_resolved,
            r->override_rule);
    return hash_bytes(h, text);
}
static void t31(void)
{
    WHDF_Definitions *d;
    WHDF_Parser *p;
    const WHDF_ParseResult *r;
    WHDF_ParseError e;
    char path[512];
    unsigned long expected = fingerprint(parse("Game_v1.0_ExampleMarker.lha", 1));
    strcpy(path, fixtures);
    strcat(path, "/missing-ignore");
    CHECK(whdf_defs_load(path, &d, &e));
    p = whdf_parser_create(d, NULL);
    CHECK(p != NULL);
    CHECK(whdf_parse(p, 1, "Game_v1.0_ExampleMarker.lha", &r, &e));
    CHECK(expected ==
          fingerprint(r)); /* No catalogue exists yet: compare full classification fingerprint. */
    whdf_parser_destroy(p);
    whdf_defs_destroy(d);
}
static void t32(void)
{
    WHDF_Definitions *d;
    WHDF_Parser *p;
    const WHDF_ParseResult *r;
    WHDF_ParseError e;
    CHECK(whdf_defs_load(directory, &d, &e));
    CHECK(whdf_defs_ignore(d, 1, "ExampleMarker", "Synthetic packaging marker"));
    p = whdf_parser_create(d, NULL);
    CHECK(whdf_parse(p, 1, "Game_v1.0_ExampleMarker.lha", &r, &e));
    CHECK(r->ignored == 1 && !r->unresolved && !strcmp(r->archive, "Game_v1.0_ExampleMarker.lha"));
    CHECK(whdf_parse(p, 2, "Game_v1.0_ExampleMarker.lha", &r, &e));
    CHECK(r->ignored == 0 && r->unresolved == 1);
    CHECK(whdf_parse(p, 1, "ExampleMarker_v1.0.lha", &r, &e));
    CHECK(!r->ignored && !strcmp(r->key, "ExampleMarker"));
    whdf_parser_destroy(p);
    whdf_defs_destroy(d);
}
static void t33(void)
{
    WHDF_Definitions *d;
    WHDF_Parser *p;
    const WHDF_ParseResult *r;
    WHDF_ParseError e;
    CHECK(whdf_defs_load(directory, &d, &e));
    CHECK(whdf_defs_ignore(d, 1, "AGA", "Redundant synthetic rule"));
    CHECK(whdf_defs_ignore(d, 1, "German_fix_by_Earok", "Cannot bridge consumed metadata"));
    p = whdf_parser_create(d, NULL);
    CHECK(whdf_parse(p, 1, "Game_AGA.lha", &r, &e));
    CHECK(!r->ignored && whdf_parse_value(r, WHDF_CHIPSET) == 3 &&
          has_diag(r, WHDF_PARSE_IGNORE_REDUNDANT));
    CHECK(whdf_parse(p, 1, "Example_v1.0_German_Ross_fix_by_Earok.lha", &r, &e));
    CHECK(!r->ignored && find(r, WHDF_PERSON, 12)->qualifier == 0);
    whdf_parser_destroy(p);
    whdf_defs_destroy(d);
}
static void t34(void)
{
    WHDF_Audit *a = whdf_audit_create(1, "fixture", 16, 8);
    const WHDF_ParseResult *r;
    FILE *file;
    char path[512], line[2048];
    int found = 0;
    CHECK(a != NULL);
    r = parse("Game_v1.0_UnknownThing_UNKNOWNTHING.lha", 1);
    CHECK(whdf_audit_record(a, 0, r));
    CHECK(whdf_audit_record(a, 0, r));
    r = parse("Other_v1.0_unknownthing.lha", 1);
    CHECK(whdf_audit_record(a, 1, r));
    CHECK(whdf_audit_occurrences(a, WHDF_UNRESOLVED) == 3);
    CHECK(whdf_audit_archives(a) == 2 && whdf_audit_keys(a) == 1);
    strcpy(path, scratch);
    strcat(path, "/audit-output.csv");
    file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file)
    {
        CHECK(whdf_audit_write(a, file));
        CHECK(fclose(file) == 0);
        file = fopen(path, "rb");
        CHECK(file != NULL);
        if (file)
        {
            while (fgets(line, sizeof line, file))
                if (strstr(line, "\"UnknownThing\",3,2,2,"))
                    found = 1;
            fclose(file);
        }
        CHECK(found);
    }
    whdf_audit_destroy(a);
}

static FILE *fixture_file(const char *name)
{
    char path[512];
    FILE *f;
    strcpy(path, fixtures);
    strcat(path, "/");
    strcat(path, name);
    f = fopen(path, "rb");
    CHECK(f != NULL);
    return f;
}
static void extra_syntax(void)
{
    WHDF_Csv *csv = whdf_malloc(sizeof *csv);
    WHDF_ParseError e;
    WHDF_DatArchive *archive = whdf_malloc(sizeof *archive);
    FILE *file;
    WHDF_DatReader *reader;
    unsigned i;
    char out[64];
    const char *bad_csv[] = {"csv-quote.csv", "csv-close.csv", "csv-unterminated.csv",
                             "csv-columns.csv", "csv-limit.csv"};
    const char *bad_dat[] = {"dat-entity.dat",    "dat-duplicate.dat", "dat-overflow.dat",
                             "dat-truncated.dat", "dat-root.dat",      "dat-spacing.dat"};
    CHECK(csv && archive);
    if (!csv || !archive)
        exit(20);
    file = fixture_file("csv-valid.csv");
    if (file)
    {
        whdf_csv_init(csv, file);
        CHECK(whdf_csv_next(csv) == 1 && csv->count == 3);
        CHECK(whdf_csv_next(csv) == 1 && csv->count == 3);
        CHECK(!strcmp(csv->cells[0], "comma,value") && !strcmp(csv->cells[1], "a\"quote") &&
              !strcmp(csv->cells[2], "spaced"));
        CHECK(whdf_csv_next(csv) == 1 && !strcmp(csv->cells[0], "line\nbreak"));
        CHECK(whdf_csv_next(csv) == 1 && whdf_csv_next(csv) == 0);
        fclose(file);
    }
    for (i = 0; i < sizeof bad_csv / sizeof bad_csv[0]; i++)
    {
        file = fixture_file(bad_csv[i]);
        if (file)
        {
            whdf_csv_init(csv, file);
            CHECK(whdf_csv_next(csv) == -1 && csv->error != NULL);
            fclose(file);
        }
    }
    file = fixture_file("dat-valid.dat");
    if (file)
    {
        reader = whdf_dat_create(file);
        CHECK(reader != NULL);
        CHECK(whdf_dat_next(reader, archive, &e) == 1);
        CHECK(!strcmp(archive->name, "A&B_v1.0.lzx") && archive->size == 0xffffffffUL &&
              archive->crc_present && archive->crc_valid && archive->crc32 == 0);
        CHECK(whdf_dat_next(reader, archive, &e) == 1 &&
              !strcmp(archive->name, "Literal&amp;Title.lha") && !archive->crc_present);
        CHECK(whdf_dat_next(reader, archive, &e) == 1 && !strcmp(archive->name, "Num&Title.lha") &&
              archive->crc_present && !archive->crc_valid);
        CHECK(whdf_dat_next(reader, archive, &e) == 0);
        whdf_dat_destroy(reader);
        fclose(file);
    }
    for (i = 0; i < sizeof bad_dat / sizeof bad_dat[0]; i++)
    {
        file = fixture_file(bad_dat[i]);
        if (file)
        {
            reader = whdf_dat_create(file);
            CHECK(reader != NULL);
            CHECK(whdf_dat_next(reader, archive, &e) == -1);
            whdf_dat_destroy(reader);
            fclose(file);
        }
    }
    CHECK(whdf_xml_decode("&amp;amp;", out, sizeof out) && !strcmp(out, "&amp;"));
    CHECK(whdf_xml_decode("&#x1F680;", out, sizeof out) && !memcmp(out, "\xf0\x9f\x9a\x80", 5));
    CHECK(!whdf_xml_decode("&#xD800;", out, sizeof out));
    CHECK(!whdf_xml_decode("&#0;", out, sizeof out));
    CHECK(!whdf_xml_decode("&unknown;", out, sizeof out));
    CHECK(!whdf_xml_decode("&amp;", out, 1));
    CHECK(whdf_display_title(defs, "1000ccTurbo", out, sizeof out) && !strcmp(out, "1000cc Turbo"));
    CHECK(whdf_display_title(defs, "5thGear", out, sizeof out) && !strcmp(out, "5th Gear"));
    CHECK(whdf_display_title(defs, "ManiacMansion", out, sizeof out) &&
          !strcmp(out, "Maniac Mansion"));
    CHECK(whdf_display_title(defs, "ATrain", out, sizeof out) && !strcmp(out, "A-Train"));
    CHECK(whdf_display_title(defs, "DDay", out, sizeof out) && !strcmp(out, "D-Day"));
    CHECK(whdf_display_title(defs, "F29Retaliator", out, sizeof out) &&
          !strcmp(out, "F29 Retaliator"));
    CHECK(whdf_display_title(defs, "3DMonster", out, sizeof out) && !strcmp(out, "3D Monster"));
    CHECK(whdf_display_title(defs, "4x4OffRoad", out, sizeof out) && !strcmp(out, "4x4 Off Road"));
    CHECK(whdf_display_title(defs, parse("ATrain_v1.0.lha", 1)->key, out, sizeof out) &&
          !strcmp(out, "A-Train"));
    CHECK(!whdf_display_title(defs, "ATrain", out, 3) && out[0] == '\0');
    whdf_free(csv);
    whdf_free(archive);
}
static void extra_metadata(void)
{
    const WHDF_ParseResult *r;
    WHDF_Definitions *d;
    WHDF_Parser *p;
    WHDF_ParseError e;
    r = parse("Game_68020_68040_1017&2020.lha", 1);
    CHECK(count(r, WHDF_CPU) == 2 && count(r, WHDF_SPS) == 2);
    CHECK(r->facts[0].number == 68020);
    CHECK(r->facts[0].strength == WHDF_HINT);
    r = parse("Game_68030_68000_1017.lha", 1);
    CHECK(count(r, WHDF_CPU) == 2 && count(r, WHDF_SPS) == 1);
    r = parse("Game_EnFrDe.lha", 1);
    CHECK(r->language_mask == ((1U << 3) | (1U << 5) | (1U << 6)));
    r = parse("Game_EnXX.lha", 1);
    CHECK(!r->language_mask && r->unresolved == 1);
    r = parse("Game_AGA_ECS.lha", 1);
    CHECK(!whdf_parse_value(r, WHDF_CHIPSET) && has_diag(r, WHDF_PARSE_CONFLICT));
    r = parse("Game_v1.0.lha", 1);
    CHECK(!r->language_mask && !whdf_parse_value(r, WHDF_CHIPSET));
    CHECK(whdf_defs_load(directory, &d, &e));
    CHECK(whdf_defs_pack(d, 1, ((1UL << WHDF_FIELD_COUNT) - 1) & ~(1UL << WHDF_CPU), 2));
    CHECK(whdf_defs_rule(d, 900000, 2, 1, WHDF_CPU, 20, 0, "1234"));
    p = whdf_parser_create(d, NULL);
    CHECK(p != NULL);
    CHECK(whdf_parse(p, 1, "My_Game_v1.0_68020.lha", &r, &e));
    CHECK(!strcmp(r->key, "My_Game") && r->tokens[1].state == WHDF_TITLE);
    CHECK(count(r, WHDF_CPU) == 0 && count(r, WHDF_SPS) == 0);
    CHECK(whdf_parse(p, 1, "My_Game_1234.lha", &r, &e));
    CHECK(count(r, WHDF_SPS) == 1);
    whdf_parser_destroy(p);
    whdf_defs_destroy(d);
}
static int count_cancel(void *context)
{
    unsigned long *count = context;
    return (*count)++ >= 3;
}
static void extra_definitions(void)
{
    const char *bad[] = {"bad-id",       "bad-reference", "bad-duplicate", "bad-language",
                         "bad-platform", "bad-override",  "bad-ignore",    "bad-title"};
    unsigned i;
    char path[512];
    WHDF_Definitions *d;
    WHDF_ParseError e;
    WHDF_ParseControl control;
    unsigned long queries = 0;
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
        strcpy(path, fixtures);
        strcat(path, "/");
        strcat(path, bad[i]);
        d = NULL;
        CHECK(!whdf_defs_load(path, &d, &e) && d == NULL);
        CHECK(e.code == WHDF_PARSE_DEFINITION && e.file[0]);
    }
    memset(&control, 0, sizeof control);
    control.context = &queries;
    control.cancelled = count_cancel;
    CHECK(!whdf_defs_load_controlled(directory, &d, &control, &e) && d == NULL &&
          e.code == WHDF_PARSE_CANCELLED);
    queries = 0;
    CHECK(whdf_parser_control(parser, &control));
    {
        const WHDF_ParseResult *result;
        CHECK(!whdf_parse(parser, 1, "Game_v1.0_AGA_De_Hack_by_Earok.lha", &result, &e) &&
              result == NULL && e.code == WHDF_PARSE_CANCELLED);
    }
    CHECK(whdf_parser_control(parser, NULL));
}
#if WHDF_MEMDEBUG
static void extra_failures(void)
{
    WHDF_MemoryIdentity baseline[128];
    size_t n = whdf_mem_snapshot(baseline, 128);
    unsigned long at;
    int success = 0;
    WHDF_Definitions *d;
    WHDF_ParseError e;
    CHECK(n <= 128);
    for (at = 0; at < 128; at++)
    {
        whdf_mem_fail_after((size_t)at, 0);
        d = NULL;
        success = whdf_defs_load(directory, &d, &e);
        whdf_mem_clear_failure();
        CHECK(success || d == NULL);
        whdf_defs_destroy(d);
        CHECK(whdf_mem_matches(baseline, n));
        if (success)
            break;
    }
    CHECK(success);
    for (at = 0; at < 4; at++)
    {
        whdf_mem_fail_after((size_t)(at * 5), 1);
        d = NULL;
        CHECK(!whdf_defs_load(directory, &d, &e) && d == NULL);
        whdf_mem_clear_failure();
        CHECK(whdf_mem_matches(baseline, n));
    }
    whdf_mem_fail_after(0, 0);
    CHECK(whdf_parser_create(defs, NULL) == NULL);
    whdf_mem_clear_failure();
    CHECK(whdf_mem_matches(baseline, n));
}
#endif

typedef struct LoadJob
{
    WHDF_Job *job;
    WHDF_Definitions *candidate;
    unsigned int rows, closed;
} LoadJob;
static int load_cancel(void *context)
{
    LoadJob *load = context;
    return whdf_job_cancel_requested(load->job);
}
static void load_advance(void *context, const char *file, unsigned long line)
{
    LoadJob *load = context;
    WHDF_Progress progress;
    memset(&progress, 0, sizeof progress);
    load->rows++;
    progress.phase = 1;
    progress.completed = load->rows;
    CHECK(file != NULL && line > 0);
    CHECK(whdf_job_progress(load->job, &progress, file, "definition row"));
    if (load->rows == 3)
        whdf_job_cancel(load->job);
}
static WHDF_Result load_unit(void *context, WHDF_Job *job)
{
    LoadJob *load = context;
    WHDF_ParseControl control;
    WHDF_ParseError error;
    load->job = job;
    control.context = load;
    control.cancelled = load_cancel;
    control.advance = load_advance;
    if (!whdf_defs_load_controlled(directory, &load->candidate, &control, &error))
    {
        CHECK(error.code == WHDF_PARSE_CANCELLED);
        return WHDF_CANCELLED;
    }
    return WHDF_DONE;
}
static void load_cleanup(void *context)
{
    LoadJob *load = context;
    whdf_defs_destroy(load->candidate);
    load->candidate = NULL;
    load->closed++;
}
static void extra_load_job(void)
{
    LoadJob load;
    WHDF_JobOptions options;
    WHDF_Job *job = NULL;
    memset(&load, 0, sizeof load);
    memset(&options, 0, sizeof options);
    options.operation = "definition-load";
    options.work = load_unit;
    options.cleanup = load_cleanup;
    options.context = &load;
    CHECK(whdf_job_begin(&options, &job, NULL) == WHDF_MORE);
    CHECK(whdf_job_step(job, 1) == WHDF_CANCELLED);
    CHECK(load.rows == 3 && load.closed == 1 && load.candidate == NULL);
    CHECK(whdf_job_end(&job) && job == NULL);
}
static void run(unsigned n, void (*test)(void))
{
    unsigned long before = failures;
    test();
    printf("T%02u %s\n", n, before == failures ? "PASS" : "FAIL");
}
int main(int argc, char **argv)
{
    WHDF_ParseError e;
    clock_t start = clock();
    unsigned long digest;
    directory = argc > 1 ? argv[1] : "assets/defs";
    fixtures = argc > 2 ? argv[2] : "build/parser-fixtures";
    scratch = argc > 3 ? argv[3] : "build/parser-runtime";
    if (!whdf_defs_load(directory, &defs, &e))
    {
        fprintf(stderr, "definitions: %s:%lu %s\n", e.file, e.line, e.message);
        return 20;
    }
    parser = whdf_parser_create(defs, NULL);
    saved = whdf_malloc(sizeof *saved);
    if (!parser || !saved)
        return 20;
    run(1, t01);
    run(2, t02);
    run(3, t03);
    run(4, t04);
    run(5, t05);
    run(6, t06);
    run(7, t07);
    run(8, t08);
    run(9, t09);
    run(10, t10);
    run(11, t11);
    run(12, t12);
    run(13, t13);
    run(14, t14);
    run(15, t15);
    run(16, t16);
    run(17, t17);
    run(18, t18);
    run(19, t19);
    run(20, t20);
    run(21, t21);
    run(22, t22);
    run(23, t23);
    run(24, t24);
    run(25, t25);
    run(26, t26);
    run(27, t27);
    run(28, t28);
    run(29, t29);
    run(30, t30);
    run(31, t31);
    run(32, t32);
    run(33, t33);
    run(34, t34);
    extra_syntax();
    extra_metadata();
    extra_definitions();
    extra_load_job();
#if WHDF_MEMDEBUG
    extra_failures();
#endif
    digest = fingerprint(parse("Elvira_v1.3_De_German_fix_by_Torti-the-Smurf_AGA.lha", 1));
    printf("parser fingerprint=%08lx\n", digest);
    whdf_free(saved);
    whdf_parser_destroy(parser);
    whdf_defs_destroy(defs);
#if WHDF_MEMDEBUG
    CHECK(whdf_mem_check() == 0 && whdf_mem_report(NULL) == 0 && whdf_mem_stats().errors == 0);
#endif
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    CHECK(whdf_mem_stats().live_blocks == 0);
#endif
    printf("parser tests: %lu checks, %lu failures; ticks=%lu/%lu\n", checks, failures,
           (unsigned long)(clock() - start), (unsigned long)CLOCKS_PER_SEC);
    return failures ? 20 : 0;
}
