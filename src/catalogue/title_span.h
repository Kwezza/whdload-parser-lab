/* Private immutable section 2 loan, valid until the resident reader closes. */
#ifndef WHDF_TITLE_SPAN_H
#define WHDF_TITLE_SPAN_H
#include "catalogue.h"

const unsigned char *whdf_v2_title_span(const WHDF_CatalogueV2 *cat,
                                        unsigned long *bytes, int *plain);

/* Validated section 3 maps each ordinal to its even section-2 offset. */
unsigned long whdf_v2_title_offset(const WHDF_CatalogueV2 *cat,
                                   unsigned long index);
#endif
