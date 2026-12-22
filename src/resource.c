/*
 * resource.c - the RES.xxx resource packs (see resource.h).
 *
 * The original maps each pack into memory with CreateFileMappingA and hands
 * out pointers into the view (Resource_OpenFile, sntrm.exe 0x4309C0). The
 * speech pack alone is 300 MB, so here each entry is read on first use and
 * cached, which also works on hosts without memory mapped files.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "clip.h"
#include "platform.h"
#include "release.h"
#include "resource.h"
#include "sound.h"

struct pack {
    int tried;      /* an open was attempted */
    FILE *file;
    u32 count;
    u32 file_size;
    u32 *offsets;   /* where each entry starts */
    u32 *sizes;     /* and how long it is */
    u8 **data;      /* loaded entries, NULL until used */
    u32 *lengths;   /* their lengths: the sizes, but for Enhanced's sounds */
};

static struct pack s_packs[RESOURCE_PACK_COUNT];
static int s_cd = 1;

void resource_init(void)
{
    memset(s_packs, 0, sizeof(s_packs));
}

/* Frees the loaded entries. clip_wave_close frees any of them, and stops
 * decoding those of Enhanced's sounds that are not finished. */
static void pack_free_data(struct pack *p)
{
    u32 i;

    for (i = 0; p->data != NULL && i < p->count; i++) {
        if (p->data[i] != NULL) {
            clip_wave_close(p->data[i]);
            p->data[i] = NULL;
        }
    }
}

static void pack_close(struct pack *p)
{
    pack_free_data(p);
    free(p->data);
    free(p->lengths);
    free(p->offsets);
    free(p->sizes);
    if (p->file != NULL) {
        fclose(p->file);
    }
    memset(p, 0, sizeof(*p));
}

void resource_shutdown(void)
{
    int i;

    for (i = 0; i < RESOURCE_PACK_COUNT; i++) {
        pack_close(&s_packs[i]);
    }
    clip_shutdown();
}

void resource_set_cd(int cd)
{
    if (cd == s_cd) {
        return;
    }
    s_cd = cd;
    /* Only pack 4 depends on the CD; reopen it on next use. */
    pack_close(&s_packs[4]);
}

static int compare_u32(const void *a, const void *b)
{
    u32 x, y;

    memcpy(&x, a, 4);
    memcpy(&y, b, 4);
    return x < y ? -1 : x > y;
}

/* sntrm.exe 0x4110C0 Sound_copyMusicResourceCache: the original copies
 * Music/MUS.<chapter + 4> to RES.002 in its own folder on each chapter;
 * here pack 2 is read from the music file itself. */
static int s_music = 0;

void resource_set_music(int file)
{
    if (file == s_music) {
        return;
    }
    s_music = file;
    pack_close(&s_packs[2]);
}

/* sntrm.exe 0x4309C0 Resource_OpenFile: "RES.%01d%02d" with the current
 * CD, then with CD 0, where the release keeps them (release.h). An
 * empty file is not there: our Legacy copy has an empty RES.304. */
static int pack_find(int pack, char *path, size_t path_size)
{
    char name[16];

    if (pack == 2 && (release_get()->quirks & RELEASE_QUIRK_NO_MUSIC)
        && release_get()->kind == RELEASE_ENHANCED) {
        /* Its 28 entries are every chapter's music, empty sounds as in
         * the other packs (enhanced_sound). */
        return release_find(RELEASE_FILES_RES, "RES.002", path, path_size);
    }
    if (pack == 2) {
        snprintf(name, sizeof(name), "MUS.%03d", s_music);
        return s_music > 0 && release_find(RELEASE_FILES_MUSIC, name, path, path_size);
    }
    snprintf(name, sizeof(name), "RES.%01d%02d", s_cd, pack);
    if (release_find(RELEASE_FILES_RES, name, path, path_size)) {
        return 1;
    }
    snprintf(name, sizeof(name), "RES.%01d%02d", 0, pack);
    return release_find(RELEASE_FILES_RES, name, path, path_size);
}

static struct pack *pack_open(int pack)
{
    struct pack *p;
    char path[1024];
    u8 header[4];
    u8 *table;
    long size;
    u32 i;

    if (pack < 0 || pack >= RESOURCE_PACK_COUNT) {
        return NULL;
    }
    p = &s_packs[pack];
    if (p->file != NULL) {
        return p;
    }
    if (p->tried) {
        return NULL;
    }
    p->tried = 1;

    if (!pack_find(pack, path, sizeof(path))) {
        san_log("resource: no file for pack %d\n", pack);
        return NULL;
    }
    p->file = fopen(path, "rb");
    if (p->file == NULL) {
        san_log("resource: cannot open %s\n", path);
        return NULL;
    }

    fseek(p->file, 0, SEEK_END);
    size = ftell(p->file);
    fseek(p->file, 0, SEEK_SET);

    if (size < 4 || fread(header, 4, 1, p->file) != 1) {
        san_fatal("Unable to read the resource pack %s", path);
    }
    p->file_size = (u32)size;
    p->count = rd_u32(header);
    if (p->count == 0 || 4 + 4 * (long)p->count > size) {
        san_fatal("The resource pack %s is damaged", path);
    }

    table = malloc(4 * (size_t)p->count);
    p->offsets = malloc(4 * ((size_t)p->count + 1));
    p->sizes = malloc(4 * ((size_t)p->count + 1));
    p->data = calloc(p->count, sizeof(u8 *));
    p->lengths = calloc(p->count, sizeof(u32));
    if (p->lengths == NULL || table == NULL || p->offsets == NULL || p->sizes == NULL || p->data == NULL) {
        san_fatal("Out of memory reading %s", path);
    }
    if (fread(table, 4, p->count, p->file) != p->count) {
        san_fatal("Unable to read the resource pack %s", path);
    }
    /* An entry ends where the next one in the file starts. Two layouts
     * need that rule, not "the next entry in the table":
     * - An offset of 0 is an entry that is not there: the music files
     *   hold one or a few of 28 entries (MUS.010 only entry 16). It is
     *   empty.
     * - The speech packs (RES.104 / 204 / 304) go back 13 times to data
     *   stored earlier, from entry 1004 on.
     * The original maps the file and reads sounds by their RIFF sizes. */
    for (i = 0; i < p->count; i++) {
        p->offsets[i] = rd_u32(table + 4 * i);
        if (p->offsets[i] > p->file_size) {
            san_fatal("The resource pack %s is damaged (entry %u)", path, (unsigned)i);
        }
        memcpy(table + 4 * i, &p->offsets[i], 4);
    }
    qsort(table, p->count, 4, compare_u32);
    for (i = 0; i < p->count; i++) {
        u32 at = p->offsets[i], lo = 0, hi = p->count, end;

        /* The first offset in the sorted table above this one. */
        while (lo < hi) {
            u32 mid = (lo + hi) / 2, v;

            memcpy(&v, table + 4 * mid, 4);
            if (v <= at) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        if (lo < p->count) {
            memcpy(&end, table + 4 * lo, 4);
        } else {
            end = p->file_size;
        }
        p->sizes[i] = at == 0 ? 0 : end - at;
    }
    free(table);

    san_log("resource: %s, %u entries\n", path, (unsigned)p->count);
    return p;
}

int resource_pack_exists(int pack)
{
    return pack_open(pack) != NULL;
}

int resource_count(int pack)
{
    struct pack *p = pack_open(pack);

    return p != NULL ? (int)p->count : 0;
}

/* Not in the original: the Enhanced release keeps every sound's place in
 * its packs, with an empty RIFF file, and the sound itself in its Unity
 * assets (clip.h). The sound, as the RIFF file it was; NULL for another
 * resource, or without the assets. */
#define EMPTY_SOUND_SIZE 44u

static u8 *enhanced_sound(int pack, u32 index, const u8 *data, u32 *length)
{
    if (*length != EMPTY_SOUND_SIZE || memcmp(data, "RIFF", 4) != 0
        || release_get()->kind != RELEASE_ENHANCED) {
        return NULL;
    }
    return clip_wave_open(pack, index, length);
}

const u8 *resource_try_get(resource_id id, u32 *size)
{
    struct pack *p = pack_open((int)RESOURCE_PACK(id));
    u32 index = RESOURCE_INDEX(id);

    if (p == NULL || index >= p->count) {
        return NULL;
    }
    if (p->data[index] == NULL) {
        u32 length = p->sizes[index];
        /* One byte more, zeroed, so text entries are always terminated. */
        u8 *buffer = malloc((size_t)length + 1), *sound;

        if (buffer == NULL) {
            sound_release_unused();     /* make room, and try once more */
            buffer = malloc((size_t)length + 1);
        }
        if (buffer == NULL) {
            san_fatal("Out of memory loading resource %08X", (unsigned)id);
        }
        if (fseek(p->file, (long)p->offsets[index], SEEK_SET) != 0
            || (length > 0 && fread(buffer, length, 1, p->file) != 1)) {
            free(buffer);
            san_fatal("Unable to read resource %08X", (unsigned)id);
        }
        buffer[length] = 0;
        sound = enhanced_sound((int)RESOURCE_PACK(id), index, buffer, &length);
        if (sound != NULL) {
            free(buffer);
            buffer = sound;
        }
        p->data[index] = buffer;
        p->lengths[index] = length;
    }
    if (size != NULL) {
        *size = p->lengths[index];
    }
    return p->data[index];
}

/* sntrm.exe 0x430C80 Resource_getData */
const u8 *resource_get(resource_id id, u32 *size)
{
    const u8 *data = resource_try_get(id, size);

    if (data == NULL) {
        san_fatal("Unable to get resource %08X", (unsigned)id);
    }
    return data;
}

void resource_release_pack(int pack)
{
    if (pack >= 0 && pack < RESOURCE_PACK_COUNT) {
        pack_free_data(&s_packs[pack]);
    }
}

void resource_release_unused(int pack, int (*in_use)(resource_id id))
{
    struct pack *p;
    u32 i;

    if (pack < 0 || pack >= RESOURCE_PACK_COUNT) {
        return;
    }
    p = &s_packs[pack];
    for (i = 0; p->data != NULL && i < p->count; i++) {
        if (p->data[i] != NULL && !in_use(RESOURCE_ID(pack, i))) {
            clip_wave_close(p->data[i]);
            p->data[i] = NULL;
        }
    }
}
