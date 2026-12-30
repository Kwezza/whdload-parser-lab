/*
 * Unified project heap interface for the host and original 68000.
 * All returned blocks belong to the caller until whdf_free/realloc. Zero-byte
 * allocation returns NULL; realloc(p, 0) releases p. Overflow returns NULL.
 * A failed non-zero realloc preserves p. No function performs cache eviction
 * or retries: the owning operation knows which resources are optional.
 * The implementation is single-threaded; callers must serialise access.
 */
#ifndef WHDF_MEMORY_H
#define WHDF_MEMORY_H

#include <stddef.h>

#ifndef WHDF_MEMDEBUG
#define WHDF_MEMDEBUG 0
#endif
#ifndef WHDF_MEMPROFILE
#define WHDF_MEMPROFILE 0
#endif
#if (WHDF_MEMDEBUG != 0 && WHDF_MEMDEBUG != 1) || \
    (WHDF_MEMPROFILE != 0 && WHDF_MEMPROFILE != 1)
#error Memory flags must be zero or one
#endif
#if WHDF_MEMDEBUG && WHDF_MEMPROFILE
#error Memory debug and profile modes are mutually exclusive
#endif

/*
 * Align tracking prefixes for every scalar type supported by our C99 targets.
 * The runtime malloc must itself provide this alignment. sizeof this union is
 * a multiple of its alignment, so adding whole prefixes preserves that promise.
 */
typedef union WHDF_MemoryAlignment {
    long double floating;
    unsigned long long integer;
    void *object;
    void (*function)(void);
} WHDF_MemoryAlignment;

#if WHDF_MEMDEBUG
void *whdf_malloc_at(size_t size, const char *file, unsigned long line,
                     const char *owner);
void *whdf_calloc_at(size_t count, size_t size, const char *file,
                     unsigned long line, const char *owner);
void *whdf_realloc_at(void *ptr, size_t size, const char *file,
                      unsigned long line, const char *owner);
char *whdf_strdup_at(const char *text, const char *file, unsigned long line,
                      const char *owner);
#define whdf_malloc(n) whdf_malloc_at((n), __FILE__, __LINE__, NULL)
#define whdf_calloc(n, s) whdf_calloc_at((n), (s), __FILE__, __LINE__, NULL)
#define whdf_realloc(p, n) whdf_realloc_at((p), (n), __FILE__, __LINE__, NULL)
#define whdf_strdup(s) whdf_strdup_at((s), __FILE__, __LINE__, NULL)
#define whdf_malloc_owned(n, owner) \
    whdf_malloc_at((n), __FILE__, __LINE__, (owner))
#else
void *whdf_malloc(size_t size);
void *whdf_calloc(size_t count, size_t size);
void *whdf_realloc(void *ptr, size_t size);
char *whdf_strdup(const char *text);
/* Owner labels are borrowed static strings in debug; erased in other builds. */
#define whdf_malloc_owned(n, owner) whdf_malloc(n)
#endif
void whdf_free(void *ptr);

#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
/* Requested bytes exclude runtime allocator overhead, stack and OS resources. */
typedef struct WHDF_MemoryStats {
    unsigned long allocations;
    unsigned long releases;
    unsigned long reallocations;
    unsigned long failures;
    unsigned long errors;
    size_t live_blocks;
    size_t live_bytes;
    size_t peak_bytes;
    size_t largest_request;
    size_t bookkeeping_bytes;
    size_t peak_bookkeeping_bytes;
    size_t last_failed_request;
} WHDF_MemoryStats;

/* Copy counters without allocation. Reset succeeds only with no live blocks. */
WHDF_MemoryStats whdf_mem_stats(void);
int whdf_mem_reset(void);
#endif

#if WHDF_MEMDEBUG
#include <stdio.h>

/* Caller-owned checkpoint storage: capture required count before comparing. */
typedef struct WHDF_MemoryIdentity {
    unsigned long id;
    size_t size;
} WHDF_MemoryIdentity;

/*
 * Return required entries, filling up to capacity without allocating. A snapshot
 * is complete only when the returned count <= capacity. matches requires the
 * exact complete snapshot: allocation IDs and sizes, independent of list order.
 * IDs survive successful resize/movement, but are never reused for another
 * allocation, even after a statistics reset. A changed size changes the match.
 */
size_t whdf_mem_snapshot(WHDF_MemoryIdentity *entries, size_t capacity);
int whdf_mem_matches(const WHDF_MemoryIdentity *entries, size_t count);

/*
 * Inspect live guards; return corrupt-block count and record errors. report
 * returns the live-block count and lists ID, size, source and borrowed owner.
 * Diagnostics never allocate through this API. NULL stream means stderr.
 * Repeated checks of unrepaired corruption report it again.
 */
size_t whdf_mem_check(void);
size_t whdf_mem_report(FILE *stream);

/*
 * Inject failure after n eligible allocation attempts; persistent also fails
 * later attempts. Failed input validation does not consume the countdown.
 * A budget limits final live requested bytes, not temporary/debug overhead.
 * Controls affect debug only and remain set until explicitly cleared/reset.
 */
void whdf_mem_fail_after(size_t n, int persistent);
void whdf_mem_clear_failure(void);
void whdf_mem_set_budget(size_t bytes);
void whdf_mem_clear_budget(void);
void whdf_mem_set_max_block(size_t bytes);
void whdf_mem_clear_max_block(void);
#endif
#endif
