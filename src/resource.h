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
 *
 * File layout (all little endian):
 *   u32 count
 *   u32 offset[count]      from the start of the file
 *   ... entries
 * An entry ends where the next one starts; the last one ends at the end of
 * the file. (The original copies one offset more than `count` and refuses
 * the size of the last entry; here the file size closes it.)
 */

#ifndef SAN_RESOURCE_H
#define SAN_RESOURCE_H

#include "sanitarium.h"

#define RESOURCE_PACK_COUNT 19

typedef u32 resource_id;

#define RESOURCE_PACK(id) (((id) >> 16) & 0x7FFF)
#define RESOURCE_INDEX(id) ((id) & 0xFFFF)
#define RESOURCE_ID(pack, index) ((resource_id)(((u32)(pack) << 16) | (u32)(index)))

void resource_init(void);
void resource_shutdown(void);

/* The CD whose pack 4 is used, 1..3. Game_setCurrentCd (0x430C70). */
void resource_set_cd(int cd);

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

#endif /* SAN_RESOURCE_H */
