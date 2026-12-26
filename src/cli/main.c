/*
 * Thin CLI exercising a synthetic job, not DAT import. The client owns display
 * throttling, console/log streams and interrupts. Each demo unit handles at most
 * one byte, so changing the observer cannot alter the generated content.
 */
#include "job.h"
#include "memory.h"
#include "cli_break.h"
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <time.h>

typedef struct Demo {
    unsigned char *candidate;
    unsigned char active[16];
    unsigned long phase, index, processed;
    int warning, fail;
} Demo;
typedef struct Client {
    int quiet, interactive, silent, cancel_enabled;
    unsigned long cancel_after;
    const Demo *demo;
    clock_t last_paint;
} Client;

static long activate(void *context)
{
    Demo *demo = context;
    memcpy(demo->active, demo->candidate, sizeof demo->active);
    return 0;
}
static void release_demo(void *context)
{
    Demo *demo = context;
    whdf_free(demo->candidate);
    demo->candidate = NULL;
}
static WHDF_Result demo_unit(void *context, WHDF_Job *job)
{
    Demo *demo = context;
    WHDF_Progress p;
    memset(&p, 0, sizeof p);
    if (demo->phase == 0) {
        demo->candidate = whdf_malloc_owned(16, "job-demo-candidate");
        if (demo->candidate == NULL) {
            (void)whdf_job_fail(job, WHDF_REASON_MEMORY, 0, NULL, "Demo candidate allocation failed");
            return WHDF_ERROR;
        }
        demo->phase = 1;
        if (demo->warning)
            (void)whdf_job_warn(job, WHDF_REASON_NOTE, 0, "demo", "Demonstration warning");
        p.phase = 1;
        (void)whdf_job_status(job, "demo", "Synthetic job; no DAT is read");
    } else if (demo->phase == 1) {
        demo->candidate[demo->index] = (unsigned char)(demo->index * 17 + 3);
        demo->index++;
        demo->processed++;
        p.phase = 2;
        p.total_known = 1;
        p.total = 16;
        p.completed = demo->index;
        if (demo->index == 16) { demo->phase = 2; demo->index = 0; }
    } else if (demo->phase == 2) {
        if (demo->fail) {
            (void)whdf_job_fail(job, WHDF_REASON_VALIDATION, 42, "demo", "Demonstration validation failure");
            return WHDF_ERROR;
        }
        if (demo->candidate[demo->index] != (unsigned char)(demo->index * 17 + 3))
            return WHDF_ERROR;
        demo->index++;
        p.phase = 3;
        p.unit = WHDF_UNIT_BYTES;
        p.total_known = 1;
        p.total = 16;
        p.completed = demo->index;
        if (demo->index == 16) demo->phase = 3;
    } else {
        p.phase = 4;
        p.total_known = 1;
        p.total = 1;
    }
    p.counts.processed = demo->processed;
    p.counts.accepted = demo->processed;
    if (!whdf_job_progress(job, &p, "demo", "Synthetic work")) return WHDF_ERROR;
    if (p.phase == 4) return whdf_job_activate(job, activate, demo);
    return WHDF_MORE;
}

static int cancel_query(void *context)
{
    Client *client = context;
    return whdf_cli_break_requested() ||
           (client->cancel_enabled && client->demo->processed >= client->cancel_after);
}
static int render(void *context, const WHDF_Event *event)
{
    Client *client = context;
    const WHDF_Progress *p = &event->summary->progress;
    clock_t now = clock();
    if (client->quiet || client->silent) return 0;
    if (event->kind != WHDF_EVENT_PHASE && event->kind != WHDF_EVENT_PROGRESS &&
        event->kind != WHDF_EVENT_TERMINAL) return 0;
    if (event->kind == WHDF_EVENT_PROGRESS &&
        now >= client->last_paint && now - client->last_paint < CLOCKS_PER_SEC / 5)
        return 0;
    client->last_paint = now;
    if (client->interactive) fputc('\r', stdout);
    if (event->kind == WHDF_EVENT_TERMINAL) {
        fprintf(stdout, "result=%d committed=%d processed=%lu %s",
                event->summary->result, event->summary->committed,
                p->counts.processed, event->message != NULL ? event->message : "");
    } else if (p->total_known) {
        fprintf(stdout, "phase=%lu %lu/%lu %u%%", p->phase, p->completed,
                p->total, whdf_progress_percent(p->completed, p->total));
    } else fprintf(stdout, "phase=%lu completed=%lu [busy]", p->phase, p->completed);
    if (!client->interactive || event->kind == WHDF_EVENT_TERMINAL) fputc('\n', stdout);
    return fflush(stdout) == 0 ? 0 : 1;
}
static int log_sink(void *context, const WHDF_LogRecord *record)
{
    FILE *stream = context != NULL ? context : stderr;
    return fprintf(stream, "%s reason=%d platform=%ld: %s\n",
                    record->level == WHDF_LOG_ERROR ? "error" : "warning",
                    record->reason, record->platform_error,
                    record->message != NULL ? record->message : "") < 0;
}

int main(int argc, char **argv)
{
    Demo demo;
    Client client;
    WHDF_JobOptions options;
    WHDF_Observer observer;
    WHDF_Logger logger;
    WHDF_Job *job = NULL;
    WHDF_Diagnostic error;
    WHDF_Result result;
    int i;
    memset(&demo, 0, sizeof demo);
    memset(&client, 0, sizeof client);
    client.demo = &demo;
    if (argc == 1) {
        puts("whdload-catalogue: job foundation ready; use --demo (no parser)");
        return 0;
    }
    if (strcmp(argv[1], "--demo") != 0) goto usage;
    for (i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--quiet") == 0) client.quiet = 1;
        else if (strcmp(argv[i], "--silent") == 0) client.silent = 1;
        else if (strcmp(argv[i], "--interactive") == 0) client.interactive = 1;
        else if (strcmp(argv[i], "--warning") == 0) demo.warning = 1;
        else if (strcmp(argv[i], "--fail") == 0) demo.fail = 1;
        else if (strcmp(argv[i], "--cancel-after") == 0 && i + 1 < argc) {
            const char *text = argv[++i];
            unsigned long number = 0;
            if (*text == '\0') goto usage;
            while (*text != '\0') {
                if (*text < '0' || *text > '9' || number > (ULONG_MAX - (unsigned)(*text - '0')) / 10)
                    goto usage;
                number = number * 10 + (unsigned)(*text++ - '0');
            }
            client.cancel_enabled = 1;
            client.cancel_after = number;
        } else goto usage;
    }
    if (!whdf_cli_break_begin()) { fputs("Cannot install interrupt handler\n", stderr); return 20; }
    (void)whdf_log_init(&logger, client.silent ? WHDF_LOG_OFF : WHDF_LOG_WARNING, log_sink, NULL);
    memset(&options, 0, sizeof options);
    observer.context = &client;
    observer.event = render;
    observer.cancel_query = cancel_query;
    options.operation = "synthetic-demo";
    options.pack = "demo";
    options.work = demo_unit;
    options.cleanup = release_demo;
    options.context = &demo;
    options.observer = &observer;
    options.logger = &logger;
    result = whdf_job_begin(&options, &job, &error);
    if (result == WHDF_ERROR) fprintf(stderr, "Begin failed: %s\n", error.message);
    else {
        while ((result = whdf_job_step(job, 4)) == WHDF_MORE) { }
        (void)whdf_job_end(&job);
    }
    whdf_cli_break_end();
#if WHDF_MEMDEBUG
    if (whdf_mem_check() != 0 || whdf_mem_report(NULL) != 0 || whdf_mem_stats().errors != 0)
        return 20;
#endif
    return whdf_job_exit_code(result);
usage:
    fputs("usage: catalogue --demo [--quiet|--silent|--interactive] [--warning] [--fail] [--cancel-after N]\n", stderr);
    return 20;
}
