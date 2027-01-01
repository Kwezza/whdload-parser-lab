/* Private resident selector for 5E.1F.1. All record pointers borrow the open
 * image. The driver owns the single active session and bounded group scratch.
 */
extern const Byte *preference_record(const WHDF_CatalogueV2 *, UL);
enum { AUTO, LOW, STANDARD, EXPANDED, IGNORE };
typedef struct {
    /* Total (unspecified pool), Chip, Fast, Slow. General expansion is
     * distinct and never populated from the four V2 qualifiers. */
    UL ram[4], cpu, label, expansion;
    /* Known bits 0..3 represent the four pool slots, 4 CPU and 5 expansion.
     * Conflict bits denote video, language, RAM, other and multiple labels. */
    unsigned known, conflict, low, chipset, video, edition, platform, mask;
    const Byte *facts;
    unsigned count;
    WHDF_CatalogueV2VariantView v;
} Facts;
typedef struct {
    UL id, rank;
    unsigned reason, lang, video, chip, edition, unknown;
    Facts f;
} Choice;
static unsigned en, fr, de, aga, ecs, ocs, pal, ntsc, lowmem, cd32;
static Choice group[64];

/* V2 stores descriptions and IDs but no token strings. Bind local references
 * once. Missing vocabulary has no explicit matches on a sparse image. */
static void bind(void)
{
    unsigned i;
    WHDF_CatalogueV2DefinitionView d;
    for (i = 1; i <= whdf_catalogue_v2_definition_count(cat); ++i) {
        OK(whdf_catalogue_v2_definition(cat, i, &d));
#define IS(fieldno, s)                                                                 \
    (d.field == (fieldno) && d.description_length == sizeof(s) - 1 &&                  \
     !memcmp(d.description, s, sizeof(s) - 1))
        if (d.field == 0 && d.external_id && d.external_id <= 16) {
            unsigned bit = 1U << (d.external_id - 1);
            if (IS(0, "English"))
                en = bit;
            if (IS(0, "German"))
                de = bit;
            if (IS(0, "French"))
                fr = bit;
        }
        if (IS(1, "Advanced Graphics Architecture"))
            aga = i;
        if (IS(1, "Enhanced Chip Set"))
            ecs = i;
        if (IS(1, "Original Chip Set"))
            ocs = i;
        if (IS(9, "NTSC 60Hz"))
            ntsc = i;
        if (IS(9, "PAL") || IS(9, "Synthetic PAL"))
            pal = i;
        if (IS(6, "Designed for low memory systems"))
            lowmem = i;
        if (IS(2, "Commodore CD32"))
            cd32 = i;
#undef IS
    }
}

/* Keep the complete evidence stream (including strength and conflicts).
 * Pack, title and local variant address archive() on this image only. */
static void extract(UL id, Facts *f)
{
    const Byte *r;
    unsigned i;
    memset(f, 0, sizeof(*f));
    OK(whdf_catalogue_v2_variant(cat, id, &f->v));
    f->mask = f->v.language_mask;
    if (f->v.extension_offset == 0xffffffffUL)
        return;
    r = preference_record(cat, f->v.extension_offset);
    f->count = whdf_be16(r);
    f->facts = r += 6;
    for (i = 0; i < f->count; i++, r += 13) {
        unsigned field = r[0], ref;
        if (r[10]) {
            f->conflict |= field == 9 ? 1 : field == 0 ? 2 : field == 8 ? 4 : 8;
            continue;
        }
        if (field == 22 || field == 23)
            continue;
        ref = whdf_be16(r + 1);
        if (field == 9) {
            unsigned value = ref && ref == pal ? 1 : ref && ref == ntsc ? 2 : 3;
            /* Multiple explicit standards can arrive without a conflict bit. */
            if (f->video && f->video != value)
                f->conflict |= 1;
            f->video = value;
        }
        if (field == 2)
            f->platform = ref && ref == cd32 ? 2 : 1;
        if (field == 21)
            f->edition = 1;
        if (field == 6 && ref && ref == lowmem)
            f->low = 1;
        if (field == 1 && r[9] == 2 && ref) {
            unsigned level = ref == aga ? 3 : ref == ecs ? 2 : ref == ocs ? 1 : 0;
            if (level > f->chipset)
                f->chipset = level;
        }
        if (field == 7 && r[9] == 2) {
            UL n = whdf_be32(r + 5);
            f->known |= 16;
            if (n > f->cpu)
                f->cpu = n;
        }
        if (field == 8) {
            unsigned q = whdf_be16(r + 3);
            UL n = whdf_be32(r + 5);
            if (n && f->label && n != f->label)
                f->conflict |=
                    16; /* Multiple amounts need not contradict pool minima. */
            if (n)
                f->label = n;
            if (q <= 3 && r[9] == 2) {
                f->known |= 1U << q;
                if (n > f->ram[q])
                    f->ram[q] = n;
            }
        }
    }
    if (f->conflict & (4 | 16))
        f->label = 0;
}

/* Qualified Slow is other RAM. There is no V2 general expansion tag. */
static int fits(Facts *f)
{
    UL *r = f->ram;
    return r[1] <= profile.chip && r[2] <= profile.fast && r[3] <= profile.other &&
           f->expansion <= profile.fast + profile.other &&
           r[0] <= profile.chip + profile.fast + profile.other;
}
/* Match the first allowed language just once. Absent tags can match
 * even when this image embeds no explicit English or PAL definition.
 * Rejection bits are decoded independently by the Python trace verifier. */
static void evaluate(UL id, Choice *a)
{
    Facts *f = &a->f;
    unsigned mask, i, absent;
    a->id = id;
    extract(id, f);
    absent = !f->mask && !(f->conflict & 2);
    mask = f->mask & ~(profile.exclude_de ? de : 0);
    for (i = 0; profile.languages[i]; i++) {
        char c = profile.languages[i];
        if ((c == '*' && (mask || !f->mask)) || (c == 'E' && absent) ||
            (mask & (c == 'F'   ? fr
                     : c == 'D' ? de
                                : en)))
            break;
    }
    a->lang = i;
    a->chip = f->chipset == 3 ? 0 : f->chipset == 2 ? 1 : 2;
    a->video = (f->conflict & 1) || f->video > 1;
    a->edition = f->edition ^ (profile.edition == 2);
    a->unknown = (f->conflict & 15) || !f->chipset || !f->video || f->video == 3 ||
                 ((f->known & 22) != 22);
    a->reason = (f->chipset > profile.level) | ((f->cpu > profile.cpu) << 1) |
                (!fits(f) << 2) | ((profile.pal && a->video) << 3) |
                (!profile.languages[i] << 4) | ((profile.strict && a->unknown) << 5) |
                ((profile.mode != IGNORE && profile.ceiling && !(f->known & 15) &&
                  f->label > profile.chip + profile.fast + profile.other)
                 << 6) |
                (((profile.platform == 1 && f->platform) ||
                  (profile.platform == 2 && f->platform != 2))
                 << 7) |
                ((profile.edition == 1 && f->edition) << 8);
    a->rank = a->unknown * 256 + a->lang * 32 + a->video * 8 + a->chip * 2 + a->edition;
}

/* Compare all retained features conservatively in stored order. */
static const Byte *feature(Facts *f, unsigned *i)
{
    while (*i < f->count) {
        const Byte *r = f->facts + 13 * (*i)++;
        if (r[0] != 8 && r[0] != 23 &&
            !(r[0] == 6 && lowmem && whdf_be16(r + 1) == lowmem))
            return r;
    }
    return NULL;
}
static int same(Facts *a, Facts *b)
{
    unsigned i = 0, j = 0;
    if (a->mask != b->mask || a->v.version_index != b->v.version_index)
        return 0;
    for (;;) {
        const Byte *x = feature(a, &i), *y = feature(b, &j);
        if (!x || !y)
            return x == y;
        if (memcmp(x, y, 13))
            return 0;
    }
}
static int newer(unsigned u, unsigned v)
{
    const Byte *x = NULL, *y = NULL;
    unsigned nx = 0, ny = 0, i = 0, j = 0;
    if (u == v)
        return 0;
    if (u != NONE)
        OK(whdf_catalogue_v2_dictionary(cat, 1, u, &x, &nx));
    if (v != NONE)
        OK(whdf_catalogue_v2_dictionary(cat, 1, v, &y, &ny));
    while (i < nx || j < ny) {
        UL m = component(x, nx, &i), n = component(y, ny, &j);
        if (m != n)
            return m > n ? 1 : -1;
    }
    return 0;
}
/* Compare representatives in priority order. Memory is already resolved
 * within each family. Equal names use CRC presence and value in this pack. */
static int ahead(UL title, Choice *a, Choice *b)
{
    WHDF_CatalogueV2VariantView *x = &a->f.v, *y = &b->f.v;
    const char *p;
    Byte l[1024], r[1024];
    int d;
    if (a->unknown != b->unknown)
        return !a->unknown;
    for (p = profile.order; *p; p++) {
        switch (*p) {
        case 'L':
            d = (int)b->lang - a->lang;
            break;
        case 'V':
            d = (int)b->video - a->video;
            break;
        case 'C':
            d = (int)b->chip - a->chip;
            break;
        case 'E':
            d = (int)b->edition - a->edition;
            break;
        case 'R':
            d = newer(x->version_index, y->version_index);
            break;
        default:
            continue;
        }
        if (d)
            return d > 0;
    }
    if (x->size != y->size)
        return x->size < y->size;
    archive(title, a->id, l);
    archive(title, b->id, r);
    d = strcmp((char *)l, (char *)r);
    if (d)
        return d < 0;
    if (x->crc_present != y->crc_present)
        return x->crc_present > y->crc_present;
    return x->crc32 < y->crc32;
}

/* Membership needs just one surviving archive. */
static UL member(UL title)
{
    WHDF_CatalogueV2TitleView t;
    UL i;
    OK(whdf_catalogue_v2_title(cat, title, &t));
    for (i = 0; i < t.variant_count; i++) {
        evaluate(t.first_variant + i, group);
        if (!group->reason)
            return group->id;
    }
    return NONE;
}

/* Eliminate dominated siblings before global ranking. An unlabelled entry
 * cannot bridge two numeric alternatives into a non-transitive ordering. */
static UL resolve(UL title)
{
    WHDF_CatalogueV2TitleView t;
    /* Keep the candidate index. vbcc -O2 reused the nested Facts address
     * as a Choice pointer when both pointers were live across this loop. */
    unsigned best = 64;
    unsigned i, j, n = 0;
    unsigned reduced = profile.mode == LOW || (profile.mode == AUTO && !profile.fast &&
                                               profile.chip + profile.other <= 2048);
    OK(whdf_catalogue_v2_title(cat, title, &t));
    CHECK(t.variant_count <= 64);
    for (i = 0; i < t.variant_count; i++) {
        evaluate(t.first_variant + i, &group[n]);
        if (!group[n].reason)
            n++;
    }
    for (i = 0; i < n; i++) {
        Choice *a = &group[i];
        Facts *x = &a->f;
        if (profile.mode != IGNORE) {
            for (j = 0; j < n; j++) {
                Facts *y = &group[j].f;
                if (i == j || a->unknown != group[j].unknown)
                    continue;
                if ((x->low != y->low ? y->low == reduced
                                      : reduced && y->label && y->label < x->label) &&
                    same(x, y))
                    break;
            }
            if (j < n)
                continue;
        }
        if (best == 64 || ahead(title, &group[i], &group[best]))
            best = i;
    }
    return best < 64 ? group[best].id : NONE;
}
/* Zero means unresolved or absent. Bitmap distinguishes the two.
 * Encoded ID 65535 is valid for archive index 65534. */
static UL winner(UL title)
{
    UL id;
    if (!winners)
        return resolve(title);
    if (winners[title])
        return (UL)winners[title] - 1;
    if (!(bitmap[title >> 3] & (1U << (title & 7))))
        return NONE;
    id = resolve(title);
    CHECK(id != NONE);
    winners[title] = (unsigned short)(id + 1);
    return id;
}

/* The optional five-map trial covers only the fixed neighbouring profiles.
 * Fold each changed predicate into the result for this archive BEFORE
 * unioning survivors at title level. No cross-archive evidence joins. */
static unsigned neighbouring_maps(UL title)
{
    WHDF_CatalogueV2TitleView t;
    UL i;
    unsigned flags = 0;
    OK(whdf_catalogue_v2_title(cat, title, &t));
    for (i = 0; i < t.variant_count; ++i) {
        Choice *a = group;
        evaluate(t.first_variant + i, a);
        if (!(a->reason & ~64U))
            flags |= 16; /* ceiling off */
        if (a->reason)
            continue;
        flags |= 1;
        if ((a->f.mask & en) || (!a->f.mask && !(a->f.conflict & 2)))
            flags |= 2;
        if (a->f.chipset <= cases[LANE_ECS].level)
            flags |= 4;
        if (!a->video)
            flags |= 8;
        if (flags == 31)
            break;
    }
    return flags;
}

/* Ceiling per generation. Atomic replacement can transiently hold two. */
static UL cache_limit = 8192;
static UL cache_bytes(int method, int slot, UL n)
{
    UL bytes = (n + 7) / 8;
    if (slot >= 0)
        return 5 * bytes;
    if (method == 2 || method == 3)
        return bytes + 2 * n;
    return bytes;
}

static int map_slot(int p)
{
    switch (p) {
    case LANE_MAIN:
    case LANE_PRIORITY:
    case LANE_LOW:
        return 0;
    case LANE_ENGLISH:
        return 1;
    case LANE_ECS:
        return 2;
    case LANE_PAL:
        return 3;
    case LANE_UNCAPPED:
        return 4;
    default:
        return -1;
    }
}
