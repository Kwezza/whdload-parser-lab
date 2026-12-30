/*
 * Portable heap implementation. Only this module calls the C heap directly.
 * Release has no tracking prefix or state. Profile adds one aligned size
 * prefix. Debug adds an intrusive live registry and byte guards, avoiding a
 * second allocation per record and any allocation during error reporting.
 * The C runtime supplies ordinary application memory on Amiga; no Chip-only
 * allocation is requested. OS-owned resources still need their OS destructors.
 */
#include "memory.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define WHDF_SIZE_MAX ((size_t)-1)
#if WHDF_PLATFORM_AMIGA
/*
 * Native testing exposed a restart during the old extreme-size suite. Do not
 * pass near-address-space requests to the vbcc/Amiga pool allocator: its own
 * headers/rounding are outside our unsigned-overflow checks. This conservative
 * 1 GiB-minus-one backend ceiling leaves signed arithmetic headroom; it is not
 * a catalogue/file-format limit. Host runtime limits remain unchanged.
 */
#define WHDF_RUNTIME_LIMIT ((size_t)LONG_MAX / 2)
#else
#define WHDF_RUNTIME_LIMIT WHDF_SIZE_MAX
#endif

#if WHDF_MEMDEBUG || WHDF_MEMPROFILE

typedef union MemoryHeader MemoryHeader;
union MemoryHeader {
    WHDF_MemoryAlignment alignment;
    struct {
        size_t size;
#if WHDF_MEMDEBUG
        MemoryHeader *next;
        const char *file;
        const char *owner;
        unsigned long line;
        unsigned long id;
#endif
    } info;
};

static WHDF_MemoryStats stats;

#if WHDF_MEMDEBUG
/* A whole alignment unit before payload keeps both guards byte-addressable. */
#define FRONT_BYTES (sizeof(WHDF_MemoryAlignment))
#define BACK_BYTES ((size_t)8)
static MemoryHeader *live;
static unsigned long next_id;
static int fail_enabled;
static int fail_persistent;
static size_t fail_countdown;
static int budget_enabled;
static size_t budget;
static int max_block_enabled;
static size_t max_block;
#else
#define FRONT_BYTES ((size_t)0)
#define BACK_BYTES ((size_t)0)
#endif

#define OVERHEAD (sizeof(MemoryHeader) + FRONT_BYTES + BACK_BYTES)

/* This arithmetic is shared by all tracked allocation and resize paths. */
static int valid_size(size_t size, size_t previous)
{
    if (size > stats.largest_request)
        stats.largest_request = size;
    if (size > WHDF_RUNTIME_LIMIT - OVERHEAD ||
        size > WHDF_SIZE_MAX - (stats.live_bytes - previous)) {
        stats.failures++;
        stats.last_failed_request = size;
        return 0;
    }
    return 1;
}

static void failed(size_t size)
{
    if (size > stats.largest_request)
        stats.largest_request = size;
    stats.failures++;
    stats.last_failed_request = size;
}

static void update_peaks(void)
{
    stats.bookkeeping_bytes = stats.live_blocks * OVERHEAD;
    if (stats.live_bytes > stats.peak_bytes)
        stats.peak_bytes = stats.live_bytes;
    if (stats.bookkeeping_bytes > stats.peak_bookkeeping_bytes)
        stats.peak_bookkeeping_bytes = stats.bookkeeping_bytes;
}

static unsigned char *payload(MemoryHeader *header)
{
    return (unsigned char *)header + sizeof(MemoryHeader) + FRONT_BYTES;
}

#if WHDF_MEMDEBUG
/*
 * Look up the pointer before reading its metadata. Subtracting a prefix from
 * an unknown or freed pointer would itself access unowned memory. Traversal
 * touches only live project headers; freed addresses are compared, never read.
 */
static MemoryHeader **find_link(const void *ptr)
{
    MemoryHeader **link = &live;
    while (*link != NULL && payload(*link) != ptr)
        link = &(*link)->info.next;
    return link;
}

static void diagnostic(const char *kind, const MemoryHeader *header)
{
    stats.errors++;
    if (header == NULL) {
        fprintf(stderr, "WHDF memory: %s (pointer not live)\n", kind);
    } else {
        fprintf(stderr, "WHDF memory: %s id=%lu bytes=%lu at %s:%lu owner=%s\n",
                kind, header->info.id, (unsigned long)header->info.size,
                header->info.file, header->info.line,
                header->info.owner != NULL ? header->info.owner : "-");
    }
}

static void set_guards(MemoryHeader *header)
{
    memset(payload(header) - FRONT_BYTES, 0xa5, FRONT_BYTES);
    memset(payload(header) + header->info.size, 0x5a, BACK_BYTES);
}

/* Check guards before resize/free while size and ownership are still valid. */
static int check_guards(MemoryHeader *header)
{
    size_t i;
    int bad = 0;
    for (i = 0; i < FRONT_BYTES; ++i) {
        if ((payload(header) - FRONT_BYTES)[i] != 0xa5) {
            diagnostic("front guard damaged", header);
            bad = 1;
            break;
        }
    }
    for (i = 0; i < BACK_BYTES; ++i) {
        if (payload(header)[header->info.size + i] != 0x5a) {
            diagnostic("back guard damaged", header);
            bad = 1;
            break;
        }
    }
    return bad;
}

static int permitted(size_t size, size_t previous)
{
    if (!valid_size(size, previous))
        return 0;
    if ((budget_enabled && stats.live_bytes - previous + size > budget) ||
        (max_block_enabled && size > max_block)) {
        failed(size);
        return 0;
    }
    if (fail_enabled) {
        if (fail_countdown == 0) {
            if (!fail_persistent)
                fail_enabled = 0;
            failed(size);
            return 0;
        }
        fail_countdown--;
    }
    return 1;
}

/*
 * Metadata strings are borrowed and must outlive the block. IDs are never
 * reused, including after resetting counters, so checkpoints cannot confuse
 * a freed allocation with another one at the same address.
 */
void *whdf_malloc_at(size_t size, const char *file, unsigned long line,
                     const char *owner)
{
    MemoryHeader *header;
    if (size == 0)
        return NULL;
    if (!permitted(size, 0))
        return NULL;
    if (next_id == ULONG_MAX) {
        failed(size);
        return NULL;
    }
    header = malloc(OVERHEAD + size);
    if (header == NULL) {
        failed(size);
        return NULL;
    }
    header->info.size = size;
    header->info.file = file != NULL ? file : "?";
    header->info.line = line;
    header->info.owner = owner;
    header->info.id = ++next_id;
    header->info.next = live;
    live = header;
    set_guards(header);
    stats.allocations++;
    stats.live_blocks++;
    stats.live_bytes += size;
    update_peaks();
    return payload(header);
}

void *whdf_calloc_at(size_t count, size_t size, const char *file,
                     unsigned long line, const char *owner)
{
    void *ptr;
    if (size != 0 && count > WHDF_SIZE_MAX / size) {
        failed(WHDF_SIZE_MAX);
        return NULL;
    }
    ptr = whdf_malloc_at(count * size, file, line, owner);
    if (ptr != NULL)
        memset(ptr, 0, count * size);
    return ptr;
}

void *whdf_realloc_at(void *ptr, size_t size, const char *file,
                      unsigned long line, const char *owner)
{
    MemoryHeader **link;
    MemoryHeader *old;
    MemoryHeader *replacement;
    size_t old_size;
    if (ptr == NULL)
        return whdf_malloc_at(size, file, line, owner);
    if (size == 0) {
        whdf_free(ptr);
        return NULL;
    }
    link = find_link(ptr);
    old = *link;
    if (old == NULL) {
        diagnostic("invalid realloc", NULL);
        return NULL;
    }
    if (check_guards(old))
        return NULL;
    old_size = old->info.size;
    if (!permitted(size, old_size))
        return NULL;
    /*
     * Debug always moves, exposing stale borrowed pointers deterministically.
     * Keep the old block live until success. Profile/release use runtime realloc
     * so debug copy overhead cannot distort profiling or release measurements.
     * This transient second block is diagnostic overhead, not requested live RAM.
     */
    replacement = malloc(OVERHEAD + size);
    if (replacement == NULL) {
        failed(size);
        return NULL;
    }
    replacement->info = old->info;
    replacement->info.size = size;
    replacement->info.file = file != NULL ? file : "?";
    replacement->info.line = line;
    if (owner != NULL)
        replacement->info.owner = owner;
    memcpy(payload(replacement), ptr, size < old_size ? size : old_size);
    set_guards(replacement);
    *link = replacement;
    free(old);
    stats.live_bytes = stats.live_bytes - old_size + size;
    stats.reallocations++;
    update_peaks();
    return payload(replacement);
}

char *whdf_strdup_at(const char *text, const char *file, unsigned long line,
                      const char *owner)
{
    size_t length;
    char *ptr;
    if (text == NULL)
        return NULL;
    length = strlen(text);
    if (length == WHDF_SIZE_MAX) {
        failed(length);
        return NULL;
    }
    ptr = whdf_malloc_at(length + 1, file, line, owner);
    if (ptr != NULL)
        memcpy(ptr, text, length + 1);
    return ptr;
}

void whdf_free(void *ptr)
{
    MemoryHeader **link;
    MemoryHeader *header;
    if (ptr == NULL)
        return;
    link = find_link(ptr);
    header = *link;
    if (header == NULL) {
        diagnostic("invalid free or double free", NULL);
        return;
    }
    (void)check_guards(header);
    *link = header->info.next;
    stats.live_bytes -= header->info.size;
    stats.live_blocks--;
    stats.releases++;
    update_peaks();
    free(header);
}

size_t whdf_mem_check(void)
{
    MemoryHeader *header;
    size_t bad = 0;
    for (header = live; header != NULL; header = header->info.next)
        bad += (size_t)check_guards(header);
    return bad;
}

size_t whdf_mem_report(FILE *stream)
{
    MemoryHeader *header;
    if (stream == NULL)
        stream = stderr;
    for (header = live; header != NULL; header = header->info.next) {
        fprintf(stream, "WHDF live id=%lu bytes=%lu at %s:%lu owner=%s\n",
                header->info.id, (unsigned long)header->info.size,
                header->info.file, header->info.line,
                header->info.owner != NULL ? header->info.owner : "-");
    }
    return stats.live_blocks;
}

size_t whdf_mem_snapshot(WHDF_MemoryIdentity *entries, size_t capacity)
{
    MemoryHeader *header;
    size_t count = 0;
    for (header = live; header != NULL; header = header->info.next) {
        if (entries != NULL && count < capacity) {
            entries[count].id = header->info.id;
            entries[count].size = header->info.size;
        }
        count++;
    }
    return count;
}

int whdf_mem_matches(const WHDF_MemoryIdentity *entries, size_t count)
{
    MemoryHeader *header;
    size_t i;
    if (count != stats.live_blocks || (count != 0 && entries == NULL))
        return 0;
    for (i = 0; i < count; ++i) {
        size_t j;
        /* Reject duplicate supplied IDs rather than matching one block twice. */
        for (j = 0; j < i; ++j)
            if (entries[i].id == entries[j].id)
                return 0;
        for (header = live; header != NULL; header = header->info.next)
            if (entries[i].id == header->info.id &&
                entries[i].size == header->info.size)
                break;
        if (header == NULL)
            return 0;
    }
    return 1;
}

void whdf_mem_fail_after(size_t n, int persistent)
{
    fail_enabled = 1;
    fail_countdown = n;
    fail_persistent = persistent != 0;
}

void whdf_mem_clear_failure(void) { fail_enabled = 0; }
void whdf_mem_set_budget(size_t bytes) { budget_enabled = 1; budget = bytes; }
void whdf_mem_clear_budget(void) { budget_enabled = 0; }
void whdf_mem_set_max_block(size_t bytes)
{
    max_block_enabled = 1;
    max_block = bytes;
}
void whdf_mem_clear_max_block(void) { max_block_enabled = 0; }

#else /* profiling: only size metadata, never a live registry or guards */

void *whdf_malloc(size_t size)
{
    MemoryHeader *header;
    if (size == 0)
        return NULL;
    if (!valid_size(size, 0))
        return NULL;
    header = malloc(OVERHEAD + size);
    if (header == NULL) {
        failed(size);
        return NULL;
    }
    header->info.size = size;
    stats.allocations++;
    stats.live_blocks++;
    stats.live_bytes += size;
    update_peaks();
    return payload(header);
}

void *whdf_calloc(size_t count, size_t size)
{
    void *ptr;
    if (size != 0 && count > WHDF_SIZE_MAX / size) {
        failed(WHDF_SIZE_MAX);
        return NULL;
    }
    ptr = whdf_malloc(count * size);
    if (ptr != NULL)
        memset(ptr, 0, count * size);
    return ptr;
}

void whdf_free(void *ptr)
{
    MemoryHeader *header;
    if (ptr == NULL)
        return;
    header = (MemoryHeader *)ptr - 1;
    stats.live_bytes -= header->info.size;
    stats.live_blocks--;
    stats.releases++;
    update_peaks();
    free(header);
}

void *whdf_realloc(void *ptr, size_t size)
{
    MemoryHeader *header;
    MemoryHeader *replacement;
    size_t previous;
    if (ptr == NULL)
        return whdf_malloc(size);
    if (size == 0) {
        whdf_free(ptr);
        return NULL;
    }
    header = (MemoryHeader *)ptr - 1;
    previous = header->info.size;
    if (!valid_size(size, previous))
        return NULL;
    replacement = realloc(header, OVERHEAD + size);
    if (replacement == NULL) {
        failed(size);
        return NULL;
    }
    replacement->info.size = size;
    stats.live_bytes = stats.live_bytes - previous + size;
    stats.reallocations++;
    update_peaks();
    return payload(replacement);
}

char *whdf_strdup(const char *text)
{
    size_t length;
    char *ptr;
    if (text == NULL)
        return NULL;
    length = strlen(text);
    if (length == WHDF_SIZE_MAX) {
        failed(length);
        return NULL;
    }
    ptr = whdf_malloc(length + 1);
    if (ptr != NULL)
        memcpy(ptr, text, length + 1);
    return ptr;
}
#endif

WHDF_MemoryStats whdf_mem_stats(void) { return stats; }

int whdf_mem_reset(void)
{
    if (stats.live_blocks != 0)
        return 0;
    memset(&stats, 0, sizeof stats);
#if WHDF_MEMDEBUG
    whdf_mem_clear_failure();
    whdf_mem_clear_budget();
    whdf_mem_clear_max_block();
#endif
    return 1;
}

#else /* release: no tracking code, objects, headers or strings */

void *whdf_malloc(size_t size)
{
    return size != 0 && size <= WHDF_RUNTIME_LIMIT ? malloc(size) : NULL;
}

void *whdf_calloc(size_t count, size_t size)
{
    if (count == 0 || size == 0 || count > WHDF_RUNTIME_LIMIT / size)
        return NULL;
    return calloc(count, size);
}

void whdf_free(void *ptr) { free(ptr); }

void *whdf_realloc(void *ptr, size_t size)
{
    if (size == 0) {
        free(ptr);
        return NULL;
    }
    if (size > WHDF_RUNTIME_LIMIT) return NULL;
    return realloc(ptr, size);
}

char *whdf_strdup(const char *text)
{
    size_t length;
    char *ptr;
    if (text == NULL)
        return NULL;
    length = strlen(text);
    if (length >= WHDF_RUNTIME_LIMIT)
        return NULL;
    ptr = malloc(length + 1);
    if (ptr != NULL)
        memcpy(ptr, text, length + 1);
    return ptr;
}
#endif
