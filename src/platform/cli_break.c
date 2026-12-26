/* Console interrupt handling belongs to the client, never the shared engine. */
#include "cli_break.h"
#include <signal.h>
static volatile sig_atomic_t requested;
#if WHDF_PLATFORM_AMIGA
#include <dos.h>
#include <dos/dos.h>
#include <proto/exec.h>
/* vbcc dos.h requires __regargs for its runtime __chkabort override. Route
 * runtime I/O break checks to a flag so the job can unwind before exit. */
void __regargs __chkabort(void)
{
    if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) requested = 1;
}
int whdf_cli_break_begin(void) { requested = 0; return 1; }
int whdf_cli_break_requested(void) { __chkabort(); return requested != 0; }
void whdf_cli_break_end(void) { }
#else
static void (*previous)(int);
static void on_interrupt(int signal_number)
{
    (void)signal_number;
    requested = 1;
}
int whdf_cli_break_begin(void)
{
    requested = 0;
    previous = signal(SIGINT, on_interrupt);
    return previous != SIG_ERR;
}
int whdf_cli_break_requested(void) { return requested != 0; }
void whdf_cli_break_end(void)
{
    if (previous != SIG_ERR) (void)signal(SIGINT, previous);
}
#endif
