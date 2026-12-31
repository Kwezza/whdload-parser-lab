/*
 * Diagnostic only. Compile the private matcher in this translation unit
 * instead of linking search_v2.o. This keeps the shipping API unchanged.
 * Time whole passes to avoid a timer call for each title or byte.
 */
#include "../src/catalogue/search_v2.c"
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

static void report(const char *phase, unsigned long start, unsigned long value)
{
    unsigned long elapsed = tick() - start;
    printf("%s %lu %lu\n", phase, elapsed, value);
    fflush(stdout);
}

/* Store each folded spelling with a zero terminator. Validated title
 * spellings never include NUL. Kind 3 gets a second independent string. */
static unsigned char *pack_text(unsigned char *out, const unsigned char *s,
                                size_t n)
{
    while (n--) {
        unsigned int c = *s++;
        if (!ignored_byte(c))
            *out++ = (unsigned char)folded_byte(c);
    }
    *out++ = 0;
    return out;
}

/* Compare only within one spelling, including the final possible start. */
static int packed_match(const unsigned char **cursor, const unsigned char *q,
                        size_t n)
{
    const unsigned char *s = *cursor;
    size_t length = strlen((const char *)s);
    *cursor = s + length + 1;
    while (length >= n) {
        if (*s == *q && !memcmp(s, q, n))
            return 1;
        ++s;
        --length;
    }
    return 0;
}

/* Keep allocations outside the timed passes. The view array and oracle
 * flags are measurement aids, not a proposed production cache. */
static int measure(WHDF_SearchV2Session *session, const char *query)
{
    unsigned long count = whdf_catalogue_v2_title_count(session->catalogue);
    unsigned long i, start, hits, expected, bytes = 0, aliases = 0, round;
    WHDF_CatalogueV2TitleView *views = NULL;
    unsigned char *packed = NULL, *out, *flags = NULL;
    const unsigned char *cursor;
    size_t size;
    int ok = 0;
    if (!count || !checked_title_bytes(count, sizeof(*views), &size))
        return 0;
    views = whdf_malloc(size);
    flags = whdf_malloc((size_t)count);
    if (!views || !flags)
        goto done;
    start = tick();
    for (i = 0; i < count; ++i)
        if (title_view(session, i, &views[i]) != WHDF_CAT_OK)
            goto done;
    report("decode", start, count);
    for (i = 0; i < count; ++i) {
        unsigned long n = (unsigned long)views[i].raw_length + 1;
        if (views[i].display_kind == 3) {
            n += (unsigned long)views[i].display_payload_length + 1;
            ++aliases;
        }
        if (n > ULONG_MAX - bytes)
            goto done;
        bytes += n;
    }
    if ((unsigned long)(size_t)bytes != bytes)
        goto done;
    packed = whdf_malloc((size_t)bytes);
    if (!packed)
        goto done;
    printf("capacity %lu %lu\n", bytes, aliases);
    start = tick();
    out = packed;
    for (i = 0; i < count; ++i) {
        out = pack_text(out, views[i].raw, views[i].raw_length);
        if (views[i].display_kind == 3)
            out = pack_text(out, views[i].display_payload,
                            views[i].display_payload_length);
    }
    report("fold_copy", start, (unsigned long)(out - packed));
    for (round = 0; round < 3; ++round) {
        /* No result cache, so repeated queries always perform full scans. */
        start = tick();
        if (whdf_search_v2_query(session, WHDF_SEARCH_CONTAINS,
                (const unsigned char *)query, strlen(query), &expected)
                != WHDF_CAT_OK || !session->query_length)
            goto done;
        report("count", start, expected);
        hits = 0;
        start = tick();
        for (i = 0; i < count; ++i) {
            flags[i] = (unsigned char)title_matches(session, &views[i]);
            hits += flags[i];
        }
        report("match_views", start, hits);
        if (hits != expected)
            goto done;
        cursor = packed;
        hits = 0;
        start = tick();
        for (i = 0; i < count; ++i) {
            int found = packed_match(&cursor, session->query, session->query_length);
            if (views[i].display_kind == 3)
                found |= packed_match(&cursor, session->query, session->query_length);
            if (found != flags[i])
                goto done;
            hits += (unsigned long)found;
        }
        report("packed_trial", start, hits);
        if (hits != expected || cursor != out)
            goto done;
        start = tick();
        for (i = 0; i < count; ++i)
            if (title_view(session, i, &views[i]) != WHDF_CAT_OK)
                goto done;
        report("decode", start, count);
    }
    ok = 1;
done:
    whdf_free(packed);
    whdf_free(flags);
    whdf_free(views);
    return ok;
}

int main(int argc, char **argv)
{
    WHDF_CatalogueV2 *cat = NULL;
    WHDF_SearchV2Session *session = NULL;
    int ok = 0;
    if (argc == 3 && start_timer() &&
        whdf_catalogue_v2_open(argv[1], &cat) == WHDF_CAT_OK &&
        whdf_search_v2_open(cat, NULL, &session) == WHDF_CAT_OK) {
        printf("frequency %lu\n", frequency);
        ok = measure(session, argv[2]);
    }
    whdf_search_v2_close(&session);
    whdf_catalogue_v2_close(&cat);
#if WHDF_PLATFORM_AMIGA
    if (TimerBase)
        CloseDevice((struct IORequest *)&request);
    if (port)
        DeleteMsgPort(port);
#endif
    puts(ok ? "PASS" : "FAIL");
    return ok && !ferror(stdout) ? 0 : 20;
}
