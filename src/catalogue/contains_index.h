/*
 * Private, session-owned v2 Contains indexes. Included by search_v2.c
 * to share the validated reader, cancellation and result emission paths.
 * No index bytes are serialised. Only explicit preparation allocates.
 */
typedef struct IndexEntry {
    unsigned short count, offset, cursor;
} IndexEntry;

typedef struct TitleIndex {
    WHDF_SearchV2Index kind;
    unsigned char code[256];
    unsigned int alphabet;
    size_t stride;
    IndexEntry *entries;
    unsigned char *data;
} TitleIndex;

static void free_index(TitleIndex *index)
{
    if (index) {
        whdf_free(index->data);
        whdf_free(index->entries);
        whdf_free(index);
    }
}

/* A pair uses a sorted ordinal list until a bitmap costs no more.
 * Its offset is in aligned two-byte units. During counting, cursor is
 * the last ordinal plus one. During filling it is the list write head. */
static int pair_bitmap(const TitleIndex *index, const IndexEntry *entry)
{
    return entry->count >= (index->stride + 1) / 2;
}

enum IndexPass { DISCOVER, COUNT_PAIRS, FILL_INDEX };

/* Walk raw and genuine alias separately. A fresh previous value at each
 * spelling prevents spurious pairs across the boundary. The reader has
 * validated every u16 length and the padded record stride. */
static WHDF_CatalogueCode index_pass(WHDF_SearchV2Session *s,
    TitleIndex *idx, enum IndexPass pass, size_t *text_bytes)
{
    unsigned long ordinal, bytes;
    unsigned long count = whdf_catalogue_v2_title_count(s->catalogue);
    int plain;
    const unsigned char *row = whdf_v2_title_span(s->catalogue, &bytes, &plain);
    unsigned char *out = idx->data;
    IndexEntry *pairs = idx->entries;
    int chars = idx->kind == WHDF_INDEX_CHARS || idx->kind == WHDF_INDEX_BOTH;
    if (pairs && idx->kind == WHDF_INDEX_BOTH)
        pairs += idx->alphabet;
    for (ordinal = 0; ordinal < count; ++ordinal) {
        unsigned long raw = ((unsigned long)row[4] << 8) | row[5];
        unsigned long payload = ((unsigned long)row[10] << 8) | row[11];
        unsigned long alias = row[8] == 3 ? payload : 0;
        const unsigned char *p = row + 12;
        int spelling;
        if (!(ordinal & 63UL) && search_cancelled(s))
            return WHDF_CAT_CANCELLED;
        row += (13UL + raw + payload) & ~1UL;
        if (idx->kind == WHDF_INDEX_TEXT && pass == DISCOVER) {
            /* The sum is bounded by the validated section size. */
            if (raw > 255 || alias > 255)
                return WHDF_CAT_UNSUPPORTED;
            *text_bytes += 2 + raw + alias;
            continue;
        }
        for (spelling = 0; spelling < 2; ++spelling) {
            unsigned long left = spelling ? alias : raw;
            unsigned int previous = 0;
            unsigned char *length = NULL;
            if (idx->kind == WHDF_INDEX_TEXT)
                length = out++;
            while (left) {
                unsigned long chunk = left > 1024 ? 1024 : left;
                left -= chunk;
                while (chunk--) {
                    unsigned int c = ascii_fold[*p++];
                    unsigned int key;
                    if (c == ' ' || c == '-' || c == '\'')
                        continue;
                    if (length) {
                        *out++ = (unsigned char)c;
                        continue;
                    }
                    /* Zero denotes an absent byte. Folded ASCII leaves
                     * fewer than 255 possible significant byte values. */
                    key = idx->code[c];
                    if (pass == DISCOVER) {
                        if (!key)
                            idx->code[c] = (unsigned char)++idx->alphabet;
                        continue;
                    }
                    if (chars && pass == FILL_INDEX) {
                        IndexEntry *entry = idx->entries + key - 1;
                        unsigned char *cell = idx->data + entry->offset +
                                              (ordinal >> 3);
                        unsigned int bit = 1U << (ordinal & 7);
                        if (!(*cell & bit)) {
                            *cell |= (unsigned char)bit;
                            ++entry->count;
                        }
                    }
                    if (idx->kind != WHDF_INDEX_CHARS) {
                        if (previous) {
                            IndexEntry *entry = pairs +
                                (previous - 1) * idx->alphabet + key - 1;
                            if (pass == COUNT_PAIRS) {
                                if (entry->cursor != ordinal + 1) {
                                    entry->cursor = (unsigned short)(ordinal + 1);
                                    ++entry->count;
                                }
                            } else if (pair_bitmap(idx, entry)) {
                                unsigned char *map =
                                    idx->data + 2UL * entry->offset;
                                map[ordinal >> 3] |=
                                    (unsigned char)(1U << (ordinal & 7));
                            } else {
                                unsigned short *list =
                                    (unsigned short *)idx->data + entry->offset;
                                if (!entry->cursor ||
                                    list[entry->cursor - 1] != ordinal)
                                    list[entry->cursor++] = (unsigned short)ordinal;
                            }
                        }
                        previous = key;
                    }
                }
                if (left && search_cancelled(s))
                    return WHDF_CAT_CANCELLED;
            }
            if (length)
                *length = (unsigned char)(out - length - 1);
        }
    }
    return WHDF_CAT_OK;
}

/* Charge directory and data separately. No temporary posting arrays.
 * All sizes derive from at most 65535 titles and 255 symbols. */
static WHDF_CatalogueCode build_index(WHDF_SearchV2Session *s,
    TitleIndex *idx, size_t ceiling, size_t *used)
{
    size_t bytes = 0, entries = 0, char_entries = 0, i;
    WHDF_CatalogueCode code = index_pass(s, idx, DISCOVER, &bytes);
    if (code != WHDF_CAT_OK)
        return code;
    if (idx->kind != WHDF_INDEX_TEXT) {
        entries = idx->alphabet;
        if (!entries)
            return WHDF_CAT_UNSUPPORTED;
        /* Combined indexing shares discovery and both posting passes.
         * Its character directory precedes the dense pair directory. */
        if (idx->kind != WHDF_INDEX_PAIRS)
            char_entries = idx->alphabet;
        if (idx->kind != WHDF_INDEX_CHARS)
            entries = char_entries + (size_t)idx->alphabet * idx->alphabet;
        if (entries > (ceiling - *used) / sizeof(IndexEntry))
            return WHDF_CAT_MEMORY;
        idx->entries = whdf_calloc(entries, sizeof(IndexEntry));
        if (!idx->entries)
            return WHDF_CAT_MEMORY;
        *used += entries * sizeof(IndexEntry);
        if (idx->kind != WHDF_INDEX_CHARS) {
            code = index_pass(s, idx, COUNT_PAIRS, &bytes);
            if (code != WHDF_CAT_OK)
                return code;
        }
        for (i = 0; i < entries; ++i) {
            IndexEntry *entry = idx->entries + i;
            if (!(i & 63U) && search_cancelled(s))
                return WHDF_CAT_CANCELLED;
            if (i < char_entries) {
                if (bytes > 65535UL)
                    return WHDF_CAT_UNSUPPORTED;
                entry->offset = (unsigned short)bytes;
                bytes += idx->stride;
                if (i + 1 == char_entries && idx->kind == WHDF_INDEX_BOTH)
                    bytes += bytes & 1U;
            } else {
                if (!entry->count)
                    continue;
                if (bytes / 2 > 65535UL)
                    return WHDF_CAT_UNSUPPORTED;
                entry->offset = (unsigned short)(bytes / 2);
                entry->cursor = 0;
                bytes += pair_bitmap(idx, entry) ?
                         (idx->stride + 1) & ~(size_t)1 : 2UL * entry->count;
            }
        }
    }
    if (!bytes)
        return WHDF_CAT_UNSUPPORTED;
    if (bytes > ceiling - *used)
        return WHDF_CAT_MEMORY;
    idx->data = whdf_calloc(bytes, 1);
    if (!idx->data)
        return WHDF_CAT_MEMORY;
    *used += bytes;
    return index_pass(s, idx, FILL_INDEX, &bytes);
}

WHDF_CatalogueCode whdf_search_v2_prepare_index(
    WHDF_SearchV2Session *s, WHDF_SearchV2Index kind,
    size_t ceiling, WHDF_SearchV2IndexInfo *info)
{
    unsigned long count;
    size_t used = sizeof(TitleIndex);
    TitleIndex *idx;
    WHDF_CatalogueCode code;
    if (!s || !info || s->index || s->query_valid || !s->accelerated ||
        (unsigned int)kind > WHDF_INDEX_BOTH)
        return WHDF_CAT_ARGUMENT;
    memset(info, 0, sizeof(*info));
    if (kind == WHDF_INDEX_NONE)
        return WHDF_CAT_OK;
    count = whdf_catalogue_v2_title_count(s->catalogue);
    if (!count || count > 65535UL) {
        info->fallback = WHDF_CAT_UNSUPPORTED;
        return WHDF_CAT_OK;
    }
    idx = ceiling >= used ? whdf_calloc(1, used) : NULL;
    if (!idx) {
        info->fallback = WHDF_CAT_MEMORY;
        return WHDF_CAT_OK;
    }
    idx->kind = kind;
    idx->stride = (count + 7) / 8;
    code = build_index(s, idx, ceiling, &used);
    if (code != WHDF_CAT_OK) {
        free_index(idx);
        info->fallback = code;
        return code == WHDF_CAT_CANCELLED ? code : WHDF_CAT_OK;
    }
    s->index = idx;
    info->selected = kind;
    info->bytes = used;
    return WHDF_CAT_OK;
}

/* Compare one length-prefixed spelling. Neither padding nor the next
 * spelling can participate, even when the current spelling is empty. */
static int folded_hit(const unsigned char *p, unsigned int length,
                      const unsigned char *query, size_t n)
{
    const unsigned char *last;
    if (length < n)
        return 0;
    last = p + (length - n);
    do {
        if (*p == *query && (n == 1 || !memcmp(p + 1, query + 1, n - 1)))
            return 1;
    } while (++p <= last);
    return 0;
}

/* The bitmap/list itself is an exact result for one symbol or one pair.
 * For longer queries each survivor must match one whole spelling. */
static WHDF_CatalogueCode scan_index(
    WHDF_SearchV2Session *s, unsigned long skip, WHDF_SearchRow *rows,
    size_t capacity, size_t *produced, unsigned long *matched, int store)
{
    const TitleIndex *idx = s->index;
    const unsigned char *q = s->query;
    const unsigned char *maps[8], *text = NULL, *titles;
    const unsigned short *list = NULL;
    const IndexEntry *best = NULL;
    unsigned long count = whdf_catalogue_v2_title_count(s->catalogue);
    unsigned long limit = count, i, bytes;
    size_t n = s->query_length, k, map_count = 0;
    int plain, exact = 0;
    unsigned int mask = 0;
    unsigned char shifts[256];
    const unsigned char *shift = NULL;
    if (search_cancelled(s))
        return WHDF_CAT_CANCELLED;
    titles = whdf_v2_title_span(s->catalogue, &bytes, &plain);
    if (idx->kind == WHDF_INDEX_TEXT) {
        text = idx->data;
    } else if (idx->kind == WHDF_INDEX_CHARS ||
               (idx->kind == WHDF_INDEX_BOTH && n == 1)) {
        /* More maps can only reject additional candidates. Cap scratch
         * independently of the query length and still verify every hit. */
        for (k = 0; k < n; ++k) {
            unsigned int key = idx->code[q[k]];
            if (!key)
                return WHDF_CAT_OK;
            best = idx->entries + key - 1;
            if (map_count < 8)
                maps[map_count++] = idx->data + best->offset;
        }
        exact = n == 1;
    } else {
        const IndexEntry *pairs = idx->entries;
        unsigned int previous = idx->code[q[0]];
        if (idx->kind == WHDF_INDEX_BOTH)
            pairs += idx->alphabet;
        if (!previous)
            return WHDF_CAT_OK;
        for (k = 1; k < n; ++k) {
            unsigned int key = idx->code[q[k]];
            const IndexEntry *entry;
            if (!key)
                return WHDF_CAT_OK;
            entry = pairs + (previous - 1) * idx->alphabet + key - 1;
            if (!entry->count)
                return WHDF_CAT_OK;
            if (!best || entry->count < best->count)
                best = entry;
            previous = key;
        }
        exact = n == 2;
        if (pair_bitmap(idx, best)) {
            maps[map_count++] = idx->data + 2UL * best->offset;
        } else {
            list = (const unsigned short *)idx->data + best->offset;
            limit = best->count;
        }
    }
    if (exact && store) {
        /* A page needs only its first ordinals. The full cardinality is
         * already known and never marks that truncated page complete. */
        if (!s->candidate_storage) {
            *matched = best->count;
            return WHDF_CAT_OK;
        }
        if (map_count && s->candidate_type == CANDIDATES_BITMAP) {
            memcpy(s->candidate_storage, maps[0], idx->stride);
            *matched = s->candidate_count = best->count;
            return WHDF_CAT_OK;
        }
    }
    plain = plain && !exact && !text && MATCH_TRIAL >= 2 && n <= 32;
    if (plain)
        shift = prepare_shifts(s, shifts);
    i = 0;
    if (!store && skip && skip == s->resume_rank && !text) {
        if (list && exact)
            i = *matched = skip;
        else if (!list) {
            i = s->resume_title & ~7UL;
            *matched = skip;
        }
    }
    for (; i < limit; ++i) {
        unsigned long ordinal = i;
        int hit = 1;
        WHDF_CatalogueCode code;
        if (!(i & 63UL) && search_cancelled(s))
            return WHDF_CAT_CANCELLED;
        if (text) {
            unsigned int raw = *text++;
            unsigned int alias = text[raw];
            hit = folded_hit(text, raw, q, n) ||
                  (alias && folded_hit(text + raw + 1, alias, q, n));
            text += raw + alias + 1;
        } else {
            if (list) {
                ordinal = list[i];
            } else {
                if (!(i & 7UL)) {
                    mask = maps[0][i >> 3];
                    for (k = 1; k < map_count && mask; ++k)
                        mask &= maps[k][i >> 3];
                    if (!mask) {
                        i += 7;
                        continue;
                    }
                }
                if (!(mask & (1U << (i & 7UL))) ||
                    (!store && skip && skip == s->resume_rank &&
                     i < s->resume_title))
                    continue;
            }
            if (plain) {
                const unsigned char *row =
                    titles + whdf_v2_title_offset(s->catalogue, ordinal);
                unsigned long raw = ((unsigned long)row[4] << 8) | row[5];
                if (raw <= 1024) {
                    hit = contiguous_hit(row + 12, raw, q, n, shift);
                    if (!hit && row[8] == 3)
                        hit = text_matches(s, row + 12 + raw,
                            ((unsigned long)row[10] << 8) | row[11]);
                } else {
                    hit = candidate_hit(s, titles, ordinal);
                }
            } else if (!exact) {
                hit = candidate_hit(s, titles, ordinal);
            }
        }
        if (hit < 0)
            return WHDF_CAT_CANCELLED;
        if (!hit)
            continue;
        code = emit_match(s, ordinal, skip, rows, capacity, produced,
                          matched, store);
        if (!store && code == WHDF_CAT_CANCELLED)
            return WHDF_CAT_OK;
        if (code != WHDF_CAT_OK)
            return code;
        if (exact && store && s->candidate_count == s->candidate_capacity) {
            *matched = best->count;
            return WHDF_CAT_OK;
        }
    }
    return WHDF_CAT_OK;
}
