/* CSV syntax is independent of parser meaning. A fixed row arena prevents
 * allocator churn during definition loading and gives explicit resource bounds. */
#include "csv.h"
#include <string.h>

void whdf_csv_init(WHDF_Csv *csv, FILE *file)
{
    memset(csv, 0, sizeof *csv);
    csv->file = file;
    csv->line = 1;
}

int whdf_csv_next(WHDF_Csv *csv)
{
    size_t used = 0, start = 0;
    int ch, quoted = 0, closed = 0, touched = 0;
    csv->count = 0;
    csv->error = NULL;
    csv->row_line = csv->line;
    csv->cells[0] = csv->data;
    for (;;)
    {
        ch = fgetc(csv->file);
        if (ch == '\r')
        {
            int next = fgetc(csv->file);
            if (next != '\n' && next != EOF)
                ungetc(next, csv->file);
            ch = '\n';
        }
        if (ch == '\n')
            csv->line++;
        if (ch == 0)
        {
            csv->error = "NUL in CSV";
            return -1;
        }
        if (ch == EOF && ferror(csv->file))
        {
            csv->error = "CSV read failed";
            return -1;
        }
        if (quoted && !closed)
        {
            if (ch == EOF)
            {
                csv->error = "Unterminated quoted field";
                return -1;
            }
            if (ch == '"')
            {
                int next = fgetc(csv->file);
                if (next == '"')
                    ch = '"';
                else
                {
                    if (next != EOF)
                        ungetc(next, csv->file);
                    closed = 1;
                    continue;
                }
            }
        }
        else
        {
            if (ch == EOF || ch == '\n' || ch == ',')
            {
                if (!quoted)
                    while (used > start &&
                           (csv->data[used - 1] == ' ' || csv->data[used - 1] == '\t'))
                        used--;
                if (used >= sizeof csv->data)
                {
                    csv->error = "CSV row too long";
                    return -1;
                }
                csv->data[used++] = '\0';
                csv->count++;
                if (ch != ',')
                {
                    if (!touched && csv->count == 1 && csv->data[0] == '\0')
                    {
                        if (ch == EOF)
                            return 0;
                        used = start = 0;
                        csv->count = 0;
                        csv->row_line = csv->line;
                        continue;
                    }
                    return 1;
                }
                if (csv->count == WHDF_CSV_COLUMNS)
                {
                    csv->error = "Too many CSV columns";
                    return -1;
                }
                start = used;
                csv->cells[csv->count] = csv->data + start;
                quoted = closed = 0;
                touched = 1;
                continue;
            }
            if (closed)
            {
                if (ch == ' ' || ch == '\t')
                    continue;
                csv->error = "Text after closing quote";
                return -1;
            }
            if (ch == '"')
            {
                if (used != start)
                {
                    csv->error = "Quote inside unquoted field";
                    return -1;
                }
                quoted = 1;
                touched = 1;
                continue;
            }
            if (used == start && (ch == ' ' || ch == '\t'))
                continue;
        }
        if (used + 1 >= sizeof csv->data)
        {
            csv->error = "CSV row too long";
            return -1;
        }
        csv->data[used++] = (char)ch;
        touched = 1;
    }
}

int whdf_csv_cell(FILE *file, const char *text)
{
    if (fputc('"', file) == EOF)
        return 0;
    while (*text != '\0')
    {
        if (*text == '"' && fputc('"', file) == EOF)
            return 0;
        if (fputc((unsigned char)*text++, file) == EOF)
            return 0;
    }
    return fputc('"', file) != EOF;
}
