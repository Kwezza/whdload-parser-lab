/*
 * Catalogue FILE and replacement adapter. Optional test callbacks are copied;
 * unset operations retain the ordinary C runtime/AmigaDOS behaviour.
 */
#include "catalogue_io.h"
#include <string.h>
#if WHDF_PLATFORM_AMIGA
#include <dos/dos.h>
#include <proto/dos.h>
#else
#include <direct.h>
#include <errno.h>
#endif

static WHDF_CatalogueIO active;

void whdf_catalogue_io_set(const WHDF_CatalogueIO *io)
{
    if (io)
        active = *io;
    else
        memset(&active, 0, sizeof(active));
}

void whdf_catalogue_io_reset(void)
{
    memset(&active, 0, sizeof(active));
}

FILE *whdf_catalogue_io_open(const char *path, const char *mode)
{
    return active.open ? active.open(active.context, path, mode) :
                         fopen(path, mode);
}

int whdf_catalogue_io_close(FILE *file)
{
    return active.close ? active.close(active.context, file) : fclose(file);
}

size_t whdf_catalogue_io_read(void *buffer, size_t size, size_t count, FILE *file)
{
    return active.read ? active.read(active.context, buffer, size, count, file) :
                         fread(buffer, size, count, file);
}

size_t whdf_catalogue_io_write(const void *buffer, size_t size, size_t count,
                               FILE *file)
{
    return active.write ? active.write(active.context, buffer, size, count, file) :
                          fwrite(buffer, size, count, file);
}

int whdf_catalogue_io_seek(FILE *file, long offset, int origin)
{
    return active.seek ? active.seek(active.context, file, offset, origin) :
                         fseek(file, offset, origin);
}

long whdf_catalogue_io_tell(FILE *file)
{
    return active.tell ? active.tell(active.context, file) : ftell(file);
}

int whdf_catalogue_io_flush(FILE *file)
{
    return active.flush ? active.flush(active.context, file) : fflush(file);
}

int whdf_catalogue_io_rename(const char *old_path, const char *new_path)
{
    return active.rename ? active.rename(active.context, old_path, new_path) :
                           rename(old_path, new_path);
}

int whdf_catalogue_io_erase(const char *path)
{
    if (active.erase)
        return active.erase(active.context, path);
#if WHDF_PLATFORM_AMIGA
    return DeleteFile((CONST_STRPTR)path) ? 0 : -1;
#else
    return remove(path);
#endif
}

int whdf_catalogue_io_mkdir(const char *path)
{
    if (active.mkdir)
        return active.mkdir(active.context, path);
#if WHDF_PLATFORM_AMIGA
    {
        BPTR lock = CreateDir((CONST_STRPTR)path);
        if (lock) {
            UnLock(lock);
            return 0;
        }
        return IoErr() == ERROR_OBJECT_EXISTS ? 1 : -1;
    }
#else
    if (_mkdir(path) == 0)
        return 0;
    return errno == EEXIST ? 1 : -1;
#endif
}

int whdf_catalogue_io_rmdir(const char *path)
{
    if (active.rmdir)
        return active.rmdir(active.context, path);
#if WHDF_PLATFORM_AMIGA
    return DeleteFile((CONST_STRPTR)path) ? 0 : -1;
#else
    return _rmdir(path);
#endif
}
