/*
 * smacker.h - a Smacker 2 video decoder, for the movies in Vids/.
 *
 * The original links RAD's SMACKW32.DLL (SmackOpen, SmackDoFrame,
 * SmackNextFrame, SmackWait, SmackClose). This decoder is written from
 * the file format: a 104 byte header, the size and kind of each frame,
 * four Huffman trees, then the frames. Each frame may hold a palette
 * change, sound for up to 7 tracks, and the picture in 4 x 4 blocks.
 *
 * The game's movies are all "SMK2", 640 x 160 with interlaced lines
 * (shown 640 x 320), 15 frames a second, one track of 16 bit mono sound
 * at 22050 Hz, compressed.
 */

#ifndef SAN_SMACKER_H
#define SAN_SMACKER_H

#include "sanitarium.h"

struct smk;

/* Opens a file; NULL when it is not a Smacker 2 file. */
struct smk *smk_open(const char *path);
void smk_close(struct smk *s);

int smk_width(const struct smk *s);
int smk_height(const struct smk *s);     /* of the picture, before the
                                          * lines are doubled */
int smk_frame_count(const struct smk *s);
u32 smk_frame_us(const struct smk *s);  /* microseconds a frame */
int smk_interlaced(const struct smk *s); /* show each line, then black */
int smk_doubled(const struct smk *s);    /* show each line twice */

/* Track 0's sound: rate, channels (1, 2) and bits (8, 16); 0 rate when
 * there is none. */
void smk_audio_format(const struct smk *s, int *rate, int *channels, int *bits);

/* Decodes the next frame. Returns 0 at the end or on damaged data. */
int smk_next(struct smk *s);

/* The frame number decoded last, from 0. */
int smk_frame(const struct smk *s);

/* The picture (width * height bytes) and palette (256 x RGB, 0..255) of
 * the frame decoded last. */
const u8 *smk_pixels(const struct smk *s);
const u8 *smk_palette(const struct smk *s);

/* Whether the palette changed in the frame decoded last. */
int smk_palette_changed(const struct smk *s);

/* Track 0's sound in the frame decoded last, 16 bit samples (8 bit
 * sound is widened), channels interleaved. Returns the number of
 * samples, all channels counted. */
int smk_audio(const struct smk *s, const s16 **samples);

#endif /* SAN_SMACKER_H */
