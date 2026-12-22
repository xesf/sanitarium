/*
 * unity.h - the Enhanced release's sounds in its Unity assets. Not in the
 * original.
 *
 * The release keeps the packs' numbering: its res.* files have an empty
 * sound in each sound's place, and its own tables say which audio clip
 * is entry `index` of pack `pack`. This reads the tables and the clips'
 * records, not the audio, which fsb.h reads from where they point.
 *
 * Files (Sanitarium_Data/): sharedassets<n>.assets are Unity's serialized
 * files (format 22, big endian header, little endian data, no type
 * descriptions), each with its audio in sharedassets<n>.resource. The
 * tables are script objects, found by name:
 *   audioData_<LANG>  i32 packs, then for each: i32 pack, i32 n, and n of
 *                     { i32 index, pointer to the clip }
 *   movieData_<LANG>  i32 n, n pointers to the videos, i32 n, n pointers
 *                     to their sounds, by the movie's number
 * A pointer is { i32 file, i64 object }: file 0 is the file it is in, n
 * the nth of the files that one refers to.
 */

#ifndef SAN_UNITY_H
#define SAN_UNITY_H

#include "sanitarium.h"

/* Where a clip's audio is: an FSB5 bank (fsb.h). */
struct unity_clip {
    const char *file;       /* the full path */
    u32 offset, size;
};

/* Reads the tables of `language` ("en", "de", "fr") and of English, for
 * the entries that the language has none for, from the assets' folder.
 * Returns 0 when there is no English table there. */
int unity_open(const char *dir, const char *language);
void unity_close(void);

/* The clip for a pack's entry, or for a movie. Returns 0 for none. */
int unity_sound(int pack, u32 index, struct unity_clip *clip);
int unity_movie_sound(int number, struct unity_clip *clip);

#endif /* SAN_UNITY_H */
