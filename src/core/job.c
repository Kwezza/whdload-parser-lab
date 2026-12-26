/*
 * Cooperative scheduling, ownership and observer dispatch, independent of XML,
 * files and UI. No callback data is kept by a sink. Durable summaries contain
 * owned, explicitly bounded strings so low-memory diagnostics do not allocate.
 */
#include "job.h"
#include "memory.h"
#include <limits.h>
#include <string.h>

struct WHDF_Job {
    WHDF_JobSummary summary;
    WHDF_WorkUnit work;
    WHDF_JobCleanup cleanup;
    void *context;
    WHDF_Observer observer;
    WHDF_Logger *logger;
    int busy, callback_busy, in_worker, in_activation;
    int cancelled, failed, started, has_progress, cleaned;
};

static void increment(unsigned long *value)
{
    if (*value != ULONG_MAX) ++*value;
}

static int copy_text(char *destination, size_t capacity, const char *source)
{
    size_t length = source != NULL ? strlen(source) : 0;
    if (length >= capacity) return 0;
    if (length != 0) memcpy(destination, source, length);
    destination[length] = '\0';
    return 1;
}

/* The caller sees an explicit text-limit error instead of truncated evidence. */
static void set_diagnostic(WHDF_Diagnostic *d, WHDF_LogLevel level,
                            WHDF_Reason reason, long platform_error,
                            const char *item, const char *message)
{
    memset(d, 0, sizeof *d);
    d->reason = reason;
    d->severity = level;
    d->platform_error = platform_error;
    if (!copy_text(d->item, sizeof d->item, item) ||
        !copy_text(d->message, sizeof d->message, message)) {
        d->reason = WHDF_REASON_TEXT_LIMIT;
        d->severity = WHDF_LOG_ERROR;
        d->platform_error = 0;
        d->item[0] = '\0';
        (void)copy_text(d->message, sizeof d->message,
                        "Diagnostic text exceeds fixed capacity");
    }
}

/* Logger and event sink failures are isolated from worker results and bytes. */
static void emit(WHDF_Job *job, WHDF_EventKind kind,
                  const char *item, const char *message)
{
    WHDF_Event event;
    WHDF_LogRecord record;
    job->callback_busy = 1;
    if (kind != WHDF_EVENT_PROGRESS) {
        memset(&record, 0, sizeof record);
        record.level = WHDF_LOG_INFO;
        record.reason = WHDF_REASON_NONE;
        if (kind == WHDF_EVENT_WARNING || kind == WHDF_EVENT_ERROR ||
            kind == WHDF_EVENT_TERMINAL) {
            record.level = job->summary.diagnostic.severity;
            record.reason = job->summary.diagnostic.reason;
            record.platform_error = job->summary.diagnostic.platform_error;
        }
        record.operation = job->summary.operation;
        record.pack = job->summary.pack;
        record.phase = job->summary.progress.phase;
        record.item = item;
        record.message = message;
        if (whdf_log_write(job->logger, &record) < 0)
            increment(&job->summary.log_failures);
    }
    if (job->observer.event != NULL) {
        event.kind = kind;
        event.summary = &job->summary;
        event.item = item;
        event.message = message;
        if (job->observer.event(job->observer.context, &event) != 0) {
            increment(&job->summary.observer_failures);
            job->observer.event = NULL;
        }
    }
    job->callback_busy = 0;
}

static int cancel_pending(WHDF_Job *job)
{
    int requested;
    if (job->summary.committed) return 0;
    if (!job->cancelled && job->observer.cancel_query != NULL) {
        job->callback_busy = 1;
        requested = job->observer.cancel_query(job->observer.context);
        job->callback_busy = 0;
        if (requested > 0) job->cancelled = 1;
        if (requested < 0) {
            increment(&job->summary.observer_failures);
            job->observer.cancel_query = NULL;
        }
    }
    return job->cancelled;
}

static int worker_reporting(const WHDF_Job *job)
{
    return job != NULL && job->in_worker && !job->callback_busy &&
           !job->in_activation && !job->summary.committed &&
           job->summary.result == WHDF_MORE;
}

static void cleanup(WHDF_Job *job)
{
    WHDF_JobCleanup release;
    void *context;
    if (job->cleaned) return;
    job->cleaned = 1;
    release = job->cleanup;
    context = job->context;
    job->cleanup = NULL;
    job->context = NULL;
    job->callback_busy = 1;
    if (release != NULL) release(context);
    job->callback_busy = 0;
}

/* Publish the real result only after resources are closed. Repeated Step on a
 * terminal job returns its stored result with no more callbacks or work. */
static WHDF_Result finish(WHDF_Job *job, WHDF_Result result)
{
    if (result == WHDF_DONE && job->summary.warnings != 0)
        result = WHDF_DONE_WARNINGS;
    job->summary.result = result;
    if (result != WHDF_ERROR) {
        set_diagnostic(&job->summary.diagnostic, WHDF_LOG_INFO,
                        result == WHDF_CANCELLED ? WHDF_REASON_CANCELLED : WHDF_REASON_COMPLETE,
                        0, NULL, result == WHDF_CANCELLED ? "Job cancelled" :
                        result == WHDF_DONE_WARNINGS ? "Job complete with warnings" : "Job complete");
    }
    cleanup(job);
    emit(job, WHDF_EVENT_TERMINAL, job->summary.diagnostic.item,
         job->summary.diagnostic.message);
    return result;
}

WHDF_Result whdf_job_begin(const WHDF_JobOptions *options, WHDF_Job **out,
                           WHDF_Diagnostic *error)
{
    WHDF_Job *job;
    WHDF_Diagnostic local;
    if (out != NULL) *out = NULL;
    if (error == NULL) error = &local;
    memset(error, 0, sizeof *error);
    if (out == NULL || options == NULL || options->work == NULL ||
        options->operation == NULL || options->operation[0] == '\0') {
        set_diagnostic(error, WHDF_LOG_ERROR, WHDF_REASON_ARGUMENT, 0, NULL,
                        "Begin requires an output handle, operation and worker");
        return WHDF_ERROR;
    }
    if (strlen(options->operation) >= WHDF_JOB_NAME_CAP ||
        (options->pack != NULL && strlen(options->pack) >= WHDF_JOB_NAME_CAP)) {
        set_diagnostic(error, WHDF_LOG_ERROR, WHDF_REASON_TEXT_LIMIT, 0, NULL,
                        "Operation or pack name exceeds fixed capacity");
        return WHDF_ERROR;
    }
    job = whdf_calloc(1, sizeof *job);
    if (job == NULL) {
        set_diagnostic(error, WHDF_LOG_ERROR, WHDF_REASON_MEMORY, 0, NULL,
                        "Unable to allocate job state");
        return WHDF_ERROR;
    }
    (void)copy_text(job->summary.operation, WHDF_JOB_NAME_CAP, options->operation);
    (void)copy_text(job->summary.pack, WHDF_JOB_NAME_CAP, options->pack);
    job->summary.result = WHDF_MORE;
    job->work = options->work;
    job->cleanup = options->cleanup;
    job->context = options->context;
    job->logger = options->logger;
    if (options->observer != NULL) job->observer = *options->observer;
    *out = job;
    return WHDF_MORE;
}

WHDF_Result whdf_job_step(WHDF_Job *job, unsigned long budget)
{
    WHDF_Result result;
    unsigned long unit;
    if (job == NULL || job->busy) return WHDF_ERROR;
    if (job->summary.result != WHDF_MORE) return job->summary.result;
    job->busy = 1;
    if (cancel_pending(job)) {
        result = finish(job, WHDF_CANCELLED);
    } else if (budget == 0) {
        result = WHDF_MORE;
    } else {
        if (!job->started) {
            job->started = 1;
            emit(job, WHDF_EVENT_STATUS, NULL, "Job started");
        }
        result = WHDF_MORE;
        for (unit = 0; unit < budget; ++unit) {
            if (cancel_pending(job)) { result = finish(job, WHDF_CANCELLED); break; }
            job->in_worker = 1;
            result = job->work(job->context, job);
            /* No cancellation can turn successful activation into a false
             * CANCELLED result, including a flag set inside the short action. */
            if (job->summary.committed) {
                result = WHDF_DONE;
            } else if (job->failed || result == WHDF_ERROR) {
                if (!job->failed)
                    (void)whdf_job_fail(job, WHDF_REASON_WORK, 0, NULL, "Worker failed");
                result = WHDF_ERROR;
            } else if (result != WHDF_MORE && result != WHDF_DONE &&
                       !(result == WHDF_CANCELLED && job->cancelled)) {
                (void)whdf_job_fail(job, WHDF_REASON_PROTOCOL, 0, NULL,
                                    "Worker returned an invalid result");
                result = WHDF_ERROR;
            } else if (cancel_pending(job)) {
                result = WHDF_CANCELLED;
            }
            job->in_worker = 0;
            if (result != WHDF_MORE) { result = finish(job, result); break; }
        }
    }
    job->busy = 0;
    return result;
}

void whdf_job_cancel(WHDF_Job *job)
{
    if (job != NULL && job->summary.result == WHDF_MORE && !job->summary.committed)
        job->cancelled = 1;
}

int whdf_job_cancel_requested(WHDF_Job *job)
{
    return worker_reporting(job) && cancel_pending(job);
}

int whdf_job_end(WHDF_Job **job)
{
    if (job == NULL || *job == NULL) return 1;
    if ((*job)->busy) return 0;
    (*job)->busy = 1;
    if ((*job)->summary.result == WHDF_MORE)
        (void)finish(*job, WHDF_CANCELLED);
    else cleanup(*job);
    whdf_free(*job);
    *job = NULL;
    return 1;
}

int whdf_job_summary(const WHDF_Job *job, WHDF_JobSummary *summary)
{
    if (job == NULL || summary == NULL) return 0;
    *summary = job->summary;
    return 1;
}

int whdf_job_status(WHDF_Job *job, const char *item, const char *message)
{
    if (!worker_reporting(job) || job->failed) return 0;
    emit(job, WHDF_EVENT_STATUS, item, message);
    return 1;
}

int whdf_job_fail(WHDF_Job *job, WHDF_Reason reason, long platform_error,
                  const char *item, const char *message)
{
    if (!worker_reporting(job) || job->failed) return 0;
    job->failed = 1;
    increment(&job->summary.errors);
    set_diagnostic(&job->summary.diagnostic, WHDF_LOG_ERROR,
                    reason > WHDF_REASON_NONE && reason <= WHDF_REASON_ACTIVATION ?
                    reason : WHDF_REASON_PROTOCOL, platform_error, item, message);
    emit(job, WHDF_EVENT_ERROR, job->summary.diagnostic.item, job->summary.diagnostic.message);
    return 1;
}

int whdf_job_warn(WHDF_Job *job, WHDF_Reason reason, long platform_error,
                  const char *item, const char *message)
{
    if (!worker_reporting(job) || job->failed) return 0;
    if ((item != NULL && strlen(item) >= WHDF_JOB_ITEM_CAP) ||
        (message != NULL && strlen(message) >= WHDF_JOB_MESSAGE_CAP) ||
        reason <= WHDF_REASON_NONE || reason > WHDF_REASON_ACTIVATION) {
        (void)whdf_job_fail(job, WHDF_REASON_TEXT_LIMIT, 0, NULL,
                            "Warning text or reason is invalid");
        return 0;
    }
    increment(&job->summary.warnings);
    set_diagnostic(&job->summary.diagnostic, WHDF_LOG_WARNING, reason, platform_error, item, message);
    emit(job, WHDF_EVENT_WARNING, job->summary.diagnostic.item, job->summary.diagnostic.message);
    return 1;
}

static int counts_monotonic(const WHDF_Counts *a, const WHDF_Counts *b)
{
    return a->processed >= b->processed && a->accepted >= b->accepted &&
           a->skipped >= b->skipped && a->groups >= b->groups && a->variants >= b->variants;
}

int whdf_job_progress(WHDF_Job *job, const WHDF_Progress *p,
                       const char *item, const char *message)
{
    WHDF_Progress *old;
    int changed;
    if (!worker_reporting(job) || job->failed) return 0;
    old = &job->summary.progress;
    changed = p != NULL && (!job->has_progress || old->phase != p->phase);
    if (p == NULL || p->phase == 0 || p->unit < WHDF_UNIT_ITEMS || p->unit > WHDF_UNIT_FILES ||
        (p->total_known != 0 && p->total_known != 1) ||
        (p->overall_known != 0 && p->overall_known != 1) ||
        (p->total_known && p->completed > p->total) ||
        (p->overall_known && p->overall_per_mille > 999) ||
        (old->overall_known && (!p->overall_known || p->overall_per_mille < old->overall_per_mille)) ||
        !counts_monotonic(&p->counts, &old->counts) ||
        (!changed && (p->unit != old->unit || p->completed < old->completed ||
         (old->total_known && (!p->total_known || p->total != old->total))))) {
        (void)whdf_job_fail(job, WHDF_REASON_PROTOCOL, 0, item, "Invalid or regressing progress");
        return 0;
    }
    *old = *p;
    job->has_progress = 1;
    emit(job, changed ? WHDF_EVENT_PHASE : WHDF_EVENT_PROGRESS, item, message);
    return 1;
}

WHDF_Result whdf_job_activate(WHDF_Job *job, WHDF_Activate action, void *context)
{
    long error;
    if (!worker_reporting(job) || job->failed || action == NULL) return WHDF_ERROR;
    if (cancel_pending(job)) return WHDF_CANCELLED;
    job->in_activation = 1;
    error = action(context);
    job->in_activation = 0;
    if (error != 0) {
        (void)whdf_job_fail(job, WHDF_REASON_ACTIVATION, error, NULL, "Activation failed; backend restored state");
        return WHDF_ERROR;
    }
    job->summary.committed = 1;
    job->summary.progress.overall_known = 1;
    job->summary.progress.overall_per_mille = 1000;
    return WHDF_DONE;
}

unsigned int whdf_progress_percent(unsigned long completed, unsigned long total)
{
    unsigned long remainder = 0;
    unsigned int quotient = 0, bit;
    if (total == 0 || completed >= total) return 100;
    /* Binary multiply/divide: each remainder stays below total. Subtraction
     * before doubling/adding avoids completed*100 overflowing on a 68000. */
    for (bit = 64; bit != 0; bit >>= 1) {
        quotient *= 2;
        if (remainder >= total - remainder) {
            remainder -= total - remainder;
            quotient++;
        } else remainder += remainder;
        if ((100U & bit) != 0) {
            if (remainder >= total - completed) {
                remainder -= total - completed;
                quotient++;
            } else remainder += completed;
        }
    }
    return quotient;
}

int whdf_job_exit_code(WHDF_Result result)
{
    if (result == WHDF_DONE) return 0;
    if (result == WHDF_DONE_WARNINGS) return 5;
    if (result == WHDF_CANCELLED) return 10;
    return 20;
}
