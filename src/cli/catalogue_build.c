/* Local offline catalogue builder command. It owns no engine progress UI. */
#include "catalogue.h"
#include "cli_break.h"
#include <stdio.h>
#include <string.h>

static int cancel_query(void *context)
{
    (void)context;
    return whdf_cli_break_requested();
}

int main(int argc, char **argv)
{
    WHDF_CatalogueBuildOptions options;
    memset(&options, 0, sizeof(options));
    WHDF_Observer observer = {NULL, NULL, cancel_query};
    WHDF_Job *job = NULL;
    WHDF_JobSummary summary;
    WHDF_Result result;
    if (argc != 5) {
        fprintf(stderr, "usage: catalogue_build defs Pack input.dat output.cat\n");
        return 20;
    }
    options.definitions_directory = argv[1];
    options.pack = argv[2];
    options.dat_path = argv[3];
    options.output_path = argv[4];
    if (!whdf_cli_break_begin())
        return 20;
    result = whdf_catalogue_build_begin(&options, &observer, &job);
    if (result != WHDF_MORE) {
        fprintf(stderr, "catalogue begin failed: %d\n", (int)result);
        whdf_cli_break_end();
        return 20;
    }
    while (result == WHDF_MORE)
        result = whdf_job_step(job, 32);
    if (result == WHDF_ERROR && whdf_job_summary(job, &summary) &&
        summary.diagnostic.message[0])
        fprintf(stderr, "catalogue build: %s\n", summary.diagnostic.message);
    whdf_job_end(&job);
    whdf_cli_break_end();
    if (result == WHDF_ERROR) {
        fprintf(stderr, "catalogue build failed\n");
        return 20;
    }
    return whdf_job_exit_code(result);
}
