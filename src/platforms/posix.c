/*
 * posix.c - files and folders for the POSIX hosts (macOS, Linux, iOS,
 * Android): the data folder, case insensitive names, the save folder.
 */

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "platform.h"
#include "platforms/backend.h"

static char s_save_dir[1024];

/* `name` in `dir`, ignoring case: the entry of that exact name first,
 * else the first that differs only in case (so that the name returned
 * is the one on disk, also on a file system that ignores case). Writes
 * the full path and returns 1. */
static int find_in_dir(const char *dir, const char *name, char *out, size_t size)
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

int platform_data_dir_candidates(char paths[][1024], int max)
{
    int count = backend_data_dir_candidates(paths, max > 2 ? max - 2 : 0);

    if (count < max) {
        snprintf(paths[count++], 1024, "data");
    }
    if (count < max) {
        snprintf(paths[count++], 1024, ".");
    }
    return count;
}

int platform_find_file(const char *dir, const char *name, char *out, size_t out_size)
{
    char at[1024], part[256];
    const char *p = name;

    snprintf(at, sizeof(at), "%s", dir);
    for (;;) {
        const char *slash = strchr(p, '/');
        size_t length = slash != NULL ? (size_t)(slash - p) : strlen(p);

        if (length == 0 || length >= sizeof(part)) {
            return 0;
        }
        memcpy(part, p, length);
        part[length] = 0;
        if (!find_in_dir(at, part, out, out_size)) {
            return 0;
        }
        if (slash == NULL) {
            return 1;
        }
        snprintf(at, sizeof(at), "%s", out);
        p = slash + 1;
    }
}

const char *platform_save_dir(void)
{
    char base[1024];

    if (s_save_dir[0] != 0) {
        return s_save_dir;
    }
    if (getenv("SANITARIUM_SAVE_DIR") != NULL && getenv("SANITARIUM_SAVE_DIR")[0] != 0) {
        snprintf(s_save_dir, sizeof(s_save_dir), "%s", getenv("SANITARIUM_SAVE_DIR"));
    } else {
        backend_user_data_dir(base, sizeof(base));
        snprintf(s_save_dir, sizeof(s_save_dir), "%s/Sanitarium", base);
    }
    if (mkdir(s_save_dir, 0755) != 0 && errno != EEXIST) {
        san_log("cannot create %s\n", s_save_dir);
    }
    return s_save_dir;
}
