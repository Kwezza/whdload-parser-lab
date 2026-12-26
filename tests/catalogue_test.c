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
        for (i = 0; i < info.variant_count; ++i)
            CHECK(whdf_catalogue_archive_name(catalogue, i,
                  (unsigned char *)name, sizeof(name), &written));
#if WHDF_MEMDEBUG
        for (i = 0; i <= 8; ++i) {
            whdf_mem_fail_after((size_t)i, 0);
            CHECK(whdf_catalogue_open(argv[4], &probe) ==
                  WHDF_CAT_OK || whdf_mem_stats().failures != 0);
            whdf_mem_clear_failure();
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
        cancel.job = job;
        CHECK(whdf_job_step(job, 1) == WHDF_CANCELLED);
        CHECK(whdf_job_end(&job));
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
        whdf_catalogue_io_reset();
        fault.close = NULL;
        fault.rename = failed_rename;
        whdf_catalogue_io_set(&fault);
        CHECK(whdf_catalogue_build(&options) != WHDF_CAT_OK);
        whdf_catalogue_io_reset();
        CHECK(whdf_catalogue_verify(argv[4]) == WHDF_CAT_OK);
    }
#endif
#if WHDF_MEMPROFILE || WHDF_MEMDEBUG
    CHECK(whdf_mem_stats().live_blocks == 0);
#endif
    printf("catalogue tests: %d failures\n", failures);
    return failures ? 20 : 0;
}
