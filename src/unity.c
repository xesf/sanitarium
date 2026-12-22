/*
 * unity.c - the Enhanced release's sound tables, from Unity's serialized
 * files (unity.h). Not in the original.
 *
 * A file is read whole into memory, its tables' entries are followed to
 * the audio clips' records (their .resource file, offset and size), and
 * the memory is freed again: only that index is kept.
 */

#include "unity.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"

#define PATH_MAX_LENGTH 1024
#define FILES_MAX 8                 /* sharedassets0 .. 7 are looked in */
#define RESOURCES_MAX 8             /* different .resource files */
#define NAME_MAX_LENGTH 64
#define PACKS_MAX 32
#define ENTRIES_MAX 65536u          /* a pack's: its index is 16 bits */
#define MOVIES_MAX 256u

#define FORMAT_UNITY_6000 22        /* the only format read */

/* Unity's class numbers. */
enum {
    CLASS_AUDIO_CLIP = 83,
    CLASS_MONO_BEHAVIOUR = 114
};

/* The header, big endian. */
enum {
    HEADER_FORMAT = 0x08,
    HEADER_BIG_ENDIAN = 0x10,
    HEADER_DATA_OFFSET = 0x20,      /* u64 */
    HEADER_SIZE = 0x30
};

/* Fields that are passed over. */
enum {
    HASH_SIZE = 16,
    GUID_SIZE = 16,
    BEHAVIOUR_HEADER = 28,          /* a script object's, before its name */
    POINTER_SIZE = 12
};

struct object {
    u64 id;
    u32 offset, size;               /* in the file */
    int class_id;
};

struct assets {
    char name[NAME_MAX_LENGTH];
    u8 *data;
    u32 size;
    struct object *objects;
    u32 object_count;
    char (*externals)[NAME_MAX_LENGTH];     /* the files referred to, without folders */
    u32 external_count;
};

/* A clip in the index: which resource file (from 1; 0 is no clip). */
struct entry {
    u8 resource;
    u32 offset, size;
};

struct table {
    struct entry *entries;
    u32 count;
};

static struct {
    char dir[PATH_MAX_LENGTH];
    char resources[RESOURCES_MAX][PATH_MAX_LENGTH];
    char resource_names[RESOURCES_MAX][NAME_MAX_LENGTH];
    int resource_count;
    struct table packs[PACKS_MAX];
    struct table movies;
} s;

/* Only while unity_open runs. */
static struct assets s_files[FILES_MAX];

/* ------------------------------------------------------------------ */
/* Reading with bounds: past the end gives zeros and sets `bad`.       */

struct reader {
    const u8 *p;
    u32 size, at;
    int bad;
};

static const u8 *take(struct reader *r, u32 n)
{
    const u8 *p = r->p + r->at;

    if (r->bad || r->size - r->at < n) {
        r->bad = 1;
        return NULL;
    }
    r->at += n;
    return p;
}

static u32 get_u8(struct reader *r)
{
    const u8 *p = take(r, 1);

    return p != NULL ? p[0] : 0;
}

static u32 get_u16(struct reader *r)
{
    const u8 *p = take(r, 2);

    return p != NULL ? rd_u16(p) : 0;
}

static u32 get_u32(struct reader *r)
{
    const u8 *p = take(r, 4);

    return p != NULL ? rd_u32(p) : 0;
}

static u64 get_u64(struct reader *r)
{
    u64 low = get_u32(r);

    return low | (u64)get_u32(r) << 32;
}

static void align4(struct reader *r)
{
    take(r, (4 - (r->at & 3)) & 3);
}

/* A string with its length before it, cut to fit. */
static void get_string(struct reader *r, char *out, size_t size)
{
    u32 n = get_u32(r);
    const u8 *p = take(r, n);
    size_t keep = SAN_MIN((size_t)n, size - 1);

    if (p == NULL) {
        keep = 0;
    } else {
        memcpy(out, p, keep);
    }
    out[keep] = 0;
    align4(r);
}

/* A string that ends with a zero, the part after its last slash. */
static void get_file_name(struct reader *r, char *out, size_t size)
{
    size_t n = 0;
    u32 c;

    while ((c = get_u8(r)) != 0) {
        if (c == '/') {
            n = 0;
        } else if (n < size - 1) {
            out[n++] = (char)c;
        }
    }
    out[n] = 0;
}

static u32 be_u32(const u8 *p)
{
    return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
}

/* ------------------------------------------------------------------ */
/* A serialized file                                                   */

static void assets_free(struct assets *a)
{
    free(a->data);
    free(a->objects);
    free(a->externals);
    memset(a, 0, sizeof(*a));
}

static int compare_objects(const void *a, const void *b)
{
    u64 x = ((const struct object *)a)->id, y = ((const struct object *)b)->id;

    return x < y ? -1 : x > y;
}

static int load_file(struct assets *a, const char *path)
{
    FILE *f = fopen(path, "rb");
    long n = 0;
    int ok = 0;

    if (f == NULL) {
        return 0;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > HEADER_SIZE && n < 0x40000000L
        && fseek(f, 0, SEEK_SET) == 0) {
        a->data = malloc((size_t)n);
        a->size = (u32)n;
        ok = a->data != NULL && fread(a->data, 1, (size_t)n, f) == (size_t)n;
    }
    fclose(f);
    return ok;
}

/* The metadata: the types, the objects, the scripts and the files that
 * this one refers to. */
static int parse(struct assets *a)
{
    struct reader r = { 0 };
    char name[NAME_MAX_LENGTH];
    s32 *classes;
    u64 data_offset;
    u32 types, i, k;

    if (be_u32(a->data + HEADER_FORMAT) != FORMAT_UNITY_6000 || a->data[HEADER_BIG_ENDIAN] != 0
        || be_u32(a->data + HEADER_DATA_OFFSET) != 0) {
        return 0;
    }
    data_offset = be_u32(a->data + HEADER_DATA_OFFSET + 4);
    r.p = a->data;
    r.size = a->size;
    r.at = HEADER_SIZE;
    get_file_name(&r, name, sizeof(name));      /* Unity's version */
    get_u32(&r);                                /* the platform */
    if (get_u8(&r) != 0) {
        return 0;       /* with type descriptions: the release has none */
    }
    types = get_u32(&r);
    if (types > r.size - r.at) {
        return 0;
    }
    classes = malloc(((size_t)types + 1) * sizeof(*classes));
    if (classes == NULL) {
        return 0;
    }
    for (i = 0; i < types; i++) {
        classes[i] = (s32)get_u32(&r);
        get_u8(&r);                             /* stripped */
        get_u16(&r);                            /* the script's index */
        if (classes[i] == CLASS_MONO_BEHAVIOUR) {
            take(&r, HASH_SIZE);
        }
        take(&r, HASH_SIZE);
    }
    a->object_count = get_u32(&r);
    if (!r.bad && a->object_count <= r.size - r.at) {
        a->objects = calloc((size_t)a->object_count + 1, sizeof(*a->objects));
    }
    if (a->objects == NULL) {
        free(classes);
        return 0;
    }
    for (i = 0; i < a->object_count; i++) {
        struct object *o = &a->objects[i];
        u64 offset;
        u32 type;

        align4(&r);
        o->id = get_u64(&r);
        offset = get_u64(&r) + data_offset;
        o->size = get_u32(&r);
        type = get_u32(&r);
        if (r.bad || type >= types || offset > a->size || o->size > a->size - offset) {
            free(classes);
            return 0;
        }
        o->offset = (u32)offset;
        o->class_id = classes[type];
    }
    free(classes);
    qsort(a->objects, a->object_count, sizeof(*a->objects), compare_objects);

    k = get_u32(&r);                            /* the scripts */
    for (i = 0; i < k && !r.bad; i++) {
        get_u32(&r);
        align4(&r);
        get_u64(&r);
    }
    a->external_count = get_u32(&r);
    if (r.bad || a->external_count > r.size - r.at) {
        return 0;
    }
    a->externals = calloc((size_t)a->external_count + 1, sizeof(*a->externals));
    if (a->externals == NULL) {
        return 0;
    }
    for (i = 0; i < a->external_count; i++) {
        get_file_name(&r, name, sizeof(name));
        take(&r, GUID_SIZE);
        get_u32(&r);                            /* its kind */
        get_file_name(&r, a->externals[i], sizeof(a->externals[i]));
    }
    return !r.bad;
}

/* The file of a name, read on its first use; NULL when it is not there
 * or cannot be read. */
static struct assets *assets_get(const char *name)
{
    char path[PATH_MAX_LENGTH];
    int i;

    for (i = 0; i < FILES_MAX && s_files[i].name[0] != 0; i++) {
        if (strcmp(s_files[i].name, name) == 0) {
            return s_files[i].object_count > 0 ? &s_files[i] : NULL;
        }
    }
    if (i == FILES_MAX) {
        return NULL;
    }
    snprintf(s_files[i].name, sizeof(s_files[i].name), "%s", name);
    if (!platform_find_file(s.dir, name, path, sizeof(path))) {
        return NULL;
    }
    if (!load_file(&s_files[i], path) || !parse(&s_files[i])) {
        san_log("unity: cannot read %s\n", path);
        assets_free(&s_files[i]);
        snprintf(s_files[i].name, sizeof(s_files[i].name), "%s", name);
        return NULL;
    }
    return &s_files[i];
}

static const struct object *find_object(const struct assets *a, u64 id)
{
    u32 lo = 0, hi = a->object_count;

    while (lo < hi) {
        u32 mid = (lo + hi) / 2;

        if (a->objects[mid].id < id) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo < a->object_count && a->objects[lo].id == id ? &a->objects[lo] : NULL;
}

static struct reader object_reader(const struct assets *a, const struct object *o)
{
    struct reader r = { 0 };

    r.p = a->data + o->offset;
    r.size = o->size;
    return r;
}

/* ------------------------------------------------------------------ */
/* The index                                                           */

/* The number (from 1) of a .resource file; 0 when it is not there. */
static int resource_number(const char *name)
{
    char path[PATH_MAX_LENGTH];
    int i;

    for (i = 0; i < s.resource_count; i++) {
        if (strcmp(s.resource_names[i], name) == 0) {
            return i + 1;
        }
    }
    if (i == RESOURCES_MAX || !platform_find_file(s.dir, name, path, sizeof(path))) {
        return 0;
    }
    snprintf(s.resource_names[i], sizeof(s.resource_names[i]), "%s", name);
    snprintf(s.resources[i], sizeof(s.resources[i]), "%s", path);
    s.resource_count++;
    return i + 1;
}

/* An AudioClip's record: where its audio is. */
static int read_clip(const struct assets *a, const struct object *o, struct entry *e)
{
    struct reader r = object_reader(a, o);
    char text[NAME_MAX_LENGTH];
    u64 offset, size;
    int number;

    if (o->class_id != CLASS_AUDIO_CLIP) {
        return 0;
    }
    get_string(&r, text, sizeof(text));     /* its name: the index in hex, or movNNN */
    take(&r, 5 * 4);                        /* load type, channels, rate, bits, length */
    get_u8(&r);                             /* a tracker module */
    align4(&r);
    get_u32(&r);                            /* the bank's sound */
    take(&r, 3);                            /* preload, in the background, 3D */
    align4(&r);
    get_string(&r, text, sizeof(text));     /* m_Resource: the file, offset, size */
    offset = get_u64(&r);
    size = get_u64(&r);
    if (r.bad || size == 0 || offset > 0x7FFFFFFFu || size > 0x7FFFFFFFu - offset) {
        return 0;
    }
    number = resource_number(text);
    if (number == 0) {
        return 0;
    }
    e->resource = (u8)number;
    e->offset = (u32)offset;
    e->size = (u32)size;
    return 1;
}

/* A table's pointer, followed to its clip. */
static int follow(const struct assets *a, struct reader *r, struct entry *e)
{
    u32 file = get_u32(r);
    u64 id = get_u64(r);
    const struct object *o;

    if (r->bad || id == 0 || file > a->external_count) {
        return 0;
    }
    if (file != 0) {
        a = assets_get(a->externals[file - 1]);
        if (a == NULL) {
            return 0;
        }
    }
    o = find_object(a, id);
    return o != NULL && read_clip(a, o, e);
}

static int put(struct table *t, u32 index, const struct entry *e, u32 max)
{
    if (index >= max) {
        return 0;
    }
    if (index >= t->count) {
        u32 count = SAN_MIN((index + 64) & ~63u, max);
        struct entry *entries = realloc(t->entries, count * sizeof(*entries));

        if (entries == NULL) {
            return 0;
        }
        memset(entries + t->count, 0, (count - t->count) * sizeof(*entries));
        t->entries = entries;
        t->count = count;
    }
    t->entries[index] = *e;
    return 1;
}

/* The script object of a name, in the files that may hold it, in order:
 * its data after the name. */
static const struct assets *find_table(const char *name, struct reader *r)
{
    int n;
    u32 i;

    for (n = 0; n < FILES_MAX; n++) {
        char file[NAME_MAX_LENGTH], text[NAME_MAX_LENGTH];
        const struct assets *a;

        snprintf(file, sizeof(file), "sharedassets%d.assets", n);
        a = assets_get(file);
        for (i = 0; a != NULL && i < a->object_count; i++) {
            if (a->objects[i].class_id != CLASS_MONO_BEHAVIOUR) {
                continue;
            }
            *r = object_reader(a, &a->objects[i]);
            take(r, BEHAVIOUR_HEADER);
            get_string(r, text, sizeof(text));
            if (!r->bad && strcmp(text, name) == 0) {
                return a;
            }
        }
    }
    return NULL;
}

static int read_sounds(const char *name)
{
    struct reader r;
    const struct assets *a = find_table(name, &r);
    u32 packs, i, k, found = 0, missing = 0;

    if (a == NULL) {
        return 0;
    }
    packs = get_u32(&r);
    for (i = 0; i < packs && !r.bad; i++) {
        u32 pack = get_u32(&r), count = get_u32(&r);

        for (k = 0; k < count && !r.bad; k++) {
            u32 index = get_u32(&r);
            struct entry e;

            if (follow(a, &r, &e) && pack < PACKS_MAX && put(&s.packs[pack], index, &e, ENTRIES_MAX)) {
                found++;
            } else {
                missing++;
            }
        }
    }
    san_log("unity: %s, %u sounds, %u not found\n", name, (unsigned)found, (unsigned)missing);
    return found > 0;
}

static int read_movies(const char *name)
{
    struct reader r;
    const struct assets *a = find_table(name, &r);
    u32 count, i, found = 0;

    if (a == NULL) {
        return 0;
    }
    count = get_u32(&r);
    if (count > MOVIES_MAX) {
        return 0;
    }
    take(&r, count * POINTER_SIZE);     /* the videos: read as files (webm.h) */
    count = get_u32(&r);
    for (i = 0; i < count && !r.bad; i++) {
        struct entry e;

        if (follow(a, &r, &e)) {
            found += (u32)put(&s.movies, i, &e, MOVIES_MAX);
        }
    }
    san_log("unity: %s, %u movies' sounds\n", name, (unsigned)found);
    return found > 0;
}

/* "audioData_" and "EN". */
static void table_name(const char *kind, const char *language, char *out, size_t size)
{
    size_t i;

    snprintf(out, size, "%s_%s", kind, language);
    for (i = strlen(kind); out[i] != 0; i++) {
        out[i] = (char)toupper((unsigned char)out[i]);
    }
}

int unity_open(const char *dir, const char *language)
{
    static const char *const english = "en";
    char name[NAME_MAX_LENGTH];
    int ok, i;

    unity_close();
    snprintf(s.dir, sizeof(s.dir), "%s", dir);
    table_name("audioData", english, name, sizeof(name));
    ok = read_sounds(name);
    if (ok) {
        table_name("movieData", english, name, sizeof(name));
        read_movies(name);
        if (strcmp(language, english) != 0) {
            /* Over the English entries. */
            table_name("audioData", language, name, sizeof(name));
            read_sounds(name);
            table_name("movieData", language, name, sizeof(name));
            read_movies(name);
        }
    }
    for (i = 0; i < FILES_MAX; i++) {
        assets_free(&s_files[i]);
    }
    return ok;
}

void unity_close(void)
{
    int i;

    for (i = 0; i < PACKS_MAX; i++) {
        free(s.packs[i].entries);
    }
    free(s.movies.entries);
    memset(&s, 0, sizeof(s));
}

static int get(const struct table *t, u32 index, struct unity_clip *clip)
{
    const struct entry *e;

    if (index >= t->count || t->entries[index].resource == 0) {
        return 0;
    }
    e = &t->entries[index];
    clip->file = s.resources[e->resource - 1];
    clip->offset = e->offset;
    clip->size = e->size;
    return 1;
}

int unity_sound(int pack, u32 index, struct unity_clip *clip)
{
    return pack >= 0 && pack < PACKS_MAX && get(&s.packs[pack], index, clip);
}

int unity_movie_sound(int number, struct unity_clip *clip)
{
    return number >= 0 && get(&s.movies, (u32)number, clip);
}
