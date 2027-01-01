/* Private accessor for validated, resident extension starts returned by
 * v2_variant only. Avoid re-walking all preceding records for every fact. */
#include "../src/catalogue/reader_v2.c"

const unsigned char *preference_record(const WHDF_CatalogueV2 *catalogue,
                                       unsigned long offset)
{
    return catalogue->section[8] + offset;
}
