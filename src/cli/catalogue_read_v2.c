/*
 * Reader-only catalogue v2 command. It links no parser, writer or job code.
 */
#include "catalogue.h"
#include "memory.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    WHDF_CatalogueV2 *catalogue = NULL;
    WHDF_CatalogueV2Info info;
    WHDF_CatalogueCode code;
    int quiet = 0, stats = 0;
    if (argc == 3 && strcmp(argv[1], "--quiet") == 0)
        quiet = 1;
    else if (argc == 3 && strcmp(argv[1], "--stats") == 0)
        stats = 1;
    else if (argc != 2) {
        fprintf(stderr,
                "usage: catalogue_read_v2 [--quiet|--stats] file.cat\n");
        return 20;
    }
    code = whdf_catalogue_v2_open(
        quiet || stats ? argv[2] : argv[1], &catalogue);
    if (code == WHDF_CAT_OK)
        code = whdf_catalogue_v2_info(catalogue, &info);
    whdf_catalogue_v2_close(&catalogue);
    if (code != WHDF_CAT_OK) {
        fprintf(stderr, "catalogue v2 rejected: %d\n", (int)code);
        return 20;
    }
    if (!quiet)
        printf("version=%u rules=%u entries=%u size=%lu pack=%08lx "
               "titles=%lu variants=%lu archives=%lu prefixes=%lu "
               "release=%08lx source=%08lx definitions=%08lx builder=%08lx "
               "integrity=%08lx\n",
               info.format_version, info.search_rules_version,
               info.directory_entries, info.total_size, info.pack_id,
               info.title_count, info.variant_count, info.archive_count,
               info.prefix_count, info.release_id, info.source_id,
               info.definition_id, info.build_id, info.stored_integrity);
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    if (stats) {
        WHDF_MemoryStats memory = whdf_mem_stats();
        printf("memory allocations=%lu releases=%lu peak=%lu largest=%lu "
               "live=%lu errors=%lu\n",
               memory.allocations, memory.releases,
               (unsigned long)memory.peak_bytes,
               (unsigned long)memory.largest_request,
               (unsigned long)memory.live_blocks,
               memory.errors);
    }
#else
    (void)stats;
#endif
    return 0;
}
