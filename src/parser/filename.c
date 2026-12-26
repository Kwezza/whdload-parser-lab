/*
 * Filename classification keeps original coordinates for every decision. No
 * stage deletes tokens or reconstructs input, which prevents false phrases
 * across consumed tags and empty components. Workspace is allocated once.
 */
#include "internal.h"
#include <limits.h>
#include <string.h>
struct WHDF_Parser
{
    const WHDF_Definitions *defs;
    WHDF_ParserLimits limits;
    WHDF_ParseResult result;
    WHDF_ParseControl control;
    int busy;
};
static int diagnostic(WHDF_ParseResult *r, WHDF_ParseCode code, unsigned int first,
                      unsigned int last, unsigned long rule)
{
    WHDF_ParseDiagnostic *d;
    if (r->diagnostic_count == WHDF_DIAG_CAP)
        return 0;
    d = &r->diagnostics[r->diagnostic_count++];
    d->code = code;
    d->first = (unsigned short)first;
    d->last = (unsigned short)last;
    d->rule = rule;
    r->review = 1;
    return 1;
}
static int enabled(const WHDF_Definitions *d, unsigned int pack, WHDF_Field field)
{
    return (d->fields[pack - 1] & (1UL << field)) != 0;
}
static int match(const WHDF_ParseResult *r, unsigned int start, unsigned int words,
                 const char *text, int available)
{
    unsigned int i;
    size_t n;
    if (start + words > r->token_count)
        return 0;
    for (i = start; i < start + words; i++)
        if (!r->tokens[i].length || (available && r->tokens[i].state != WHDF_AVAILABLE))
            return 0;
    n = r->tokens[start + words - 1].offset + r->tokens[start + words - 1].length -
        r->tokens[start].offset;
    return whdf_span_equal(r->archive + r->tokens[start].offset, n, text);
}
static void mark(WHDF_ParseResult *r, unsigned int start, unsigned int words, WHDF_TokenState state,
                 unsigned long rule, unsigned int fact)
{
    unsigned int i;
    for (i = start; i < start + words; i++)
    {
        r->tokens[i].state = state;
        r->tokens[i].anchor = (unsigned short)start;
        r->tokens[i].span = (unsigned short)(i == start ? words : 0);
        r->tokens[i].rule = rule;
        r->tokens[i].fact = (unsigned short)fact;
    }
}
static int single(WHDF_Field f)
{
    return f == WHDF_CHIPSET || f == WHDF_PLATFORM || f == WHDF_MEDIA || f == WHDF_VERSION;
}
static int fact(WHDF_Parser *p, WHDF_Field field, unsigned int id, unsigned int qualifier,
                unsigned long number, WHDF_Strength strength, unsigned long rule,
                unsigned int start, unsigned int words)
{
    WHDF_ParseResult *r = &p->result;
    unsigned int i, index = r->fact_count;
    WHDF_Fact *f;
    for (i = 0; i < r->fact_count; i++)
    {
        WHDF_Fact *a = &r->facts[i];
        if (a->field == field && a->id == id && a->qualifier == qualifier && a->number == number &&
            a->strength == strength)
        {
            if (field == WHDF_VERSION)
            {
                WHDF_Token *t = &r->tokens[a->first];
                if (t->length != r->tokens[start].length ||
                    memcmp(r->archive + t->offset, r->archive + r->tokens[start].offset, t->length))
                    continue;
            }
            index = i;
            break;
        }
    }
    if (index == r->fact_count)
    {
        if (index >= p->limits.facts)
            return 0;
        f = &r->facts[r->fact_count++];
        memset(f, 0, sizeof *f);
        f->field = field;
        f->id = (unsigned short)id;
        f->qualifier = (unsigned short)qualifier;
        f->number = number;
        f->strength = strength;
        f->first = (unsigned short)start;
        f->rule = rule;
    }
    else
        f = &r->facts[index];
    f->last = (unsigned short)(start + words - 1);
    f->occurrences++;
    mark(r, start, words, words > 1 ? WHDF_CONSUMED : WHDF_RECOGNISED, rule, index);
    return 1;
}
static int commit_rule(WHDF_Parser *p, const WHDF_Rule *rule, unsigned int start)
{
    const WHDF_Value *v = whdf_value(p->defs, rule->field, rule->value);
    return v && fact(p, rule->field, rule->value, rule->qualifier ? rule->qualifier : v->qualifier,
                     v->number, v->strength, rule->id, start, rule->words);
}
static int same_outputs(const WHDF_Rule *a, const WHDF_Rule *b)
{
    return a->field == b->field && a->value == b->value && a->qualifier == b->qualifier;
}
static int choose(WHDF_Parser *p, unsigned int pack, unsigned int start, unsigned int words,
                  unsigned int priority)
{
    const WHDF_Definitions *d = p->defs;
    WHDF_ParseResult *r = &p->result;
    const WHDF_Rule *winner = NULL;
    int index, ambiguous = 0;
    unsigned long other = 0;
    index = d->buckets[whdf_ascii((unsigned char)r->archive[r->tokens[start].offset])];
    for (; index >= 0; index = d->rules[index].next)
    {
        const WHDF_Rule *q = &d->rules[index];
        if (q->words != words || q->priority != priority || !(q->packs & (1UL << (pack - 1))) ||
            !enabled(d, pack, q->field) || !match(r, start, words, d->arena + q->token, 1))
            continue;
        if (!winner)
            winner = q;
        else if (!same_outputs(winner, q))
        {
            ambiguous = 1;
            other = q->id;
        }
        else if (q->id < winner->id)
            winner = q;
    }
    if (!winner)
        return 1;
    if (ambiguous)
    {
        mark(r, start, words, WHDF_BLOCKED, winner->id, 65535);
        return diagnostic(r, WHDF_PARSE_AMBIGUITY, start, start + words - 1, winner->id) &&
               diagnostic(r, WHDF_PARSE_AMBIGUITY, start, start + words - 1, other);
    }
    return commit_rule(p, winner, start);
}
static int numeric(const char *s, size_t n, unsigned long *out)
{
    size_t i;
    unsigned long v = 0;
    if (!n)
        return 0;
    for (i = 0; i < n; i++)
    {
        unsigned digit = (unsigned)(s[i] - '0');
        if (digit > 9 || v > (0xffffffffUL - digit) / 10)
            return 0;
        v = v * 10 + digit;
    }
    *out = v;
    return 1;
}
static int standard(WHDF_Parser *p, unsigned int pack, unsigned int start)
{
    WHDF_ParseResult *r = &p->result;
    WHDF_Token *t = &r->tokens[start];
    const char *s = r->archive + t->offset;
    const WHDF_Definitions *d = p->defs;
    unsigned int best = 65536U;
    size_t i;
    if (t->length >= 2 && whdf_ascii((unsigned char)*s) == 'v' && s[1] >= '0' && s[1] <= '9' &&
        enabled(d, pack, WHDF_VERSION))
    {
        size_t n = 1;
        unsigned long major;
        while (n < t->length && s[n] >= '0' && s[n] <= '9')
            n++;
        if (t->length >= sizeof r->version || !numeric(s + 1, n - 1, &major))
            return 0;
        if (!r->version[0])
        {
            memcpy(r->version, s, t->length);
            r->version[t->length] = '\0';
        }
        return fact(p, WHDF_VERSION, 0, 0, major, WHDF_UNKNOWN, 0, start, 1);
    }
    for (i = 0; i < d->rule_count; i++)
    {
        const WHDF_Rule *q = &d->rules[i];
        if (q->words == 1 && q->priority < best && (q->packs & (1UL << (pack - 1))) &&
            enabled(d, pack, q->field) && match(r, start, 1, d->arena + q->token, 1))
            best = q->priority;
    }
    if (best < 65536U)
        return choose(p, pack, start, 1, best);
    for (i = 0; i < d->rule_count; i++)
    {
        const WHDF_Rule *q = &d->rules[i];
        if (q->field == WHDF_CPU && (q->packs & (1UL << (pack - 1))) && q->words == 1 &&
            match(r, start, 1, d->arena + q->token, 1))
            return 1;
    }
    /* Concatenated two-letter language codes are one original token. Resolve
     * every component before committing any output, never infer a language
     * from a credit phrase or accept a partially recognised concatenation. */
    if (enabled(d, pack, WHDF_LANGUAGE) && t->length >= 4 && t->length % 2 == 0 && t->length <= 32)
    {
        unsigned int ids[16], count = 0;
        size_t at;
        int valid = 1;
        for (at = 0; at < t->length; at += 2)
        {
            size_t k;
            for (k = 0; k < d->value_count; k++)
                if (d->values[k].field == WHDF_LANGUAGE &&
                    whdf_span_equal(s + at, 2, d->arena + d->values[k].token))
                    break;
            if (k == d->value_count)
            {
                valid = 0;
                break;
            }
            ids[count++] = d->values[k].id;
        }
        if (valid)
        {
            for (at = 0; at < count; at++)
                if (!fact(p, WHDF_LANGUAGE, ids[at], 0, 0, WHDF_UNKNOWN, 0, start, 1))
                    return 0;
            return 1;
        }
    }
    if (enabled(d, pack, WHDF_SPS))
    {
        size_t at = 0;
        unsigned int count = 0;
        unsigned long values[8];
        while (at < t->length)
        {
            size_t end = at;
            while (end < t->length && s[end] != '&')
                end++;
            if (count == 8 || end - at < 4 || !numeric(s + at, end - at, &values[count]))
                return 1;
            count++;
            if (end == t->length)
            {
                at = end;
                break;
            }
            at = end + 1;
            if (at == t->length)
                return 1;
        }
        if (count)
        {
            for (i = 0; i < count; i++)
                if (!fact(p, WHDF_SPS, 0, 0, values[i], WHDF_UNKNOWN, 0, start, 1))
                    return 0;
        }
    }
    return 1;
}
static unsigned long stable_rule(const char *s, unsigned int pack)
{
    unsigned long h = pack;
    for (; *s; s++)
        h = ((h << 5) + h + (unsigned char)*s) & 0xffffffffUL;
    return h ? h : 1;
}

WHDF_Parser *whdf_parser_create(const WHDF_Definitions *defs, const WHDF_ParserLimits *limits)
{
    WHDF_Parser *p;
    WHDF_ParserLimits l;
    if (!defs)
        return NULL;
    l.name_bytes = WHDF_NAME_CAP - 1;
    l.token_bytes = 255;
    l.tokens = WHDF_TOKEN_CAP;
    l.facts = WHDF_FACT_CAP;
    if (limits)
        l = *limits;
    if (!l.name_bytes || l.name_bytes >= WHDF_NAME_CAP || !l.token_bytes ||
        l.token_bytes > l.name_bytes || !l.tokens || l.tokens > WHDF_TOKEN_CAP || !l.facts ||
        l.facts > WHDF_FACT_CAP)
        return NULL;
    p = whdf_calloc(1, sizeof *p);
    if (p)
    {
        p->defs = defs;
        p->limits = l;
    }
    return p;
}
void whdf_parser_destroy(WHDF_Parser *p) { whdf_free(p); }
int whdf_parser_control(WHDF_Parser *p, const WHDF_ParseControl *control)
{
    if (!p || p->busy)
        return 0;
    if (control)
        p->control = *control;
    else
        memset(&p->control, 0, sizeof p->control);
    return 1;
}
static int parse_cancelled(WHDF_Parser *p)
{
    return p->control.cancelled && p->control.cancelled(p->control.context);
}
unsigned int whdf_parse_value(const WHDF_ParseResult *r, WHDF_Field field)
{
    if (!r)
        return 0;
    unsigned int i;
    if (field == WHDF_PLATFORM)
        return r->platform_resolved;
    for (i = 0; i < r->fact_count; i++)
        if (r->facts[i].field == field && !r->facts[i].conflict)
            return r->facts[i].id;
    return 0;
}

int whdf_parse(WHDF_Parser *p, unsigned int pack, const char *archive, const WHDF_ParseResult **out,
               WHDF_ParseError *error)
{
    WHDF_ParseResult *r;
    const WHDF_Definitions *d;
    size_t length, base = 0, end, start, i, j;
    unsigned int titles, words;
    if (out)
        *out = NULL;
    if (!p || p->busy || !out || !archive || pack < 1 || pack > WHDF_PACK_COUNT ||
        !p->defs->pack_names[pack - 1])
        return whdf_error(error, WHDF_PARSE_ARGUMENT, "filename", 0,
                          "Invalid parser/pack/input/output");
    p->busy = 1;
    r = &p->result;
    d = p->defs;
    memset(r, 0, sizeof *r);
    r->pack = pack;
    if (parse_cancelled(p))
        goto cancel;
    length = strlen(archive);
    if (!length || length > p->limits.name_bytes)
        goto limit;
    memcpy(r->archive, archive, length + 1);
    for (i = 0; i < length; i++)
        if (archive[i] == '/' || archive[i] == '\\' || archive[i] == ':')
            base = i + 1;
    end = length;
    if (end >= 4 &&
        (whdf_equal(archive + end - 4, ".lha") || whdf_equal(archive + end - 4, ".lzx") ||
         whdf_equal(archive + end - 4, ".zip")))
        end -= 4;
    start = base;
    for (i = base; i <= end; i++)
        if (i == end || archive[i] == '_')
        {
            WHDF_Token *t;
            if (r->token_count >= p->limits.tokens || i - start > p->limits.token_bytes)
                goto limit;
            t = &r->tokens[r->token_count];
            t->offset = (unsigned short)start;
            t->length = (unsigned short)(i - start);
            t->anchor = (unsigned short)r->token_count;
            t->span = 1;
            t->fact = 65535;
            t->state = t->length ? WHDF_AVAILABLE : WHDF_EMPTY;
            r->token_count++;
            start = i + 1;
        }
    titles = d->title_components[pack - 1];
    if (!r->tokens[0].length || titles > r->token_count)
        goto malformed;
    for (i = 0; i < titles; i++)
        if (!r->tokens[i].length)
            goto malformed;
    length = r->tokens[titles - 1].offset + r->tokens[titles - 1].length - base;
    memcpy(r->key, archive + base, length);
    r->key[length] = '\0';
    mark(r, 0, titles, WHDF_TITLE, 0, 65535);
    for (i = titles; i < r->token_count; i++)
        if (!r->tokens[i].length &&
            !diagnostic(r, WHDF_PARSE_MALFORMED, (unsigned)i, (unsigned)i, 0))
            goto limit;
    /* Global order is length, priority, then original leftmost position. The
     * bucket only narrows exact lookup; it never changes conflict precedence. */
    for (words = d->max_words; words >= 2; words--)
    {
        unsigned int priority = 0;
        int first = 1;
        for (;;)
        {
            unsigned int next = 65536U;
            for (i = 0; i < d->rule_count; i++)
            {
                const WHDF_Rule *q = &d->rules[i];
                if (q->words == words && (first || q->priority > priority) && q->priority < next &&
                    (q->packs & (1UL << (pack - 1))) && enabled(d, pack, q->field))
                    next = q->priority;
            }
            if (next == 65536U)
                break;
            if (parse_cancelled(p))
                goto cancel;
            priority = next;
            first = 0;
            for (i = titles; i + words <= r->token_count; i++)
                if (!choose(p, pack, (unsigned)i, words, priority))
                    goto limit;
        }
    }
    for (i = titles; i < r->token_count; i++)
    {
        if (parse_cancelled(p))
            goto cancel;
        if (r->tokens[i].state == WHDF_AVAILABLE && !standard(p, pack, (unsigned)i))
            goto limit;
    }
    /* Conflicting single-valued evidence is retained for audit but withheld from
     * resolved facts; a correction may not hide the conflict. */
    for (i = 0; i < r->fact_count; i++)
        for (j = 0; j < i; j++)
            if (r->facts[i].field == r->facts[j].field && single(r->facts[i].field))
            {
                r->facts[i].conflict = r->facts[j].conflict = 1;
                if (!diagnostic(r, WHDF_PARSE_CONFLICT, r->facts[j].first, r->facts[i].last, 0))
                    goto limit;
            }
    for (i = titles; i < r->token_count; i++)
        if (r->tokens[i].fact < r->fact_count && r->facts[r->tokens[i].fact].conflict)
            r->tokens[i].state = WHDF_CONFLICT;
    for (i = 0; i < r->fact_count; i++)
    {
        WHDF_Fact *f = &r->facts[i];
        if (f->conflict)
        {
            if (f->field == WHDF_VERSION)
                r->version[0] = '\0';
            continue;
        }
        if (f->field == WHDF_LANGUAGE && f->id >= 1 && f->id <= 16)
            r->language_mask |= (unsigned short)(1U << (f->id - 1));
        if (f->field == WHDF_PLATFORM)
            r->platform_source = r->platform_resolved = f->id;
    }
    for (i = 0; i < d->override_count; i++)
    {
        const WHDF_Override *o = &d->overrides[i];
        if (o->pack != pack || strcmp(d->arena + o->key, r->key))
            continue;
        if (o->from == r->platform_source &&
            (!d->arena[o->archive] || !strcmp(d->arena + o->archive, archive + base)))
        {
            r->platform_resolved = (unsigned short)o->to;
            r->override_rule = stable_rule(d->arena + o->key, pack);
        }
        else if (!diagnostic(r, WHDF_PARSE_OVERRIDE_STALE, 0, 0,
                             stable_rule(d->arena + o->key, pack)))
            goto limit;
    }
    for (words = 16; words >= 1; words--)
        for (i = titles; i + words <= r->token_count; i++)
            for (j = 0; j < d->ignore_count; j++)
            {
                const WHDF_Ignore *q = &d->ignores[j];
                if (q->pack != pack || q->words != words ||
                    !match(r, (unsigned)i, words, d->arena + q->token, 0))
                    continue;
                if (match(r, (unsigned)i, words, d->arena + q->token, 1))
                {
                    mark(r, (unsigned)i, words, WHDF_IGNORED,
                         stable_rule(d->arena + q->token, pack), 65535);
                    r->tokens[i].reason = d->arena + q->reason;
                }
                else if (!diagnostic(r, WHDF_PARSE_IGNORE_REDUNDANT, (unsigned)i,
                                     (unsigned)(i + words - 1),
                                     stable_rule(d->arena + q->token, pack)))
                    goto limit;
            }
    for (i = titles; i < r->token_count; i++)
    {
        WHDF_Token *t = &r->tokens[i];
        if (t->state == WHDF_AVAILABLE)
        {
            t->state = WHDF_UNRESOLVED;
            r->review = 1;
        }
        if (t->anchor == i)
        {
            if (t->state == WHDF_IGNORED)
                r->ignored++;
            if (t->state == WHDF_UNRESOLVED || t->state == WHDF_BLOCKED ||
                t->state == WHDF_CONFLICT)
                r->unresolved++;
        }
    }
    /* Emit facts in original source order, not in phrase-discovery order. Token
     * links are remapped as facts move; every duplicate occurrence keeps its span. */
    for (i = 1; i < r->fact_count; i++)
    {
        j = i;
        while (j > 0 && (r->facts[j].first < r->facts[j - 1].first ||
                         (r->facts[j].first == r->facts[j - 1].first &&
                          r->facts[j].field < r->facts[j - 1].field)))
        {
            WHDF_Fact temp = r->facts[j];
            size_t k;
            r->facts[j] = r->facts[j - 1];
            r->facts[j - 1] = temp;
            for (k = 0; k < r->token_count; k++)
            {
                if (r->tokens[k].fact == j)
                    r->tokens[k].fact = (unsigned short)(j - 1);
                else if (r->tokens[k].fact == j - 1)
                    r->tokens[k].fact = (unsigned short)j;
            }
            j--;
        }
    }
    *out = r;
    p->busy = 0;
    return 1;
cancel:
    p->busy = 0;
    memset(r, 0, sizeof *r);
    return whdf_error(error, WHDF_PARSE_CANCELLED, "filename", 0,
                      "Filename classification cancelled");
limit:
    p->busy = 0;
    memset(r, 0, sizeof *r);
    return whdf_error(error, WHDF_PARSE_LIMIT, "filename", 0,
                      "Filename, token, fact or diagnostic capacity exceeded");
malformed:
    p->busy = 0;
    memset(r, 0, sizeof *r);
    return whdf_error(error, WHDF_PARSE_MALFORMED, "filename", 0,
                      "Missing protected title component");
}

unsigned int whdf_parser_incompatible(const WHDF_ParseResult *r, const WHDF_Hardware *h)
{
    unsigned int i, reasons = 0;
    if (!r || !h)
        return 8;
    for (i = 0; i < r->fact_count; i++)
    {
        const WHDF_Fact *f = &r->facts[i];
        if (f->conflict || f->strength != WHDF_REQUIRED)
            continue;
        if (f->field == WHDF_CPU && f->number > h->cpu)
            reasons |= 1;
        if (f->field == WHDF_CHIPSET && (f->id > 31 || !(h->chipsets & (1UL << f->id))))
            reasons |= 2;
        if (f->field == WHDF_MEMORY)
        {
            unsigned long available = f->qualifier == 1   ? h->chip_kib
                                      : f->qualifier == 2 ? h->fast_kib
                                                          : h->total_kib;
            if (f->number > available)
                reasons |= 4;
        }
    }
    return reasons;
}

static int lower(int c) { return c >= 'a' && c <= 'z'; }
static int upper(int c) { return c >= 'A' && c <= 'Z'; }
static int digit(int c) { return c >= '0' && c <= '9'; }
int whdf_display_title(const WHDF_Definitions *d, const char *key, char *out, size_t cap)
{
    size_t i, n = 0, length;
    const char *override = NULL;
    if (!out || !cap)
        return 0;
    out[0] = '\0';
    if (!d || !key)
        return 0;
    length = strlen(key);
    for (i = 0; i < d->title_count; i++)
        if (whdf_equal(key, d->arena + d->titles[i].key))
        {
            override = d->arena + d->titles[i].title;
            break;
        }
    if (override)
    {
        if (strlen(override) >= cap)
            return 0;
        strcpy(out, override);
        return 1;
    }
    for (i = 0; i < length; i++)
    {
        char c = key[i];
        int space = 0;
        if (i)
        {
            char prev = key[i - 1], next = i + 1 < length ? key[i + 1] : '\0';
            space = (upper(c) && lower(prev)) || (upper(c) && upper(prev) && lower(next)) ||
                    (digit(c) && lower(prev)) || (upper(c) && digit(prev));
            if (digit(c) && prev == 'x' && i >= 2 && digit(key[i - 2]))
                space = 0;
            if (c == 'D' && digit(prev) && (i == 1 || digit(key[i - 2])) &&
                (!next || upper(next) || digit(next)))
                space = 0;
            if (c == '&' || prev == '&')
                space = 1;
            /* Keep model/ordinal/unit runs intact. Exceptional spellings use data. */
            if ((i >= 2 && key[i - 2] == 'M' && prev == 'c') || (digit(prev) && lower(c)))
                space = 0;
        }
        if (space && n && out[n - 1] != ' ')
        {
            if (n + 1 >= cap)
                goto overflow;
            out[n++] = ' ';
        }
        if (n + 1 >= cap)
            goto overflow;
        out[n++] = c;
    }
    out[n] = '\0';
    return 1;
overflow:
    out[0] = '\0';
    return 0;
}
