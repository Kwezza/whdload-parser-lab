/*
 * Streaming Logiqx ROM attributes, with bounded tag and inter-record work.
 * Unknown attributes (including source MD5/SHA fields) are not interpreted.
 * XML escapes are decoded exactly once, with explicit UTF-8 scalar validation.
 */
#include "dat.h"
#include "internal.h"
#include "memory.h"
#include <limits.h>
#include <string.h>
struct WHDF_DatReader
{
    FILE *file;
    WHDF_ParseControl control;
    unsigned long bytes;
    int cancelled;
    unsigned long line;
    int root, closed, header;
    char name[256], revision[64];
    char tag[4096];
};
static int read_byte(WHDF_DatReader *reader)
{
    if (reader->control.cancelled && ((reader->bytes++ & 255UL) == 0) &&
        reader->control.cancelled(reader->control.context))
    {
        reader->cancelled = 1;
        return EOF;
    }
    return fgetc(reader->file);
}
void whdf_dat_control(WHDF_DatReader *reader, const WHDF_ParseControl *control)
{
    if (!reader)
        return;
    if (control)
        reader->control = *control;
    else
        memset(&reader->control, 0, sizeof reader->control);
}
static int append_utf8(char *out, size_t *used, size_t cap, unsigned long cp)
{
    unsigned char bytes[4];
    size_t n, i;
    if (cp == 0 || cp > 0x10ffffUL || (cp >= 0xd800 && cp <= 0xdfff) ||
        (cp < 32 && cp != 9 && cp != 10 && cp != 13))
        return 0;
    if (cp < 128)
    {
        bytes[0] = (unsigned char)cp;
        n = 1;
    }
    else if (cp < 2048)
    {
        bytes[0] = (unsigned char)(192 | (cp >> 6));
        bytes[1] = (unsigned char)(128 | (cp & 63));
        n = 2;
    }
    else if (cp < 65536)
    {
        bytes[0] = (unsigned char)(224 | (cp >> 12));
        bytes[1] = (unsigned char)(128 | ((cp >> 6) & 63));
        bytes[2] = (unsigned char)(128 | (cp & 63));
        n = 3;
    }
    else
    {
        bytes[0] = (unsigned char)(240 | (cp >> 18));
        bytes[1] = (unsigned char)(128 | ((cp >> 12) & 63));
        bytes[2] = (unsigned char)(128 | ((cp >> 6) & 63));
        bytes[3] = (unsigned char)(128 | (cp & 63));
        n = 4;
    }
    if (*used + n >= cap)
        return 0;
    for (i = 0; i < n; i++)
        out[(*used)++] = (char)bytes[i];
    return 1;
}
int whdf_xml_decode(const char *source, char *out, size_t cap)
{
    size_t n = 0;
    if (!source || !out || !cap)
        return 0;
    while (*source)
    {
        if (*source != '&')
        {
            if (n + 1 >= cap)
                goto bad;
            out[n++] = *source++;
        }
        else
        {
            const char *end = strchr(source, ';');
            unsigned long cp = 0;
            size_t len;
            const char *s;
            if (!end || end - source > 16)
                goto bad;
            len = (size_t)(end - source + 1);
            if (len == 5 && !memcmp(source, "&amp;", 5))
                cp = '&';
            else if (len == 4 && !memcmp(source, "&lt;", 4))
                cp = '<';
            else if (len == 4 && !memcmp(source, "&gt;", 4))
                cp = '>';
            else if (len == 6 && !memcmp(source, "&quot;", 6))
                cp = '"';
            else if (len == 6 && !memcmp(source, "&apos;", 6))
                cp = '\'';
            else if (source[1] == '#')
            {
                unsigned int base = 10;
                s = source + 2;
                if (*s == 'x')
                {
                    base = 16;
                    s++;
                }
                if (s == end)
                    goto bad;
                for (; s < end; s++)
                {
                    unsigned int digit = *s >= '0' && *s <= '9'   ? (unsigned)(*s - '0')
                                         : *s >= 'a' && *s <= 'f' ? (unsigned)(*s - 'a' + 10)
                                         : *s >= 'A' && *s <= 'F' ? (unsigned)(*s - 'A' + 10)
                                                                  : 99;
                    if (digit >= base || cp > (0x10ffffUL - digit) / base)
                        goto bad;
                    cp = cp * base + digit;
                }
            }
            else
                goto bad;
            if (!append_utf8(out, &n, cap, cp))
                goto bad;
            source = end + 1;
        }
    }
    out[n] = '\0';
    return 1;
bad:
    out[0] = '\0';
    return 0;
}
WHDF_DatReader *whdf_dat_create(FILE *file)
{
    WHDF_DatReader *r;
    if (!file)
        return NULL;
    r = whdf_calloc(1, sizeof *r);
    if (r)
    {
        r->file = file;
        r->line = 1;
    }
    return r;
}
void whdf_dat_destroy(WHDF_DatReader *reader) { whdf_free(reader); }
const char *whdf_dat_name(const WHDF_DatReader *r) { return r ? r->name : ""; }
const char *whdf_dat_revision(const WHDF_DatReader *r) { return r ? r->revision : ""; }
static int space(int c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static int decimal(const char *s, unsigned long *out)
{
    unsigned long n = 0;
    if (!*s)
        return 0;
    for (; *s; s++)
    {
        unsigned v = (unsigned)(*s - '0');
        if (v > 9 || n > (0xffffffffUL - v) / 10)
            return 0;
        n = n * 10 + v;
    }
    *out = n;
    return 1;
}
int whdf_dat_next(WHDF_DatReader *r, WHDF_DatArchive *archive, WHDF_ParseError *error)
{
    unsigned long work = 0;
    int ch, quote, comment;
    size_t n;
    char *s;
    if (!r || !archive)
        return -1;
    r->cancelled = 0;
    for (;;)
    {
        do
        {
            ch = read_byte(r);
            if (ch == '\n')
                r->line++;
            if (++work > 65536UL)
                goto limit;
        } while (ch != EOF && ch != '<');
        if (ch == EOF)
        {
            if (r->cancelled || ferror(r->file) || !r->root || !r->closed)
                goto malformed;
            return 0;
        }
        n = 0;
        quote = 0;
        comment = 0;
        for (;;)
        {
            ch = read_byte(r);
            if (++work > 65536UL)
                goto limit;
            if (ch == EOF)
                goto malformed;
            if (ch == '\n')
                r->line++;
            if (!quote && ch == '>')
                break;
            if ((ch == '\'' || ch == '"') && (!quote || quote == ch))
                quote = quote ? 0 : ch;
            if (ch == 0)
                goto malformed;
            if (n + 1 >= sizeof r->tag)
                goto limit;
            r->tag[n++] = (char)ch;
            if (n == 3 && !memcmp(r->tag, "!--", 3))
            {
                int a = 0, b = 0;
                for (;;)
                {
                    ch = read_byte(r);
                    if (ch == EOF)
                        goto malformed;
                    if (ch == '\n')
                        r->line++;
                    if (++work > 65536UL)
                        goto limit;
                    if (a == '-' && b == '-' && ch == '>')
                        break;
                    a = b;
                    b = ch;
                }
                comment = 1;
                break;
            }
        }
        if (comment)
            continue;
        r->tag[n] = '\0';
        s = r->tag;
        if (!strncmp(s, "datafile", 8) && (s[8] == '\0' || space(s[8])))
        {
            if (r->root || r->closed)
                goto malformed;
            r->root = 1;
            continue;
        }
        if (!strcmp(s, "/datafile"))
        {
            if (!r->root || r->closed)
                goto malformed;
            r->closed = 1;
            continue;
        }
        if (!strcmp(s, "header"))
        {
            r->header = 1;
            continue;
        }
        if (!strcmp(s, "/header"))
        {
            r->header = 0;
            continue;
        }
        if (r->header && (!strcmp(s, "name") || !strcmp(s, "version")))
        {
            char text[512];
            size_t length = 0;
            int is_name = !strcmp(s, "name");
            while ((ch = read_byte(r)) != EOF && ch != '<')
            {
                if (ch == '\n')
                    r->line++;
                if (++work > 65536UL || length + 1 >= sizeof text)
                    goto limit;
                text[length++] = (char)ch;
            }
            if (ch == EOF)
                goto malformed;
            ungetc(ch, r->file);
            text[length] = '\0';
            if (!whdf_xml_decode(text, is_name ? r->name : r->revision,
                                 is_name ? sizeof r->name : sizeof r->revision))
                goto malformed;
            continue;
        }
        if (strncmp(s, "rom", 3) || (!space(s[3]) && s[3] != '/' && s[3] != '\0'))
            continue;
        if (!r->root || r->closed)
            goto malformed;
        memset(archive, 0, sizeof *archive);
        {
            int got_name = 0, got_size = 0, got_crc = 0;
            s += 3;
            while (*s)
            {
                char *key, *value;
                int q;
                while (space(*s))
                    s++;
                if (*s == '/')
                {
                    s++;
                    while (space(*s))
                        s++;
                    if (*s)
                        goto malformed;
                    break;
                }
                if (!*s)
                    break;
                key = s;
                while (*s && !space(*s) && *s != '=')
                    s++;
                if (!*s)
                    goto malformed;
                if (*s != '=')
                {
                    *s++ = '\0';
                    while (space(*s))
                        s++;
                    if (*s != '=')
                        goto malformed;
                }
                else
                    *s = '\0';
                s++;
                while (space(*s))
                    s++;
                q = *s++;
                if (q != '\'' && q != '"')
                    goto malformed;
                value = s;
                while (*s && *s != q)
                    s++;
                if (!*s)
                    goto malformed;
                *s++ = '\0';
                if (*s && !space(*s) && *s != '/')
                    goto malformed;
                if (!strcmp(key, "name"))
                {
                    if (got_name++ ||
                        !whdf_xml_decode(value, archive->name, sizeof archive->name) ||
                        !archive->name[0])
                        goto malformed;
                }
                else if (!strcmp(key, "size"))
                {
                    if (got_size++ || !decimal(value, &archive->size))
                        goto malformed;
                }
                else if (!strcmp(key, "crc"))
                {
                    size_t i;
                    unsigned long crc = 0;
                    if (got_crc++)
                        goto malformed;
                    archive->crc_present = 1;
                    archive->crc_valid = strlen(value) == 8;
                    for (i = 0; value[i] && archive->crc_valid; i++)
                    {
                        unsigned v =
                            value[i] >= '0' && value[i] <= '9'   ? (unsigned)(value[i] - '0')
                            : value[i] >= 'a' && value[i] <= 'f' ? (unsigned)(value[i] - 'a' + 10)
                            : value[i] >= 'A' && value[i] <= 'F' ? (unsigned)(value[i] - 'A' + 10)
                                                                 : 99;
                        if (v > 15)
                            archive->crc_valid = 0;
                        else
                            crc = (crc << 4) | v;
                    }
                    archive->crc32 = crc;
                }
            }
            if (!got_name || !got_size)
                goto malformed;
        }
        return 1;
    }
limit:
    whdf_error(error, WHDF_PARSE_LIMIT, "DAT", r->line,
               "XML tag or inter-record byte budget exceeded");
    return -1;
malformed:
    if (r->cancelled)
    {
        whdf_error(error, WHDF_PARSE_CANCELLED, "DAT", r->line, "DAT scan cancelled");
        return -1;
    }
    whdf_error(error, WHDF_PARSE_MALFORMED, "DAT", r->line,
               "Malformed, truncated or unreadable Logiqx DAT");
    return -1;
}
