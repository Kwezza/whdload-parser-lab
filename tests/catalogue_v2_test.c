/* Complete v2 candidate, mutation, recovery and fault-injection regressions. */
#include "catalogue.h"
#include "catalogue_io.h"
#include "memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(value) do { if (!(value)) return fail(__LINE__, #value); } while (0)

static int fail(int line, const char *expression)
{
    fprintf(stderr, "catalogue_v2_test failure at line %d: %s\n",
            line, expression);
    return 20;
}

static unsigned long local_crc32(const unsigned char *bytes, size_t length)
{
    unsigned long crc = 0xffffffffUL;
    size_t index;
    unsigned int bit;
    for (index = 0; index < length; ++index) {
        crc ^= bytes[index];
        for (bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^
                ((0UL - (crc & 1UL)) & 0xedb88320UL);
    }
    return crc ^ 0xffffffffUL;
}

static int read_file(const char *path, unsigned char **bytes_out, size_t *length_out)
{
    FILE *file = fopen(path, "rb");
    long length;
    unsigned char *bytes;
    if (!file || fseek(file, 0, SEEK_END) != 0 ||
        (length = ftell(file)) < 0 || fseek(file, 0, SEEK_SET) != 0) {
        if (file)
            fclose(file);
        return 0;
    }
    bytes = (unsigned char *)whdf_malloc((size_t)length + 1);
    if (!bytes) {
        fclose(file);
        return 0;
    }
    if (fread(bytes, 1, (size_t)length, file) != (size_t)length) {
        fclose(file);
        whdf_free(bytes);
        return 0;
    }
    if (fclose(file) != 0) {
        whdf_free(bytes);
        return 0;
    }
    *bytes_out = bytes;
    *length_out = (size_t)length;
    return 1;
}

static int write_file(const char *path, const unsigned char *bytes,
                      size_t length)
{
    FILE *file = fopen(path, "wb");
    int ok = file && fwrite(bytes, 1, length, file) == length;
    if (file && fclose(file) != 0)
        ok = 0;
    return ok;
}

static int same_file(const char *left, const char *right)
{
    unsigned char *a = NULL, *b = NULL;
    size_t al = 0, bl = 0;
    int same = read_file(left, &a, &al) && read_file(right, &b, &bl) &&
               al == bl && memcmp(a, b, al) == 0;
    whdf_free(a);
    whdf_free(b);
    return same;
}

static int file_is(const char *path, const char *text)
{
    FILE *file = fopen(path, "rb");
    size_t length = strlen(text), index;
    int same = file != NULL;
    for (index = 0; same && index < length; ++index)
        same = fgetc(file) == (unsigned char)text[index];
    if (file && same)
        same = fgetc(file) == EOF && !ferror(file);
    if (file && fclose(file) != 0)
        same = 0;
    return same;
}

static unsigned long section_offset(const unsigned char *bytes,
                                    unsigned int wanted)
{
    unsigned int count = whdf_be16(bytes + 14), index;
    for (index = 0; index < count; ++index)
        if (whdf_be16(bytes + 72 + index * 12) == wanted)
            return whdf_be32(bytes + 76 + index * 12);
    return 0xffffffffUL;
}

static int repair_crc(const char *path)
{
    unsigned char *bytes = NULL;
    size_t length = 0;
    unsigned long crc;
    int ok;
    if (!read_file(path, &bytes, &length) || length < 68) {
        whdf_free(bytes);
        return 0;
    }
    bytes[64] = bytes[65] = bytes[66] = bytes[67] = 0;
    crc = local_crc32(bytes, length);
    whdf_put_be32(bytes + 64, crc);
    ok = write_file(path, bytes, length);
    whdf_free(bytes);
    return ok;
}

static int mutate(const char *source, const char *target, unsigned int kind)
{
    unsigned char *bytes = NULL;
    size_t length = 0;
    unsigned long offset;
    int ok = 0;
    if (!read_file(source, &bytes, &length) || length < 192)
        goto done;
    if (kind == 1) {
        offset = section_offset(bytes, 3);
        if (offset == 0xffffffffUL)
            goto done;
        bytes[offset] ^= 1;
    } else if (kind == 2) {
        offset = section_offset(bytes, 10);
        if (offset == 0xffffffffUL || whdf_be32(bytes + offset) == 0)
            goto done;
        bytes[offset + 8] ^= 1;
    } else if (kind == 3) {
        unsigned long cursor, end, count;
        offset = section_offset(bytes, 9);
        end = offset + whdf_be32(bytes + 72 + 8 * 12 + 8);
        if (offset == 0xffffffffUL || offset + 4 > length)
            goto done;
        count = whdf_be32(bytes + offset);
        cursor = offset + 4;
        while (count && cursor < end) {
            unsigned int facts = whdf_be16(bytes + cursor);
            unsigned long raw = 6UL + facts * 13UL;
            if (facts) {
                bytes[cursor + 6] = 24;
                ok = 1;
                break;
            }
            cursor += (raw + 1UL) & ~1UL;
            --count;
        }
        if (!ok)
            goto done;
    } else {
        unsigned long cursor, end, variants, index;
        offset = section_offset(bytes, 5);
        end = offset + whdf_be32(bytes + 72 + 4 * 12 + 8);
        variants = whdf_be32(bytes + 44);
        cursor = offset;
        for (index = 0; index < variants; ++index) {
            unsigned int encoded;
            if (cursor + 14 > end)
                goto done;
            encoded = whdf_be16(bytes + cursor + 10);
            if (encoded) {
                bytes[cursor + 14] = 0xa0;
                ok = 1;
                break;
            }
            cursor += (14UL + encoded + 1UL) & ~1UL;
        }
        if (!ok)
            goto done;
    }
    ok = write_file(target, bytes, length) && repair_crc(target);
done:
    whdf_free(bytes);
    return ok;
}

static int cancel_every_poll(void *context)
{
    unsigned long *calls = (unsigned long *)context;
    ++*calls;
    return 1;
}

typedef struct LateCancel {
    unsigned long calls;
} LateCancel;

static int cancel_after_candidate(void *context)
{
    LateCancel *late = (LateCancel *)context;
    return ++late->calls >= 64;
}

#if !WHDF_MEMDEBUG
typedef struct SelectFault {
    const char *path;
    const char *mode;
    FILE *target;
    unsigned int reads, writes, seeks, closes;
} SelectFault;

static FILE *select_open(void *context, const char *path, const char *mode)
{
    SelectFault *fault = (SelectFault *)context;
    FILE *file = fopen(path, mode);
    size_t path_length = strlen(path), selected_length = strlen(fault->path);
    if (file && strcmp(path, fault->path) == 0 &&
        strcmp(mode, fault->mode) == 0)
        fault->target = file;
    else if (file && path_length >= selected_length &&
             strcmp(path + path_length - selected_length, fault->path) == 0 &&
             strcmp(mode, fault->mode) == 0)
        fault->target = file;
    return file;
}

static size_t select_read(void *context, void *buffer, size_t size,
                          size_t count, FILE *file)
{
    SelectFault *fault = (SelectFault *)context;
    if (file == fault->target) {
        ++fault->reads;
        return 0;
    }
    return fread(buffer, size, count, file);
}

static size_t fail_write(void *context, const void *buffer, size_t size,
                         size_t count, FILE *file)
{
    (void)buffer; (void)size; (void)count; (void)file;
    ++((SelectFault *)context)->writes;
    return 0;
}

static int fail_flush(void *context, FILE *file)
{
    (void)file;
    ++((SelectFault *)context)->writes;
    return EOF;
}

static int fail_seek(void *context, FILE *file, long offset, int origin)
{
    SelectFault *fault = (SelectFault *)context;
    if (file == fault->target) {
        ++fault->seeks;
        return -1;
    }
    return fseek(file, offset, origin);
}

static int fail_close(void *context, FILE *file)
{
    ++((SelectFault *)context)->closes;
    fclose(file);
    return EOF;
}

static int fail_rename(void *context, const char *old_path,
                       const char *new_path)
{
    (void)context; (void)old_path; (void)new_path;
    return -1;
}

typedef struct RollbackFault {
    unsigned int calls;
    char previous[512];
} RollbackFault;

static int fail_promotion_and_rollback(void *context,
                                       const char *old_path,
                                       const char *new_path)
{
    RollbackFault *fault = (RollbackFault *)context;
    ++fault->calls;
    if (fault->calls == 1 && strlen(new_path) < sizeof(fault->previous))
        strcpy(fault->previous, new_path);
    if (fault->calls >= 2)
        return -1;
    return rename(old_path, new_path);
}
#endif

int main(int argc, char **argv)
{
    WHDF_CatalogueBuildOptions options, games;
    WHDF_CatalogueControl control;
    unsigned long calls = 0;
    const char *output =
        WHDF_MEMDEBUG ? "build/catalogue-v2-lifecycle-debug.cat" :
        WHDF_MEMPROFILE ? "build/catalogue-v2-lifecycle-profile.cat" :
                          "build/catalogue-v2-lifecycle-release.cat";
    const char *baseline =
        WHDF_MEMDEBUG ? "build/catalogue-v2-baseline-debug.cat" :
        WHDF_MEMPROFILE ? "build/catalogue-v2-baseline-profile.cat" :
                          "build/catalogue-v2-baseline-release.cat";
    char candidate[160];
    char alias_path[128];
    char legacy_backup[160];
    const char *long_output =
        "build/cv2-1234567890123456789012.cat";
#if !WHDF_MEMDEBUG
    const char *sentinel = "build/catalogue-v2-sentinel";
#endif
    static const unsigned char old_v1[9] =
        {'W','H','D','F','C','A','T',0,'!'} ;
    unsigned char check_magic[sizeof(old_v1)];
    snprintf(candidate, sizeof(candidate), "%s.candidate", output);
    snprintf(legacy_backup, sizeof(legacy_backup), "%s.backup", output);
    CHECK(write_file(candidate, (const unsigned char *)"foreign", 7));
    snprintf(alias_path, sizeof(alias_path), "build/catalogue-v2-alias-%s.cat",
             WHDF_MEMDEBUG ? "debug" :
             WHDF_MEMPROFILE ? "profile" : "release");
    FILE *file;
    if (argc == 2) {
        WHDF_CatalogueCode code = whdf_catalogue_v2_verify(argv[1]);
        if (code != WHDF_CAT_OK)
            fprintf(stderr, "catalogue v2 verification failed: %d\n", (int)code);
        return code == WHDF_CAT_OK ? 0 : 20;
    }
    memset(&options, 0, sizeof(options));
    options.definitions_directory = "assets/defs";
    options.pack = "DemosBeta";
    options.dat_path = "assets/dats/DemB(2026-04-20).dat";
    options.output_path = output;
    options.workspace_limit = 786432;
    file = fopen(output, "wb");
    CHECK(file != NULL);
    CHECK(fwrite("keep", 1, 4, file) == 4);
    CHECK(fclose(file) == 0);
    control.context = &calls;
    control.cancelled = cancel_every_poll;
    CHECK(whdf_catalogue_build_v2_controlled(&options, &control) ==
          WHDF_CAT_CANCELLED);
    CHECK(calls != 0);
    CHECK((file = fopen(output, "rb")) != NULL);
    CHECK(fgetc(file) == 'k' && fclose(file) == 0);
    CHECK(file_is(candidate, "foreign"));
    file = fopen(output, "wb");
    CHECK(file != NULL);
    CHECK(fwrite(old_v1, 1, sizeof(old_v1), file) == sizeof(old_v1));
    CHECK(fclose(file) == 0);
    control.cancelled = NULL;
    CHECK(whdf_catalogue_build_v2_controlled(&options, &control) ==
          WHDF_CAT_UNSUPPORTED);
    CHECK((file = fopen(output, "rb")) != NULL);
    CHECK(fread(check_magic, 1, sizeof(check_magic), file) == sizeof(check_magic));
    CHECK(memcmp(check_magic, old_v1, sizeof(check_magic)) == 0);
    CHECK(fclose(file) == 0);
    remove(output);
    CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_OK);
    CHECK(whdf_catalogue_v2_verify(output) == WHDF_CAT_OK);
    CHECK((file = fopen(baseline, "wb")) != NULL);
    CHECK(fclose(file) == 0);
    remove(baseline);
    {
        unsigned char *bytes = NULL;
        size_t length = 0;
        CHECK(read_file(output, &bytes, &length));
        CHECK(write_file(baseline, bytes, length));
        whdf_free(bytes);
    }
    {
        LateCancel late = {0};
        control.context = &late;
        control.cancelled = cancel_after_candidate;
        CHECK(whdf_catalogue_build_v2_controlled(&options, &control) ==
              WHDF_CAT_CANCELLED);
        CHECK(late.calls != 0);
        CHECK(same_file(output, baseline));
        CHECK(file_is(candidate, "foreign"));
    }
    CHECK(whdf_catalogue_v2_verify_controlled(output, NULL, 1) ==
          WHDF_CAT_MEMORY);
    {
        unsigned int mutation;
        for (mutation = 1; mutation <= 4; ++mutation) {
            char path[128];
            if (mutation == 2)
                continue;
            snprintf(path, sizeof(path), "build/catalogue-v2-%s-mut%u.cat",
                     WHDF_MEMDEBUG ? "debug" :
                     WHDF_MEMPROFILE ? "profile" : "release", mutation);
            CHECK(mutate(output, path, mutation));
            CHECK(whdf_catalogue_v2_verify(path) == WHDF_CAT_FORMAT);
            remove(path);
        }
    }
    memset(&games, 0, sizeof(games));
    games.definitions_directory = "assets/defs";
    games.pack = "Games";
    games.dat_path = "assets/dats/Game(2026-04-17).dat";
    games.output_path =
        WHDF_MEMDEBUG ? "build/catalogue-v2-games-debug.cat" :
        WHDF_MEMPROFILE ? "build/catalogue-v2-games-profile.cat" :
                          "build/catalogue-v2-games-release.cat";
    games.workspace_limit = options.workspace_limit;
    CHECK(whdf_catalogue_build_v2(&games) == WHDF_CAT_OK);
    CHECK(whdf_catalogue_v2_verify(games.output_path) == WHDF_CAT_OK);
    CHECK(mutate(games.output_path, alias_path, 2));
    CHECK(whdf_catalogue_v2_verify(alias_path) ==
          WHDF_CAT_FORMAT);
    CHECK(write_file(legacy_backup, (const unsigned char *)"legacy", 6));
    CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_OK);
    CHECK(file_is(legacy_backup, "legacy"));
    {
        char lock[256], marker[320];
        unsigned long hash = whdf_catalogue_crc32(
            (const unsigned char *)output, strlen(output));
        snprintf(lock, sizeof(lock), "build/whdf%08lx-lock", hash);
        snprintf(marker, sizeof(marker), "%s/owner", lock);
        CHECK(whdf_catalogue_io_mkdir(lock) == 0);
        CHECK(write_file(marker, (const unsigned char *)"owned", 5));
        CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_IO);
        CHECK(file_is(marker, "owned"));
        CHECK(same_file(output, baseline));
        CHECK(remove(marker) == 0);
        CHECK(whdf_catalogue_io_rmdir(lock) == 0);
    }
    options.output_path = long_output;
    CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_OK);
    CHECK(whdf_catalogue_v2_verify(long_output) == WHDF_CAT_OK);
    options.output_path = output;
#if WHDF_MEMDEBUG
    whdf_catalogue_v2_force_writer_hash_collision(1);
    whdf_catalogue_v2_force_verifier_hash_collision(1);
    CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_OK);
    CHECK(whdf_catalogue_v2_verify(output) == WHDF_CAT_OK);
    CHECK(whdf_mem_stats().live_blocks == 0);
    whdf_catalogue_v2_force_writer_hash_collision(0);
    whdf_catalogue_v2_force_verifier_hash_collision(0);
    {
        WHDF_CatalogueCode code;
        unsigned int attempted = 0;
        do {
            whdf_mem_fail_after(attempted, 0);
            code = whdf_catalogue_build_v2(&options);
            whdf_mem_clear_failure();
            if (code != WHDF_CAT_OK &&
                code != WHDF_CAT_MEMORY)
                fprintf(stderr, "allocation failure %u returned %d\n",
                        attempted, (int)code);
            if (code != WHDF_CAT_OK)
                CHECK(code == WHDF_CAT_MEMORY);
            CHECK(same_file(output, baseline) == 1);
            ++attempted;
        } while (code != WHDF_CAT_OK && attempted < 1024);
        CHECK(code == WHDF_CAT_OK);
        whdf_mem_fail_after(0, 1);
        CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_MEMORY);
        whdf_mem_clear_failure();
        whdf_mem_set_budget(0);
        CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_MEMORY);
        whdf_mem_clear_budget();
        CHECK(whdf_catalogue_v2_verify(output) == WHDF_CAT_OK);
    }
#else
    {
        WHDF_CatalogueIO fault;
        SelectFault selected;
        memset(&fault, 0, sizeof(fault));
        memset(&selected, 0, sizeof(selected));
        selected.path = "candidate.cat";
        selected.mode = "rb";
        fault.context = &selected;
        fault.open = select_open;
        fault.read = select_read;
        whdf_catalogue_io_set(&fault);
        CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_IO);
        whdf_catalogue_io_reset();
        CHECK(selected.reads != 0);
        CHECK(same_file(output, baseline));
        CHECK(file_is(candidate, "foreign"));
        memset(&fault, 0, sizeof(fault));
        memset(&selected, 0, sizeof(selected));
        selected.path = "candidate.cat";
        selected.mode = "rb";
        fault.context = &selected;
        fault.open = select_open;
        fault.seek = fail_seek;
        whdf_catalogue_io_set(&fault);
        CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_IO);
        whdf_catalogue_io_reset();
        CHECK(selected.seeks != 0);
        CHECK(same_file(output, baseline));
        memset(&fault, 0, sizeof(fault));
        fault.context = &selected;
        fault.close = fail_close;
        whdf_catalogue_io_set(&fault);
        CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_IO);
        whdf_catalogue_io_reset();
        CHECK(selected.closes != 0);
        CHECK(same_file(output, baseline));
        memset(&fault, 0, sizeof(fault));
        fault.context = &selected;
        fault.write = fail_write;
        whdf_catalogue_io_set(&fault);
        CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_IO);
        whdf_catalogue_io_reset();
        CHECK(selected.writes != 0);
        CHECK(same_file(output, baseline));
        memset(&fault, 0, sizeof(fault));
        memset(&selected, 0, sizeof(selected));
        fault.context = &selected;
        fault.flush = fail_flush;
        whdf_catalogue_io_set(&fault);
        CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_IO);
        whdf_catalogue_io_reset();
        CHECK(selected.writes != 0);
        CHECK(same_file(output, baseline));
        memset(&fault, 0, sizeof(fault));
        fault.context = &selected;
        fault.rename = fail_rename;
        whdf_catalogue_io_set(&fault);
        CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_IO);
        whdf_catalogue_io_reset();
        CHECK(same_file(output, baseline));
        CHECK(file_is(candidate, "foreign"));
        {
            RollbackFault rollback;
            memset(&rollback, 0, sizeof(rollback));
            memset(&fault, 0, sizeof(fault));
            fault.context = &rollback;
            fault.rename = fail_promotion_and_rollback;
            whdf_catalogue_io_set(&fault);
            CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_IO);
            whdf_catalogue_io_reset();
            CHECK(rollback.calls == 3);
            CHECK((file = fopen(output, "rb")) == NULL);
            CHECK(file_is(candidate, "foreign"));
            CHECK(same_file(rollback.previous, baseline));
            CHECK(rename(rollback.previous, output) == 0);
        }
        CHECK((file = fopen(sentinel, "wb")) != NULL);
        CHECK(fwrite("sentinel", 1, 8, file) == 8 && fclose(file) == 0);
        remove(sentinel);
    }
#endif
#if WHDF_MEMPROFILE || WHDF_MEMDEBUG
    CHECK(whdf_mem_stats().live_blocks == 0);
#endif
    remove(games.output_path);
    remove(alias_path);
    remove(baseline);
    remove(long_output);
    remove(legacy_backup);
    remove(output);
    remove(candidate);
    return 0;
}
