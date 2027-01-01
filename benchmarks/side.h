/* Private combined index interchange trial. Only the little-endian host
 * writes. The guest and host both validate before publishing ownership. */
static UL table[256], io_ticks;
static int loaded;

/* Reflected CRC32 for accidental corruption of locally generated files. */
static UL digest(UL c, const Byte *p, UL n)
{
    while (n--)
        c = table[(c ^ *p++) & 255] ^ (c >> 8);
    return c;
}

static UL title_crc(void)
{
    UL i, j, c, n;
    int plain;
    const Byte *p = whdf_v2_title_span(cat, &n, &plain);
    for (i = 0; i < 256; ++i) {
        c = i;
        for (j = 0; j < 8; ++j)
            c = (c >> 1) ^ ((c & 1) ? 0xedb88320UL : 0);
        table[i] = c;
    }
    return digest(0xffffffffUL, p, n);
}

static UL number(const Byte *p)
{
    return (((UL)p[0] << 8 | p[1]) << 16) | ((UL)p[2] << 8) | p[3];
}

#if !WHDF_PLATFORM_AMIGA
static void encode(Byte *p, UL n)
{
    int i;
    for (i = 3; i >= 0; --i) {
        p[i] = (Byte)n;
        n >>= 8;
    }
}

static void swap_words(Byte *p, UL bytes)
{
    while (bytes) {
        Byte t = p[0];
        p[0] = p[1];
        p[1] = t;
        p += 2;
        bytes -= 2;
    }
}

/* Only sparse postings contain words. Maps retain their bit order. */
static void swap_lists(TitleIndex *x, UL entries)
{
    UL i;
    for (i = x->alphabet; i < entries; ++i) {
        IndexEntry *e = x->entries + i;
        if (!pair_bitmap(x, e))
            swap_words(x->data + 2UL * e->offset, 2UL * e->count);
    }
}

/* Restore the original in-memory index for the control queries. */
static void save_index(WHDF_SearchV2IndexInfo *ix)
{
    TitleIndex *x = session->index;
    Byte h[20] = {'W','I','X',1};
    UL a = x->alphabet, entries = a * (a + 1), d = entries * 6;
    UL n = ix->bytes - sizeof(*x) - d, c;
    FILE *f = fopen("side", "wb");
    CHECK(f && sizeof(IndexEntry) == 6);
    encode(h + 4, title_crc());
    encode(h + 8, info.title_count);
    encode(h + 12, n);
    swap_lists(x, entries);
    swap_words((Byte *)x->entries, d);
    c = digest(0xffffffffUL, h, 16);
    c = digest(c, x->code, 256);
    c = digest(c, (Byte *)x->entries, d);
    encode(h + 16, digest(c, x->data, n) ^ 0xffffffffUL);
    CHECK(fwrite(h, 1, 20, f) == 20 && fwrite(x->code, 1, 256, f) == 256);
    CHECK(fwrite(x->entries, 1, d, f) == d && fwrite(x->data, 1, n, f) == n);
    CHECK(!fclose(f));
    swap_words((Byte *)x->entries, d);
    swap_lists(x, entries);
}
#endif

/* Check each address before using it, even with a matching CRC. */
static int validate_index(TitleIndex *x, UL entries, UL n)
{
    UL i, j, pos = 0;
    for (i = 0; i < entries; ++i) {
        IndexEntry *e = x->entries + i;
        if (e->count > info.title_count)
            return 0;
        if (i < x->alphabet) {
            if (pos != e->offset)
                return 0;
            pos += x->stride;
            if (i + 1 == x->alphabet)
                pos += pos & 1;
        } else if (e->count) {
            if (pos != 2UL * e->offset)
                return 0;
            if (pair_bitmap(x, e))
                pos += (x->stride + 1UL) & ~1UL;
            else {
                if (pos + 2UL * e->count > n)
                    return 0;
                for (j = 0; j < e->count; ++j) {
                    UL v = ((UL)x->data[pos] << 8) | x->data[pos + 1];
                    if (v >= info.title_count)
                        return 0;
                    pos += 2;
                }
            }
        } else if (e->offset)
            return 0;
    }
    return pos == n;
}

/* Fixed benchmark path. Leave session empty on every failure. */
static int restore_index(UL budget, WHDF_SearchV2IndexInfo *ix)
{
    Byte h[20], codes[256];
    UL t = now(), i, a = 0, entries, d, n, c;
    FILE *f = fopen("side", "rb");
    TitleIndex *x = NULL;
    int ok = 0;
    memset(ix, 0, sizeof(*ix));
    if (!f)
        return 0;
    if (sizeof(IndexEntry) != 6 || fread(h, 1, 20, f) != 20 ||
        memcmp(h, "WIX\001", 4) || number(h + 8) != info.title_count ||
        fread(codes, 1, 256, f) != 256)
        goto done;
    for (i = 0; i < 256; ++i)
        if (codes[i] > a)
            a = codes[i];
    entries = a * (a + 1);
    d = 6 * entries;
    n = number(h + 12);
    if (!a || !n || n > budget || sizeof(*x) + d > budget - n)
        goto done;
    x = whdf_calloc(1, sizeof(*x));
    if (!x)
        goto done;
    x->entries = whdf_calloc(1, d);
    x->data = whdf_calloc(1, n);
    if (!x->entries || !x->data || fread(x->entries, 1, d, f) != d ||
        fread(x->data, 1, n, f) != n || fgetc(f) != EOF || ferror(f))
        goto done;
    io_ticks = now() - t;
    if (number(h + 4) != title_crc())
        goto done;
    c = digest(0xffffffffUL, h, 16);
    c = digest(c, codes, 256);
    c = digest(c, (Byte *)x->entries, d);
    if ((digest(c, x->data, n) ^ 0xffffffffUL) != number(h + 16))
        goto done;
    x->kind = WHDF_INDEX_BOTH;
    x->alphabet = a;
    x->stride = (info.title_count + 7) / 8;
    memcpy(x->code, codes, 256);
#if !WHDF_PLATFORM_AMIGA
    swap_words((Byte *)x->entries, d);
#endif
    if (!validate_index(x, entries, n))
        goto done;
#if !WHDF_PLATFORM_AMIGA
    swap_lists(x, entries);
#endif
    ok = 1;
done:
    if (fclose(f) || !ok) {
        free_index(x);
        return 0;
    }
    session->index = x;
    ix->selected = WHDF_INDEX_BOTH;
    ix->bytes = sizeof(*x) + d + n;
    return 1;
}
