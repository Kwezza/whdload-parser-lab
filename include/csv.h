/* Bounded, streaming CSV. FILE ownership remains with the caller. Row pointers
 * refer to reader storage until the next call. Quoted commas, quotes and line
 * breaks are supported; excess columns/bytes and malformed quoting are errors. */
#ifndef WHDF_CSV_H
#define WHDF_CSV_H
#include <stdio.h>
#define WHDF_CSV_BYTES 4096
#define WHDF_CSV_COLUMNS 16
typedef struct WHDF_Csv
{
    FILE *file;
    unsigned long line, row_line;
    char data[WHDF_CSV_BYTES];
    char *cells[WHDF_CSV_COLUMNS];
    unsigned int count;
    const char *error;
} WHDF_Csv;
void whdf_csv_init(WHDF_Csv *csv, FILE *file);
/* 1 row, 0 end, -1 error. Blank lines are skipped; there is no comment syntax. */
int whdf_csv_next(WHDF_Csv *csv);
int whdf_csv_cell(FILE *file, const char *text);
#endif
