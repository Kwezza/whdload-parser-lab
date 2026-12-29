/* Explicit opt-in WHDFetch catalogue v2 production writer command. */
#include "catalogue.h"
#include "cli_break.h"
#include <stdio.h>

static int cancel_query(void *context)
{
    (void)context;
    return whdf_cli_break_requested();
}

int main(int argc, char **argv)
{
    WHDF_CatalogueBuildOptions options;
    WHDF_CatalogueControl control = {NULL, cancel_query};
    WHDF_CatalogueCode result;
    if (argc != 5) {
        fprintf(stderr,
                "usage: catalogue_build_v2 defs Pack input.dat output.v2.cat\n");
        return 20;
    }
    options.definitions_directory = argv[1];
    options.pack = argv[2];
    options.dat_path = argv[3];
    options.output_path = argv[4];
    if (!whdf_cli_break_begin())
        return 20;
    result = whdf_catalogue_build_v2_controlled(&options, &control);
    whdf_cli_break_end();
    if (result != WHDF_CAT_OK) {
        fprintf(stderr, "catalogue v2 build failed: %d\n", (int)result);
        return 20;
    }
    return 0;
}
