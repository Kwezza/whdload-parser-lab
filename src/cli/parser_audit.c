/*
 * Streaming parser audit client. One archive per job unit, bounded definition
 * loading with inner cancellation polls, and text reports only. There is no
 * catalogue writer, sorting workspace or retained archive-name collection.
 */
#include "cli_break.h"
#include "csv.h"
#include "dat.h"
#include "job.h"
#include "memory.h"
#include "parser.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef struct Scan
{
    const char *directory, *input_path, *prefix, *pack_name;
    unsigned int pack;
    WHDF_Definitions *defs;
    WHDF_Parser *parser;
    WHDF_DatReader *reader;
    WHDF_Audit *audit;
    FILE *input, *records, *unmatched, *rules;
    WHDF_Job *job;
    unsigned long rows, definition_rows, rejected, overrides, cancel_after;
    int prepared, cancel_enabled, quiet;
    WHDF_ParseError error;
} Scan;
static int cancel(void *context)
{
    Scan *s = context;
    return whdf_cli_break_requested() || (s->cancel_enabled && s->rows >= s->cancel_after);
}
static int inner_cancel(void *context)
{
    Scan *s = context;
    return whdf_job_cancel_requested(s->job);
}
static void definition_progress(void *context, const char *file, unsigned long line)
{
    Scan *s = context;
    WHDF_Progress p;
    memset(&p, 0, sizeof p);
    s->definition_rows++;
    p.phase = 1;
    p.completed = s->definition_rows;
    if (line == 0)
        return;
    (void)whdf_job_progress(s->job, &p, file, "Loading editable definitions");
}
static void cleanup(void *context)
{
    Scan *s = context;
    if (s->input)
    {
        fclose(s->input);
        s->input = NULL;
    }
    if (s->records)
    {
        fclose(s->records);
        s->records = NULL;
    }
    if (s->unmatched)
    {
        fclose(s->unmatched);
        s->unmatched = NULL;
    }
    if (s->rules)
    {
        fclose(s->rules);
        s->rules = NULL;
    }
    whdf_dat_destroy(s->reader);
    s->reader = NULL;
    whdf_audit_destroy(s->audit);
    s->audit = NULL;
    whdf_parser_destroy(s->parser);
    s->parser = NULL;
    whdf_defs_destroy(s->defs);
    s->defs = NULL;
}
static FILE *report(const Scan *s, const char *suffix)
{
    char name[512];
    if (strlen(s->prefix) + strlen(suffix) >= sizeof name)
        return NULL;
    strcpy(name, s->prefix);
    strcat(name, suffix);
    return fopen(name, "wb");
}
static int compatible_header(const char *label, const char *name)
{
    static const char *const expected[] = {"Commodore Amiga - WHDLoad - Games",
                                           "Commodore Amiga - WHDLoad - Demos",
                                           "Commodore Amiga - WHDLoad - Magazines",
                                           "Commodore Amiga - WHDLoad - Games - Beta & Unofficial",
                                           "Commodore Amiga - WHDLoad - Demos - Beta & Unofficial"};
    static const char prefix[] = "Commodore Amiga - WHDLoad - ";
    unsigned int initial = whdf_pack_id(label);
    if (initial)
        return !strcmp(name, expected[initial - 1]);
    return !strncmp(name, prefix, sizeof prefix - 1) && !strcmp(name + sizeof prefix - 1, label);
}
static int record(FILE *file, const WHDF_DatArchive *archive, const WHDF_ParseResult *r,
                  const WHDF_Definitions *defs)
{
    unsigned int i;
    char display[WHDF_NAME_CAP];
    if (!whdf_csv_cell(file, archive->name) ||
        fprintf(file, ",%lu,%08lx,%d,%d,", archive->size, archive->crc32, archive->crc_present,
                archive->crc_valid) < 0)
        return 0;
    if (!r)
        return fputs("Rejected,,,,,,,,\n", file) != EOF;
    if (!whdf_display_title(defs, r->key, display, sizeof display))
        return 0;
    if (!whdf_csv_cell(file, r->key) || fputc(',', file) == EOF || !whdf_csv_cell(file, display) ||
        fprintf(file, ",%u,%u,%u,%lu,%u,%u,\"", r->language_mask, r->platform_source,
                r->platform_resolved, r->override_rule, r->unresolved, r->ignored) < 0)
        return 0;
    for (i = 0; i < r->fact_count; i++)
    {
        const WHDF_Fact *f = &r->facts[i];
        if (fprintf(file, "%s:%u:%u:%lu:%u:%u:%u:%lu:%u:%d;", whdf_field_name(f->field), f->id,
                    f->qualifier, f->number, f->first, f->last, f->occurrences, f->rule,
                    (unsigned int)f->strength, f->conflict) < 0)
            return 0;
    }
    return fputs("\"\n", file) != EOF;
}
static WHDF_Result unit(void *context, WHDF_Job *job)
{
    Scan *s = context;
    WHDF_DatArchive archive;
    const WHDF_ParseResult *result;
    WHDF_Progress p;
    int rc;
    s->job = job;
    memset(&s->error, 0, sizeof s->error);
    if (!s->prepared)
    {
        WHDF_ParseControl control;
        control.context = s;
        control.cancelled = inner_cancel;
        control.advance = definition_progress;
        if (!whdf_defs_load_controlled(s->directory, &s->defs, &control, &s->error))
        {
            if (s->error.code == WHDF_PARSE_CANCELLED)
                return WHDF_CANCELLED;
            goto failure;
        }
        s->pack = whdf_defs_pack_id(s->defs, s->pack_name);
        if (!s->pack)
            goto failure;
        s->parser = whdf_parser_create(s->defs, NULL);
        if (s->parser)
            whdf_parser_control(s->parser, &control);
        s->input = fopen(s->input_path, "rb");
        if (!s->parser || !s->input)
            goto failure;
        s->reader = whdf_dat_create(s->input);
        if (s->reader)
            whdf_dat_control(s->reader, &control);
        if (!s->reader)
            goto failure;
        s->records = report(s, ".records.csv");
        if (!s->records)
            goto failure;
        if (fputs("Archive,Bytes,CRC32,CRCPresent,CRCValid,RawKey,DisplayTitle,LanguageMask,"
                  "OriginalPlatform,ResolvedPlatform,Override,Unresolved,Ignored,Facts\n",
                  s->records) == EOF)
            goto failure;
        s->prepared = 1;
        return WHDF_MORE;
    }
    rc = whdf_dat_next(s->reader, &archive, &s->error);
    if (rc < 0 && s->error.code == WHDF_PARSE_CANCELLED)
        return WHDF_CANCELLED;
    if (rc < 0)
        goto failure;
    if (rc == 0)
    {
        if (!s->audit)
        {
            whdf_job_fail(job, WHDF_REASON_VALIDATION, 0, NULL, "DAT contains no archives");
            return WHDF_ERROR;
        }
        s->unmatched = report(s, ".unmatched.csv");
        s->rules = report(s, ".rules.csv");
        {
            WHDF_ParseControl control;
            memset(&control, 0, sizeof control);
            control.context = s;
            control.cancelled = inner_cancel;
            if (!s->unmatched || !s->rules ||
                !whdf_audit_write_controlled(s->audit, s->unmatched, &control) ||
                !whdf_audit_write_rules_controlled(s->audit, s->rules, &control))
            {
                if (whdf_job_cancel_requested(job))
                    return WHDF_CANCELLED;
                goto failure;
            }
        }
        /* Fallible flush/close belongs to work, before DONE; cleanup only unwinds. */
        {
            FILE *f = s->records;
            s->records = NULL;
            if (fclose(f) != 0)
                goto failure;
            f = s->unmatched;
            s->unmatched = NULL;
            if (fclose(f) != 0)
                goto failure;
            f = s->rules;
            s->rules = NULL;
            if (fclose(f) != 0)
                goto failure;
        }
        printf("parser audit: pack=%s archives=%lu accepted=%lu rejected=%lu keys=%u "
               "unresolved=%lu ignored=%lu overrides=%lu\n",
               whdf_defs_pack_name(s->defs, s->pack), s->rows, whdf_audit_archives(s->audit),
               s->rejected, whdf_audit_keys(s->audit),
               whdf_audit_occurrences(s->audit, WHDF_UNRESOLVED),
               whdf_audit_occurrences(s->audit, WHDF_IGNORED), s->overrides);
        return WHDF_DONE;
    }
    if (!s->audit)
    {
        if (!compatible_header(s->pack_name, whdf_dat_name(s->reader)))
        {
            whdf_job_fail(job, WHDF_REASON_VALIDATION, 0, NULL,
                          "DAT header does not match requested pack");
            return WHDF_ERROR;
        }
        s->audit = whdf_audit_create(s->pack, whdf_dat_revision(s->reader), 65536, 2048);
        if (!s->audit || !whdf_audit_bind_definitions(s->audit, s->defs))
            goto failure;
    }
    if (!whdf_parse(s->parser, s->pack, archive.name, &result, &s->error))
    {
        if (s->error.code == WHDF_PARSE_CANCELLED)
            return WHDF_CANCELLED;
        s->rejected++;
        if (!whdf_job_warn(job, WHDF_REASON_VALIDATION, 0, NULL, s->error.message))
            return WHDF_ERROR;
    }
    else
    {
        if (!whdf_audit_record(s->audit, s->rows, result))
            goto failure;
        if (result->override_rule)
            s->overrides++;
    }
    if (!record(s->records, &archive, result, s->defs))
        goto failure;
    s->rows++;
    memset(&p, 0, sizeof p);
    p.phase = 2;
    p.unit = WHDF_UNIT_ARCHIVES;
    p.completed = s->rows;
    p.counts.processed = s->rows;
    p.counts.accepted = s->rows - s->rejected;
    p.counts.skipped = s->rejected;
    if (!whdf_job_progress(job, &p, archive.name, "Classifying DAT archives"))
        return WHDF_ERROR;
    return WHDF_MORE;
failure:
    whdf_job_fail(job, s->error.code == WHDF_PARSE_MEMORY ? WHDF_REASON_MEMORY : WHDF_REASON_WORK,
                  (long)s->error.line, s->error.file,
                  s->error.message[0] ? s->error.message
                                      : "Audit allocation, file or capacity failure");
    return WHDF_ERROR;
}
static int observe(void *context, const WHDF_Event *event)
{
    Scan *s = context;
    if (!s->quiet && (event->kind == WHDF_EVENT_PHASE || event->kind == WHDF_EVENT_TERMINAL))
        fprintf(stderr, "audit phase=%lu completed=%lu %s\n", event->summary->progress.phase,
                event->summary->progress.completed, event->message ? event->message : "");
    if (event->kind == WHDF_EVENT_ERROR)
        fprintf(stderr, "audit error: %s\n", event->message ? event->message : "");
    return 0;
}
int main(int argc, char **argv)
{
    Scan scan;
    WHDF_JobOptions options;
    WHDF_Observer observer;
    WHDF_Job *job = NULL;
    WHDF_Diagnostic error;
    WHDF_Result result;
    clock_t start = clock();
    if (argc < 5 || argc > 7)
    {
        fputs(
            "usage: parser_audit defs Pack input.dat output-prefix [--quiet] [--cancel-after=N]\n",
            stderr);
        return 20;
    }
    memset(&scan, 0, sizeof scan);
    scan.directory = argv[1];
    scan.pack_name = argv[2];
    scan.input_path = argv[3];
    scan.prefix = argv[4];
    {
        int i;
        for (i = 5; i < argc; i++)
        {
            if (!strcmp(argv[i], "--quiet"))
                scan.quiet = 1;
            else if (!strncmp(argv[i], "--cancel-after=", 15))
            {
                char *end;
                const char *text = argv[i] + 15;
                unsigned long n = 0;
                if (!*text)
                    return 20;
                for (end = (char *)text; *end; end++)
                {
                    unsigned digit = (unsigned)(*end - '0');
                    if (digit > 9 || n > (0xffffffffUL - digit) / 10)
                        return 20;
                    n = n * 10 + digit;
                }
                scan.cancel_after = n;
                scan.cancel_enabled = 1;
            }
            else
                return 20;
        }
    }
    if (!whdf_cli_break_begin())
        return 20;
    memset(&options, 0, sizeof options);
    observer.context = &scan;
    observer.event = observe;
    observer.cancel_query = cancel;
    options.operation = "parser-audit";
    options.pack = scan.pack_name;
    options.work = unit;
    options.cleanup = cleanup;
    options.context = &scan;
    options.observer = &observer;
    result = whdf_job_begin(&options, &job, &error);
    if (result == WHDF_MORE)
    {
        while ((result = whdf_job_step(job, 1)) == WHDF_MORE)
        {
        }
        whdf_job_end(&job);
    }
    else
        fprintf(stderr, "begin: %s\n", error.message);
    whdf_cli_break_end();
#if WHDF_MEMDEBUG
    if (whdf_mem_check() != 0 || whdf_mem_report(NULL) != 0 || whdf_mem_stats().errors)
        return 20;
#endif
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    {
        WHDF_MemoryStats stats = whdf_mem_stats();
        printf("parser memory: requested_peak=%lu bookkeeping_peak=%lu live=%lu\n",
               (unsigned long)stats.peak_bytes, (unsigned long)stats.peak_bookkeeping_bytes,
               (unsigned long)stats.live_bytes);
        if (stats.live_blocks)
            return 20;
    }
#endif
    printf("parser elapsed ticks=%lu/%lu\n", (unsigned long)(clock() - start),
           (unsigned long)CLOCKS_PER_SEC);
    return whdf_job_exit_code(result);
}
