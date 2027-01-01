/* Single-session resident preference experiment. Private generated search
 * includes expose only the intersection and dense ordinal hooks. */
#include "memory.h"
#include "search_v2.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if WHDF_PLATFORM_AMIGA
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/timer.h>
struct Device *TimerBase;
static struct timerequest request;
#endif
#define CHECK(x)                                                                       \
    do {                                                                               \
        if (!(x)) {                                                                    \
            printf("ERROR %d\n", __LINE__);                                            \
            exit(10);                                                                  \
        }                                                                              \
    } while (0)
#define OK(x) CHECK((x) == WHDF_CAT_OK)
#define NONE 65535UL
typedef unsigned long UL;
typedef unsigned char Byte;
#ifdef SELECTOR
typedef struct {
    unsigned level;
    UL chip, fast, other, cpu;
    const char *languages, *order;
    int strict, pal, mode, ceiling, platform, edition, exclude_de;
} Profile;
#else
typedef struct {
    unsigned int chipset;
    UL chip, fast;
    const char *languages;
    UL cpu;
    int reverse, strict, pal;
} Profile;
#endif
#include "inputs.h"

static WHDF_CatalogueV2 *cat;
static WHDF_CatalogueV2Info info;
static WHDF_SearchV2Session *session;
static Profile profile;
static int filtering, active = -1;
static Byte *bitmap, population[256];
static unsigned short *winners, *mapping;
static UL members, stride, blank_rank, blank_pos;
static UL winner(UL title);
static UL eligible(UL i)
{
    if (!filtering)
        return 1;
    if (bitmap)
        return bitmap[i >> 3] & (1U << (i & 7));
    return winner(i) != NONE;
}
static int direct_index(void) { return !filtering || mapping != NULL; }
static UL blank_count(void)
{
    UL i, n = 0;
    if (!filtering)
        return info.title_count;
    if (bitmap)
        return members;
    for (i = 0; i < info.title_count; ++i)
        if (eligible(i))
            ++n;
    return n;
}
/* Resume in pack order or replay after restart. */
static UL blank_next(UL rank)
{
    if (!filtering)
        return rank;
    if (mapping)
        return mapping[rank];
    if (rank < blank_rank)
        blank_rank = blank_pos = 0;
    while (blank_pos < info.title_count) {
        UL i = blank_pos++;
        if (eligible(i) && blank_rank++ == rank)
            return i;
    }
    return NONE;
}
#include "filtered.h"

static UL hz;
static UL now(void)
{
#if WHDF_PLATFORM_AMIGA
    struct EClockVal v;
    hz = ReadEClock(&v);
    return v.ev_lo;
#else
    hz = CLOCKS_PER_SEC;
    return (UL)clock();
#endif
}

#ifndef SELECTOR
typedef struct {
    UL id, size, rank;
    unsigned int version, reason;
} Choice;
#endif

/* Compare numeric components independently of punctuation and leading zeroes. */
static UL component(const Byte *s, unsigned int n, unsigned int *i)
{
    UL x = 0;
    while (*i < n && (s[*i] < '0' || s[*i] > '9'))
        ++*i;
    while (*i < n && s[*i] >= '0' && s[*i] <= '9') {
        CHECK(x <= 429496728UL);
        x = x * 10 + s[(*i)++] - '0';
    }
    return x;
}

static void archive(UL title, UL id, Byte *buf)
{
    size_t n;
    OK(whdf_catalogue_v2_archive_name(cat, title, id, buf, 1024, &n));
    CHECK(n < 1024);
    buf[n] = 0;
}

#ifdef SELECTOR
#include "selector.h"
#else
static int better(UL title, Choice a, Choice b)
{
    const Byte *x = NULL, *y = NULL;
    unsigned int nx = 0, ny = 0, i = 0, j = 0;
    Byte left[1024], right[1024];
    int cmp;
    if (b.id == NONE || a.rank != b.rank)
        return b.id == NONE || a.rank < b.rank;
    if (a.version != b.version) {
        if (a.version != NONE)
            OK(whdf_catalogue_v2_dictionary(cat, 1, a.version, &x, &nx));
        if (b.version != NONE)
            OK(whdf_catalogue_v2_dictionary(cat, 1, b.version, &y, &ny));
        while (i < nx || j < ny) {
            UL m = component(x, nx, &i), n = component(y, ny, &j);
            if (m != n)
                return m > n;
        }
    }
    if (a.size != b.size)
        return a.size < b.size;
    archive(title, a.id, left);
    archive(title, b.id, right);
    cmp = strcmp((char *)left, (char *)right);
    return cmp ? cmp < 0 : a.id < b.id;
}

/* Required facts alone constrain hardware. Preserve weaker video metadata
 * for the explicit NTSC exclusion and preference. */
extern const Byte *preference_record(const WHDF_CatalogueV2 *, UL);
static Choice evaluate(UL id)
{
    WHDF_CatalogueV2VariantView v;
    const Byte *record = NULL;
    unsigned int facts = 0;
    WHDF_CatalogueV2FactView f;
    WHDF_CatalogueV2DefinitionView d;
    unsigned int chipset = 0, video = 0, edition = 0, i, lang, mask, chiprank, unknown;
    UL ram[3] = {0, 0, 0}, cpu = 0;
    Choice a;
    OK(whdf_catalogue_v2_variant(cat, id, &v));
    if (v.extension_offset != 0xffffffffUL) {
        record = preference_record(cat, v.extension_offset);
        facts = whdf_be16(record);
        record += 6;
    }
    for (i = 0; i < facts; ++i, record += 13) {
        f.field = record[0];
        if (record[10] || f.field == 22)
            continue;
        f.local_definition = whdf_be16(record + 1);
        f.qualifier = whdf_be16(record + 3);
        f.number = whdf_be32(record + 5);
        f.strength = record[9];
        if (f.field == 21)
            edition = 1;
        if (f.field == 9 || (f.field == 1 && f.strength == 2)) {
            if (!f.local_definition)
                continue;
            OK(whdf_catalogue_v2_definition(cat, f.local_definition, &d));
            if (f.field == 9)
                video = d.external_id;
            else if (d.external_id > chipset)
                chipset = d.external_id;
        }
        if (f.strength != 2)
            continue;
        if (f.field == 7 && f.number > cpu)
            cpu = f.number;
        if (f.field == 8 && f.qualifier < 3 && f.number > ram[f.qualifier])
            ram[f.qualifier] = f.number;
    }
    mask = v.language_mask ? v.language_mask : 8;
    for (lang = 0; profile.languages[lang]; ++lang) {
        char c = profile.languages[lang];
        if (c == '*' || (mask & (c == 'F' ? 32 : c == 'D' ? 64 : 8)))
            break;
    }
    unknown = !chipset || !cpu || !video || !ram[1] || !ram[2];
    a.id = id;
    a.size = v.size;
    a.version = v.version_index;
    a.reason = (chipset > profile.chipset) | ((cpu > profile.cpu) << 1) |
               ((ram[1] > profile.chip || ram[2] > profile.fast ||
                 (profile.chip != ULONG_MAX && ram[0] > profile.chip + profile.fast))
                << 2) |
               ((profile.pal && video == 2) << 3) |
               ((!profile.languages[lang] || (unknown && profile.strict)) << 4);
    chiprank = chipset == 3 ? 0 : chipset == 2 ? 1 : 2;
    a.rank = unknown * 256 +
             (profile.reverse ? lang * 8 + chiprank : chiprank * 8 + lang) * 4 +
             (video != 1) * 2 + edition;
    return a;
}

static UL resolve(UL title, Byte *planes)
{
    WHDF_CatalogueV2TitleView t;
    Choice best = {NONE, 0, 0, 0, 0};
    UL i;
    OK(whdf_catalogue_v2_title(cat, title, &t));
    for (i = t.first_variant; i < t.first_variant + t.variant_count; ++i) {
        Choice a = evaluate(i);
        if (planes) {
            unsigned int k, bit = 1U << (i & 7);
            Byte *b = planes + (i >> 3);
            for (k = 0; k < 5; ++k, b += stride)
                if (!(a.reason & (1U << k)))
                    *b |= bit;
            *b = b[-(long)stride] & b[-2 * (long)stride] & b[-3 * (long)stride] &
                 b[-4 * (long)stride] & b[-5 * (long)stride];
            if (!(*b & bit))
                continue;
        } else if (a.reason)
            continue;
        if (better(title, a, best))
            best = a;
    }
    return best.id;
}
static UL winner(UL title) { return winners ? winners[title] : resolve(title, NULL); }

#endif

/* Stage one complete generation. The allocation begins with aligned u16s.
 * Cancellation leaves the old query and index usable. */
static int change(int p, int method, int compact, UL stop)
{
    UL i, n = info.title_count, bytes = (n + 7) / 8, count = 0;
    Profile old = profile;
    Byte *block = NULL, *bits = NULL;
#ifdef SELECTOR
    static UL populations[5];
    static int bundled;
    int slot = method >= 4 ? map_slot(p) : -1;
    UL staged[5] = {0};
    UL need = cache_bytes(method, slot, n);
#else
    Byte *planes = NULL;
#endif
    unsigned short *ids = NULL, *dense = NULL;
    static Byte *owned;
#ifdef RETURN_MAP
    /* Keep one main membership snapshot only while away from main.
     * The spare slice shares the active generation's lifetime. */
    static Byte *saved;
    static UL saved_count;
    Byte *keep = NULL;
    int restore = saved && map_slot(p) == 0 && !stop;
    if (method == 3 && map_slot(p) != 0 && !stop &&
        bitmap && map_slot(active) == 0 && need + bytes <= cache_limit) {
        keep = bitmap;
        need += bytes;
    }
#endif
#ifdef SELECTOR
    /* A failed allocation left this lane usable on demand. Permit retry. */
    if (p == active && !stop && (bitmap || !method || p < 0))
#else
    if (p == active && !stop)
#endif
        return 1;
#ifdef SELECTOR
    /* Map tables are borrowed slices of owned, never separately freed. */
    if (bundled && slot >= 0 && !stop) {
        if (winners)
            memset(winners, 0, 2 * n);
        bitmap = owned + (winners ? 2 * n : 0) + bytes * slot;
        members = populations[slot];
        active = p;
        profile = cases[p];
        invalidate_query(session);
        blank_rank = blank_pos = 0;
        return 1;
    }
    /* Rank-only transitions reuse membership. Discard cached winners. */
    if ((method == 1 || method == 3) && bitmap && !stop &&
        (map_slot(p)==0 && map_slot(active)==0)) {
        if (winners)
            memset(winners, 0, 2 * n);
#else
    if (method == 1 && bitmap && !stop &&
        ((p == 2 && active == 0) || (p == 0 && active == 2))) {
#endif
        profile = cases[p];
        active = p;
        invalidate_query(session);
        blank_rank = blank_pos = 0;
        return 1;
    }
    if (p >= 0 && method) {
#ifdef SELECTOR
        if (need <= cache_limit)
            block = whdf_calloc(1, need);
#else
        block = whdf_calloc(1, bytes + (method >= 2 ? 2 * n : 0) +
                                   (method == 3 ? 6 * stride : 0));
#endif
        if (block) {
            if (method == 2 || method == 3 || method == 5)
                ids = (unsigned short *)block;
            bits = block + (ids ? 2 * n : 0);
#ifndef SELECTOR
            if (method == 3)
                planes = bits + bytes;
#endif
        }
    }
    if (p >= 0)
        profile = cases[p];
#ifdef SELECTOR
    if (bits && slot >= 0) {
        profile = cases[LANE_MAIN];
        for (i=0; i<n; ++i) {
            unsigned k, flags;
            if (stop && i==stop) {
                profile=old;
                whdf_free(block);
                return 0;
            }
            flags = neighbouring_maps(i);
            for (k=0;k<5;++k)
                if (flags & (1U<<k)) {
                    bits[k*bytes + (i>>3)] |= 1U << (i&7);
                    ++staged[k];
                }
        }
        profile=cases[p];
        memcpy(populations, staged, sizeof(staged));
        bits += bytes * slot;
        count = populations[slot];
    } else
#endif
#ifdef RETURN_MAP
    if (bits && restore) {
        memcpy(bits, saved, bytes);
        count = saved_count;
    } else
#endif
    if (bits) {
        for (i = 0; i < n; ++i) {
            UL id;
            if (stop && i == stop) {
                profile = old;
                whdf_free(block);
                return 0;
            }
#ifdef SELECTOR
            id = method == 2 ? resolve(i) : member(i);
            if (ids && method == 2 && id != NONE)
                ids[i] = (unsigned short)(id + 1);
#else
            id = resolve(i, planes);
            if (ids)
                ids[i] = (unsigned short)id;
#endif
            if (id != NONE) {
                bits[i >> 3] |= 1U << (i & 7);
                ++count;
            }
        }
        if (compact && count) {
            UL j = 0;
#ifdef SELECTOR
            if (need + 2 * count <= cache_limit)
#endif
                dense = whdf_malloc(2 * count);
            if (dense)
                for (i = 0; i < n; ++i)
                    if (bits[i >> 3] & (1U << (i & 7)))
                        dense[j++] = (unsigned short)i;
        }
    }
    invalidate_query(session);
    if (compact || mapping) {
        free_index(session->index);
        session->index = NULL;
    }
    whdf_free(mapping);
#ifdef RETURN_MAP
    /* Commit only after cancellation points. A failed allocation drops
     * both maps and the existing demand path handles the new profile. */
    saved = NULL;
    if (bits && keep) {
        saved = bits + bytes;
        memcpy(saved, keep, bytes);
        saved_count = members;
    }
#endif
    whdf_free(owned);
#ifdef SELECTOR
    bundled = bits && slot >= 0;
#endif
    owned = block;
    mapping = dense;
    bitmap = bits;
    winners = ids;

    members = count;
    active = p;
    filtering = p >= 0;
    blank_rank = blank_pos = 0;
    return 1;
}

#if defined(RETURN_MAP) && WHDF_MEMDEBUG
/* Compare every bit against full winner selection outside timed work.
 * Do not populate lazy winner slots before the measured pages. */
static void check_membership(void)
{
    UL i, count = 0;
    if (!bitmap)
        return;
    for (i = 0; i < info.title_count; ++i) {
        UL id = resolve(i);
        CHECK(!!eligible(i) == (id != NONE));
        count += id != NONE;
    }
    CHECK(count == members);
}
#endif

static WHDF_SearchContinuation token;
static WHDF_SearchRow rows[20];
static UL total;
static int audit;
static size_t page_size = 20;

/* Record count, page, resolution, display flush and first archive inspection
 * separately. Audit mode drains each query and prints every identity. */
static void query(const char *text, int mode, int later)
{
    UL start = now(), qtime, ptime, wtime, output, inspect, ids[20];
    size_t i, n, len;
    Byte buf[1024];
    if (!later) {
        OK(whdf_search_v2_query(session, mode, (const Byte *)text, strlen(text),
                                &total));
        OK(whdf_search_v2_continue_first(session, &token));
    }
    qtime = now();
    if (audit)
        printf("Q %d %s %lu\n", mode, *text ? text : "-", total);
    do {
        OK(whdf_search_v2_page(session, &token, rows, page_size, &n));
        ptime = now();
        CHECK(n || token.next_index == total);
        for (i = 0; i < n; ++i)
            ids[i] = filtering ? winner(rows[i].title_index) : NONE;
        wtime = now();
        for (i = 0; i < n; ++i) {
            UL t = rows[i].title_index;
            if (audit)
                printf("R %lu %lu\n", t, ids[i]);
            else {
                OK(whdf_catalogue_v2_display(cat, t, buf, sizeof(buf), &len));
                printf("R %lu %lu %.*s\n", t, ids[i], (int)len, (char *)buf);
            }
        }
        fflush(stdout);
        output = now();
        if (!audit && n) {
            UL t = rows[0].title_index;
            WHDF_CatalogueV2TitleView v;
            OK(whdf_catalogue_v2_title(cat, t, &v));
            archive(t, filtering ? ids[0] : v.first_variant, buf);
        }
        inspect = now();
        if (!audit)
            printf("Q %s %lu %lu %lu %lu %lu %lu %s\n",
                   later   ? "next"
                   : *text ? text
                           : "-",
                   total, qtime - start, ptime - qtime, wtime - ptime, output - start,
                   inspect - output, n ? (char *)buf : "-");
    } while (audit && token.next_index < total);
}

static void exercise(void)
{
    int i;
    const char *edits[] = {"",     "L",     "next", "LO",  "LOT",
                           "LOTU", "LOTUS", "LOTU", "LOT", NULL};
    for (i = 0; terms[i]; ++i) {
        if (!audit) {
            OK(whdf_search_v2_query(session, 1, NULL, 0, &total));
        } else
            invalidate_query(session);
        query(terms[i], 1, 0);
    }
    for (i = 0; edits[i]; ++i)
        if (!audit || i != 2)
            query(edits[i], 1, i == 2);
    if (audit) {
        query("A", 0, 0);
        query("LOTUS", 2, 0);
        query("1869", 2, 0);
        query("4TH", 0, 0);
        query("ADIFFERENTJOURNEY", 2, 0);
        query("TRAINADIFFERENT", 1, 0);
        query("TRAIN", 1, 0);
        query("JOURNEY", 1, 0);
        query("L", 1, 0);
        query("L", 1, 0);
    }
}

#if WHDF_MEMDEBUG
#include "catalogue_io.h"

/* Once open returns, any new catalogue access through the project seam
 * is a regression, including a read through an accidentally retained FILE. */
static FILE *deny_open(void *opaque, const char *path, const char *mode)
{
    (void)opaque;
    (void)path;
    (void)mode;
    abort();
}

static size_t deny_read(void *opaque, void *buf, size_t size, size_t n, FILE *file)
{
    (void)opaque;
    (void)buf;
    (void)size;
    (void)n;
    (void)file;
    abort();
}

/* Dump rejection dimensions and successful confidence/preference keys
 * once per profile, independently of the title cache being exercised. */
static void reasons(int method, int kind)
{
    UL i;
#ifdef SELECTOR
    if (!audit || method < 0 || kind != 4 || page_size != 20)
#else
    if (!audit || method != 3 || kind != 4 || page_size != 20)
#endif
        return;
    for (i = 0; i < info.variant_count; ++i) {
#ifdef SELECTOR
        Choice a;
        evaluate(i, &a);
#else
        Choice a = evaluate(i);
#endif
        WHDF_CatalogueV2VariantView v;
        OK(whdf_catalogue_v2_variant(cat, i, &v));
#ifdef SELECTOR
        printf("WHY %lu %u %lu %d %d %d\n", i, a.reason, a.reason ? 0UL : a.rank,
               !v.language_mask && !(a.f.conflict & 2),
               !a.f.video && !(a.f.conflict & 1), a.f.label == 15360);
#else
        printf("WHY %lu %u %lu %d\n", i, a.reason, a.reason ? 0UL : a.rank,
               !v.language_mask);
#endif
    }
}
#endif

#ifdef SIDE
#include "side.h"
#endif

/* Arguments: catalogue, method (-1 unfiltered), index, dense, audit page.
 * Selector adds an optional per-generation byte ceiling. Methods 0..5
 * are demand, bitmap, eager, lazy, maps and maps with lazy winners. */
int main(int argc, char **argv)
{
    WHDF_SearchOptions options;
    WHDF_SearchV2StoragePolicy policy = {WHDF_SEARCH_V2_STORAGE_PAGE, 80};
    WHDF_SearchV2StorageInfo storage;
    WHDF_SearchV2IndexInfo ix;
    int method, kind, compact, i, p;
    UL start, opened, built, ready, budget;
#ifdef SELECTOR
    int changes[] = {0, 0, 1, 0, 2, 0, 3, 0, 4, 0, 5, 0, 6, 0, 7, 8, 9};
    int limit;
#if WHDF_MEMDEBUG
    int recovery = argc == 7 && !strcmp(argv[6], "retry");
#endif
#else
    int changes[] = {0, 0, 1, 0, 2, 0, 3};
#endif
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    WHDF_MemoryStats stats;
    UL allocations;
#endif
#ifdef SELECTOR
    CHECK(argc == 6 || argc == 7);
    if (argc == 7) {
#if WHDF_MEMDEBUG
        if (!recovery)
#endif
            cache_limit = strtoul(argv[6], NULL, 10);
    }
#else
    CHECK(argc == 6);
#endif
    method = atoi(argv[2]);
    kind = atoi(argv[3]);
    compact = atoi(argv[4]);
    audit = atoi(argv[5]);
#ifdef SELECTOR
    CHECK(method >= -1 && method <= 5 && (kind == 0 || kind == 1 || kind == 4));
    CHECK(!compact || (method == 1 || method == 2));
#else
    CHECK(method >= -1 && method <= 3 && (kind == 0 || kind == 1 || kind == 4));
#endif
    CHECK(audit >= 0 && audit <= 20);
    if (audit)
        page_size = audit;
#ifdef SELECTOR
    if (!cache_limit)
        compact = 0;
#endif
    if (audit && !method && !kind)
        policy.optional_byte_ceiling = 0;
    budget = kind == 4 ? 81920UL : kind ? 16384UL : 0;
#if WHDF_PLATFORM_AMIGA
    request.tr_node.io_Message.mn_ReplyPort = CreateMsgPort();
    CHECK(request.tr_node.io_Message.mn_ReplyPort);
    CHECK(!OpenDevice((STRPTR) "timer.device", UNIT_ECLOCK,
                      (struct IORequest *)&request, 0));
    TimerBase = request.tr_node.io_Device;
#endif
    for (i = 1; i < 256; ++i)
        population[i] = population[i >> 1] + (i & 1);
    memset(&options, 0, sizeof(options));
    start = now();
    OK(whdf_catalogue_v2_open(argv[1], &cat));
    OK(whdf_catalogue_v2_info(cat, &info));
    CHECK(info.variant_count <= NONE && info.title_count <= NONE);
    stride = (info.variant_count + 7) / 8;
    OK(whdf_search_v2_open_policy(cat, &options, &policy, &storage, &session));
#if WHDF_MEMDEBUG
    {
        static WHDF_CatalogueIO io;
        io.open = deny_open;
        io.read = deny_read;
        whdf_catalogue_io_set(&io);
    }
#endif
    opened = now();
#ifdef SELECTOR
    if (!bind()) {
        puts("Unsupported or ambiguous selector vocabulary");
        change(-1, 0, 0, 0);
        whdf_search_v2_close(&session);
        whdf_catalogue_v2_close(&cat);
#if WHDF_MEMDEBUG
        whdf_catalogue_io_reset();
#endif
#if WHDF_PLATFORM_AMIGA
        CloseDevice((struct IORequest *)&request);
        DeleteMsgPort(request.tr_node.io_Message.mn_ReplyPort);
#endif
        return 10;
    }
#endif
    CHECK(change(method < 0 ? -1 : 0, method, compact, 0));
    built = now();
#if WHDF_MEMDEBUG
    if (audit && kind && !method && page_size == 10)
        whdf_mem_fail_after(0, 0);
#endif
#ifdef SIDE
    CHECK(kind == 4 && method == 3 && !compact);
#if !WHDF_PLATFORM_AMIGA
    if (getenv("WRITE_SIDE")) {
        OK(whdf_search_v2_prepare_index(session, kind, budget, &ix));
        CHECK(session->index);
        save_index(&ix);
    } else
#endif
    {
#if WHDF_MEMDEBUG && !WHDF_PLATFORM_AMIGA
        if (getenv("FAIL_SIDE"))
            whdf_mem_fail_after(atoi(getenv("FAIL_SIDE")), 0);
#endif
        loaded = restore_index(budget, &ix);
#if WHDF_MEMDEBUG && !WHDF_PLATFORM_AMIGA
        whdf_mem_clear_failure();
#endif
    }
#else
    OK(whdf_search_v2_prepare_index(session, kind, budget, &ix));
#endif
#if WHDF_MEMDEBUG
    if (audit && kind && !method && page_size == 10) {
        whdf_mem_clear_failure();
        CHECK(!session->index);
    }
#endif
    ready = now();
#ifdef SIDE
    printf("SIDE %d %lu %lu\n", loaded, io_ticks, ready - built - io_ticks);
#endif
    printf("READY %lu %lu %lu %lu %lu %lu %lu %lu %d\n", hz, opened - start,
           built - opened, ready - built, ready - start, (UL)ix.bytes,
           mapping ? 2 * members : 0UL, members, (int)ix.selected);
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    stats = whdf_mem_stats();
    allocations = stats.allocations;
    printf("MEM %lu %lu %lu %lu\n", (UL)stats.live_bytes, (UL)stats.peak_bytes,
           (UL)stats.largest_request, allocations);
#endif
#if WHDF_MEMDEBUG
    reasons(method, kind);
#endif
#if defined(RETURN_MAP) && WHDF_MEMDEBUG
    check_membership();
#endif
    exercise();
#ifdef SELECTOR
    if (!audit) {
        query("L", 1, 0);
        query("L", 1, 0);
    }
#endif
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    stats = whdf_mem_stats();
    CHECK(stats.allocations == allocations);
#endif
#if defined(SELECTOR) && WHDF_MEMDEBUG
    /* Measure a failed replacement, uncached page and same-lane retry
     * separately from the paired release launches. Lane 7 is unbundled. */
    if (recovery) {
        CHECK(!audit && (method == 3 || method == 5) && winners);
        for (i = 0; i < 3; ++i) {
            p = i == 2 ? LANE_MAIN : 7;
            if (!i)
                whdf_mem_fail_after(0, 0);
            start = now();
            CHECK(change(p, method, 0, 0));
            built = now();
            whdf_mem_clear_failure();
            CHECK((bitmap != NULL) == (i != 0));
            CHECK((winners != NULL) == (i != 0));
            printf("RECOVER %d %lu %lu\n", p, built - start, members);
            allocations = whdf_mem_stats().allocations;
            query("ISHAR3", 1, 0);
            CHECK(whdf_mem_stats().allocations == allocations);
        }
        method = -1;
    }
#endif
    if (method >= 0) {
        WHDF_SearchContinuation stale;
        size_t n;
#ifdef SELECTOR
        limit = audit ? sizeof(cases)/sizeof(cases[0]) :
                (method == 1 || method >= 4 || (method == 3 && argc == 7)) ? sizeof(changes)/sizeof(changes[0]) : 7;
        for (i = 1; i < limit; ++i) {
#else
        for (i = 1; i < (int)(audit ? sizeof(cases) / sizeof(cases[0])
                                    : sizeof(changes) / sizeof(changes[0]));
             ++i) {
#endif
            p = audit ? i : changes[i];
            OK(whdf_search_v2_continue_first(session, &stale));
            if (audit)
                OK(whdf_search_v2_page(session, &stale, rows, 1, &n));
            start = now();
            CHECK(change(p, method, compact, 0));
            built = now();
            if (compact && !session->index)
                OK(whdf_search_v2_prepare_index(session, kind, budget, &ix));
            ready = now();
            printf("CHANGE %d %lu %lu %lu %lu\n", p, built - start, ready - built,
                   members, (UL)ix.bytes);
#if defined(SELECTOR) && (WHDF_MEMDEBUG || WHDF_MEMPROFILE)
            allocations = whdf_mem_stats().allocations;
#endif
#if defined(RETURN_MAP) && WHDF_MEMDEBUG
            check_membership();
#endif
            if (audit) {
#if WHDF_MEMDEBUG
                reasons(method, kind);
#endif
                CHECK(whdf_search_v2_page(session, &stale, rows, 1, &n) != WHDF_CAT_OK);
                query("", 1, 0);
                query("L", 1, 0);
            } else
                query("ISHAR3", 1, 0);
#if defined(SELECTOR) && (WHDF_MEMDEBUG || WHDF_MEMPROFILE)
            CHECK(whdf_mem_stats().allocations == allocations);
#endif
        }
#ifdef SELECTOR
        if (audit && cache_limit < cache_bytes(method, method == 4 ? 0 : -1, info.title_count))
            CHECK(!winners && (!bitmap || method == 4));
        else
#endif
        if (audit && method && info.title_count > 1) {
            OK(whdf_search_v2_continue_first(session, &stale));
            CHECK(!change(0, method, compact, 1));
            OK(whdf_search_v2_page(session, &stale, rows, 1, &n));
            query("", 1, 0);
#if WHDF_MEMDEBUG
            whdf_mem_fail_after(0, 0);
            CHECK(change(1, method, compact, 0));
            whdf_mem_clear_failure();
            CHECK(!bitmap);
            puts("RETRY 1");
            query("", 1, 0);
#ifdef SELECTOR
            CHECK(change(1, method, compact, 0));
            CHECK(bitmap);
            query("", 1, 0);
#endif
#endif
            CHECK(change(0, method, compact, 0));
            CHECK(bitmap);
            puts("RETRY 0");
            query("", 1, 0);
        }
    }
#if defined(RETURN_MAP) && WHDF_MEMDEBUG
    /* Cancel a return with a saved map, then fail its allocation.
     * The outgoing lane must survive cancellation and retry must rebuild. */
    if (audit && bitmap && info.title_count > 1) {
        CHECK(change(0, method, 0, 0));
        CHECK(change(1, method, 0, 0));
        CHECK(!change(0, method, 0, 1) && active == 1);
        check_membership();
        whdf_mem_fail_after(0, 0);
        CHECK(change(0, method, 0, 0) && !bitmap);
        whdf_mem_clear_failure();
        CHECK(change(0, method, 0, 0) && bitmap);
        check_membership();
    }
#endif
    change(-1, 0, 0, 0);
    whdf_search_v2_close(&session);
    whdf_catalogue_v2_close(&cat);
#if WHDF_MEMDEBUG
    whdf_catalogue_io_reset();
#endif
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    stats = whdf_mem_stats();
    printf("CLOSE %lu %lu %lu %lu\n", (UL)stats.peak_bytes, (UL)stats.largest_request,
           (UL)stats.live_bytes, stats.errors);
    CHECK(!stats.live_bytes && !stats.errors);
#endif
#if WHDF_PLATFORM_AMIGA
    CloseDevice((struct IORequest *)&request);
    DeleteMsgPort(request.tr_node.io_Message.mn_ReplyPort);
#endif
    puts("DONE");
    return 0;
}
