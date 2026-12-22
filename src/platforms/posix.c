/*
 * posix.c - folders and large files for the POSIX hosts (macOS, Linux,
 * iOS, Android), under files.c.
 */

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "platform.h"
#include "platforms/backend.h"

/* `name` in `dir`, ignoring case: the entry of that exact name first,
 * else the first that differs only in case (so that the name returned
 * is the one on disk, also on a file system that ignores case). Writes
 * the full path and returns 1. */
int backend_find_in_dir(const char *dir, const char *name, char *out, size_t size)
{
    DIR *d;
    struct dirent *entry;
    int found = 0;

    d = opendir(dir);
    if (d != NULL) {
        while ((entry = readdir(d)) != NULL) {
            if (strcmp(entry->d_name, name) == 0) {
                snprintf(out, size, "%s/%s", dir, entry->d_name);
                found = 2;
                break;
            }
            if (!found && strcasecmp(entry->d_name, name) == 0) {
                snprintf(out, size, "%s/%s", dir, entry->d_name);
                found = 1;
            }
        }
        closedir(d);
    }
    if (found) {
        return 1;
    }
    /* "." and "..", and folders that cannot be listed. */
    snprintf(out, size, "%s/%s", dir, name);
    return access(out, F_OK) == 0;
}

int backend_make_dir(const char *path)
{
    return mkdir(path, 0755) == 0 || errno == EEXIST;
}

u64 platform_file_size(FILE *f)
{
    off_t size;

    if (fseeko(f, 0, SEEK_END) != 0 || (size = ftello(f)) < 0 || fseeko(f, 0, SEEK_SET) != 0) {
        return 0;
    }
    return (u64)size;
}

int platform_file_seek(FILE *f, u64 at)
{
    return fseeko(f, (off_t)at, SEEK_SET) == 0;
}
