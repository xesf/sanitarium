/*
 * backend.h - what the shared platform code (files.c) needs from each host
 * backend. The engine itself only sees platform.h.
 */

#ifndef SAN_BACKEND_H
#define SAN_BACKEND_H

#include <stddef.h>

/* Folders to look for the game data in, after SANITARIUM_DATA_DIR, in
 * order. Writes up to `max` paths of `size` bytes each; returns how many.
 * (The program's folder, the app bundle's resources, ...) */
int backend_data_dir_candidates(char paths[][1024], int max);

/* The folder under which saves and settings go, without the game's own
 * folder name: ~/Library/Application Support on macOS. */
void backend_user_data_dir(char *out, size_t size);

/* `name` (one part of a path) in `dir`, ignoring case: the full path, with
 * the name's case as on disk, to `out`. Returns 1 when there. In posix.c
 * and windows_files.c, as is the next. */
int backend_find_in_dir(const char *dir, const char *name, char *out, size_t size);

/* Makes a folder; 1 when it is there afterwards. */
int backend_make_dir(const char *path);

#endif /* SAN_BACKEND_H */
