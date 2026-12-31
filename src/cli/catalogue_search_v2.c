/*
 * Reader-only resident title search command. The command owns argument parsing
 * and console formatting; the search engine remains independent of UI and I/O.
 */
#include "search_v2.h"
#include "memory.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int parse_limit(const char *text, size_t *limit)
{
    char *end;
    unsigned long value;
    errno = 0;
    value = strtoul(text, &end, 10);
    if (errno || !text[0] || *end || value == 0 || value > 1000000UL)
        return 0;
    *limit = (size_t)value;
    return 1;
}

static int parse_mode(const char *text, WHDF_SearchMode *mode)
{
    if (!strcmp(text, "starts")) {
        *mode = WHDF_SEARCH_STARTS_WITH;
        return 1;
    }
    if (!strcmp(text, "contains")) {
        *mode = WHDF_SEARCH_CONTAINS;
        return 1;
    }
    if (!strcmp(text, "exact")) {
        *mode = WHDF_SEARCH_EXACT;
        return 1;
    }
    return 0;
}

static int escaped(const char *text, size_t index)
{
    size_t slashes = 0;
    while (index && text[index - 1] == '\\') {
        ++slashes;
        --index;
    }
    return (slashes & 1u) != 0;
}

static int syntax_query(const char *text,
                        unsigned char *output, size_t capacity,
                        size_t *output_length)
{
    size_t length = strlen(text), begin = 0, end = length, i, used = 0;
    for (i = 0; i < length; ++i) {
        if (text[i] != '\\')
            continue;
        if (i + 1 == length ||
            (text[i + 1] != '*' && text[i + 1] != '='))
            return 0;
    }
    if (length >= 2 && text[0] == '*' && text[length - 1] == '*' &&
        !escaped(text, 0) && !escaped(text, length - 1)) {
        begin = 1;
        end = length - 1;
    } else if (text[0] == '=' && !escaped(text, 0)) {
        if (length > 1 && text[length - 1] == '*' &&
            !escaped(text, length - 1))
            return 0;
        begin = 1;
    } else if (length && text[length - 1] == '*' &&
               !escaped(text, length - 1)) {
        end = length - 1;
    }
    for (i = begin; i < end; ++i) {
        if (text[i] == '\\') {
            if (i + 1 >= end)
                return 0;
            ++i;
        }
        if (used >= capacity)
            return 0;
        output[used++] = (unsigned char)text[i];
    }
    *output_length = used;
    return 1;
}

static WHDF_SearchMode auto_mode(const char *text)
{
    size_t length = strlen(text);
    if (length >= 2 && text[0] == '*' && text[length - 1] == '*' &&
        !escaped(text, 0) && !escaped(text, length - 1))
        return WHDF_SEARCH_CONTAINS;
    if (length && text[0] == '=' && !escaped(text, 0))
        return WHDF_SEARCH_EXACT;
    return WHDF_SEARCH_STARTS_WITH;
}

static int literal_query(const char *text, unsigned char *output,
                         size_t capacity, size_t *output_length)
{
    size_t i, length = strlen(text);
    if (length > capacity)
        return 0;
    for (i = 0; i < length; ++i)
        output[i] = (unsigned char)text[i];
    *output_length = length;
    return 1;
}

int main(int argc, char **argv)
{
    WHDF_CatalogueV2 *catalogue = NULL;
    WHDF_SearchV2Session *search = NULL;
    WHDF_SearchContinuation continuation;
    WHDF_SearchOptions options;
    WHDF_SearchMode mode = WHDF_SEARCH_STARTS_WITH;
    unsigned char query[WHDF_SEARCH_TEXT_CAP + 1];
    const char *path = NULL, *text = "";
    size_t length = 0, limit = 20, shown = 0;
    unsigned long total;
    WHDF_CatalogueCode code;
    int explicit_mode = 0, query_seen = 0, i;

    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--mode") && i + 1 < argc) {
            if (!parse_mode(argv[++i], &mode))
                goto usage;
            explicit_mode = 1;
        } else if (!strcmp(argv[i], "--limit") && i + 1 < argc) {
            if (!parse_limit(argv[++i], &limit))
                goto usage;
        } else if (!path) {
            path = argv[i];
        } else if (!query_seen) {
            text = argv[i];
            query_seen = 1;
        } else {
            goto usage;
        }
    }
    if (!path)
        goto usage;
    if (explicit_mode) {
        if (!literal_query(text, query, sizeof(query) - 1, &length))
            goto usage;
    } else {
        mode = auto_mode(text);
        if (!syntax_query(text, query, sizeof(query) - 1, &length))
            goto usage;
    }
    code = whdf_catalogue_v2_open(path, &catalogue);
    if (code != WHDF_CAT_OK) {
        fprintf(stderr, "catalogue v2 rejected: %d\n", (int)code);
        return 20;
    }
    memset(&options, 0, sizeof(options));
    options.algorithm = WHDF_SEARCH_AUTO;
    code = whdf_search_v2_open(catalogue, &options, &search);
    if (code != WHDF_CAT_OK)
        goto failed;
    code = whdf_search_v2_query(search, mode, query, length, &total);
    if (code != WHDF_CAT_OK)
        goto failed;
    code = whdf_search_v2_continue_first(search, &continuation);
    if (code != WHDF_CAT_OK)
        goto failed;
    while (shown < limit && shown < (size_t)total) {
        WHDF_SearchRow rows[16];
        size_t count = 0, page = limit - shown;
        unsigned long irow;
        if (page > sizeof(rows) / sizeof(rows[0]))
            page = sizeof(rows) / sizeof(rows[0]);
        code = whdf_search_v2_page(search, &continuation, rows, page, &count);
        if (code != WHDF_CAT_OK)
            goto failed;
        for (irow = 0; irow < count; ++irow) {
            WHDF_CatalogueV2TitleView title;
            unsigned char *display_buffer;
            size_t display_written;
            code = whdf_catalogue_v2_title(
                catalogue, rows[irow].title_index, &title);
            if (code != WHDF_CAT_OK)
                goto failed;
            display_buffer = (unsigned char *)whdf_malloc(
                (size_t)title.display_length + 1);
            if (!display_buffer) {
                code = WHDF_CAT_MEMORY;
                goto failed;
            }
            code = whdf_catalogue_v2_display(
                catalogue, rows[irow].title_index, display_buffer,
                (size_t)title.display_length + 1, &display_written);
            if (code != WHDF_CAT_OK) {
                whdf_free(display_buffer);
                goto failed;
            }
            printf("%lu\t", rows[irow].title_index);
            fwrite(display_buffer, 1, display_written, stdout);
            putchar('\n');
            whdf_free(display_buffer);
        }
        shown += count;
        if (count == 0)
            break;
    }
    printf("matches=%lu shown=%lu more=%s\n", total, (unsigned long)shown,
           shown < total ? "yes" : "no");
    whdf_search_v2_close(&search);
    whdf_catalogue_v2_close(&catalogue);
    return 0;
failed:
    whdf_search_v2_close(&search);
    whdf_catalogue_v2_close(&catalogue);
    fprintf(stderr, "search rejected: %d\n", (int)code);
    return 20;
usage:
    fprintf(stderr,
            "usage: catalogue_search_v2 [--mode starts|contains|exact] "
            "[--limit 1..1000000] file.cat [query]\n");
    return 20;
}

