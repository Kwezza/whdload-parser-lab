/* Private EClock support shared by single-file search diagnostics. */
#include <stdio.h>
#include <time.h>
#if WHDF_PLATFORM_AMIGA
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/timer.h>
struct Device *TimerBase;
static struct MsgPort *port;
static struct timerequest request;
#endif

static unsigned long frequency;

static int start_timer(void)
{
#if WHDF_PLATFORM_AMIGA
    struct EClockVal now;
    port = CreateMsgPort();
    if (!port)
        return 0;
    request.tr_node.io_Message.mn_ReplyPort = port;
    if (OpenDevice((STRPTR)"timer.device", UNIT_ECLOCK,
                   (struct IORequest *)&request, 0))
        return 0;
    TimerBase = request.tr_node.io_Device;
    frequency = ReadEClock(&now);
#else
    frequency = CLOCKS_PER_SEC;
#endif
    return frequency != 0;
}

/* Unsigned subtraction handles rollover for passes shorter than 2^32 ticks. */
static unsigned long tick(void)
{
#if WHDF_PLATFORM_AMIGA
    struct EClockVal now;
    (void)ReadEClock(&now);
    return now.ev_lo;
#else
    return (unsigned long)clock();
#endif
}

static void stop_timer(void)
{
#if WHDF_PLATFORM_AMIGA
    if (TimerBase)
        CloseDevice((struct IORequest *)&request);
    if (port)
        DeleteMsgPort(port);
#endif
}
