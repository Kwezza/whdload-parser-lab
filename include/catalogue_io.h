/*
 * Narrow catalogue file-operation seam. Production leaves callbacks unset.
 * Tests may inject partial reads/writes, close/flush and replacement failures.
 */
#ifndef WHDF_CATALOGUE_IO_H
#define WHDF_CATALOGUE_IO_H
#include <stddef.h>
#include <stdio.h>

typedef struct WHDF_CatalogueIO {
    void *context;
    FILE *(*open)(void *, const char *, const char *);
    int (*close)(void *, FILE *);
    size_t (*read)(void *, void *, size_t, size_t, FILE *);
    size_t (*write)(void *, const void *, size_t, size_t, FILE *);
    int (*seek)(void *, FILE *, long, int);
    long (*tell)(void *, FILE *);
    int (*flush)(void *, FILE *);
    int (*rename)(void *, const char *, const char *);
    int (*erase)(void *, const char *);
    int (*mkdir)(void *, const char *);
    int (*rmdir)(void *, const char *);
} WHDF_CatalogueIO;

void whdf_catalogue_io_set(const WHDF_CatalogueIO *io);
void whdf_catalogue_io_reset(void);
FILE *whdf_catalogue_io_open(const char *path, const char *mode);
int whdf_catalogue_io_close(FILE *file);
size_t whdf_catalogue_io_read(void *buffer, size_t size, size_t count, FILE *file);
size_t whdf_catalogue_io_write(const void *buffer, size_t size, size_t count, FILE *file);
int whdf_catalogue_io_seek(FILE *file, long offset, int origin);
long whdf_catalogue_io_tell(FILE *file);
int whdf_catalogue_io_flush(FILE *file);
int whdf_catalogue_io_rename(const char *old_path, const char *new_path);
int whdf_catalogue_io_erase(const char *path);
int whdf_catalogue_io_mkdir(const char *path);
int whdf_catalogue_io_rmdir(const char *path);

#ifdef WHDF_CATALOGUE_IO_SCOPE
#define fopen whdf_catalogue_io_open
#define fclose whdf_catalogue_io_close
#define fread whdf_catalogue_io_read
#define fwrite whdf_catalogue_io_write
#define fseek whdf_catalogue_io_seek
#define ftell whdf_catalogue_io_tell
#define fflush whdf_catalogue_io_flush
#define rename whdf_catalogue_io_rename
#define remove whdf_catalogue_io_erase
#endif
#endif
