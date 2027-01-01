/*
 * Local WIX2 companion for the combined Contains index. Included only
 * by search_v2.c. Validate wire bytes before publishing the three owned
 * allocations. The host install check separately proves posting parity.
 */
#include "catalogue_io.h"

static unsigned long wix_word(const unsigned char *p)
{
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
           ((unsigned long)p[2] << 8) | p[3];
}

/* Bound both file reads and resident fingerprint work between polls.
 * A NULL stream hashes already resident bytes without modifying them. */
static WHDF_CatalogueCode wix_digest(WHDF_SearchV2Session *s, FILE *file,
    unsigned char *dest, const unsigned char *p, unsigned long left,
    const unsigned long *table, unsigned long *crc)
{
    unsigned long c = *crc;
    while (left) {
        size_t n = left > 2048 ? 2048 : (size_t)left;
        if (search_cancelled(s))
            return WHDF_CAT_CANCELLED;
        if (file) {
            if (whdf_catalogue_io_read(dest, 1, n, file) != n)
                return WHDF_CAT_IO;
            p = dest;
            dest += n;
        }
        left -= n;
        while (n--)
            c = table[(c ^ *p++) & 255] ^ (c >> 8);
    }
    *crc = c;
    return WHDF_CAT_OK;
}

static unsigned short wix_short(const unsigned char *p)
{
    return (unsigned short)(((unsigned int)p[0] << 8) | p[1]);
}

/* Decode in place. Character offsets are bytes, pair offsets are words.
 * Sparse lists must be strictly increasing. Bitmap cardinalities are
 * compared with the independent runtime build at installation. */
static WHDF_CatalogueCode wix_decode(WHDF_SearchV2Session *s, TitleIndex *x,
    size_t entries, size_t length, unsigned long titles)
{
    size_t i, pos = 0;
    for (i = 0; i < entries; ++i) {
        IndexEntry *e = x->entries + i;
        const unsigned char *wire = (const unsigned char *)e;
        if (!(i & 63) && search_cancelled(s))
            return WHDF_CAT_CANCELLED;
        e->count = wix_short(wire);
        e->offset = wix_short(wire + 2);
        if (e->count > titles || e->cursor)
            return WHDF_CAT_FORMAT;
        if (i < x->alphabet) {
            if (pos != e->offset || !e->count)
                return WHDF_CAT_FORMAT;
            pos += x->stride;
            if (i + 1 == x->alphabet)
                pos += pos & 1;
        } else if (!e->count) {
            if (e->offset)
                return WHDF_CAT_FORMAT;
        } else {
            if (pos != 2UL * e->offset)
                return WHDF_CAT_FORMAT;
            if (pair_bitmap(x, e))
                pos += (x->stride + 1) & ~(size_t)1;
            else {
                size_t j;
                unsigned short *list = (unsigned short *)(x->data + pos);
                if (2UL * e->count > length - pos)
                    return WHDF_CAT_FORMAT;
                for (j = 0; j < e->count; ++j) {
                    unsigned short v = wix_short(x->data + pos);
                    if (v >= titles || (j && v <= list[j - 1]))
                        return WHDF_CAT_FORMAT;
                    if ((pos & 2047) == 0 && search_cancelled(s))
                        return WHDF_CAT_CANCELLED;
                    list[j] = v;
                    pos += 2;
                }
            }
        }
        if (pos > length)
            return WHDF_CAT_FORMAT;
    }
    return pos == length ? WHDF_CAT_OK : WHDF_CAT_FORMAT;
}

/* The caller owns cleanup even on short reads. Never use an untrusted
 * file length for allocation until both the representation and the
 * caller's separate index budget have been checked. */
static WHDF_CatalogueCode wix_read(WHDF_SearchV2Session *s, FILE *file,
    TitleIndex *x, size_t ceiling, size_t *used)
{
    unsigned char h[28], seen[256];
    unsigned long table[256], crc = 0xffffffffUL, title_crc = crc;
    unsigned long i, j, n, bytes, a = 0, entries, directory;
    const unsigned char *span;
    WHDF_CatalogueV2Info info;
    WHDF_CatalogueCode code;
    int plain;
    if (whdf_catalogue_io_read(h, 1, sizeof(h), file) != sizeof(h))
        return WHDF_CAT_IO;
    if (memcmp(h, "WIX\002", 4) || wix_word(h + 4) != 1 ||
        sizeof(IndexEntry) != 6 || sizeof(unsigned short) != 2)
        return WHDF_CAT_UNSUPPORTED;
    code = whdf_catalogue_v2_info(s->catalogue, &info);
    if (code != WHDF_CAT_OK)
        return code;
    if (info.search_rules_version != wix_word(h + 4))
        return WHDF_CAT_UNSUPPORTED;
    if (!info.title_count || info.title_count > 65535UL ||
        wix_word(h + 8) != info.stored_integrity ||
        wix_word(h + 12) != info.title_count)
        return WHDF_CAT_INTEGRITY;
    for (i = 0; i < 256; ++i) {
        unsigned long v = i;
        for (j = 0; j < 8; ++j)
            v = (v >> 1) ^ ((v & 1) ? 0xedb88320UL : 0);
        table[i] = v;
    }
    code = wix_digest(s, NULL, NULL, h, 24, table, &crc);
    if (code == WHDF_CAT_OK)
        code = wix_digest(s, file, x->code, NULL, 256, table, &crc);
    if (code != WHDF_CAT_OK)
        return code;
    memset(seen, 0, sizeof(seen));
    for (i = 0; i < 256; ++i) {
        unsigned int key = x->code[i];
        if (key) {
            if (seen[key])
                return WHDF_CAT_FORMAT;
            seen[key] = 1;
            ++a;
        }
    }
    if (!a)
        return WHDF_CAT_FORMAT;
    for (i = 1; i <= a; ++i)
        if (!seen[i])
            return WHDF_CAT_FORMAT;
    entries = a * (a + 1);
    directory = entries * sizeof(IndexEntry);
    n = wix_word(h + 16);
    if (!n || n > 139264UL || (n & 1))
        return WHDF_CAT_FORMAT;
    if (directory + n > ceiling - sizeof(*x))
        return WHDF_CAT_MEMORY;
    *used = sizeof(*x) + directory + n;
    x->kind = WHDF_INDEX_BOTH;
    x->alphabet = (unsigned int)a;
    x->stride = (info.title_count + 7) / 8;
    x->entries = whdf_malloc(directory);
    if (!x->entries)
        return WHDF_CAT_MEMORY;
    x->data = whdf_malloc(n);
    if (!x->data)
        return WHDF_CAT_MEMORY;
    code = wix_digest(s, file, (unsigned char *)x->entries, NULL,
                      directory, table, &crc);
    if (code == WHDF_CAT_OK)
        code = wix_digest(s, file, x->data, NULL, n, table, &crc);
    if (code != WHDF_CAT_OK)
        return code;
    if (whdf_catalogue_io_read(h, 1, 1, file) || !feof(file) || ferror(file))
        return WHDF_CAT_IO;
    if ((crc ^ 0xffffffffUL) != wix_word(h + 24))
        return WHDF_CAT_INTEGRITY;
    span = whdf_v2_title_span(s->catalogue, &bytes, &plain);
    code = wix_digest(s, NULL, NULL, span, bytes, table, &title_crc);
    if (code != WHDF_CAT_OK)
        return code;
    if ((title_crc ^ 0xffffffffUL) != wix_word(h + 20))
        return WHDF_CAT_INTEGRITY;
    return wix_decode(s, x, entries, n, info.title_count);
}

WHDF_CatalogueCode whdf_search_v2_load_index(WHDF_SearchV2Session *s,
    const char *path, size_t ceiling, WHDF_SearchV2IndexInfo *info)
{
    TitleIndex *x = NULL;
    WHDF_CatalogueCode code = WHDF_CAT_MEMORY;
    size_t used = 0;
    FILE *file;
    if (!s || !path || !*path || !info || s->index || s->query_valid ||
        !s->accelerated)
        return WHDF_CAT_ARGUMENT;
    memset(info, 0, sizeof(*info));
    if (search_cancelled(s))
        code = WHDF_CAT_CANCELLED;
    else if (ceiling >= sizeof(*x)) {
        file = whdf_catalogue_io_open(path, "rb");
        if (!file)
            code = WHDF_CAT_IO;
        else {
            x = whdf_calloc(1, sizeof(*x));
            if (x)
                code = wix_read(s, file, x, ceiling, &used);
            if (whdf_catalogue_io_close(file) && code == WHDF_CAT_OK)
                code = WHDF_CAT_IO;
            if (search_cancelled(s))
                code = WHDF_CAT_CANCELLED;
        }
    }
    if (code != WHDF_CAT_OK) {
        free_index(x);
        info->fallback = code;
        return code == WHDF_CAT_CANCELLED ? code : WHDF_CAT_OK;
    }
    s->index = x;
    info->selected = WHDF_INDEX_BOTH;
    info->bytes = used;
    return WHDF_CAT_OK;
}
