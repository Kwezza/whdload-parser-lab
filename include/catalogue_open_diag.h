/*
 * Benchmark-only observation hooks for ordinary catalogue open diagnosis.
 * This header has no production ABI effect and is intentionally unavailable
 * unless the same WHDF_CATALOGUE_OPEN_DIAG macro is used for the reader.
 */
#ifndef WHDF_CATALOGUE_OPEN_DIAG_H
#define WHDF_CATALOGUE_OPEN_DIAG_H

#include "catalogue.h"

#if !WHDF_CATALOGUE_OPEN_DIAG
#error catalogue_open_diag.h requires WHDF_CATALOGUE_OPEN_DIAG=1
#endif

typedef enum WHDF_CatalogueOpenPhase {
    WHDF_OPEN_PUBLIC = 0,
    WHDF_OPEN_FILE_OPEN,
    WHDF_OPEN_HEADER,
    WHDF_OPEN_DIRECTORY,
    WHDF_OPEN_SECTION_ALLOC,
    WHDF_OPEN_SECTION_READ,
    WHDF_OPEN_PREFIXES,
    WHDF_OPEN_TITLES,
    WHDF_OPEN_ALIASES,
    WHDF_OPEN_VARIANTS,
    WHDF_OPEN_ARCHIVES,
    WHDF_OPEN_DICTIONARY,
    WHDF_OPEN_DEFINITIONS,
    WHDF_OPEN_EXTENSIONS,
    WHDF_OPEN_FACTS,
    WHDF_OPEN_EXCEPTIONS,
    WHDF_OPEN_FINALISE,
    WHDF_OPEN_FILE_CLOSE,
    WHDF_OPEN_RELEASE,
    WHDF_OPEN_PHASE_COUNT
} WHDF_CatalogueOpenPhase;

typedef enum WHDF_CatalogueOpenCounter {
    WHDF_OPEN_ATTEMPTS = 0,
    WHDF_OPEN_SEEKS,
    WHDF_OPEN_READS,
    WHDF_OPEN_BYTES,
    WHDF_OPEN_CHUNKS,
    WHDF_OPEN_ALLOCATIONS,
    WHDF_OPEN_RECORDS,
    WHDF_OPEN_COUNTER_COUNT
} WHDF_CatalogueOpenCounter;

typedef enum WHDF_CatalogueOpenEventKind {
    WHDF_OPEN_EVENT_BEGIN = 0,
    WHDF_OPEN_EVENT_END,
    WHDF_OPEN_EVENT_COUNT
} WHDF_CatalogueOpenEventKind;

typedef struct WHDF_CatalogueOpenEvent {
    WHDF_CatalogueOpenPhase phase;
    WHDF_CatalogueOpenCounter counter;
    WHDF_CatalogueOpenEventKind kind;
    unsigned int section;
    unsigned long amount;
} WHDF_CatalogueOpenEvent;

typedef struct WHDF_CatalogueOpenObserver {
    void *context;
    void (*event)(void *context, const WHDF_CatalogueOpenEvent *event);
} WHDF_CatalogueOpenObserver;

#define WHDF_OPEN_NO_SECTION 0xffffffffU

WHDF_CatalogueCode whdf_catalogue_open_diagnosed(
    const char *path, const WHDF_CatalogueControl *control,
    const WHDF_CatalogueOpenObserver *observer, WHDF_Catalogue **out);
void whdf_catalogue_close_diagnosed(
    WHDF_Catalogue **catalogue,
    const WHDF_CatalogueOpenObserver *observer);
WHDF_CatalogueCode whdf_catalogue_v2_open_diagnosed(
    const char *path, const WHDF_CatalogueControl *control,
    const WHDF_CatalogueOpenObserver *observer, WHDF_CatalogueV2 **out);
void whdf_catalogue_v2_close_diagnosed(
    WHDF_CatalogueV2 **catalogue,
    const WHDF_CatalogueOpenObserver *observer);

#endif
