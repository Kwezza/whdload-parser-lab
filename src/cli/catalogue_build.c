/* Local offline catalogue builder command. It owns no engine progress UI. */
#include "catalogue.h"
#include <stdio.h>

int main(int argc, char **argv)
{
    WHDF_CatalogueBuildOptions options;
    WHDF_CatalogueCode result;
    if (argc != 5) {
        fprintf(stderr, "usage: catalogue_build defs Pack input.dat output.cat\n");
        return 20;
    }
    options.definitions_directory = argv[1];
    options.pack = argv[2];
    options.dat_path = argv[3];
    options.output_path = argv[4];
    result = whdf_catalogue_build(&options);
    if (result != WHDF_CAT_OK) {
        fprintf(stderr, "catalogue build failed: %d\n", (int)result);
        return 20;
    }
    return 0;
}
