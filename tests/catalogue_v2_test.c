/* Candidate lifecycle controls for the explicit catalogue v2 writer. */
#include "catalogue.h"
#include <stdio.h>
#include <string.h>

#define CHECK(value) do { if (!(value)) return fail(__LINE__); } while (0)

static int cancel_every_poll(void *context)
{
    unsigned long *calls = (unsigned long *)context;
    ++*calls;
    return 1;
}

static int fail(int line)
{
    fprintf(stderr, "catalogue_v2_test failure at line %d\n", line);
    return 20;
}

static int file_is(const char *path, const unsigned char *wanted,
                   size_t wanted_length)
{
    char buffer[32];
    FILE *file = fopen(path, "rb");
    size_t count;
    if (!file)
        return 0;
    count = fread(buffer, 1, sizeof(buffer), file);
    return fclose(file) == 0 && count == wanted_length &&
           memcmp(buffer, wanted, count) == 0;
}

int main(void)
{
    WHDF_CatalogueBuildOptions options;
    WHDF_CatalogueControl control;
    unsigned long calls = 0;
    const char *output = "build/catalogue-v2-lifecycle.cat";
    const char *candidate = "build/catalogue-v2-lifecycle.cat.candidate";
    static const unsigned char old_v1[9] =
        {'W','H','D','F','C','A','T',0,'!'} ;
    FILE *file = fopen(output, "wb");
    CHECK(file != NULL);
    CHECK(fwrite("keep", 1, 4, file) == 4);
    CHECK(fclose(file) == 0);
    options.definitions_directory = "assets/defs";
    options.pack = "DemosBeta";
    options.dat_path = "assets/dats/DemB(2026-04-20).dat";
    options.output_path = output;
    control.context = &calls;
    control.cancelled = cancel_every_poll;
    CHECK(whdf_catalogue_build_v2_controlled(&options, &control) ==
          WHDF_CAT_CANCELLED);
    CHECK(calls != 0);
    CHECK(file_is(output, (const unsigned char *)"keep", 4));
    CHECK((file = fopen(candidate, "rb")) == NULL);
    file = fopen(output, "wb");
    CHECK(file != NULL);
    CHECK(fwrite(old_v1, 1, sizeof(old_v1), file) == sizeof(old_v1));
    CHECK(fclose(file) == 0);
    control.cancelled = NULL;
    CHECK(whdf_catalogue_build_v2_controlled(&options, &control) ==
          WHDF_CAT_UNSUPPORTED);
    CHECK(file_is(output, old_v1, sizeof(old_v1)));
    CHECK((file = fopen(candidate, "rb")) == NULL);
    remove(output);
    CHECK(whdf_catalogue_build_v2(&options) == WHDF_CAT_OK);
    CHECK(whdf_catalogue_v2_verify(output) == WHDF_CAT_OK);
    remove(output);
    return 0;
}
