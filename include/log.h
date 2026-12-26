/*
 * Structured, allocation-free logging. Sinks own formatting and I/O; the core
 * never prints. Record strings are borrowed through the synchronous sink call.
 * A failed sink is disabled until reinitialised, without changing engine work.
 * Callers serialise access; recursive writes to the same logger are rejected.
 */
#ifndef WHDF_LOG_H
#define WHDF_LOG_H

typedef enum WHDF_LogLevel {
    WHDF_LOG_DEBUG, WHDF_LOG_INFO, WHDF_LOG_WARNING, WHDF_LOG_ERROR, WHDF_LOG_OFF
} WHDF_LogLevel;

typedef enum WHDF_Reason {
    WHDF_REASON_NONE, WHDF_REASON_STARTED, WHDF_REASON_COMPLETE,
    WHDF_REASON_CANCELLED, WHDF_REASON_NOTE, WHDF_REASON_ARGUMENT,
    WHDF_REASON_MEMORY, WHDF_REASON_WORK, WHDF_REASON_PROTOCOL,
    WHDF_REASON_TEXT_LIMIT, WHDF_REASON_WRITE, WHDF_REASON_VALIDATION,
    WHDF_REASON_ACTIVATION
} WHDF_Reason;

typedef struct WHDF_LogRecord {
    WHDF_LogLevel level;
    WHDF_Reason reason;
    const char *operation;
    const char *pack;
    unsigned long phase;
    const char *item;
    const char *message;
    long platform_error;
} WHDF_LogRecord;

/* A sink returns zero on success; any non-zero result disables that sink. */
typedef int (*WHDF_LogSink)(void *context, const WHDF_LogRecord *record);
typedef struct WHDF_Logger {
    WHDF_LogLevel threshold;
    WHDF_LogSink sink;
    void *context;
    unsigned long failures;
    int busy;
    int disabled;
} WHDF_Logger;

/* Invalid parameters return zero; init never calls the sink or allocates. */
int whdf_log_init(WHDF_Logger *logger, WHDF_LogLevel threshold,
                  WHDF_LogSink sink, void *context);
/* Return 1 written, 0 filtered/disabled/absent, -1 invalid/reentrant/sink failure. */
int whdf_log_write(WHDF_Logger *logger, const WHDF_LogRecord *record);
#endif
