/* Include only in the separate call-level trial. Route every operation
 * through the same project functions as the ordinary reader. */
#define WHDF_CATALOGUE_IO_SCOPE
#include "catalogue_io.h"

typedef struct {
    UL calls, ticks;
} Cost;
static Cost reading, seeking, allocating;

/* Count only time inside the project call, including the ending timer read. */
static void charge(Cost *cost, UL start)
{
    cost->ticks += now() - start;
    ++cost->calls;
}

static size_t timed_read(void *data, size_t size, size_t count, FILE *file)
{
    UL start = now();
    size_t result = fread(data, size, count, file);
    charge(&reading, start);
    return result;
}

static int timed_seek(FILE *file, long offset, int origin)
{
    UL start = now();
    int result = fseek(file, offset, origin);
    charge(&seeking, start);
    return result;
}

static void *timed_malloc(size_t size)
{
    UL start = now();
    void *result = whdf_malloc(size);
    charge(&allocating, start);
    return result;
}

static void *timed_calloc(size_t count, size_t size)
{
    UL start = now();
    void *result = whdf_calloc(count, size);
    charge(&allocating, start);
    return result;
}

/* Include guards keep the original seam from redefining these macros. */
#undef fread
#undef fseek
#undef whdf_malloc
#undef whdf_calloc
#define fread timed_read
#define fseek timed_seek
#define whdf_malloc timed_malloc
#define whdf_calloc timed_calloc
#include "../src/catalogue/reader_v2.c"
