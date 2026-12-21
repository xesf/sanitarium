/*
 * movie.h - Movie_: the movies, with their captions. Smacker (CD, GOG)
 * and the Enhanced release's WebM (VP8, silent) play; Legacy's Ogg
 * Theora movies are skipped until their decoder exists (movie_open in
 * movie.c).
 */

#ifndef SAN_MOVIE_H
#define SAN_MOVIE_H

#include "resource.h"

/* "Movie Subtitles" (cfgShowMovieSubtitles, 0x45A3C0). */
extern int g_movie_subtitles;

/* How movies are shown. Their picture is 2:1 (640 x 320 on screen,
 * 640 x 160 in the file with every other line black).
 *   MOVIE_VIEW_ORIGINAL  640 x 320 with the black lines, as in 1998
 *   MOVIE_VIEW_LINES     640 x 320, each line shown twice
 *   MOVIE_VIEW_FIT       (the default) as large as the view allows
 *                        without cropping,
 *                        keeping rows 400 .. 480 for the captions:
 *                        768 x 384 in 16:10, 800 x 400 in 16:9
 *   MOVIE_VIEW_FILL      the full height (960 x 480), the sides cropped;
 *                        the captions over the picture
 * Pixels are repeated (8 bit colour), never blended. WebM's picture is
 * 640 x 320 itself: shown whole in every view, without black lines. */
enum movie_view {
    MOVIE_VIEW_ORIGINAL,
    MOVIE_VIEW_LINES,
    MOVIE_VIEW_FIT,
    MOVIE_VIEW_FILL
};

extern enum movie_view g_movie_view;

/* The in-game bars at their full size (rows above and below the 640 x
 * 320 movie, in the original's 480). */
#define MOVIE_BARS 82

/* Not in the original: in the fit view, the in-game bars (`bars` rows
 * of MOVIE_BARS) scaled to the edges of the fitted movie, so the scene's
 * bars meet the movie's picture. Other views: `bars` both. */
void movie_bars(int bars, int *top, int *bottom);

/* "original", "lines", "fit", "fill"; -1 for another name. */
int movie_view_from_name(const char *name);

/* "Cinematic Volume" (cfgMovieVolume), -500 by default. */
extern int g_movie_volume;

/* sntrm.exe 0x410990 Movie_play: plays movie <number> to its end,
 * or until the player skips it. A movie that is not there, or of a
 * format without a decoder yet, is skipped. Returns 0 when the window
 * was closed. */
int movie_play(int number);

/* A frame of the movie at `ms` into it, drawn on the screen with its
 * caption, for --shot. Returns 0 when there is no such movie. */
int movie_shot(int number, int ms);

/* Not in the original: every frame of the movie, for tools: its pixels
 * (<frame>.pgm, palette indices, as in the file: 640 x 160 for the
 * game's interlaced movies) and its palette (<frame>.pal, 768 bytes RGB),
 * or for a true colour movie (WebM) <frame>.ppm, with frames.txt, into
 * the folder (it must exist). Returns 0 when there
 * is no such movie or nothing was written. */
int movie_export_frames(int number, const char *folder);

/* Not in the original: one caption in the movies' style, on rows
 * 400 .. 480 of the screen as it is, when subtitles are on. */
void movie_caption(const char *text);

#endif /* SAN_MOVIE_H */
