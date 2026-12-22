/*
 * fsb.c - FMOD's sound banks with one sound (fsb.h). Not in the original.
 */

#include "fsb.h"
#include "platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The bank's header. */
enum {
    FSB_VERSION = 0x04,
    FSB_SOUNDS = 0x08,
    FSB_HEADERS_SIZE = 0x0C,
    FSB_NAMES_SIZE = 0x10,
    FSB_DATA_SIZE = 0x14,
    FSB_CODEC = 0x18,
    FSB_HEADER_SIZE = 0x3C      /* version 1's */
};

/* A chunk's type, in a sound's header. */
enum {
    CHUNK_CHANNELS = 1,
    CHUNK_RATE = 2,
    CHUNK_VORBIS = 11
};

#define SOUND_HEADERS_MAX 65536u    /* a long sound's Vorbis chunk has a seek table */
#define READ_SIZE 65536u            /* a packet's size is 16 bits */

struct fsb {
    FILE *file;
    struct fsb_info info;
    u32 left;                   /* data bytes not read yet */
    u8 buffer[READ_SIZE];
};

static int sound_header(struct fsb_info *info, const u8 *p, u32 size)
{
    /* The rate's 4 bit index. */
    static const int rates[16] = { 4000, 8000, 11000, 11025, 16000, 22050, 24000, 32000, 44100,
                                   48000, 96000, 0, 0, 0, 0, 0 };
    static const int channels[4] = { 1, 2, 6, 8 };
    u32 low, high, at = 8;
    int more, has_setup = 0;

    if (size < 8) {
        return 0;
    }
    low = rd_u32(p);
    high = rd_u32(p + 4);
    more = (int)(low & 1);
    info->rate = rates[(low >> 1) & 15];
    info->channels = channels[(low >> 5) & 3];
    info->frames = high >> 2;
    while (more) {
        u32 chunk, length;

        if (size - at < 4) {
            return 0;
        }
        chunk = rd_u32(p + at);
        at += 4;
        length = (chunk >> 1) & 0xFFFFFF;
        if (size - at < length) {
            return 0;
        }
        switch (chunk >> 25) {
        case CHUNK_CHANNELS:
            if (length >= 1) {
                info->channels = p[at];
            }
            break;
        case CHUNK_RATE:
            if (length >= 4) {
                info->rate = rd_s32(p + at);
            }
            break;
        case CHUNK_VORBIS:
            if (length >= 4) {
                info->setup_crc = rd_u32(p + at);
                has_setup = 1;
            }
            break;
        default:
            break;
        }
        at += length;
        more = (int)(chunk & 1);
    }
    return info->rate > 0 && info->channels > 0 && info->channels <= 8
           && (info->codec != FSB_VORBIS || has_setup);
}

static int read_headers(struct fsb *f, u32 offset, u32 size)
{
    u8 h[FSB_HEADER_SIZE], *headers;
    u32 headers_size, names_size;
    int ok;

    if (size < FSB_HEADER_SIZE || !platform_file_seek(f->file, offset)
        || fread(h, sizeof(h), 1, f->file) != 1 || memcmp(h, "FSB5", 4) != 0
        || rd_u32(h + FSB_VERSION) != 1 || rd_u32(h + FSB_SOUNDS) != 1) {
        return 0;
    }
    headers_size = rd_u32(h + FSB_HEADERS_SIZE);
    names_size = rd_u32(h + FSB_NAMES_SIZE);
    f->info.codec = (enum fsb_codec)rd_u32(h + FSB_CODEC);
    if ((f->info.codec != FSB_PCM16 && f->info.codec != FSB_VORBIS) || headers_size > SOUND_HEADERS_MAX
        || names_size > size || size - names_size < FSB_HEADER_SIZE + headers_size) {
        return 0;
    }
    headers = malloc((size_t)headers_size + 1);
    ok = headers != NULL && fread(headers, 1, headers_size, f->file) == headers_size
         && sound_header(&f->info, headers, headers_size)
         && platform_file_seek(f->file, (u64)offset + FSB_HEADER_SIZE + headers_size + names_size);
    free(headers);
    f->left = SAN_MIN(rd_u32(h + FSB_DATA_SIZE), size - FSB_HEADER_SIZE - headers_size - names_size);
    return ok;
}

struct fsb *fsb_open(const char *path, u32 offset, u32 size)
{
    struct fsb *f = calloc(1, sizeof(*f));

    if (f == NULL) {
        return NULL;
    }
    f->file = fopen(path, "rb");
    if (f->file == NULL || !read_headers(f, offset, size)) {
        san_log("fsb: no sound at %u of %s\n", (unsigned)offset, path);
        fsb_close(f);
        return NULL;
    }
    return f;
}

void fsb_close(struct fsb *f)
{
    if (f != NULL) {
        if (f->file != NULL) {
            fclose(f->file);
        }
        free(f);
    }
}

const struct fsb_info *fsb_info(const struct fsb *f)
{
    return &f->info;
}

int fsb_next(struct fsb *f, const u8 **data, size_t *size)
{
    u32 n;

    if (f->info.codec == FSB_VORBIS) {
        u8 length[2];

        if (f->left < 2 || fread(length, 2, 1, f->file) != 1) {
            f->left = 0;
            return 0;
        }
        f->left -= 2;
        n = rd_u16(length);
    } else {
        u32 frame = 2u * (u32)f->info.channels;

        n = SAN_MIN(f->left, READ_SIZE) / frame * frame;
    }
    /* A size of 0 is the padding after the last packet. */
    if (n == 0 || n > f->left || fread(f->buffer, 1, n, f->file) != n) {
        f->left = 0;
        return 0;
    }
    f->left -= n;
    *data = f->buffer;
    *size = n;
    return 1;
}
