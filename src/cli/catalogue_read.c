/*
 * Reader-only catalogue command. Its link set intentionally excludes parser,
 * importer, XML, CSV and job modules.
 */
#include "catalogue.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    WHDF_Catalogue *catalogue = NULL;
    WHDF_CatalogueCode result;
    int full = 0;
    if (argc == 3 && strcmp(argv[1], "--full") == 0)
        full = 1;
    else if (argc != 2) {
        fprintf(stderr, "usage: catalogue_read [--full] file.cat\n");
        return 20;
    }
    result = full ? whdf_catalogue_verify(argv[2]) :
                    whdf_catalogue_open(argv[1], &catalogue);
    if (result != WHDF_CAT_OK) {
        fprintf(stderr, "catalogue rejected: %d\n", (int)result);
        return 20;
    }
    if (!full)
        whdf_catalogue_close(&catalogue);
    return 0;
}
