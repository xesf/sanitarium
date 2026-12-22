/*
 * clip.h - the Enhanced release's sounds, for the packs and the movies.
 * Not in the original.
 *
 * It joins the parts: unity.h says where a sound is, fsb.h reads its
 * bank, vorbis.h decodes it. The banks leave Vorbis's setup headers out
 * and name them by their CRC-32; the release's own UnityPlayer.dll holds
 * them, and they are read from there.
 *
 * Without those files (a copy of the data folder alone) there is no
 * sound; it is said once.
 */

#ifndef SAN_CLIP_H
#define SAN_CLIP_H

#include "sanitarium.h"

/* A pack entry's sound as a RIFF WAVE file in memory (16 bit PCM), of its
 * whole length. Its first seconds are decoded, and clip_update decodes
 * the rest while it plays, so that a long music does not stop the game.
 * NULL when the release has no clip for it. */
u8 *clip_wave_open(int pack, u32 index, u32 *size);
void clip_wave_close(u8 *wave);

/* Decodes the next part of the waves that are not finished. Called once
 * a frame, by every loop that runs while sounds play. */
void clip_update(void);

/* A movie's sound, read in order. NULL when there is none. */
struct clip;
struct clip *clip_movie_open(int number);
void clip_close(struct clip *c);
int clip_rate(const struct clip *c);
int clip_channels(const struct clip *c);
/* Up to `frames` frames of interleaved samples; fewer at the end. */
int clip_read(struct clip *c, s16 *samples, int frames);

void clip_shutdown(void);

#endif /* SAN_CLIP_H */
