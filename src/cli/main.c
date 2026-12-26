/* Minimal shared-core smoke test. No parser or catalogue is linked yet. */
#include "memory.h"
#include <stdio.h>

int main(void)
{
    char *message = whdf_strdup("whdload-catalogue: memory foundation ready");
    if (message == NULL) {
        fputs("Unable to allocate bootstrap message\n", stderr);
        return 20;
    }
    puts(message);
    whdf_free(message);
#if WHDF_MEMDEBUG
    if (whdf_mem_check() != 0 || whdf_mem_report(NULL) != 0)
        return 20;
#endif
    return 0;
}
