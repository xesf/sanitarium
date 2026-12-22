/*
 * files.c - the data folder, case insensitive paths and the save folder,
 * the same on every host. The system's calls are in posix.c and
 * windows_files.c (backend.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "platforms/backend.h"

static char s_save_dir[1024];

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
        if (!backend_find_in_dir(at, part, out, out_size)) {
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
    if (!backend_make_dir(s_save_dir)) {
        san_log("cannot create %s\n", s_save_dir);
    }
    return s_save_dir;
}
