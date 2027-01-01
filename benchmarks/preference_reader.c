/* Private accessor for validated, resident extension starts returned by
 * v2_variant only. Avoid re-walking all preceding records for every fact. */
#include "../src/catalogue/reader_v2.c"

const unsigned char *preference_record(const WHDF_CatalogueV2 *catalogue,
                                       unsigned long offset)
{
    return catalogue->section[8] + offset;
}

/* Borrow a validated title header and the base of its fixed variant table.
 * The caller stays inside the validated title range until close. */
const unsigned char *membership_row(const WHDF_CatalogueV2 *catalogue,
                                    unsigned long index, const unsigned char **base)
{
    unsigned long offset;
    *base = catalogue->section[3];
    return v2_title_row(catalogue, index, &offset);
}
