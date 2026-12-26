/* Bounded review aggregation. Stable archive ordinals make repeated planning
 * and validation passes idempotent. Preflight allocations precede all counters,
 * so failure cannot leave a half-counted record. No binary catalogue is emitted. */
#include "csv.h"
#include "internal.h"
#include <limits.h>
#include <string.h>
typedef struct AuditRow
{
    size_t token, reason, example;
    unsigned long occurrences, archives, last;
    unsigned int first;
    WHDF_TokenState state;
} AuditRow;
struct WHDF_Audit
{
    unsigned int pack, max_keys;
    char revision[64];
    unsigned long max_archives, archives;
    unsigned char *seen;
    AuditRow *rows;
    size_t count, capacity;
    char *arena;
    size_t used, arena_capacity;
    unsigned long totals[9];
    const WHDF_Definitions *defs;
    unsigned long *hits, *shadow;
};
static const char *status(WHDF_TokenState s)
{
    return s == WHDF_IGNORED    ? "Ignored"
           : s == WHDF_BLOCKED  ? "Ambiguous"
           : s == WHDF_CONFLICT ? "Conflict"
           : s == WHDF_EMPTY    ? "Malformed"
                                : "Unresolved";
}
WHDF_Audit *whdf_audit_create(unsigned int pack, const char *revision, unsigned long max_archives,
                              unsigned int max_keys)
{
    WHDF_Audit *a;
    if (pack < 1 || pack > WHDF_PACK_COUNT || !revision || strlen(revision) >= 64 ||
        !max_archives || max_archives > 1048576UL || !max_keys || max_keys > 4096)
        return NULL;
    a = whdf_calloc(1, sizeof *a);
    if (!a)
        return NULL;
    a->seen = whdf_calloc((max_archives + 7) / 8, 1);
    if (!a->seen)
    {
        whdf_audit_destroy(a);
        return NULL;
    }
    a->pack = pack;
    strcpy(a->revision, revision);
    a->max_archives = max_archives;
    a->max_keys = max_keys;
    return a;
}
void whdf_audit_destroy(WHDF_Audit *a)
{
    if (a)
    {
        whdf_free(a->hits);
        whdf_free(a->shadow);
        whdf_free(a->seen);
        whdf_free(a->rows);
        whdf_free(a->arena);
        whdf_free(a);
    }
}
int whdf_audit_bind_definitions(WHDF_Audit *a, const WHDF_Definitions *d)
{
    size_t n;
    if (!a || !d || a->archives || a->defs)
        return 0;
    n = d->rule_count + d->ignore_count + d->override_count;
    a->hits = whdf_calloc(n ? n : 1, sizeof *a->hits);
    a->shadow = whdf_calloc(n ? n : 1, sizeof *a->shadow);
    if (!a->hits || !a->shadow)
    {
        whdf_free(a->hits);
        whdf_free(a->shadow);
        a->hits = a->shadow = NULL;
        return 0;
    }
    a->defs = d;
    return 1;
}
static void rule_usage(WHDF_Audit *a, const WHDF_ParseResult *r)
{
    const WHDF_Definitions *d = a->defs;
    size_t i, j;
    if (!d)
        return;
    for (i = 0; i < r->token_count; i++)
    {
        const WHDF_Token *t = &r->tokens[i];
        if (t->anchor != i)
            continue;
        for (j = 0; j < d->rule_count; j++)
            if (t->rule == d->rules[j].id)
                a->hits[j]++;
        if (t->state == WHDF_IGNORED)
        {
            size_t length =
                r->tokens[i + t->span - 1].offset + r->tokens[i + t->span - 1].length - t->offset;
            for (j = 0; j < d->ignore_count; j++)
                if (d->ignores[j].pack == a->pack &&
                    whdf_span_equal(r->archive + t->offset, length, d->arena + d->ignores[j].token))
                    a->hits[d->rule_count + j]++;
        }
    }
    for (i = 0; i < r->diagnostic_count; i++)
        if (r->diagnostics[i].code == WHDF_PARSE_IGNORE_REDUNDANT)
        {
            unsigned first = r->diagnostics[i].first, last = r->diagnostics[i].last;
            size_t length =
                r->tokens[last].offset + r->tokens[last].length - r->tokens[first].offset;
            for (j = 0; j < d->ignore_count; j++)
                if (d->ignores[j].pack == a->pack &&
                    whdf_span_equal(r->archive + r->tokens[first].offset, length,
                                    d->arena + d->ignores[j].token))
                    a->shadow[d->rule_count + j]++;
        }
    for (j = 0; j < d->override_count; j++)
    {
        const WHDF_Override *o = &d->overrides[j];
        size_t index = d->rule_count + d->ignore_count + j;
        if (o->pack != a->pack || strcmp(r->key, d->arena + o->key))
            continue;
        if (r->override_rule && r->platform_source == o->from && r->platform_resolved == o->to &&
            (!d->arena[o->archive] || !strcmp(r->archive, d->arena + o->archive)))
            a->hits[index]++;
        else
            a->shadow[index]++;
    }
}
static size_t store(WHDF_Audit *a, const char *s, size_t n)
{
    size_t off = a->used;
    memcpy(a->arena + off, s, n);
    a->arena[off + n] = '\0';
    a->used += n + 1;
    return off;
}
int whdf_audit_record(WHDF_Audit *a, unsigned long ordinal, const WHDF_ParseResult *r)
{
    struct Plan
    {
        unsigned int first, length;
        size_t row;
        int new_row;
    } plan[WHDF_TOKEN_CAP];
    unsigned int n = 0, i, j;
    size_t needed, rows;
    unsigned char mask;
    if (!a || !r || r->pack != a->pack || ordinal >= a->max_archives)
        return 0;
    mask = (unsigned char)(1U << (ordinal % 8));
    if (a->seen[ordinal / 8] & mask)
        return 1;
    needed = a->used;
    rows = a->count;
    for (i = 0; i < r->token_count; i++)
    {
        const WHDF_Token *t = &r->tokens[i];
        size_t index, length;
        int fresh = 0;
        if (t->anchor != i ||
            (t->state != WHDF_UNRESOLVED && t->state != WHDF_IGNORED && t->state != WHDF_BLOCKED &&
             t->state != WHDF_CONFLICT && t->state != WHDF_EMPTY))
            continue;
        length = r->tokens[i + (t->span ? t->span : 1) - 1].offset +
                 r->tokens[i + (t->span ? t->span : 1) - 1].length - t->offset;
        for (index = 0; index < a->count; index++)
            if (a->rows[index].state == t->state &&
                whdf_span_equal(r->archive + t->offset, length, a->arena + a->rows[index].token))
                break;
        if (index == a->count)
        {
            for (j = 0; j < n; j++)
                if (plan[j].length == length && r->tokens[plan[j].first].state == t->state)
                {
                    unsigned int k;
                    for (k = 0; k < length; k++)
                        if (whdf_ascii((unsigned char)r->archive[t->offset + k]) !=
                            whdf_ascii(
                                (unsigned char)r->archive[r->tokens[plan[j].first].offset + k]))
                            break;
                    if (k == length)
                    {
                        index = plan[j].row;
                        break;
                    }
                }
            if (j == n)
            {
                const char *reason = t->reason ? t->reason : status(t->state);
                fresh = 1;
                index = rows++;
                needed += length + 1 + strlen(reason) + 1 + strlen(r->archive) + 1;
            }
        }
        if (needed > 262144UL || rows > a->max_keys ||
            a->totals[t->state] > ULONG_MAX - WHDF_TOKEN_CAP)
            return 0;
        plan[n].first = i;
        plan[n].length = (unsigned int)length;
        plan[n].row = index;
        plan[n].new_row = fresh;
        n++;
    }
    if (!whdf_reserve((void **)&a->rows, &a->capacity, rows, sizeof *a->rows, a->max_keys) ||
        !whdf_reserve((void **)&a->arena, &a->arena_capacity, needed, 1, 262144UL))
        return 0;
    for (i = 0; i < n; i++)
    {
        const WHDF_Token *t = &r->tokens[plan[i].first];
        AuditRow *row = &a->rows[plan[i].row];
        if (plan[i].new_row)
        {
            const char *reason = t->reason ? t->reason : status(t->state);
            memset(row, 0, sizeof *row);
            row->token = store(a, r->archive + t->offset, plan[i].length);
            row->reason = store(a, reason, strlen(reason));
            row->example = store(a, r->archive, strlen(r->archive));
            row->state = t->state;
            row->first = plan[i].first;
            row->last = ULONG_MAX;
        }
        row->occurrences++;
        if (row->last != ordinal)
        {
            row->archives++;
            row->last = ordinal;
        }
        a->totals[t->state]++;
    }
    rule_usage(a, r);
    a->count = rows;
    a->archives++;
    a->seen[ordinal / 8] |= mask;
    return 1;
}
unsigned long whdf_audit_occurrences(const WHDF_Audit *a, WHDF_TokenState state)
{
    return a && state >= 0 && state <= WHDF_CONFLICT ? a->totals[state] : 0;
}
unsigned long whdf_audit_archives(const WHDF_Audit *a) { return a ? a->archives : 0; }
unsigned int whdf_audit_keys(const WHDF_Audit *a) { return a ? (unsigned int)a->count : 0; }
int whdf_audit_write_controlled(const WHDF_Audit *a, FILE *out, const WHDF_ParseControl *control)
{
    size_t i;
    if (!a || !out)
        return 0;
    if (fputs("Pack,DATRevision,Token,Occurrences,ArchiveCount,FirstPosition,ExampleArchive,Status,"
              "Reason\n",
              out) == EOF)
        return 0;
    for (i = 0; i < a->count; i++)
    {
        if (control && control->cancelled && control->cancelled(control->context))
            return 0;
        const AuditRow *r = &a->rows[i];
        if (!whdf_csv_cell(out, a->defs ? whdf_defs_pack_name(a->defs, a->pack)
                                        : whdf_pack_name(a->pack)) ||
            fputc(',', out) == EOF || !whdf_csv_cell(out, a->revision) || fputc(',', out) == EOF ||
            !whdf_csv_cell(out, a->arena + r->token))
            return 0;
        if (fprintf(out, ",%lu,%lu,%u,", r->occurrences, r->archives, r->first) < 0 ||
            !whdf_csv_cell(out, a->arena + r->example) || fputc(',', out) == EOF ||
            !whdf_csv_cell(out, status(r->state)) || fputc(',', out) == EOF ||
            !whdf_csv_cell(out, a->arena + r->reason) || fputc('\n', out) == EOF)
            return 0;
    }
    return !ferror(out);
}

static const char *filename(const char *path)
{
    const char *base = path;
    for (; *path; path++)
        if (*path == '/' || *path == '\\' || *path == ':')
            base = path + 1;
    return base;
}
int whdf_audit_write_rules_controlled(const WHDF_Audit *a, FILE *out,
                                      const WHDF_ParseControl *control)
{
    const WHDF_Definitions *d;
    size_t i, n;
    if (!a || !a->defs || !out)
        return 0;
    d = a->defs;
    n = d->rule_count + d->ignore_count + d->override_count;
    if (fputs("Type,Rule,Pack,Token,Occurrences,Shadowed,Status,Reason,Source,Line\n", out) == EOF)
        return 0;
    for (i = 0; i < n; i++)
    {
        if (control && control->cancelled && control->cancelled(control->context))
            return 0;

        const char *type, *token, *reason = "", *source = "";
        unsigned long id = 0, line = 0;
        int applicable = 1;
        if (i < d->rule_count)
        {
            const WHDF_Rule *r = &d->rules[i];
            type = "Recognition";
            id = r->id;
            token = d->arena + r->token;
            source = d->arena + r->origin.file;
            line = r->origin.line;
            applicable =
                (r->packs & (1UL << (a->pack - 1))) && (d->fields[a->pack - 1] & (1UL << r->field));
        }
        else if (i < d->rule_count + d->ignore_count)
        {
            const WHDF_Ignore *r = &d->ignores[i - d->rule_count];
            type = "Ignore";
            token = d->arena + r->token;
            reason = d->arena + r->reason;
            source = d->arena + r->origin.file;
            line = r->origin.line;
            applicable = r->pack == a->pack;
        }
        else
        {
            const WHDF_Override *r = &d->overrides[i - d->rule_count - d->ignore_count];
            type = "Override";
            token = d->arena + r->key;
            reason = d->arena + r->reason;
            source = d->arena + r->source;
            line = r->origin.line;
            applicable = r->pack == a->pack;
        }
        if (!applicable)
            continue;
        if (!whdf_csv_cell(out, type) || fprintf(out, ",%lu,", id) < 0 ||
            !whdf_csv_cell(out, a->defs ? whdf_defs_pack_name(a->defs, a->pack)
                                        : whdf_pack_name(a->pack)) ||
            fputc(',', out) == EOF || !whdf_csv_cell(out, token) ||
            fprintf(out, ",%lu,%lu,", a->hits[i], a->shadow[i]) < 0 ||
            !whdf_csv_cell(out, a->hits[i]     ? "Used"
                                : a->shadow[i] ? "ShadowedOrStale"
                                               : "Unused") ||
            fputc(',', out) == EOF || !whdf_csv_cell(out, reason) || fputc(',', out) == EOF ||
            !whdf_csv_cell(out, type[0] == 'O' ? source : filename(source)) ||
            fprintf(out, ",%lu\n", line) < 0)
            return 0;
    }
    return !ferror(out);
}

int whdf_audit_write(const WHDF_Audit *a, FILE *out)
{
    return whdf_audit_write_controlled(a, out, NULL);
}
int whdf_audit_write_rules(const WHDF_Audit *a, FILE *out)
{
    return whdf_audit_write_rules_controlled(a, out, NULL);
}
