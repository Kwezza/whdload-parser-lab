/*
 * Memory contract tests, shared by Windows and the 68000. Negative scenarios
 * run in separate processes and return 20 only when the named detector fires.
 * A successful normal run requires no outstanding blocks or diagnostic errors.
 * Synthetic jobs below test allocator ownership, not a future parser/catalogue.
 */
#include "memory.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static unsigned long checks;
static unsigned long failures;
#define CHECK(expr) do { \
    checks++; \
    if (!(expr)) { \
        fprintf(stderr, "FAIL line %lu: %s\n", (unsigned long)__LINE__, #expr); \
        failures++; \
    } \
} while (0)

static int basic_contract(void)
{
    unsigned char *p;
    unsigned char *q;
    char *copy;
    size_t i;
    volatile size_t impossible = (size_t)-1;
    struct AlignmentProbe { char byte; WHDF_MemoryAlignment value; };
    size_t alignment = offsetof(struct AlignmentProbe, value);

    CHECK(whdf_malloc(0) == NULL);
    CHECK(whdf_calloc(0, 8) == NULL);
    CHECK(whdf_calloc(8, 0) == NULL);
    CHECK(whdf_calloc(impossible, 2) == NULL);
    CHECK(whdf_malloc(impossible) == NULL);
    CHECK(whdf_calloc(1, impossible) == NULL);
    CHECK(whdf_realloc(NULL, impossible) == NULL);
    CHECK(whdf_realloc(NULL, 0) == NULL);
    CHECK(whdf_strdup(NULL) == NULL);
    whdf_free(NULL);
    copy = whdf_strdup("");
    CHECK(copy != NULL && copy[0] == '\0');
    whdf_free(copy);
    copy = whdf_strdup("owned copy");
    CHECK(copy != NULL && strcmp(copy, "owned copy") == 0);
    whdf_free(copy);

    /* Write every supported widest scalar through the returned pointer. */
    p = whdf_malloc(sizeof(WHDF_MemoryAlignment));
    CHECK(p != NULL);
    if (p == NULL)
        return 0;
    CHECK((uintptr_t)p % alignment == 0);
    ((WHDF_MemoryAlignment *)p)->floating = 1.25L;
    CHECK(((WHDF_MemoryAlignment *)p)->floating == 1.25L);
    ((WHDF_MemoryAlignment *)p)->integer = 1234567;
    CHECK(((WHDF_MemoryAlignment *)p)->integer == 1234567);
    whdf_free(p);

    /* Vary lengths to expose odd-size padding and alignment mistakes. */
    for (i = 1; i <= 65; ++i) {
        p = whdf_calloc(i, 1);
        CHECK(p != NULL);
        if (p == NULL)
            return 0;
        CHECK((uintptr_t)p % alignment == 0);
        CHECK(p[0] == 0 && p[i - 1] == 0);
        memset(p, 0x31, i);
        q = whdf_realloc(p, i + 79);
        CHECK(q != NULL);
        if (q == NULL) {
            whdf_free(p);
            return 0;
        }
#if WHDF_MEMDEBUG
        CHECK(q != p); /* Debug deliberately moves; other modes may stay put. */
#endif
        p = q;
        CHECK((uintptr_t)p % alignment == 0);
        CHECK(p[0] == 0x31 && p[i - 1] == 0x31);
        q = whdf_realloc(p, i);
        CHECK(q != NULL);
        if (q == NULL) {
            whdf_free(p);
            return 0;
        }
        p = q;
        CHECK(p[0] == 0x31 && p[i - 1] == 0x31);
        q = whdf_realloc(p, impossible);
        CHECK(q == NULL);
        CHECK(p[0] == 0x31 && p[i - 1] == 0x31);
        CHECK(whdf_realloc(p, 0) == NULL);
    }
    p = whdf_realloc(NULL, 9);
    CHECK(p != NULL);
    if (p != NULL) {
        p[0] = 0x71;
        /* Host exercises a runtime rejection. Native protects the legacy pool
         * allocator from extreme address-space-sized requests at its boundary. */
        CHECK(whdf_realloc(p, impossible / 2) == NULL);
        CHECK(p[0] == 0x71);
    }
    whdf_free(p);
    return 1;
}

#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
static void accounting(void)
{
    WHDF_MemoryStats s;
    unsigned char *p;
    unsigned char *q;
    unsigned char *grown;
    volatile size_t impossible = (size_t)-1;
    CHECK(whdf_mem_reset());
    p = whdf_malloc(11);
    q = whdf_calloc(3, 7);
    CHECK(p != NULL && q != NULL);
    if (p == NULL || q == NULL) {
        whdf_free(p); whdf_free(q);
        return;
    }
    s = whdf_mem_stats();
    CHECK(s.allocations == 2 && s.live_blocks == 2);
    CHECK(s.live_bytes == 32 && s.peak_bytes == 32);
    CHECK(s.largest_request == 21 && s.failures == 0);
    CHECK(s.bookkeeping_bytes > 0 && s.peak_bookkeeping_bytes == s.bookkeeping_bytes);
    CHECK(!whdf_mem_reset());
    grown = whdf_realloc(p, 40);
    CHECK(grown != NULL);
    if (grown == NULL) {
        whdf_free(p); whdf_free(q);
        return;
    }
    p = grown;
    s = whdf_mem_stats();
    CHECK(s.reallocations == 1 && s.allocations == 2 && s.live_bytes == 61);
    CHECK(s.peak_bytes == 61 && s.largest_request == 40);
    CHECK(whdf_realloc(q, impossible) == NULL);
    s = whdf_mem_stats();
    CHECK(s.live_bytes == 61 && s.live_blocks == 2 && s.reallocations == 1);
    CHECK(s.failures == 1 && s.last_failed_request == impossible);
    whdf_free(p); whdf_free(q);
    s = whdf_mem_stats();
    CHECK(s.live_bytes == 0 && s.live_blocks == 0 && s.releases == 2);
    CHECK(s.bookkeeping_bytes == 0 && s.peak_bookkeeping_bytes > 0);
    CHECK(whdf_mem_reset());
}
#endif

#if WHDF_MEMDEBUG
typedef struct TestJob {
    char *label;
    void *scratch;
    void *result;
} TestJob;

static void end_job(TestJob *job)
{
    if (job != NULL) {
        whdf_free(job->result);
        whdf_free(job->scratch);
        whdf_free(job->label);
        whdf_free(job);
    }
}

/* Every partial-construction exit unwinds; cancellation uses the same owner. */
static TestJob *begin_job(void)
{
    TestJob *job = whdf_calloc(1, sizeof *job);
    void *grown;
    if (job == NULL)
        return NULL;
    job->label = whdf_strdup("test job");
    if (job->label == NULL) { end_job(job); return NULL; }
    job->scratch = whdf_malloc(53);
    if (job->scratch == NULL) { end_job(job); return NULL; }
    job->result = whdf_malloc(17);
    if (job->result == NULL) { end_job(job); return NULL; }
    grown = whdf_realloc(job->result, 43);
    if (grown == NULL) { end_job(job); return NULL; }
    job->result = grown;
    return job;
}

static void debug_contract(void)
{
    unsigned char *p;
    void *q;
    void *optional;
    TestJob *job;
    WHDF_MemoryIdentity baseline[1];
    WHDF_MemoryIdentity duplicate[2];
    WHDF_MemoryStats before;
    WHDF_MemoryStats after;
    unsigned long i;
    unsigned long step;
    size_t byte_budget;
    size_t complete_bytes;
    int persistent;

    CHECK(whdf_mem_reset());
    p = whdf_malloc_owned(32, "retained-reference");
    CHECK(p != NULL);
    if (p == NULL)
        return;
    memset(p, 0x6b, 32);
    CHECK(whdf_mem_snapshot(NULL, 0) == 1);
    CHECK(whdf_mem_snapshot(baseline, 1) == 1);
    CHECK(whdf_mem_matches(baseline, 1));
    CHECK(!whdf_mem_matches(NULL, 1));
    before = whdf_mem_stats();
    whdf_mem_fail_after(0, 0);
    CHECK(whdf_realloc(p, 64) == NULL);
    after = whdf_mem_stats();
    CHECK(after.live_bytes == before.live_bytes && after.reallocations == before.reallocations);
    CHECK(after.failures == before.failures + 1 && p[31] == 0x6b);
    CHECK(whdf_mem_matches(baseline, 1));
    q = whdf_malloc(8); /* single failure must not poison the next attempt */
    CHECK(q != NULL);
    whdf_free(q);

    whdf_mem_fail_after(0, 1);
    CHECK(whdf_malloc(8) == NULL);
    CHECK(whdf_strdup("no") == NULL);
    CHECK(whdf_calloc(2, 4) == NULL);
    CHECK(whdf_realloc(p, 64) == NULL && p[31] == 0x6b);
    whdf_mem_clear_failure();
    CHECK(whdf_mem_matches(baseline, 1));

    /* Budget uses final live bytes: shrinking an over-budget block is allowed
     * only once its new size fits. Failed growth leaves accounting untouched. */
    whdf_mem_set_budget(40);
    CHECK(whdf_malloc(9) == NULL);
    q = whdf_malloc(8);
    CHECK(q != NULL);
    CHECK(whdf_realloc(p, 33) == NULL);
    whdf_free(q);
    q = whdf_realloc(p, 40);
    CHECK(q != NULL);
    if (q != NULL) p = q;
    CHECK(whdf_mem_stats().live_bytes == 40);
    whdf_mem_set_budget(0);
    CHECK(whdf_malloc(1) == NULL);
    whdf_mem_clear_budget();
    whdf_free(p);
    CHECK(!whdf_mem_matches(baseline, 1));

    /* An equal-byte replacement is not the same checkpoint allocation. */
    p = whdf_malloc(32);
    CHECK(p != NULL && !whdf_mem_matches(baseline, 1));
    whdf_mem_snapshot(duplicate, 1);
    q = whdf_malloc(32);
    duplicate[1] = duplicate[0];
    CHECK(!whdf_mem_matches(duplicate, 2));
    whdf_free(q); whdf_free(p);

    p = whdf_malloc_owned(32, "retained-reference");
    CHECK(p != NULL);
    if (p == NULL) return;
    memset(p, 0x6b, 32);
    whdf_mem_snapshot(baseline, 1);
    /* Sweep every allocation, including resize, in a multi-owner fixture. */
    for (persistent = 0; persistent <= 1; ++persistent) {
        for (step = 0; step < 5; ++step) {
            before = whdf_mem_stats();
            whdf_mem_fail_after((size_t)step, persistent);
            job = begin_job();
            CHECK(job == NULL);
            whdf_mem_clear_failure();
            CHECK(whdf_mem_matches(baseline, 1));
            CHECK(p[0] == 0x6b && p[31] == 0x6b);
            after = whdf_mem_stats();
            CHECK(after.failures == before.failures + 1);
        }
        whdf_mem_fail_after(5, persistent);
        job = begin_job();
        CHECK(job != NULL);
        whdf_mem_clear_failure();
        end_job(job);
        CHECK(whdf_mem_matches(baseline, 1));
    }

    /* Cover every requested-byte budget across partial construction and resize,
     * while the last valid owner's identity and contents remain unchanged. */
    complete_bytes = 32 + sizeof(TestJob) + sizeof("test job") + 53 + 43;
    for (byte_budget = 0; byte_budget <= complete_bytes; ++byte_budget) {
        whdf_mem_set_budget(byte_budget);
        job = begin_job();
        CHECK((job != NULL) == (byte_budget == complete_bytes));
        end_job(job);
        CHECK(whdf_mem_matches(baseline, 1));
        CHECK(p[31] == 0x6b);
    }
    whdf_mem_clear_budget();

    /* Exercise optional-resource release and exactly one caller-owned retry. */
    optional = whdf_malloc(64);
    CHECK(optional != NULL);
    whdf_mem_set_budget(128);
    q = whdf_malloc(64);
    CHECK(q == NULL);
    whdf_free(optional);
    q = whdf_malloc(64);
    CHECK(q != NULL);
    whdf_free(q);
    whdf_mem_clear_budget();
    whdf_mem_fail_after(0, 1);
    q = whdf_malloc(64);
    if (q == NULL) q = whdf_malloc(64);
    CHECK(q == NULL);
    whdf_mem_clear_failure();
    CHECK(whdf_mem_matches(baseline, 1));

    /* Stress ordinary ownership/cancellation now; search/profile stress must
     * wait for those modules instead of pretending these are real queries. */
    for (i = 0; i < 10000; ++i) {
        q = whdf_malloc(1 + (size_t)(i % 127));
        CHECK(q != NULL);
        whdf_free(q);
    }
    for (i = 0; i < 1000; ++i) {
        job = begin_job();
        CHECK(job != NULL);
        end_job(job);
    }
    CHECK(whdf_mem_matches(baseline, 1));
    CHECK(whdf_mem_check() == 0);

    /* Report to the caller's stream: the host harness verifies all fields.
     * No tmpfile dependence on restricted Windows or Amiga scratch volumes. */
    CHECK(whdf_mem_report(stdout) == 1);
    whdf_free(p);
    CHECK(whdf_mem_matches(NULL, 0));
    CHECK(whdf_mem_report(NULL) == 0);
    CHECK(whdf_mem_stats().errors == 0);
}

static int negative(const char *name)
{
    unsigned char *p;
    int stack_value = 1;
    int detected = 0;
    CHECK(whdf_mem_reset());
    p = whdf_malloc_owned(8, "intentional-negative");
    if (p == NULL) return 1;
    if (strcmp(name, "leak") == 0) {
        detected = whdf_mem_report(NULL) == 1;
    } else if (strcmp(name, "front") == 0) {
        p[-1] = 0;
        detected = whdf_mem_check() == 1;
        p[-1] = 0xa5;
    } else if (strcmp(name, "back") == 0) {
        p[8] = 0;
        detected = whdf_mem_check() == 1;
        p[8] = 0x5a;
    } else if (strcmp(name, "free-guard") == 0) {
        p[8] = 0;
        whdf_free(p);
        p = NULL;
        detected = whdf_mem_stats().errors == 1;
    } else if (strcmp(name, "realloc-guard") == 0) {
        p[8] = 0;
        detected = whdf_realloc(p, 16) == NULL &&
                   whdf_mem_stats().errors == 1 && whdf_mem_stats().live_bytes == 8;
        p[8] = 0x5a;
    } else if (strcmp(name, "unknown") == 0) {
        whdf_free(&stack_value);
        detected = whdf_mem_stats().errors == 1;
    } else if (strcmp(name, "unknown-realloc") == 0) {
        detected = whdf_realloc(&stack_value, 8) == NULL && whdf_mem_stats().errors == 1;
    } else if (strcmp(name, "double") == 0) {
        whdf_free(p);
        whdf_free(p); /* no intervening allocation: address cannot be reused */
        p = NULL;
        detected = whdf_mem_stats().errors == 1;
    }
    whdf_free(p);
    if (!detected || whdf_mem_stats().live_blocks != 0)
        return 1;
    printf("EXPECTED DETECTOR: %s\n", name);
    return 20;
}
#endif

int main(int argc, char **argv)
{
#if WHDF_MEMDEBUG
    if (argc == 3 && strcmp(argv[1], "--negative") == 0)
        return negative(argv[2]);
#else
    (void)argv;
#endif
    if (argc != 1)
        return 1;
    (void)basic_contract();
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    CHECK(whdf_mem_stats().live_blocks == 0);
    accounting();
#endif
#if WHDF_MEMDEBUG
    debug_contract();
#endif
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    CHECK(whdf_mem_stats().live_blocks == 0);
    CHECK(whdf_mem_stats().errors == 0);
#endif
    printf("memory tests: %lu checks, %lu failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
