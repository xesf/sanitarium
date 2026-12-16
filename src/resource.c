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

#include "platform.h"
#include "resource.h"

struct pack {
    int tried;      /* an open was attempted */
    FILE *file;
    u32 count;
    u32 file_size;
    u32 *offsets;   /* count + 1: the last one is the file size */
    u8 **data;      /* loaded entries, NULL until used */
};

static struct pack s_packs[RESOURCE_PACK_COUNT];
static int s_cd = 1;

void resource_init(void)
{
    memset(s_packs, 0, sizeof(s_packs));
}

static void pack_close(struct pack *p)
{
    u32 i;

    if (p->data != NULL) {
        for (i = 0; i < p->count; i++) {
            free(p->data[i]);
        }
    }
    free(p->data);
    free(p->offsets);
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

/* sntrm.exe 0x4309C0 Resource_OpenFile: "RES.%01d%02d" with the current
 * CD, then with CD 0. */
static int pack_find(int pack, char *path, size_t path_size)
{
    char name[16];

    snprintf(name, sizeof(name), "RES.%01d%02d", s_cd, pack);
    if (platform_find_data_file(name, path, path_size)) {
        return 1;
    }
    snprintf(name, sizeof(name), "RES.%01d%02d", 0, pack);
    return platform_find_data_file(name, path, path_size);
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
    p->data = calloc(p->count, sizeof(u8 *));
    if (table == NULL || p->offsets == NULL || p->data == NULL) {
        san_fatal("Out of memory reading %s", path);
    }
    if (fread(table, 4, p->count, p->file) != p->count) {
        san_fatal("Unable to read the resource pack %s", path);
    }
    for (i = 0; i < p->count; i++) {
        p->offsets[i] = rd_u32(table + 4 * i);
        if (p->offsets[i] > p->file_size || (i > 0 && p->offsets[i] < p->offsets[i - 1])) {
            san_fatal("The resource pack %s is damaged (entry %u)", path, (unsigned)i);
        }
    }
    p->offsets[p->count] = p->file_size;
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

const u8 *resource_try_get(resource_id id, u32 *size)
{
    struct pack *p = pack_open((int)RESOURCE_PACK(id));
    u32 index = RESOURCE_INDEX(id);
    u32 length;

    if (p == NULL || index >= p->count) {
        return NULL;
    }
    length = p->offsets[index + 1] - p->offsets[index];
    if (p->data[index] == NULL) {
        /* One byte more, zeroed, so text entries are always terminated. */
        u8 *buffer = malloc((size_t)length + 1);

        if (buffer == NULL) {
            san_fatal("Out of memory loading resource %08X", (unsigned)id);
        }
        if (fseek(p->file, (long)p->offsets[index], SEEK_SET) != 0
            || (length > 0 && fread(buffer, length, 1, p->file) != 1)) {
            free(buffer);
            san_fatal("Unable to read resource %08X", (unsigned)id);
        }
        buffer[length] = 0;
        p->data[index] = buffer;
    }
    if (size != NULL) {
        *size = length;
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
    struct pack *p;
    u32 i;

    if (pack < 0 || pack >= RESOURCE_PACK_COUNT) {
        return;
    }
    p = &s_packs[pack];
    if (p->data == NULL) {
        return;
    }
    for (i = 0; i < p->count; i++) {
        free(p->data[i]);
        p->data[i] = NULL;
    }
}
