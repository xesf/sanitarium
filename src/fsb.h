/*
 * fsb.h - a reader of FMOD's sound banks (FSB5), as Unity stores each
 * audio clip: one bank with one sound, in a .resource file (unity.h). Not
 * in the original.
 *
 * Layout, little endian (checked against every bank of the Enhanced
 * release):
 *   0x00  "FSB5"
 *   0x04  u32 version (1), u32 sounds, u32 size of their headers,
 *         u32 size of the names, u32 size of the data, u32 codec
 *   0x3C  the sounds' headers: a u64 of fields (more follows, rate,
 *         channels, data offset, frames), then chunks: a u32 (more
 *         follows, size, type) and their bytes
 *   then the names, then the data.
 * Vorbis data is packets, each after its u16 size; the setup header is
 * not there, only its CRC-32 (the first u32 of the Vorbis chunk).
 */

#ifndef SAN_FSB_H
#define SAN_FSB_H

#include "sanitarium.h"

struct fsb;

enum fsb_codec {
    FSB_PCM16 = 2,
    FSB_VORBIS = 15
};

struct fsb_info {
    enum fsb_codec codec;
    int rate, channels;
    u32 frames;                 /* the sound's length */
    u32 setup_crc;              /* Vorbis: the setup header's CRC-32 */
};

/* Opens the bank at `offset` of a file. NULL, with a message in the log,
 * when it is not a bank with one sound of a codec above. */
struct fsb *fsb_open(const char *path, u32 offset, u32 size);
void fsb_close(struct fsb *f);

const struct fsb_info *fsb_info(const struct fsb *f);

/* The next Vorbis packet, or the next run of PCM bytes (whole frames).
 * Valid until the next call. Returns 0 at the end. */
int fsb_next(struct fsb *f, const u8 **data, size_t *size);

#endif /* SAN_FSB_H */
