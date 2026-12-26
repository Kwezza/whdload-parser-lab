/* CLI interrupt adapter: one serial registration, no heap allocation. */
#ifndef WHDF_CLI_BREAK_H
#define WHDF_CLI_BREAK_H
int whdf_cli_break_begin(void);
int whdf_cli_break_requested(void);
void whdf_cli_break_end(void);
#endif
