/*
 * vorbis.h - a Vorbis I audio decoder, for the Enhanced release's sounds
 * (clip.h). Not in the original.
 *
 * Written from the format's public description, the Vorbis I
 * specification: the setup header, codebooks (scalar and vector, lookup
 * types 1 and 2), floor 1, residues 0, 1 and 2, mappings with channel
 * coupling, the inverse MDCT, and the windows with their overlap.
 *
 * Only the packets are read, not a container: the caller has them. The
 * identification header's fields (channels, block sizes) are arguments,
 * because the banks that hold these sounds (fsb.h) leave that header
 * out. Floor type 0, which no encoder in use writes, is refused.
 */

#ifndef SAN_VORBIS_H
#define SAN_VORBIS_H

#include "sanitarium.h"

/* A setup header, read once and shared by every stream that uses it. */
struct vorbis_setup;

/* Reads a setup header packet (it starts with "\5vorbis"; bytes after
 * its end are ignored). The block sizes are powers of 2 from 64 to 8192,
 * the short one first. NULL when it is damaged or uses floor 0. */
struct vorbis_setup *vorbis_setup_open(const u8 *data, size_t size, int channels, int short_block,
                                       int long_block);
void vorbis_setup_close(struct vorbis_setup *s);

/* One stream. The setup must outlive it. */
struct vorbis;
struct vorbis *vorbis_open(const struct vorbis_setup *setup);
void vorbis_close(struct vorbis *v);

/* Decodes the next audio packet. Returns how many frames came out (0 for
 * a stream's first packet, which has nothing to overlap with) and where:
 * 16 bit samples, interleaved, valid until the next call. A packet that
 * cannot be read gives -1, and the stream goes on with the next. */
int vorbis_packet(struct vorbis *v, const u8 *data, size_t size, const s16 **samples);

#endif /* SAN_VORBIS_H */
