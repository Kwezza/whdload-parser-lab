/* Structured logging policy only. Rendering and file handles belong to clients. */
#include "log.h"
#include <stddef.h>
#include <limits.h>

int whdf_log_init(WHDF_Logger *logger, WHDF_LogLevel threshold,
                  WHDF_LogSink sink, void *context)
{
    if (logger == NULL || threshold < WHDF_LOG_DEBUG || threshold > WHDF_LOG_OFF)
        return 0;
    logger->threshold = threshold;
    logger->sink = sink;
    logger->context = context;
    logger->failures = 0;
    logger->busy = 0;
    logger->disabled = 0;
    return 1;
}

int whdf_log_write(WHDF_Logger *logger, const WHDF_LogRecord *record)
{
    int result;
    if (logger == NULL)
        return 0;
    if (record == NULL || record->level < WHDF_LOG_DEBUG ||
        record->level >= WHDF_LOG_OFF || logger->busy)
        return -1;
    if (logger->disabled || logger->sink == NULL ||
        record->level < logger->threshold)
        return 0;
    logger->busy = 1;
    result = logger->sink(logger->context, record);
    logger->busy = 0;
    if (result != 0) {
        logger->disabled = 1;
        if (logger->failures != ULONG_MAX)
            logger->failures++;
        return -1;
    }
    return 1;
}
