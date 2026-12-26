/*
 * Editable definitions compile to compact vectors and a shared string arena.
 * Arena offsets, not pointers, survive growth. Definition loading is atomic:
 * malformed rows or allocation failure destroy the candidate, never a caller's
 * previous set. Stable value/rule IDs never depend on CSV order.
 */
#include "csv.h"
#include "internal.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#if WHDF_PLATFORM_AMIGA
#include <dos/dos.h>
#include <proto/dos.h>
#endif

static const char *const packs[] = {"Games", "Demos", "Magazines", "GamesBeta", "DemosBeta"};
static const char *const fields[] = {
    "Language", "Chipset",     "Platform",  "Media",      "Contributor", "Modification",
    "Variant",  "CPU",         "Memory",    "Video",      "Disks",       "Display",
    "Audio",    "Compilation", "CoverDisk", "CrackGroup", "DemoGroup",   "Publisher",
    "Layout",   "ArchiveForm", "Magazine",  "Edition",    "Version",     "SPS"};
int whdf_ascii(int c) { return c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c; }
int whdf_equal(const char *a, const char *b)
{
    while (*a && whdf_ascii((unsigned char)*a) == whdf_ascii((unsigned char)*b))
    {
        a++;
        b++;
    }
    return whdf_ascii((unsigned char)*a) == whdf_ascii((unsigned char)*b);
}
int whdf_span_equal(const char *a, size_t n, const char *b)
{
    size_t i;
    for (i = 0; i < n; i++)
        if (!b[i] || whdf_ascii((unsigned char)a[i]) != whdf_ascii((unsigned char)b[i]))
            return 0;
    return b[n] == '\0';
}
const char *whdf_pack_name(unsigned int p) { return p >= 1 && p <= 5 ? packs[p - 1] : ""; }
unsigned int whdf_pack_id(const char *s)
{
    unsigned int i;
    if (!s)
        return 0;
    for (i = 0; i < 5; i++)
        if (whdf_equal(s, packs[i]))
            return i + 1;
    return 0;
}
const char *whdf_field_name(WHDF_Field f)
{
    return f >= 0 && f < WHDF_FIELD_COUNT ? fields[f] : "";
}
WHDF_Field whdf_field_id(const char *s)
{
    if (!s)
        return WHDF_FIELD_COUNT;
    unsigned int i;
    for (i = 0; i < WHDF_FIELD_COUNT; i++)
        if (whdf_equal(s, fields[i]))
            return (WHDF_Field)i;
    return WHDF_FIELD_COUNT;
}
int whdf_error(WHDF_ParseError *e, WHDF_ParseCode code, const char *file, unsigned long line,
               const char *message)
{
    if (e)
    {
        size_t n;
        memset(e, 0, sizeof *e);
        e->code = code;
        e->line = line;
        n = strlen(file ? file : "");
        if (n >= sizeof e->file)
            n = sizeof e->file - 1;
        memcpy(e->file, file ? file : "", n);
        n = strlen(message ? message : "");
        if (n >= sizeof e->message)
            n = sizeof e->message - 1;
        memcpy(e->message, message ? message : "", n);
    }
    return 0;
}
int whdf_reserve(void **data, size_t *cap, size_t need, size_t element, size_t limit)
{
    size_t n;
    void *p;
    if (need <= *cap)
        return 1;
    if (need > limit)
        return 0;
    n = *cap ? *cap : (limit < 16 ? limit : 16);
    while (n < need)
    {
        if (n > limit / 2)
        {
            n = limit;
            break;
        }
        n *= 2;
    }
    if (element && n > (size_t)-1 / element)
        return 0;
    p = whdf_realloc(*data, n * element);
    if (!p)
        return 0;
    *data = p;
    *cap = n;
    return 1;
}
size_t whdf_store(WHDF_Definitions *d, const char *s)
{
    size_t n = strlen(s) + 1, off = d->used;
    if (n > 262144UL - d->used)
        return WHDF_NO_OFFSET;
    if (!whdf_reserve((void **)&d->arena, &d->arena_capacity,
                      d->used + n, 1, 262144UL)) {
        d->memory_failure = 1;
        return WHDF_NO_OFFSET;
    }
    memcpy(d->arena + d->used, s, n);
    d->used += n;
    return off;
}
unsigned int whdf_words(const char *s)
{
    unsigned int n = 1;
    if (!s || strlen(s) >= WHDF_NAME_CAP)
        return 0;
    int empty = 1;
    for (; *s; s++)
    {
        if (*s == '_')
        {
            if (empty)
                return 0;
            n++;
            empty = 1;
        }
        else
        {
            if (*s == '*' || *s == '?' || *s == '[' || *s == ']' || *s == '/' || *s == '\\')
                return 0;
            empty = 0;
        }
    }
    return empty || n > 16 ? 0 : n;
}
const char *whdf_defs_pack_name(const WHDF_Definitions *d, unsigned int id)
{
    return d && id >= 1 && id <= WHDF_PACK_COUNT ? d->arena + d->pack_names[id - 1] : "";
}
unsigned int whdf_defs_pack_id(const WHDF_Definitions *d, const char *name)
{
    if (!d || !name)
        return 0;
    unsigned int i;
    for (i = 1; i <= WHDF_PACK_COUNT; i++)
        if (d->pack_names[i - 1] && whdf_equal(name, whdf_defs_pack_name(d, i)))
            return i;
    return 0;
}
int whdf_defs_register_pack(WHDF_Definitions *d, unsigned int id, const char *name,
                            unsigned long fields, unsigned int titles)
{
    size_t off;
    unsigned int i;
    if (!d || !name || !*name || strlen(name) >= 64 || !id || id > WHDF_PACK_COUNT || !titles ||
        titles > WHDF_TOKEN_CAP || (fields & ~((1UL << WHDF_FIELD_COUNT) - 1)))
        return 0;
    for (i = 1; i <= WHDF_PACK_COUNT; i++)
        if (i != id && d->pack_names[i - 1] && whdf_equal(name, whdf_defs_pack_name(d, i)))
            return 0;
    off = whdf_store(d, name);
    if (off == WHDF_NO_OFFSET)
        return 0;
    d->pack_names[id - 1] = off;
    d->fields[id - 1] = fields;
    d->title_components[id - 1] = titles;
    return 1;
}
WHDF_Definitions *whdf_defs_create(void)
{
    WHDF_Definitions *d = whdf_calloc(1, sizeof *d);
    unsigned int i;
    if (!d)
        return NULL;
    for (i = 0; i < 256; i++)
        d->buckets[i] = -1;
    for (i = 0; i < 5; i++)
    {
        d->fields[i] = (1UL << WHDF_FIELD_COUNT) - 1;
        d->title_components[i] = 1;
    }
    if (whdf_store(d, "") == WHDF_NO_OFFSET)
    {
        whdf_defs_destroy(d);
        return NULL;
    }
    for (i = 0; i < 5; i++)
        if (!whdf_defs_register_pack(d, i + 1, packs[i], (1UL << WHDF_FIELD_COUNT) - 1, 1))
        {
            whdf_defs_destroy(d);
            return NULL;
        }
    return d;
}
void whdf_defs_destroy(WHDF_Definitions *d)
{
    if (d)
    {
        whdf_free(d->arena);
        whdf_free(d->values);
        whdf_free(d->rules);
        whdf_free(d->ignores);
        whdf_free(d->overrides);
        whdf_free(d->titles);
        whdf_free(d);
    }
}
const WHDF_Value *whdf_value(const WHDF_Definitions *d, WHDF_Field f, unsigned int id)
{
    size_t i;
    if (!d)
        return NULL;
    for (i = 0; i < d->value_count; i++)
        if (d->values[i].field == f && d->values[i].id == id)
            return &d->values[i];
    return NULL;
}
int whdf_defs_value(WHDF_Definitions *d, WHDF_Field f, unsigned int id, const char *token,
                    const char *description, unsigned long number, unsigned int qualifier,
                    WHDF_Strength strength)
{
    WHDF_Value v;
    size_t old;
    if (!d || f < 0 || f >= WHDF_FIELD_COUNT || !id || id > 65535 || qualifier > 65535 || !token ||
        !*token || !description || strength < WHDF_UNKNOWN || strength > WHDF_REQUIRED)
        return 0;
    if (!whdf_reserve((void **)&d->values, &d->value_capacity,
                      d->value_count + 1, sizeof v, 2048)) {
        d->memory_failure = 1;
        return 0;
    }
    old = d->used;
    memset(&v, 0, sizeof v);
    v.field = f;
    v.id = (unsigned short)id;
    v.number = number;
    v.qualifier = (unsigned short)qualifier;
    v.strength = strength;
    v.token = whdf_store(d, token);
    v.description = whdf_store(d, description);
    if (v.token == WHDF_NO_OFFSET || v.description == WHDF_NO_OFFSET)
    {
        d->used = old;
        return 0;
    }
    v.origin = d->origin;
    d->values[d->value_count++] = v;
    return 1;
}
int whdf_defs_platform(WHDF_Definitions *d, unsigned int id, const char *token,
                       const char *description, const char *base, int arcade)
{
    size_t old_count = d ? d->value_count : 0, old_used = d ? d->used : 0, off;
    if (!base || !*base || (arcade != 0 && arcade != 1) ||
        !whdf_defs_value(d, WHDF_PLATFORM, id, token, description, (unsigned long)arcade, 0,
                         WHDF_UNKNOWN))
        return 0;
    off = whdf_store(d, base);
    if (off == WHDF_NO_OFFSET)
    {
        d->value_count = old_count;
        d->used = old_used;
        return 0;
    }
    d->values[d->value_count - 1].extra = off;
    return 1;
}
int whdf_defs_rule(WHDF_Definitions *d, unsigned long id, unsigned long scope,
                   unsigned int priority, WHDF_Field f, unsigned int value, unsigned int qualifier,
                   const char *token)
{
    WHDF_Rule r;
    unsigned int words;
    size_t old;
    int first;
    if (!d || !id || !scope || (scope & ~WHDF_ALL_PACKS) || priority > 65535 || f < 0 ||
        f >= WHDF_FIELD_COUNT || !value || value > 65535 || qualifier > 65535 || !token ||
        !(words = whdf_words(token)))
        return 0;
    if (!whdf_reserve((void **)&d->rules, &d->rule_capacity,
                      d->rule_count + 1, sizeof r, 4096)) {
        d->memory_failure = 1;
        return 0;
    }
    old = d->used;
    memset(&r, 0, sizeof r);
    r.id = id;
    r.packs = scope;
    r.priority = (unsigned short)priority;
    r.field = f;
    r.value = (unsigned short)value;
    r.qualifier = (unsigned short)qualifier;
    r.words = (unsigned short)words;
    r.token = whdf_store(d, token);
    if (r.token == WHDF_NO_OFFSET)
    {
        d->used = old;
        return 0;
    }
    first = whdf_ascii((unsigned char)*token);
    r.next = d->buckets[first];
    d->buckets[first] = (int)d->rule_count;
    r.origin = d->origin;
    d->rules[d->rule_count++] = r;
    if (words > d->max_words)
        d->max_words = words;
    return 1;
}
int whdf_defs_pack(WHDF_Definitions *d, unsigned int pack, unsigned long enabled,
                   unsigned int titles)
{
    if (!d || pack < 1 || pack > WHDF_PACK_COUNT || !titles || titles > WHDF_TOKEN_CAP ||
        (enabled & ~((1UL << WHDF_FIELD_COUNT) - 1)))
        return 0;
    d->fields[pack - 1] = enabled;
    d->title_components[pack - 1] = titles;
    return 1;
}
int whdf_defs_ignore(WHDF_Definitions *d, unsigned int pack, const char *token, const char *reason)
{
    WHDF_Ignore r;
    size_t old;
    if (!d || pack < 1 || pack > WHDF_PACK_COUNT || !token || !reason || !*reason ||
        !(r.words = whdf_words(token)))
        return 0;
    if (!whdf_reserve((void **)&d->ignores, &d->ignore_capacity, d->ignore_count + 1, sizeof r,
                      1024)) {
        d->memory_failure = 1;
        return 0;
    }
    old = d->used;
    r.pack = pack;
    r.token = whdf_store(d, token);
    r.reason = whdf_store(d, reason);
    if (r.token == WHDF_NO_OFFSET || r.reason == WHDF_NO_OFFSET)
    {
        d->used = old;
        return 0;
    }
    r.origin = d->origin;
    d->ignores[d->ignore_count++] = r;
    return 1;
}
int whdf_defs_override(WHDF_Definitions *d, unsigned int pack, const char *key, unsigned int from,
                       unsigned int to, const char *archive, const char *reason, const char *source)
{
    WHDF_Override r;
    size_t old;
    if (!d || pack < 1 || pack > WHDF_PACK_COUNT || !key || !*key || !from || !to || from > 65535 ||
        to > 65535 || from == to || !archive || !reason || !*reason || !source || !*source)
        return 0;
    if (!whdf_reserve((void **)&d->overrides, &d->override_capacity, d->override_count + 1,
                      sizeof r, 1024)) {
        d->memory_failure = 1;
        return 0;
    }
    old = d->used;
    r.pack = pack;
    r.from = from;
    r.to = to;
    r.key = whdf_store(d, key);
    r.archive = whdf_store(d, archive);
    r.reason = whdf_store(d, reason);
    r.source = whdf_store(d, source);
    if (r.key == WHDF_NO_OFFSET || r.archive == WHDF_NO_OFFSET || r.reason == WHDF_NO_OFFSET ||
        r.source == WHDF_NO_OFFSET)
    {
        d->used = old;
        return 0;
    }
    r.origin = d->origin;
    d->overrides[d->override_count++] = r;
    return 1;
}
const char *whdf_defs_text(const WHDF_Definitions *d, WHDF_Field field, unsigned int id)
{
    const WHDF_Value *v = whdf_value(d, field, id);
    return v ? d->arena + v->description : "";
}
const char *whdf_defs_base(const WHDF_Definitions *d, unsigned int platform)
{
    const WHDF_Value *v = whdf_value(d, WHDF_PLATFORM, platform);
    return v ? d->arena + v->extra : "";
}
int whdf_defs_arcade(const WHDF_Definitions *d, unsigned int platform)
{
    const WHDF_Value *v = whdf_value(d, WHDF_PLATFORM, platform);
    return v && v->number != 0;
}
unsigned long whdf_defs_review_count(const WHDF_Definitions *d) { return d ? d->review_count : 0; }

static int cancelled(WHDF_Definitions *d)
{
    return d->control.cancelled && d->control.cancelled(d->control.context);
}
int whdf_defs_validate(WHDF_Definitions *d, WHDF_ParseError *e)
{
    size_t i, j;
    WHDF_Origin origin = {0, 0};
    if (!d)
        return whdf_error(e, WHDF_PARSE_ARGUMENT, "definitions", 0, "Missing definition set");
    d->review_count = 0;
    for (i = 0; i < d->value_count; i++)
    {
        if (cancelled(d))
            return whdf_error(e, WHDF_PARSE_CANCELLED, "definitions", 0,
                              "Definition validation cancelled");
        WHDF_Value *v = &d->values[i];
        origin = v->origin;
        if ((v->field == WHDF_LANGUAGE && v->id > 16) ||
            (v->field == WHDF_PLATFORM &&
             (v->number > 1 || !d->arena[v->extra])) ||
            (v->qualifier &&
             (v->field == WHDF_MEMORY ? v->qualifier > 3 : 1)))
            goto bad;
        for (j = 0; j < i; j++)
            if (d->values[j].field == v->field &&
                (d->values[j].id == v->id ||
                 whdf_equal(d->arena + d->values[j].token, d->arena + v->token)))
                goto bad;
    }
    for (i = 0; i < d->rule_count; i++)
    {
        if (cancelled(d))
            return whdf_error(e, WHDF_PARSE_CANCELLED, "definitions", 0,
                              "Definition validation cancelled");
        WHDF_Rule *a = &d->rules[i];
        origin = a->origin;
        const char *at = d->arena + a->token;
        if (!whdf_value(d, a->field, a->value) ||
            (a->qualifier &&
             (a->field == WHDF_PERSON ?
                  !whdf_value(d, WHDF_MODIFICATION, a->qualifier) :
              a->field == WHDF_MEMORY ? a->qualifier > 3 : 1)))
            goto bad;
        for (j = 0; j < i; j++)
        {
            WHDF_Rule *b = &d->rules[j];
            const char *bt = d->arena + b->token;
            if (a->id == b->id)
                goto bad;
            if (!(a->packs & b->packs))
                continue;
            if (whdf_equal(at, bt))
            {
                if (a->priority == b->priority)
                    goto bad;
                d->review_count++;
            }
            else if (strstr(at, bt) || strstr(bt, at))
                d->review_count++;
        }
    }
    for (i = 0; i < d->ignore_count; i++)
    {
        origin = d->ignores[i].origin;
        for (j = 0; j < i; j++)
            if (d->ignores[i].pack == d->ignores[j].pack &&
                whdf_equal(d->arena + d->ignores[i].token, d->arena + d->ignores[j].token))
                goto bad;
    }
    for (i = 0; i < d->override_count; i++)
    {
        WHDF_Override *a = &d->overrides[i];
        origin = a->origin;
        if (!whdf_value(d, WHDF_PLATFORM, a->from) || !whdf_value(d, WHDF_PLATFORM, a->to))
            goto bad;
        for (j = 0; j < i; j++)
        {
            WHDF_Override *b = &d->overrides[j];
            if (a->pack == b->pack && !strcmp(d->arena + a->key, d->arena + b->key) &&
                a->from == b->from &&
                (!d->arena[a->archive] || !d->arena[b->archive] ||
                 !strcmp(d->arena + a->archive, d->arena + b->archive)))
                goto bad;
        }
    }
    for (i = 0; i < d->title_count; i++)
    {
        origin = d->titles[i].origin;
        for (j = 0; j < i; j++)
            if (whdf_equal(d->arena + d->titles[i].key, d->arena + d->titles[j].key))
                goto bad;
    }
    return 1;
bad:
    return whdf_error(e, WHDF_PARSE_DEFINITION,
                      d->arena[origin.file] ? d->arena + origin.file : "definitions", origin.line,
                      "Duplicate, conflicting or invalid definition/reference");
}

static int number(const char *s, unsigned long *n)
{
    unsigned long v = 0;
    if (!*s)
        return 0;
    for (; *s; s++)
    {
        unsigned digit = (unsigned)(*s - '0');
        if (digit > 9 || v > (0xffffffffUL - digit) / 10)
            return 0;
        v = v * 10 + digit;
    }
    *n = v;
    return 1;
}
static unsigned long scope(const WHDF_Definitions *d, const char *s)
{
    char part[64];
    unsigned long bits = 0;
    size_t n = 0;
    if (!strcmp(s, "*"))
        return WHDF_ALL_PACKS;
    for (;; s++)
    {
        if (*s == '|' || !*s)
        {
            unsigned id;
            part[n] = '\0';
            id = whdf_defs_pack_id(d, part);
            if (!id)
                return 0;
            bits |= 1UL << (id - 1);
            n = 0;
            if (!*s)
                break;
        }
        else
        {
            if (n + 1 >= sizeof part)
                return 0;
            part[n++] = *s;
        }
    }
    return bits;
}
static WHDF_Strength strength(const char *s)
{
    if (whdf_equal(s, "required"))
        return WHDF_REQUIRED;
    if (whdf_equal(s, "hint"))
        return WHDF_HINT;
    return WHDF_UNKNOWN;
}
static unsigned int platform_id(const WHDF_Definitions *d, const char *s)
{
    size_t i;
    for (i = 0; i < d->value_count; i++)
        if (d->values[i].field == WHDF_PLATFORM && whdf_equal(d->arena + d->values[i].token, s))
            return d->values[i].id;
    return 0;
}

/* Each physical schema is explicit. CSV syntax is shared; no legacy loader or
 * implicit defaults are reused. File/line diagnostics identify rejected input. */
static int load_file(WHDF_Definitions *d, const char *directory, const char *name, int kind,
                     WHDF_ParseError *error)
{
    char path[512];
    FILE *file;
    WHDF_Csv *csv;
    int rc, ok = 1;
    unsigned int expected = 0;
    const char *header = NULL;
    if (strlen(directory) + strlen(name) + 2 > sizeof path)
        return whdf_error(error, WHDF_PARSE_LIMIT, name, 0, "Definition path too long");
    strcpy(path, directory);
    if (path[0] && path[strlen(path) - 1] != '/' && path[strlen(path) - 1] != ':')
        strcat(path, "/");
    strcat(path, name);
    file = fopen(path, "rb");
    if (!file)
    {
        /* vbcc's Amiga stdio does not reliably translate DOS open errors to
         * ENOENT. Inspect the native error immediately; permission and other
         * failures must still reject the candidate definitions. */
#if WHDF_PLATFORM_AMIGA
        if (kind == 7 && IoErr() == ERROR_OBJECT_NOT_FOUND)
#else
        if (kind == 7 && errno == ENOENT)
#endif
            return 1;
        return whdf_error(error, WHDF_PARSE_DEFINITION, path, 0,
                          "Cannot open required definition file");
    }
    csv = whdf_malloc(sizeof *csv);
    if (!csv)
    {
        fclose(file);
        return whdf_error(error, WHDF_PARSE_MEMORY, path, 0, "CSV reader allocation failed");
    }
    whdf_csv_init(csv, file);
    d->origin.file = whdf_store(d, path);
    d->origin.line = 1;
    if (d->origin.file == WHDF_NO_OFFSET)
    {
        whdf_free(csv);
        fclose(file);
        return whdf_error(error, WHDF_PARSE_MEMORY, path, 0, "Source provenance allocation failed");
    }
    switch (kind)
    {
    case 0:
    case 1:
    case 2:
        header = "ID,Token,Description";
        expected = 3;
        break;
    case 3:
        header = "ID,Token,Description,BaseHardware,Arcade";
        expected = 5;
        break;
    case 4:
        header = "Field,ID,Token,Description,Number,Qualifier,Strength";
        expected = 7;
        break;
    case 5:
        header = "ID,Pack,Priority,Field,Value,Qualifier,Token";
        expected = 7;
        break;
    case 6:
        header = "Pack,GroupKey,MatchPlatform,SetPlatform,ArchiveName,Reason,Source";
        expected = 7;
        break;
    case 7:
        header = "Pack,Token,Reason";
        expected = 3;
        break;
    case 8:
        header = "RawKey,Replacement";
        expected = 2;
        break;
    case 9:
        header = "ID,Pack,Fields,TitleComponents";
        expected = 4;
        break;
    }
    rc = whdf_csv_next(csv);
    if (rc != 1 || csv->count != expected)
        ok = 0;
    else
    {
        const char *part = header;
        unsigned int col;
        for (col = 0; col < csv->count; col++)
        {
            const char *end = strchr(part, ',');
            size_t length = end ? (size_t)(end - part) : strlen(part);
            if (strlen(csv->cells[col]) != length || memcmp(csv->cells[col], part, length))
            {
                ok = 0;
                break;
            }
            part = end ? end + 1 : part + length;
        }
    }
    while (ok && (rc = whdf_csv_next(csv)) == 1)
    {
        d->origin.line = csv->row_line;
        if (cancelled(d))
        {
            whdf_error(error, WHDF_PARSE_CANCELLED, path, csv->row_line,
                       "Definition load cancelled");
            whdf_free(csv);
            fclose(file);
            return 0;
        }
        if (d->control.advance)
            d->control.advance(d->control.context, path, csv->row_line);
        unsigned long a = 0, b = 0, c = 0;
        char **s = csv->cells;
        WHDF_Field field = WHDF_FIELD_COUNT;
        if (csv->count != expected)
        {
            ok = 0;
            break;
        }
        if (kind <= 3)
        {
            field = kind == 0   ? WHDF_CHIPSET
                    : kind == 1 ? WHDF_MEDIA
                    : kind == 2 ? WHDF_LANGUAGE
                                : WHDF_PLATFORM;
            ok = number(s[0], &a) && a > 0 && a <= 65535;
            if (kind == 3)
                ok = ok && number(s[4], &b) && b <= 1;
            if (ok)
                ok = whdf_defs_value(d, field, (unsigned)a, s[1], s[2], b, 0,
                                     field == WHDF_CHIPSET ? WHDF_REQUIRED : WHDF_UNKNOWN);
            if (ok && kind == 3)
            {
                size_t extra = whdf_store(d, s[3]);
                ok = extra != WHDF_NO_OFFSET;
                if (ok)
                    d->values[d->value_count - 1].extra = extra;
            }
            if (ok)
                ok = whdf_defs_rule(d, 1000000UL + (unsigned long)field * 65536UL + a,
                                    WHDF_ALL_PACKS, 10, field, (unsigned)a, 0, s[1]);
        }
        else if (kind == 4)
        {
            field = whdf_field_id(s[0]);
            ok = number(s[1], &a) && number(s[4], &b) && number(s[5], &c) &&
                 (whdf_equal(s[6], "required") || whdf_equal(s[6], "hint") ||
                  whdf_equal(s[6], "unknown"));
            if (ok)
                ok = whdf_defs_value(d, field, (unsigned)a, s[2], s[3], b, (unsigned)c,
                                     strength(s[6]));
        }
        else if (kind == 5)
        {
            unsigned long value, qualifier, mask = scope(d, s[1]);
            field = whdf_field_id(s[3]);
            ok = number(s[0], &a) && number(s[2], &b) && number(s[4], &value) &&
                 number(s[5], &qualifier) && mask;
            if (ok)
                ok = whdf_defs_rule(d, a, mask, (unsigned)b, field, (unsigned)value,
                                    (unsigned)qualifier, s[6]);
        }
        else if (kind == 6)
        {
            ok = whdf_defs_override(d, whdf_defs_pack_id(d, s[0]), s[1], platform_id(d, s[2]),
                                    platform_id(d, s[3]), s[4], s[5], s[6]);
        }
        else if (kind == 7)
        {
            ok = whdf_defs_ignore(d, whdf_defs_pack_id(d, s[0]), s[1], s[2]);
        }
        else if (kind == 8)
        {
            WHDF_Title t;
            ok = *s[0] && *s[1] &&
                 whdf_reserve((void **)&d->titles, &d->title_capacity, d->title_count + 1, sizeof t,
                              1024);
            if (!ok && *s[0] && *s[1])
                d->memory_failure = 1;
            if (ok)
            {
                t.key = whdf_store(d, s[0]);
                t.title = whdf_store(d, s[1]);
                ok = t.key != WHDF_NO_OFFSET && t.title != WHDF_NO_OFFSET;
                if (ok)
                {
                    t.origin = d->origin;
                    d->titles[d->title_count++] = t;
                }
            }
        }
        else
        {
            unsigned long enabled = 0;
            char *part = s[2], *end;
            ok = number(s[0], &b) && b >= 1 && b <= WHDF_PACK_COUNT && !d->pack_names[b - 1] &&
                 number(s[3], &a);
            if (!strcmp(part, "*"))
                enabled = (1UL << WHDF_FIELD_COUNT) - 1;
            else
                do
                {
                    end = strchr(part, '|');
                    if (end)
                        *end = '\0';
                    field = whdf_field_id(part);
                    if (field == WHDF_FIELD_COUNT)
                    {
                        ok = 0;
                        break;
                    }
                    enabled |= 1UL << field;
                    part = end ? end + 1 : NULL;
                } while (part);
            if (ok)
                ok = whdf_defs_register_pack(d, (unsigned)b, s[1], enabled, (unsigned)a);
        }
    }
    if (rc < 0 || !ok)
        whdf_error(error, d->memory_failure ? WHDF_PARSE_MEMORY :
                          WHDF_PARSE_DEFINITION, path, csv->row_line,
                   d->memory_failure ? "Definition allocation failed" :
                   csv->error ? csv->error : "Invalid schema, field, value or resource limit");
    if (fclose(file) != 0)
    {
        ok = 0;
        whdf_error(error, WHDF_PARSE_DEFINITION, path, csv->row_line, "Definition close failed");
    }
    whdf_free(csv);
    return ok && rc >= 0;
}
int whdf_defs_load_controlled(const char *directory, WHDF_Definitions **out,
                              const WHDF_ParseControl *control, WHDF_ParseError *error)
{
    static const char *const names[] = {
        "Chipset.csv",        "Media.csv", "Language.csv",           "Platform.csv",
        "Values.csv",         "Rules.csv", "metadata_overrides.csv", "ignore_tokens.csv",
        "name_overrides.csv", "Packs.csv"};
    WHDF_Definitions *d;
    unsigned int i;
    if (out)
        *out = NULL;
    if (!directory || !out)
        return whdf_error(error, WHDF_PARSE_ARGUMENT, "definitions", 0,
                          "Missing definition directory/output");
    d = whdf_defs_create();
    if (!d)
        return whdf_error(error, WHDF_PARSE_MEMORY, "definitions", 0,
                          "Definition allocation failed");
    if (control)
        d->control = *control;
    memset(d->pack_names, 0, sizeof d->pack_names);
    memset(d->fields, 0, sizeof d->fields);
    if (!load_file(d, directory, names[9], 9, error))
    {
        whdf_defs_destroy(d);
        return 0;
    }
    for (i = 0; i < 9; i++)
        if (!load_file(d, directory, names[i], (int)i, error))
        {
            whdf_defs_destroy(d);
            return 0;
        }
    if (!whdf_defs_validate(d, error))
    {
        whdf_defs_destroy(d);
        return 0;
    }
    d->origin.file = 0;
    d->origin.line = 0;
    memset(&d->control, 0, sizeof d->control);
    *out = d;
    return 1;
}

int whdf_defs_load(const char *directory, WHDF_Definitions **out, WHDF_ParseError *error)
{
    return whdf_defs_load_controlled(directory, out, NULL, error);
}
