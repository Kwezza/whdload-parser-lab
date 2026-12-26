/* Bounded Logiqx DAT archive reader. No XML tree, external entity resolution or
 * catalogue representation. Reader owns buffers, caller owns and closes FILE. */
#ifndef WHDF_DAT_H
#define WHDF_DAT_H
#include "parser.h"
typedef struct WHDF_DatReader WHDF_DatReader;
typedef struct WHDF_DatArchive
{
    char name[WHDF_NAME_CAP];
    unsigned long size, crc32;
    int crc_present, crc_valid;
} WHDF_DatArchive;
WHDF_DatReader *whdf_dat_create(FILE *file);
void whdf_dat_destroy(WHDF_DatReader *reader);
void whdf_dat_control(WHDF_DatReader *reader, const WHDF_ParseControl *control);
const char *whdf_dat_name(const WHDF_DatReader *reader);
const char *whdf_dat_revision(const WHDF_DatReader *reader);
/* 1 archive, 0 clean EOF, -1 syntax/resource/I/O failure. */
int whdf_dat_next(WHDF_DatReader *reader, WHDF_DatArchive *archive, WHDF_ParseError *error);
int whdf_xml_decode(const char *source, char *out, size_t capacity);
#endif
