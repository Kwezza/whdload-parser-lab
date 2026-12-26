/*
 * Logging/lifecycle contracts on host and 68000. The backend is a bounded
 * synthetic byte builder, not a parser. Its owned candidate and handle counter
 * make cleanup/cancellation observable without filesystem or GUI dependencies.
 */
#include "job.h"
#include "memory.h"
#include "cli_break.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#if WHDF_PLATFORM_AMIGA
#include <dos/dos.h>
#include <proto/exec.h>
#else
#include <signal.h>
#endif
static unsigned long checks, failures;
static clock_t max_step_ticks;
#define CHECK(x) do { checks++; if (!(x)) { failures++; \
 fprintf(stderr,"FAIL line %lu: %s\n",(unsigned long)__LINE__,#x); } } while (0)

typedef struct Fixture {
    unsigned char *candidate;
    char *scratch;
    unsigned char active[8];
    unsigned long phase, index, calls, releases, handles, activations;
    int warning, fail_phase, bad_progress, bad_return, late_cancel, activation_error;
    WHDF_Job *job;
} Fixture;
typedef struct View {
    Fixture *fixture;
    WHDF_Job **handle;
    unsigned long events, phases, paints, terminals, logs, query_calls;
    unsigned long cancel_after;
    int cancel_enabled, cancel_at_activation, terminal_cancel, broken_event, broken_query;
    int recursive, broken_log;
    WHDF_Logger *logger;
} View;

static long activate(void *context)
{
    Fixture *f = context;
    f->activations++;
    if (f->late_cancel) whdf_job_cancel(f->job);
    if (f->activation_error) return 222;
    memcpy(f->active, f->candidate, sizeof f->active);
    return 0;
}
static void release_fixture(void *context)
{
    Fixture *f = context;
    f->releases++;
    whdf_free(f->scratch); f->scratch = NULL;
    whdf_free(f->candidate); f->candidate = NULL;
    f->handles = 0;
}
static WHDF_Result unit(void *context, WHDF_Job *job)
{
    Fixture *f = context;
    WHDF_Progress p;
    f->job = job;
    f->calls++;
    if (f->bad_return) return WHDF_DONE_WARNINGS; /* forbidden worker return */
    memset(&p, 0, sizeof p);
    if (f->phase == 0) {
        f->candidate = whdf_malloc_owned(8, "job-test-candidate");
        if (f->candidate == NULL) goto memory_error;
        f->handles = 1;
        f->scratch = whdf_strdup("scratch");
        if (f->scratch == NULL) goto memory_error;
        f->phase = 1;
        if (f->warning) (void)whdf_job_warn(job, WHDF_REASON_NOTE, 0, "fixture", "fixture warning");
        CHECK(whdf_job_status(job, "fixture", "prepared"));
        p.phase = 1; /* unknown total */
    } else if (f->phase == 1) {
        if (f->fail_phase == 2) {
            (void)whdf_job_fail(job, WHDF_REASON_WRITE, 221, "candidate", "simulated full disk");
            return WHDF_ERROR;
        }
        f->candidate[f->index] = (unsigned char)(f->index * 11 + 3);
        f->index++;
        p.phase = 2; p.total_known = 1; p.total = 8; p.completed = f->index;
        p.counts.processed = f->index; p.counts.accepted = f->index;
        if (f->bad_progress) p.completed = 9;
        if (f->index == 8) { f->phase = 2; f->index = 0; }
    } else if (f->phase == 2) {
        if (f->fail_phase == 3) {
            (void)whdf_job_fail(job, WHDF_REASON_VALIDATION, 223, "candidate", "simulated failed validation");
            return WHDF_ERROR;
        }
        CHECK(f->candidate[f->index] == (unsigned char)(f->index * 11 + 3));
        f->index++;
        p.phase = 3; p.unit = WHDF_UNIT_BYTES;
        p.total_known = 1; p.total = 8; p.completed = f->index;
        p.counts.processed = 8; p.counts.accepted = 8;
        if (f->index == 8) f->phase = 3;
    } else {
        p.phase = 4; p.total_known = 1; p.total = 1;
        p.counts.processed = 8; p.counts.accepted = 8;
    }
    p.overall_known = 1;
    p.overall_per_mille = (unsigned int)(f->calls * 20);
    if (!whdf_job_progress(job, &p, "fixture", "unit")) return WHDF_ERROR;
    if (p.phase == 4) return whdf_job_activate(job, activate, f);
    return WHDF_MORE;
memory_error:
    (void)whdf_job_fail(job, WHDF_REASON_MEMORY, 0, "candidate", "fixture allocation failed");
    return WHDF_ERROR;
}
static int event_sink(void *context, const WHDF_Event *event)
{
    View *v = context;
    v->events++;
    if (event->kind == WHDF_EVENT_PHASE) v->phases++;
    if (event->kind == WHDF_EVENT_TERMINAL) {
        v->terminals++;
        CHECK(v->fixture->handles == 0 && v->fixture->releases == 1);
        if (v->terminal_cancel) whdf_job_cancel(*v->handle);
    }
    /* Simulated GUI throttles paints, but drains close/cancel between Steps. */
    if (event->kind != WHDF_EVENT_PROGRESS || v->events % 5 == 0) v->paints++;
    if (v->cancel_at_activation && event->kind == WHDF_EVENT_PHASE &&
        event->summary->progress.phase == 4) whdf_job_cancel(*v->handle);
    if (v->recursive) {
        CHECK(whdf_job_step(*v->handle, 1) == WHDF_ERROR);
        CHECK(!whdf_job_end(v->handle));
        CHECK(!whdf_job_status(*v->handle, NULL, "recursive"));
    }
    return v->broken_event;
}
static int query(void *context)
{
    View *v = context;
    v->query_calls++;
    if (v->broken_query) return -1;
    return v->cancel_enabled && v->fixture->calls >= v->cancel_after;
}
static int log_sink(void *context, const WHDF_LogRecord *record)
{
    View *v = context;
    v->logs++;
    CHECK(record->operation != NULL && strcmp(record->operation, "fixture") == 0);
    CHECK(record->message != NULL);
    if (v->recursive) CHECK(whdf_log_write(v->logger, record) == -1);
    return v->broken_log;
}
static void setup(Fixture *f, View *v, WHDF_JobOptions *o,
                  WHDF_Observer *observer, WHDF_Logger *logger, WHDF_Job **job)
{
    memset(f, 0, sizeof *f); memset(v, 0, sizeof *v); memset(o, 0, sizeof *o);
    memset(f->active, 0xee, sizeof f->active);
    *job = NULL;
    v->fixture = f; v->handle = job; v->logger = logger;
    observer->context = v; observer->event = event_sink; observer->cancel_query = query;
    CHECK(whdf_log_init(logger, WHDF_LOG_DEBUG, log_sink, v));
    o->operation = "fixture"; o->pack = "test"; o->work = unit;
    o->cleanup = release_fixture; o->context = f; o->observer = observer; o->logger = logger;
}
static WHDF_Result drive(WHDF_Job *job, unsigned long budget)
{
    WHDF_Result result;
    unsigned long ticks = 0;
    do {
        clock_t start = clock();
        clock_t elapsed;
        result = whdf_job_step(job, budget);
        elapsed = clock() - start;
        if (elapsed > max_step_ticks) max_step_ticks = elapsed;
        ticks++;
    } while (result == WHDF_MORE && ticks < 100);
    CHECK(ticks < 100);
    return result;
}
static void completed_bytes(const Fixture *f)
{
    unsigned long i;
    for (i = 0; i < sizeof f->active; i++) CHECK(f->active[i] == (unsigned char)(i * 11 + 3));
}
static void old_bytes(const Fixture *f)
{
    unsigned long i;
    for (i = 0; i < sizeof f->active; i++) CHECK(f->active[i] == 0xee);
}
static void lifecycle(void)
{
    Fixture f; View v; WHDF_JobOptions o; WHDF_Observer observer; WHDF_Logger logger;
    WHDF_Job *job; WHDF_JobSummary s; WHDF_Diagnostic error;
    unsigned long mode, step, before;
    for (mode = 0; mode < 6; mode++) {
        setup(&f, &v, &o, &observer, &logger, &job);
        if (mode == 0) { o.observer = NULL; o.logger = NULL; }
        if (mode == 1) logger.threshold = WHDF_LOG_OFF;
        if (mode == 2) f.warning = 1;
        if (mode == 3) { v.broken_event = 1; v.broken_query = 1; v.broken_log = 1; }
        if (mode == 4) v.recursive = 1;
        if (mode == 5) { f.late_cancel = 1; v.terminal_cancel = 1; }
        CHECK(whdf_job_begin(&o, &job, &error) == WHDF_MORE);
        CHECK(f.calls == 0 && v.events == 0 && v.logs == 0);
        CHECK(whdf_job_step(job, 0) == WHDF_MORE && f.calls == 0);
        CHECK(whdf_job_step(job, 2) == WHDF_MORE && f.calls == 2);
        CHECK(drive(job, mode == 4 ? 1 : 3) == (mode == 2 ? WHDF_DONE_WARNINGS : WHDF_DONE));
        CHECK(whdf_job_summary(job, &s));
        CHECK(s.committed && s.progress.overall_known && s.progress.overall_per_mille == 1000);
        CHECK(f.releases == 1 && f.handles == 0 && f.activations == 1);
        CHECK(s.warnings == (mode == 2 ? 1UL : 0UL) && s.errors == 0);
        if (mode == 3) CHECK(s.observer_failures == 2 && s.log_failures == 1 && logger.failures == 1);
        if (mode == 4) CHECK(v.events > 10);
        if (mode != 0 && mode != 3) CHECK(v.phases == 4 && v.terminals == 1 && v.paints < v.events);
        completed_bytes(&f);
        before = f.calls;
        CHECK(whdf_job_step(job, ULONG_MAX) == s.result);
        CHECK(f.calls == before);
        CHECK(whdf_job_end(&job) && job == NULL && f.releases == 1);
        CHECK(whdf_job_end(&job));
        CHECK(strcmp(s.operation, "fixture") == 0); /* owned after End */
    }
    for (step = 0; step < 18; step++) {
        setup(&f, &v, &o, &observer, &logger, &job);
        v.cancel_enabled = 1; v.cancel_after = step;
        CHECK(whdf_job_begin(&o, &job, NULL) == WHDF_MORE);
        CHECK(drive(job, 32) == WHDF_CANCELLED);
        CHECK(f.calls == step && f.releases == 1 && f.activations == 0 && f.handles == 0);
        CHECK(whdf_job_summary(job, &s) && !s.committed && s.progress.overall_per_mille < 1000);
        old_bytes(&f);
        CHECK(whdf_job_end(&job));
    }
    setup(&f, &v, &o, &observer, &logger, &job);
    v.cancel_at_activation = 1;
    CHECK(whdf_job_begin(&o, &job, NULL) == WHDF_MORE);
    CHECK(drive(job, 64) == WHDF_CANCELLED && f.activations == 0);
    old_bytes(&f); CHECK(whdf_job_end(&job));
    setup(&f, &v, &o, &observer, &logger, &job);
    CHECK(whdf_job_begin(&o, &job, NULL) == WHDF_MORE);
    CHECK(whdf_job_step(job, 3) == WHDF_MORE);
    whdf_job_cancel(job); /* GUI close between event-loop ticks */
    CHECK(whdf_job_step(job, 0) == WHDF_CANCELLED && f.releases == 1);
    CHECK(whdf_job_end(&job));
    setup(&f, &v, &o, &observer, &logger, &job);
    CHECK(whdf_job_begin(&o, &job, NULL) == WHDF_MORE);
    CHECK(whdf_job_end(&job) && f.calls == 0 && f.releases == 1);
    setup(&f, &v, &o, &observer, &logger, &job);
    CHECK(whdf_job_begin(&o, &job, NULL) == WHDF_MORE);
    CHECK(whdf_job_step(job, 1) == WHDF_MORE);
    CHECK(whdf_job_end(&job) && f.releases == 1 && f.handles == 0);
}
static void errors(void)
{
    Fixture f; View v; WHDF_JobOptions o; WHDF_Observer observer; WHDF_Logger logger;
    WHDF_Job *job; WHDF_JobSummary s; WHDF_Diagnostic d;
    unsigned int kind;
    for (kind = 0; kind < 5; kind++) {
        setup(&f, &v, &o, &observer, &logger, &job);
        if (kind == 0) f.fail_phase = 2;
        if (kind == 1) f.fail_phase = 3;
        if (kind == 2) { f.activation_error = 1; f.late_cancel = 1; }
        if (kind == 3) f.bad_progress = 1;
        if (kind == 4) f.bad_return = 1;
        CHECK(whdf_job_begin(&o, &job, &d) == WHDF_MORE);
        CHECK(drive(job, 5) == WHDF_ERROR);
        CHECK(whdf_job_summary(job, &s) && s.errors == 1 && !s.committed);
        CHECK(s.diagnostic.reason == (kind == 0 ? WHDF_REASON_WRITE : kind == 1 ?
              WHDF_REASON_VALIDATION : kind == 2 ? WHDF_REASON_ACTIVATION : WHDF_REASON_PROTOCOL));
        CHECK(f.handles == 0 && f.releases == 1);
        old_bytes(&f); CHECK(whdf_job_end(&job));
        CHECK(s.diagnostic.message[0] != '\0');
    }
    CHECK(whdf_job_begin(NULL, &job, &d) == WHDF_ERROR && job == NULL && d.reason == WHDF_REASON_ARGUMENT);
    CHECK(whdf_job_step(NULL, 1) == WHDF_ERROR && whdf_job_end(NULL));
    CHECK(!whdf_job_summary(NULL, &s));
    setup(&f, &v, &o, &observer, &logger, &job);
    o.operation = "";
    CHECK(whdf_job_begin(&o, &job, &d) == WHDF_ERROR && f.releases == 0);
}
static WHDF_Result empty_unit(void *context, WHDF_Job *job)
{
    WHDF_Progress p;
    CHECK(context == NULL);
    memset(&p, 0, sizeof p); p.phase = 1; p.total_known = 1;
    CHECK(whdf_job_progress(job, &p, NULL, "empty"));
    return WHDF_DONE;
}
static WHDF_Result bad_text(void *context, WHDF_Job *job)
{
    char text[WHDF_JOB_MESSAGE_CAP + 1];
    CHECK(context == NULL);
    memset(text, 'x', sizeof text); text[sizeof text - 1] = '\0';
    CHECK(!whdf_job_warn(job, WHDF_REASON_NOTE, 0, NULL, text));
    return WHDF_MORE;
}

typedef struct ProgressCase { unsigned int kind, calls; } ProgressCase;
static WHDF_Result progress_case(void *context, WHDF_Job *job)
{
    ProgressCase *test = context;
    WHDF_Progress p;
    memset(&p, 0, sizeof p);
    p.phase = 1; p.total_known = 1; p.total = 10; p.completed = 2;
    p.overall_known = 1; p.overall_per_mille = 200;
    p.counts.processed = 2;
    if (test->calls++ != 0) {
        p.completed = 3; p.counts.processed = 3;
        if (test->kind == 0) p.completed = 1; /* within-phase regression */
        if (test->kind == 1) p.total = 11; /* changed known plan */
        if (test->kind == 2) p.total_known = 0;
        if (test->kind == 3) p.unit = WHDF_UNIT_BYTES;
        if (test->kind == 4) p.overall_per_mille = 199;
        if (test->kind == 5) p.overall_known = 0;
        if (test->kind == 6) p.overall_per_mille = 1000;
        if (test->kind == 7) p.counts.processed = 1;
        if (test->kind == 8) p.phase = 0;
        if (test->kind == 9) p.total_known = 2;
        if (test->kind == 10) p.overall_known = 2;
        if (test->kind == 11) p.unit = (WHDF_Unit)99;
        if (test->kind == 12) {
            /* Resolving an unknown total is valid; no invented extra phase. */
            p.completed = 3;
        }
        if (test->kind == 13) p.phase = 2; /* phase count can reset */
    } else if (test->kind == 12) p.total_known = 0;
    if (!whdf_job_progress(job, &p, NULL, "case")) return WHDF_ERROR;
    return test->calls == 2 ? WHDF_DONE : WHDF_MORE;
}

static int count_log(void *context, const WHDF_LogRecord *record)
{
    unsigned int *count = context;
    CHECK(record->level == WHDF_LOG_WARNING || record->level == WHDF_LOG_ERROR);
    (*count)++;
    return 0;
}
static void progress_and_log(void)
{
    unsigned long total, done;
    WHDF_Logger logger; WHDF_LogRecord record;
    WHDF_JobOptions o; WHDF_Job *job; WHDF_JobSummary s;
    ProgressCase test;
    unsigned int kind, written = 0;
    char name[WHDF_JOB_NAME_CAP + 1];
    CHECK(whdf_progress_percent(0, 0) == 100);
    CHECK(whdf_progress_percent(ULONG_MAX, ULONG_MAX) == 100);
    CHECK(whdf_progress_percent(ULONG_MAX / 2, ULONG_MAX) == 49);
    CHECK(whdf_progress_percent(ULONG_MAX - 1, ULONG_MAX) == 99);
    for (total = 1; total <= 100; total++)
        for (done = 0; done <= total; done++)
            CHECK(whdf_progress_percent(done, total) == (unsigned int)(done * 100 / total));
    memset(&record, 0, sizeof record); record.level = WHDF_LOG_INFO;
    CHECK(whdf_log_write(NULL, &record) == 0);
    CHECK(!whdf_log_init(NULL, WHDF_LOG_INFO, NULL, NULL));
    CHECK(!whdf_log_init(&logger, (WHDF_LogLevel)99, NULL, NULL));
    CHECK(whdf_log_init(&logger, WHDF_LOG_OFF, NULL, NULL));
    CHECK(whdf_log_write(&logger, &record) == 0);
    CHECK(whdf_log_write(&logger, NULL) == -1);
    CHECK(whdf_log_init(&logger, WHDF_LOG_WARNING, count_log, &written));
    record.level = WHDF_LOG_DEBUG; CHECK(whdf_log_write(&logger, &record) == 0);
    record.level = WHDF_LOG_INFO; CHECK(whdf_log_write(&logger, &record) == 0);
    record.level = WHDF_LOG_WARNING; CHECK(whdf_log_write(&logger, &record) == 1);
    record.level = WHDF_LOG_ERROR; CHECK(whdf_log_write(&logger, &record) == 1 && written == 2);
    memset(&o, 0, sizeof o); o.operation = "empty"; o.work = empty_unit;
    CHECK(whdf_job_begin(&o, &job, NULL) == WHDF_MORE);
    CHECK(drive(job, 1) == WHDF_DONE);
    CHECK(whdf_job_summary(job, &s) && !s.committed && !s.progress.overall_known);
    CHECK(whdf_job_end(&job));
    o.work = progress_case; o.context = &test;
    for (kind = 0; kind < 14; kind++) {
        test.kind = kind; test.calls = 0;
        CHECK(whdf_job_begin(&o, &job, NULL) == WHDF_MORE);
        CHECK(drive(job, 1) == (kind < 12 ? WHDF_ERROR : WHDF_DONE));
        CHECK(whdf_job_summary(job, &s));
        if (kind < 12) CHECK(s.diagnostic.reason == WHDF_REASON_PROTOCOL);
        CHECK(whdf_job_end(&job));
    }
    memset(name, 'x', sizeof name); name[WHDF_JOB_NAME_CAP] = '\0';
    o.operation = name;
    CHECK(whdf_job_begin(&o, &job, &s.diagnostic) == WHDF_ERROR && job == NULL);
    name[WHDF_JOB_NAME_CAP - 1] = '\0';
    CHECK(whdf_job_begin(&o, &job, NULL) == WHDF_MORE);
    CHECK(whdf_job_end(&job));
    o.work = bad_text; o.context = NULL;
    CHECK(whdf_job_begin(&o, &job, NULL) == WHDF_MORE);
    CHECK(drive(job, 1) == WHDF_ERROR);
    CHECK(whdf_job_summary(job, &s) && s.diagnostic.reason == WHDF_REASON_TEXT_LIMIT);
    CHECK(whdf_job_end(&job));
    CHECK(whdf_job_exit_code(WHDF_DONE) == 0 && whdf_job_exit_code(WHDF_DONE_WARNINGS) == 5);
    CHECK(whdf_job_exit_code(WHDF_CANCELLED) == 10 && whdf_job_exit_code(WHDF_ERROR) == 20);
    CHECK(whdf_job_exit_code(WHDF_MORE) == 20);
    CHECK(whdf_cli_break_begin());
    CHECK(!whdf_cli_break_requested());
#if WHDF_PLATFORM_AMIGA
    (void)SetSignal(SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C);
    CHECK(whdf_cli_break_requested());
#else
    CHECK(raise(SIGINT) == 0 && whdf_cli_break_requested());
#endif
    whdf_cli_break_end();
}
#if WHDF_MEMDEBUG
static void allocation_failures(void)
{
    Fixture f; View v; WHDF_JobOptions o; WHDF_Observer observer; WHDF_Logger logger;
    WHDF_Job *job; WHDF_JobSummary s; WHDF_Diagnostic d;
    void *retained;
    WHDF_MemoryIdentity baseline[1];
    size_t point;
    int persistent;
    retained = whdf_malloc_owned(13, "last-valid-state");
    CHECK(retained != NULL); if (retained == NULL) return;
    CHECK(whdf_mem_snapshot(baseline, 1) == 1);
    for (persistent = 0; persistent < 2; persistent++) {
        for (point = 0; point <= 3; point++) {
            setup(&f, &v, &o, &observer, &logger, &job);
            whdf_mem_fail_after(point, persistent);
            if (point == 0) {
                CHECK(whdf_job_begin(&o, &job, &d) == WHDF_ERROR && job == NULL);
                CHECK(d.reason == WHDF_REASON_MEMORY && f.releases == 0);
            } else {
                CHECK(whdf_job_begin(&o, &job, &d) == WHDF_MORE);
                CHECK(drive(job, 4) == (point < 3 ? WHDF_ERROR : WHDF_DONE));
                CHECK(whdf_job_summary(job, &s));
                CHECK(whdf_job_end(&job) && f.releases == 1 && f.handles == 0);
            }
            whdf_mem_clear_failure();
            CHECK(whdf_mem_matches(baseline, 1));
        }
    }
    whdf_free(retained);
}
#endif
int main(void)
{
    lifecycle(); errors(); progress_and_log();
#if WHDF_MEMDEBUG
    allocation_failures();
    CHECK(whdf_mem_check() == 0 && whdf_mem_report(NULL) == 0);
#endif
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    CHECK(whdf_mem_stats().live_blocks == 0 && whdf_mem_stats().errors == 0);
#endif
    printf("job tests: %lu checks, %lu failures\n", checks, failures);
    printf("job timing: max_step_ticks=%lu ticks_per_second=%lu (CPU timer resolution)\n",
            (unsigned long)max_step_ticks, (unsigned long)CLOCKS_PER_SEC);
    return failures == 0 ? 0 : 20;
}
