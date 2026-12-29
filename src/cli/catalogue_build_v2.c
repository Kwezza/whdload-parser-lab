/* Explicit opt-in WHDFetch catalogue v2 production writer command. */
#include "catalogue.h"
#include "cli_break.h"
#include "memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    char *end;
    int show_stats = 0;
    memset(&options, 0, sizeof(options));
    if (argc < 5 || argc > 7 ||
        (argc == 7 && strcmp(argv[6], "--stats") != 0)) {
        fprintf(stderr,
                "usage: catalogue_build_v2 defs Pack input.dat output.v2.cat "
                "[workspace-bytes] [--stats]\n");
        return 20;
    }
    options.definitions_directory = argv[1];
    options.pack = argv[2];
    options.dat_path = argv[3];
    options.output_path = argv[4];
    if (argc >= 6 && strcmp(argv[5], "--stats") == 0)
        show_stats = 1;
    else if (argc >= 6) {
        unsigned long value = strtoul(argv[5], &end, 10);
        if (!argv[5][0] || *end ||
            value != (unsigned long)(size_t)value) {
            fprintf(stderr, "invalid workspace limit\n");
            return 20;
        }
        options.workspace_limit = (size_t)value;
        show_stats = argc == 7;
    }
    if (!whdf_cli_break_begin())
        return 20;
    result = whdf_catalogue_build_v2_controlled(&options, &control);
    whdf_cli_break_end();
    if (result != WHDF_CAT_OK) {
        fprintf(stderr, "catalogue v2 build failed: %d\n", (int)result);
        return 20;
    }
    if (show_stats) {
        WHDF_CatalogueV2Stats writer, verifier;
        whdf_catalogue_v2_writer_stats(&writer);
        whdf_catalogue_v2_verifier_stats(&verifier);
        printf("v2 stats writer inputs=%lu unique=%lu probes=%lu "
               "comparisons=%lu bytes=%lu reads=%lu seeks=%lu "
               "linear=%lu workspace=%lu\n",
               writer.extension_inputs, writer.extension_unique,
               writer.hash_probes, writer.payload_comparisons,
               writer.payload_bytes, writer.payload_reads,
               writer.payload_seeks, writer.prior_pair_checks,
               writer.workspace_limit);
        printf("v2 stats verifier unique=%lu probes=%lu comparisons=%lu "
               "bytes=%lu linear=%lu workspace=%lu\n",
               verifier.extension_unique, verifier.hash_probes,
               verifier.payload_comparisons, verifier.payload_bytes,
               verifier.prior_pair_checks, verifier.workspace_limit);
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
        {
            WHDF_MemoryStats memory = whdf_mem_stats();
            printf("v2 memory allocations=%lu failures=%lu peak=%lu "
                   "largest=%lu bookkeeping=%lu live=%lu\n",
                   memory.allocations, memory.failures,
                   (unsigned long)memory.peak_bytes,
                   (unsigned long)memory.largest_request,
                   (unsigned long)memory.peak_bookkeeping_bytes,
                   (unsigned long)memory.live_blocks);
        }
#endif
    }
    return 0;
}
