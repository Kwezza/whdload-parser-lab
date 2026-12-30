/*
 * Catalogue resident-reader smoke and recovery regressions. The independent
 * Python verifier supplies full all-pack semantic and byte evidence.
 */
#include "catalogue.h"
#include "catalogue_io.h"
#include "memory.h"
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "catalogue check failed at line %d: %s\n", __LINE__, #test); \
    ++failures; } } while (0)

    static int same_file_bytes(const char *left, const char *right)
    {
        unsigned char a[512], b[512];
        size_t ac, bc;
        FILE *fa = fopen(left, "rb"), *fb = fopen(right, "rb");
        if (!fa || !fb) {
            if (fa) fclose(fa);
            if (fb) fclose(fb);
            return 0;
        }
        do {
            ac = fread(a, 1, sizeof(a), fa);
            bc = fread(b, 1, sizeof(b), fb);
            if (ac != bc || memcmp(a, b, ac) != 0) {
                fclose(fa); fclose(fb);
                return 0;
            }
        } while (ac != 0);
        if (ferror(fa) || ferror(fb) || fclose(fa) || fclose(fb))
            return 0;
        return 1;
    }

#if !WHDF_MEMDEBUG
static int copy_file_bytes(const char *source, const char *target)
{
    unsigned char bytes[512];
    size_t count;
    FILE *input = fopen(source, "rb"), *output = fopen(target, "wb");
    if (!input || !output) {
        if (input) fclose(input);
        if (output) fclose(output);
        return 0;
    }
    while ((count = fread(bytes, 1, sizeof(bytes), input)) != 0)
        if (fwrite(bytes, 1, count, output) != count) {
            fclose(input); fclose(output);
            return 0;
        }
    {
        int input_error = ferror(input);
        int input_close = fclose(input);
        int output_close = fclose(output);
        return !input_error && input_close == 0 && output_close == 0;
    }
}

static int copy_file_bad_magic(const char *source, const char *target)
{
    unsigned char bytes[512];
    size_t count;
    int first = 1;
    FILE *input = fopen(source, "rb"), *output = fopen(target, "wb");
    if (!input || !output) {
        if (input) fclose(input);
        if (output) fclose(output);
        return 0;
    }
    while ((count = fread(bytes, 1, sizeof(bytes), input)) != 0) {
        if (first && count) {
            bytes[0] = 0;
            first = 0;
        }
        if (fwrite(bytes, 1, count, output) != count) {
            fclose(input); fclose(output);
            return 0;
        }
    }
    {
        int input_error = ferror(input);
        int input_close = fclose(input);
        int output_close = fclose(output);
        return !first && !input_error &&
               input_close == 0 && output_close == 0;
    }
}
#endif

static void synthetic_bytes(void)
{
    unsigned char bytes[4] = {0x12, 0x34, 0x56, 0x78};
    CHECK(whdf_be16(bytes) == 0x1234u);
    CHECK(whdf_be32(bytes) == 0x12345678UL);
    whdf_put_be32(bytes, 0xfedcba98UL);
    CHECK(memcmp(bytes, "\xfe\xdc\xba\x98", 4) == 0);
    CHECK(whdf_catalogue_crc32((const unsigned char *)"123456789", 9) ==
          0xcbf43926UL);
}

typedef struct CancelObserver {
    WHDF_Job *job;
    unsigned long events;
    int cancel_at;
} CancelObserver;

typedef struct CancelControl {
    unsigned long calls, cancel_at;
} CancelControl;

static int cancel_control(void *opaque)
{
    CancelControl *control = (CancelControl *)opaque;
    return ++control->calls >= control->cancel_at;
}

static int cancel_event(void *opaque, const WHDF_Event *event)
{
    CancelObserver *observer = (CancelObserver *)opaque;
    if (event->kind == WHDF_EVENT_PROGRESS && ++observer->events ==
            (unsigned long)observer->cancel_at)
        whdf_job_cancel(observer->job);
    return 0;
}

static int never_cancel(void *opaque)
{
    (void)opaque;
    return 0;
}

#if !WHDF_MEMDEBUG
static size_t partial_read(void *opaque, void *buffer, size_t size,
                           size_t count, FILE *file)
{
    (void)opaque;
    (void)size;
    if (count == 0)
        return 0;
    return fread(buffer, 1, 1, file);
}

static size_t failed_write(void *opaque, const void *buffer, size_t size,
                           size_t count, FILE *file)
{
    (void)opaque; (void)buffer; (void)size; (void)count; (void)file;
    return 0;
}

static int failed_flush(void *opaque, FILE *file)
{
    (void)opaque; (void)file;
    return EOF;
}

static int failed_close(void *opaque, FILE *file)
{
    (void)opaque;
    (void)fclose(file);
    return EOF;
}

static int failed_rename(void *opaque, const char *old_path,
                         const char *new_path)
{
    (void)opaque; (void)old_path; (void)new_path;
    return -1;
}

typedef struct RenameFault {
    unsigned int calls, fail_at;
} RenameFault;

static int staged_rename(void *opaque, const char *old_path,
                         const char *new_path)
{
    RenameFault *fault = (RenameFault *)opaque;
    if (++fault->calls == fault->fail_at)
        return -1;
    return rename(old_path, new_path);
}

typedef struct CloseFault {
    const char *path, *mode;
    FILE *target;
    unsigned int matches, fail_match, calls;
    int closed;
} CloseFault;

static int path_ends_with(const char *path, const char *suffix)
{
    size_t path_length = strlen(path), suffix_length = strlen(suffix);
    return path_length >= suffix_length &&
           strcmp(path + path_length - suffix_length, suffix) == 0;
}

static FILE *tracked_open(void *opaque, const char *path, const char *mode)
{
    CloseFault *fault = (CloseFault *)opaque;
    FILE *file = fopen(path, mode);
    if (file && path_ends_with(path, fault->path) &&
        strcmp(mode, fault->mode) == 0 &&
        ++fault->matches == fault->fail_match)
        fault->target = file;
    return file;
}

static int tracked_close(void *opaque, FILE *file)
{
    CloseFault *fault = (CloseFault *)opaque;
    if (file == fault->target) {
        ++fault->calls;
        if (!fault->closed) {
            fault->closed = 1;
            fclose(file);
        }
        return EOF;
    }
    return fclose(file);
}

typedef struct CancelOpen {
    const char *path, *mode;
    WHDF_Job *job;
    unsigned int calls;
} CancelOpen;

static FILE *cancel_open(void *opaque, const char *path, const char *mode)
{
    CancelOpen *cancel = (CancelOpen *)opaque;
    FILE *file = fopen(path, mode);
    if (file && path_ends_with(path, cancel->path) &&
        strcmp(mode, cancel->mode) == 0 && !cancel->calls++) {
        whdf_job_cancel(cancel->job);
    }
    return file;
}
#endif

int main(int argc, char **argv)
{
    WHDF_Catalogue *catalogue = NULL;
#if WHDF_MEMDEBUG
    WHDF_Catalogue *probe = NULL;
#endif
    WHDF_CatalogueInfo info;
    WHDF_CatalogueBuildOptions options;
    char name[1024];
    size_t written;
    unsigned long i;
    WHDF_Job *job = NULL;
    CancelObserver cancel = {NULL, 0, 3};
    WHDF_Observer observer = {&cancel, cancel_event, never_cancel};
    memset(&options, 0, sizeof(options));
    synthetic_bytes();
    if (argc != 5) {
        fprintf(stderr, "usage: catalogue_test defs Pack input.dat output.cat\n");
        return 20;
    }
    options.definitions_directory = argv[1];
    options.pack = argv[2];
    options.dat_path = argv[3];
    options.output_path = argv[4];
    CHECK(whdf_catalogue_build(&options) == WHDF_CAT_OK);
    CHECK(whdf_catalogue_verify(argv[4]) == WHDF_CAT_OK);
    CHECK(whdf_catalogue_open(argv[4], &catalogue) == WHDF_CAT_OK);
    if (catalogue) {
        CHECK(whdf_catalogue_info(catalogue, &info) == WHDF_CAT_OK);
        CHECK(info.variant_count == info.archive_count);
        CHECK(info.title_count <= info.variant_count);
        CHECK(whdf_catalogue_title(catalogue, info.title_count, NULL) ==
              WHDF_CAT_ARGUMENT);
        CHECK(whdf_catalogue_variant(catalogue, info.variant_count, NULL) ==
              WHDF_CAT_ARGUMENT);
        CHECK(whdf_catalogue_archive_name(catalogue, info.variant_count,
              (unsigned char *)name, sizeof(name), &written) == 0);
        CHECK(written == 0);
        for (i = 0; i < info.variant_count; ++i)
            CHECK(whdf_catalogue_archive_name(catalogue, i,
                  (unsigned char *)name, sizeof(name), &written));
#if WHDF_MEMDEBUG
        {
            unsigned int attempted = 0;
            WHDF_CatalogueCode open_code;
            do {
                whdf_mem_fail_after((size_t)attempted, 0);
                open_code = whdf_catalogue_open(argv[4], &probe);
                CHECK(probe == NULL || open_code == WHDF_CAT_OK);
                if (open_code != WHDF_CAT_OK)
                    CHECK(open_code == WHDF_CAT_MEMORY);
                whdf_mem_clear_failure();
                whdf_catalogue_close(&probe);
                ++attempted;
            } while (open_code != WHDF_CAT_OK && attempted < 32);
            CHECK(open_code == WHDF_CAT_OK);
            CHECK(probe == NULL);
        }
        for (i = 0; i < 100; ++i) {
            CHECK(whdf_catalogue_open(argv[4], &probe) == WHDF_CAT_OK);
            whdf_catalogue_close(&probe);
        }
#endif
        CHECK(remove(argv[4]) == 0);
        CHECK(whdf_catalogue_archive_name(catalogue, 0,
              (unsigned char *)name, sizeof(name), &written));
        whdf_catalogue_close(&catalogue);
    }
    CHECK(whdf_catalogue_build(&options) == WHDF_CAT_OK);
    CHECK(whdf_catalogue_build_begin(&options, &observer, &job) == WHDF_MORE);
    if (job) {
        WHDF_Result result = WHDF_ERROR;
        cancel.job = job;
        do {
            result = whdf_job_step(job, 1);
        } while (result == WHDF_MORE && cancel.events < 50);
        CHECK(result == WHDF_CANCELLED);
        CHECK(cancel.events >= (unsigned long)cancel.cancel_at);
        CHECK(whdf_job_end(&job));
    }
    CHECK(whdf_catalogue_build_begin(&options, NULL, &job) == WHDF_MORE);
    if (job) {
        WHDF_Result result = WHDF_ERROR;
        unsigned int steps = 0;
        do {
            result = whdf_job_step(job, 1);
            ++steps;
        } while (result == WHDF_MORE && steps < 4);
        CHECK(result == WHDF_MORE);
        whdf_job_cancel(job);
        CHECK(whdf_job_step(job, 1) == WHDF_CANCELLED);
        CHECK(whdf_job_end(&job));
    }
    {
        CancelControl cancel_verify = {0, 2};
        WHDF_CatalogueControl control = {&cancel_verify, cancel_control};
        CHECK(whdf_catalogue_verify_controlled(argv[4], &control) ==
              WHDF_CAT_CANCELLED);
    }
    if (strcmp(argv[2], "DemosBeta") == 0) {
        char job_output[600], observed_output[600];
        WHDF_Result result = WHDF_ERROR;
        CancelObserver observed = {NULL, 0, 0};
        WHDF_Observer enabled = {&observed, cancel_event, never_cancel};
        snprintf(job_output, sizeof(job_output), "%s.job", argv[4]);
        options.output_path = job_output;
        CHECK(whdf_catalogue_build_begin(&options, NULL, &job) == WHDF_MORE);
        while (job && (result = whdf_job_step(job, 1)) == WHDF_MORE) {}
        CHECK(result == WHDF_DONE);
        CHECK(whdf_job_end(&job));
        options.output_path = argv[4];
        CHECK(same_file_bytes(argv[4], job_output));
        snprintf(observed_output, sizeof(observed_output), "%s.observed",
                 argv[4]);
        options.output_path = observed_output;
        CHECK(whdf_catalogue_build_begin(&options, &enabled, &job) == WHDF_MORE);
        while (job && (result = whdf_job_step(job, 1)) == WHDF_MORE) {}
        CHECK(result == WHDF_DONE);
        CHECK(observed.events != 0);
        CHECK(whdf_job_end(&job));
        CHECK(same_file_bytes(job_output, observed_output));
        options.output_path = argv[4];
    }
    CHECK(whdf_catalogue_verify(argv[4]) == WHDF_CAT_OK);
#if !WHDF_MEMDEBUG
    /* Avoid repeated debug-fault state while the allocator sweep owns controls. */
    {
        WHDF_CatalogueIO fault;
        memset(&fault, 0, sizeof(fault));
        fault.read = partial_read;
        whdf_catalogue_io_set(&fault);
        CHECK(whdf_catalogue_open(argv[4], &catalogue) == WHDF_CAT_IO);
        whdf_catalogue_io_reset();
        fault.read = NULL;
        fault.write = failed_write;
        whdf_catalogue_io_set(&fault);
        CHECK(whdf_catalogue_build(&options) != WHDF_CAT_OK);
        whdf_catalogue_io_reset();
        fault.write = NULL;
        fault.flush = failed_flush;
        whdf_catalogue_io_set(&fault);
        CHECK(whdf_catalogue_build(&options) != WHDF_CAT_OK);
        whdf_catalogue_io_reset();
        fault.flush = NULL;
        fault.close = failed_close;
        whdf_catalogue_io_set(&fault);
        CHECK(whdf_catalogue_open(argv[4], &catalogue) != WHDF_CAT_OK);
        CHECK(catalogue == NULL);
        whdf_catalogue_io_reset();
        fault.close = NULL;
        fault.rename = failed_rename;
        whdf_catalogue_io_set(&fault);
        CHECK(whdf_catalogue_build(&options) != WHDF_CAT_OK);
        whdf_catalogue_io_reset();
        {
            RenameFault rename_fault = {0, 2};
            memset(&fault, 0, sizeof(fault));
            fault.context = &rename_fault;
            fault.rename = staged_rename;
            whdf_catalogue_io_set(&fault);
            CHECK(whdf_catalogue_build(&options) != WHDF_CAT_OK);
            whdf_catalogue_io_reset();
            CHECK(whdf_catalogue_verify(argv[4]) == WHDF_CAT_OK);
        }
        if (strcmp(argv[2], "DemosBeta") == 0) {
            unsigned int mode;
            for (mode = 0; mode < 2; ++mode) {
                char close_output[600], candidate[700];
                CloseFault close_fault;
                WHDF_Result result = WHDF_MORE;
                snprintf(close_output, sizeof(close_output), "%s.close%u",
                         argv[4], mode);
                snprintf(candidate, sizeof(candidate), "candidate.cat");
                memset(&fault, 0, sizeof(fault));
                memset(&close_fault, 0, sizeof(close_fault));
                close_fault.path = candidate;
                close_fault.mode = mode == 0 ? "wb+" : "rb";
                close_fault.fail_match = mode == 0 ? 1 : 2;
                fault.context = &close_fault;
                fault.open = tracked_open;
                fault.close = tracked_close;
                options.output_path = close_output;
                whdf_catalogue_io_set(&fault);
                CHECK(whdf_catalogue_build_begin(&options, NULL, &job) ==
                      WHDF_MORE);
                while (job && (result = whdf_job_step(job, 1)) ==
                       WHDF_MORE) {}
                CHECK(result == WHDF_ERROR);
                CHECK(close_fault.calls == 1);
                CHECK(whdf_job_end(&job));
                whdf_catalogue_io_reset();
                options.output_path = argv[4];
                remove(candidate);
            }
            for (mode = 0; mode < 2; ++mode) {
                char cancel_output[600], candidate[700];
                CancelOpen cancel_open_fault;
                WHDF_Result result = WHDF_MORE;
                snprintf(cancel_output, sizeof(cancel_output), "%s.cancel%u",
                         argv[4], mode);
                snprintf(candidate, sizeof(candidate), "candidate.cat");
                memset(&fault, 0, sizeof(fault));
                memset(&cancel_open_fault, 0, sizeof(cancel_open_fault));
                cancel_open_fault.path = candidate;
                cancel_open_fault.mode = mode == 0 ? "wb+" : "rb";
                options.output_path = cancel_output;
                fault.context = &cancel_open_fault;
                fault.open = cancel_open;
                CHECK(whdf_catalogue_build_begin(&options, NULL, &job) ==
                      WHDF_MORE);
                cancel_open_fault.job = job;
                whdf_catalogue_io_set(&fault);
                while (job && (result = whdf_job_step(job, 1)) ==
                       WHDF_MORE) {}
                CHECK(result == WHDF_CANCELLED);
                CHECK(cancel_open_fault.calls == 1);
                CHECK(whdf_job_end(&job));
                whdf_catalogue_io_reset();
                options.output_path = argv[4];
                remove(candidate);
            }
            {
                char recovery_output[600], backup[650], previous[650];
                char damaged[650];
                RenameFault rename_fault = {0, 2};
                FILE *active;
                CHECK(snprintf(recovery_output, sizeof(recovery_output),
                               "%s.promote-recovery", argv[4]) <
                      (int)sizeof(recovery_output));
                CHECK(snprintf(backup, sizeof(backup), "%s.backup",
                               recovery_output) < (int)sizeof(backup));
                CHECK(snprintf(previous, sizeof(previous), "%s.previous",
                               recovery_output) < (int)sizeof(previous));
                CHECK(snprintf(damaged, sizeof(damaged), "%s.damaged",
                               recovery_output) < (int)sizeof(damaged));
                CHECK(copy_file_bytes(argv[4], backup));
                active = fopen(recovery_output, "wb");
                CHECK(active != NULL);
                if (active) {
                    CHECK(fwrite("corrupt", 1, 7, active) == 7);
                    CHECK(fclose(active) == 0);
                }
                CHECK(whdf_catalogue_verify(recovery_output) ==
                      WHDF_CAT_FORMAT);
                CHECK(copy_file_bad_magic(argv[4], damaged));
                CHECK(copy_file_bytes(damaged, recovery_output));
                CHECK(whdf_catalogue_verify(recovery_output) ==
                      WHDF_CAT_FORMAT);
                memset(&fault, 0, sizeof(fault));
                fault.context = &rename_fault;
                fault.rename = staged_rename;
                options.output_path = recovery_output;
                whdf_catalogue_io_set(&fault);
                CHECK(whdf_catalogue_build(&options) != WHDF_CAT_OK);
                whdf_catalogue_io_reset();
                CHECK(same_file_bytes(backup, argv[4]));
                CHECK(rename_fault.calls == 3);
                CHECK(same_file_bytes(recovery_output, damaged));
                remove(recovery_output);
                remove(previous);
                remove(backup);
                remove(damaged);
                options.output_path = argv[4];
            }
        }
        CHECK(whdf_catalogue_verify(argv[4]) == WHDF_CAT_OK);
    }
#endif
#if WHDF_MEMDEBUG
    if (strcmp(argv[2], "DemosBeta") == 0) {
        WHDF_CatalogueCode build_code;
        unsigned int attempted = 0;
        do {
            whdf_mem_fail_after((size_t)attempted, 0);
            build_code = whdf_catalogue_build(&options);
            whdf_mem_clear_failure();
            if (build_code != WHDF_CAT_OK &&
                build_code != WHDF_CAT_MEMORY)
                fprintf(stderr, "allocation failure %u returned %d\n",
                        attempted, (int)build_code);
            if (build_code != WHDF_CAT_OK)
                CHECK(build_code == WHDF_CAT_MEMORY);
            CHECK(whdf_catalogue_verify(argv[4]) == WHDF_CAT_OK);
            ++attempted;
        } while (build_code != WHDF_CAT_OK && attempted < 128);
        CHECK(build_code == WHDF_CAT_OK);
        whdf_mem_fail_after(0, 1);
        CHECK(whdf_catalogue_build(&options) == WHDF_CAT_MEMORY);
        whdf_mem_clear_failure();
        whdf_mem_set_budget(0);
        CHECK(whdf_catalogue_build(&options) == WHDF_CAT_MEMORY);
        whdf_mem_clear_budget();
        CHECK(whdf_catalogue_verify(argv[4]) == WHDF_CAT_OK);
    }
#endif
#if WHDF_MEMPROFILE || WHDF_MEMDEBUG
    CHECK(whdf_mem_stats().live_blocks == 0);
#endif
    printf("catalogue tests: %d failures\n", failures);
    return failures ? 20 : 0;
}
