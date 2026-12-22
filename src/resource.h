/*
 * resource.h - the RES.xxx resource packs.
 *
 * A resource id is a 32 bit value:
 *   bit 31       set on most ids in the scene files; ignored
 *   bits 16..30  pack number (0..18)
 *   bits 0..15   entry index in the pack
 * as split by Resource_splitId (sntrm.exe 0x430CC0).
 *
 * Pack n lives in RES.<cd><nn>: the file for the current CD is tried first,
 * then CD 0 (RES.0nn). Only pack 4 differs per CD (RES.104, .204, .304).
 * Pack 2 is the chapter's music, Music/MUS.<chapter + 4>. The Enhanced
 * release has all music in RES.002, and every sound of its packs in its
 * Unity assets (clip.h): resource_get gives the sound itself.
 *
 * File layout (all little endian):
 *   u32 count
 *   u32 offset[count]      from the start of the file
 *   ... entries
 * An entry ends where the next one in the file starts, the last at the end
 * of the file; an offset of 0 is an empty entry (the music files), and
 * the speech packs point back to earlier data from entry 1004 on, so the
 * table is not in file order. (The original maps the file and takes
 * sizes from the data; its Resource_getSize subtracts table neighbours.)
 */

#ifndef SAN_RESOURCE_H
#define SAN_RESOURCE_H

#include "sanitarium.h"

#define RESOURCE_PACK_COUNT 19

typedef u32 resource_id;

#define RESOURCE_PACK(id) (((id) >> 16) & 0x7FFF)
#define RESOURCE_INDEX(id) ((id) & 0xFFFF)
/* Set in the ids the data stores; RESOURCE_PACK leaves it out. */
#define RESOURCE_HIGH_BIT 0x80000000u
#define RESOURCE_ID(pack, index) ((resource_id)(((u32)(pack) << 16) | (u32)(index)))

void resource_init(void);
void resource_shutdown(void);

/* The CD whose pack 4 is used, 1..3. Game_setCurrentCd (0x430C70). */
void resource_set_cd(int cd);

/* The music file pack 2 is read from: Music/MUS.<file> (chapter + 4).
 * Pointers into pack 2 are no longer valid after a change. */
void resource_set_music(int file);

/* Whether the pack file is there. */
int resource_pack_exists(int pack);

/* Number of entries in the pack, 0 if it cannot be opened. */
int resource_count(int pack);

/* The bytes of a resource, loaded on first use and kept until the pack is
 * released. Fatal when the id is out of range, like the original. Sets
 * *size when `size` is not NULL. Resource_getData (0x430C80) and
 * Resource_getSize (0x430CF0). */
const u8 *resource_get(resource_id id, u32 *size);

/* Like resource_get, but returns NULL instead of failing. */
const u8 *resource_try_get(resource_id id, u32 *size);

/* Frees every loaded entry of a pack, for scene changes. Pointers returned
 * for that pack are no longer valid. */
void resource_release_pack(int pack);

/* Frees a pack's loaded entries that `in_use` does not claim (it gets
 * RESOURCE_ID(pack, index)). */
void resource_release_unused(int pack, int (*in_use)(resource_id id));

#endif /* SAN_RESOURCE_H */
