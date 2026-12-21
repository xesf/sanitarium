/*
 * webm.h - a WebM (Matroska) reader, for the Enhanced release's movies
 * (StreamingAssets/vids/movNNN.webm). Not in the original.
 *
 * It reads the EBML header, the Segment's Info (TimecodeScale, Duration)
 * and Tracks (the first video track: its codec, size and frame duration),
 * then the Clusters in order: their Timecode, and the SimpleBlocks and
 * BlockGroups of that track, laced or not. The rest (SeekHead, Cues,
 * Tags, Void, ...) is skipped. Clusters and the Segment may be of
 * unknown size. Every size is checked against its parent and the file.
 * The file is read as it plays, one block at a time.
 */

#ifndef SAN_WEBM_H
#define SAN_WEBM_H

#include <stddef.h>
#include <stdint.h>

#include "sanitarium.h"

struct webm;

struct webm_info {
    char codec[32];             /* CodecID: "V_VP8", "V_VP9", ... */
    int width, height;          /* PixelWidth, PixelHeight */
    u64 frame_ns;               /* DefaultDuration, 0 when not given */
    double duration_ms;         /* Info's Duration, 0 when not given */
};

/* Opens a file and reads its header, up to the first Cluster. NULL when
 * it is not a Matroska file with a video track. */
struct webm *webm_open(const char *path);
void webm_close(struct webm *w);

const struct webm_info *webm_info(const struct webm *w);

/* The video track's next frame: its bytes (valid until the next call),
 * its time in nanoseconds and whether it is a key frame. Returns 0 at
 * the end of the file or on damaged data. */
int webm_next(struct webm *w, const u8 **data, size_t *size, int64_t *time_ns, int *key);

#endif /* SAN_WEBM_H */
