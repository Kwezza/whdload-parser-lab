/*
 * Parser-independent cooperative operation lifecycle. Begin copies options and
 * allocates one job; it performs no work and calls no observer. A successful
 * Begin transfers context cleanup to the job. A failed Begin leaves it with the
 * caller. Step invokes at most budget bounded worker units. The backend must
 * bound each unit itself: a unit count is not a wall-clock guarantee.
 */
#ifndef WHDF_JOB_H
#define WHDF_JOB_H
#include "log.h"

#define WHDF_JOB_NAME_CAP 64
#define WHDF_JOB_ITEM_CAP 192
#define WHDF_JOB_MESSAGE_CAP 256

typedef enum WHDF_Result {
    WHDF_MORE, WHDF_DONE, WHDF_DONE_WARNINGS, WHDF_CANCELLED, WHDF_ERROR
} WHDF_Result;
typedef enum WHDF_Unit {
    WHDF_UNIT_ITEMS, WHDF_UNIT_BYTES, WHDF_UNIT_ARCHIVES,
    WHDF_UNIT_GROUPS, WHDF_UNIT_FILES
} WHDF_Unit;
typedef enum WHDF_EventKind {
    WHDF_EVENT_STATUS, WHDF_EVENT_PHASE, WHDF_EVENT_PROGRESS,
    WHDF_EVENT_WARNING, WHDF_EVENT_ERROR, WHDF_EVENT_TERMINAL
} WHDF_EventKind;

typedef struct WHDF_Counts {
    unsigned long processed, accepted, skipped, groups, variants;
} WHDF_Counts;
typedef struct WHDF_Progress {
    unsigned long phase; /* Non-zero backend-defined identity, not an array index. */
    WHDF_Unit unit;
    unsigned long completed, total;
    int total_known;
    int overall_known;
    unsigned int overall_per_mille;
    WHDF_Counts counts; /* Cumulative job counts, independent of phase units. */
} WHDF_Progress;

/* Fixed owned text avoids failure-path allocations; excess text is an error. */
typedef struct WHDF_Diagnostic {
    WHDF_Reason reason;
    WHDF_LogLevel severity;
    long platform_error;
    char item[WHDF_JOB_ITEM_CAP];
    char message[WHDF_JOB_MESSAGE_CAP];
} WHDF_Diagnostic;
typedef struct WHDF_JobSummary {
    WHDF_Result result;
    char operation[WHDF_JOB_NAME_CAP];
    char pack[WHDF_JOB_NAME_CAP];
    WHDF_Progress progress;
    unsigned long warnings, errors, observer_failures, log_failures;
    int committed;
    WHDF_Diagnostic diagnostic;
} WHDF_JobSummary;

typedef struct WHDF_Job WHDF_Job;
/* All event data is borrowed only until callback return, even summary pointers. */
typedef struct WHDF_Event {
    WHDF_EventKind kind;
    const WHDF_JobSummary *summary;
    const char *item;
    const char *message;
} WHDF_Event;
typedef struct WHDF_Observer {
    void *context;
    int (*event)(void *context, const WHDF_Event *event); /* 0 OK, else disable. */
    int (*cancel_query)(void *context); /* >0 cancel, 0 continue, <0 disable. */
} WHDF_Observer;

/*
 * Worker returns MORE, DONE or ERROR. Other returns are protocol errors. Report
 * failures through whdf_job_fail for a stable diagnostic before returning ERROR.
 * Cleanup runs exactly once on a terminal transition or abandoned End, closing
 * only context-owned resources. It must not fail or perform more operation work.
 */
typedef WHDF_Result (*WHDF_WorkUnit)(void *context, WHDF_Job *job);
typedef void (*WHDF_JobCleanup)(void *context);
typedef struct WHDF_JobOptions {
    const char *operation; /* Required non-empty; pack may be NULL/empty. */
    const char *pack;
    WHDF_WorkUnit work;
    WHDF_JobCleanup cleanup;
    void *context;
    const WHDF_Observer *observer; /* Optional; descriptor copied, context borrowed. */
    WHDF_Logger *logger; /* Optional borrowed logger, valid through End. */
} WHDF_JobOptions;

/* Begin clears *out on failure and optionally fills a caller-owned diagnostic. */
WHDF_Result whdf_job_begin(const WHDF_JobOptions *options, WHDF_Job **out,
                           WHDF_Diagnostic *error);
WHDF_Result whdf_job_step(WHDF_Job *job, unsigned long budget);
/* Cancel is safe in callbacks. Terminal/committed jobs ignore late requests. */
void whdf_job_cancel(WHDF_Job *job);
/* Worker-only inner-loop poll, independent of display throttling. */
int whdf_job_cancel_requested(WHDF_Job *job);
/*
 * End cancels unfinished work without stepping, cleans and clears *job. NULL is
 * harmless. Recursive Step returns ERROR without altering the outer job; End
 * during Step/callback returns zero without freeing. Both are otherwise serial.
 */
int whdf_job_end(WHDF_Job **job);
/* Copy before End: the summary owns all its strings and survives job disposal. */
int whdf_job_summary(const WHDF_Job *job, WHDF_JobSummary *summary);

/* Worker-only reporting. Phase changes are forced events; no repaint throttling
 * belongs here. Invalid progress/text is a protocol diagnostic and fails work.
 * Overall estimates are monotonic, <=999 until successful activation. */
int whdf_job_progress(WHDF_Job *job, const WHDF_Progress *progress,
                       const char *item, const char *message);
int whdf_job_status(WHDF_Job *job, const char *item, const char *message);
int whdf_job_warn(WHDF_Job *job, WHDF_Reason reason, long platform_error,
                  const char *item, const char *message);
int whdf_job_fail(WHDF_Job *job, WHDF_Reason reason, long platform_error,
                  const char *item, const char *message);

/*
 * Worker-only activation barrier. Polls cancellation immediately before action;
 * action must finish or restore its short replacement before returning. Zero
 * means activated; non-zero is a platform failure. No callbacks or work units
 * are inserted inside action. Cancel during successful action cannot undo DONE.
 * This is a control boundary, not a filesystem transaction implementation.
 */
typedef long (*WHDF_Activate)(void *context);
WHDF_Result whdf_job_activate(WHDF_Job *job, WHDF_Activate action, void *context);

/* Overflow-free floor(completed*100/total), clamped. Empty known phase => 100. */
unsigned int whdf_progress_percent(unsigned long completed, unsigned long total);
/* Amiga-compatible process statuses: OK 0, warnings 5, cancelled 10, failure 20. */
int whdf_job_exit_code(WHDF_Result result);
#endif
