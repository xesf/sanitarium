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

static char s_data_dir[1024];
static char s_save_dir[1024];

/* `name` in `dir`, ignoring case. Writes the full path and returns 1. */
static int find_in_dir(const char *dir, const char *name, char *out, size_t size)
{
    DIR *d;
    struct dirent *entry;
    int found = 0;

    snprintf(out, size, "%s/%s", dir, name);
    if (access(out, F_OK) == 0) {
        return 1;
    }
    d = opendir(dir);
    if (d == NULL) {
        return 0;
    }
    while ((entry = readdir(d)) != NULL) {
        if (strcasecmp(entry->d_name, name) == 0) {
            snprintf(out, size, "%s/%s", dir, entry->d_name);
            found = 1;
            break;
        }
    }
    closedir(d);
    return found;
}

/* A folder holds the game when it has the main resource pack. */
static int is_data_dir(const char *dir)
{
    char path[1024];

    return find_in_dir(dir, "RES.001", path, sizeof(path))
           && find_in_dir(dir, "SCN.005", path, sizeof(path));
}

const char *platform_data_dir(void)
{
    char candidates[8][1024];
    const char *env;
    int count, i;

    if (s_data_dir[0] != 0) {
        return s_data_dir;
    }
    env = getenv("SANITARIUM_DATA_DIR");
    if (env != NULL && env[0] != 0) {
        snprintf(s_data_dir, sizeof(s_data_dir), "%s", env);
        return s_data_dir;
    }
    count = backend_data_dir_candidates(candidates, 6);
    snprintf(candidates[count++], sizeof(candidates[0]), "data");
    snprintf(candidates[count++], sizeof(candidates[0]), ".");
    for (i = 0; i < count; i++) {
        if (is_data_dir(candidates[i])) {
            snprintf(s_data_dir, sizeof(s_data_dir), "%s", candidates[i]);
            return s_data_dir;
        }
    }
    snprintf(s_data_dir, sizeof(s_data_dir), "data");
    return s_data_dir;
}

int platform_find_data_file(const char *name, char *out, size_t out_size)
{
    const char *dir = platform_data_dir();
    const char *slash = strchr(name, '/');

    if (slash != NULL) {
        char folder[256];
        char sub[1024];
        size_t length = (size_t)(slash - name);

        if (length >= sizeof(folder)) {
            return 0;
        }
        memcpy(folder, name, length);
        folder[length] = 0;
        if (!find_in_dir(dir, folder, sub, sizeof(sub))) {
            return 0;
        }
        return find_in_dir(sub, slash + 1, out, out_size);
    }
    return find_in_dir(dir, name, out, out_size);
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
