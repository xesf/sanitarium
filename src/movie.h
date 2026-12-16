/*
 * movie.h - Movie_: the Smacker movies in Vids/, with their captions.
 */

#ifndef SAN_MOVIE_H
#define SAN_MOVIE_H

/* "Movie Subtitles" (cfgShowMovieSubtitles, 0x45A3C0). */
extern int g_movie_subtitles;

/* How movies are shown. Their picture is 2:1 (640 x 320 on screen,
 * 640 x 160 in the file with every other line black).
 *   MOVIE_VIEW_ORIGINAL  640 x 320 with the black lines, as in 1998
 *   MOVIE_VIEW_LINES     640 x 320, each line shown twice
 *   MOVIE_VIEW_FIT       as large as the view allows without cropping,
 *                        keeping rows 400 .. 480 for the captions:
 *                        768 x 384 in 16:10, 800 x 400 in 16:9
 *   MOVIE_VIEW_FILL      the full height (960 x 480), the sides cropped;
 *                        the captions over the picture
 * Pixels are repeated (8 bit colour), never blended. */
enum movie_view {
    MOVIE_VIEW_ORIGINAL,
    MOVIE_VIEW_LINES,
    MOVIE_VIEW_FIT,
    MOVIE_VIEW_FILL
};

extern enum movie_view g_movie_view;

/* "original", "lines", "fit", "fill"; -1 for another name. */
int movie_view_from_name(const char *name);

/* "Cinematic Volume" (cfgMovieVolume), -500 by default. */
extern int g_movie_volume;

/* sntrm.exe 0x410990 Movie_play: plays Vids/MOV<number>.SMK to its end,
 * or until the player skips it. Returns 0 when the window was closed. */
int movie_play(int number);

/* A frame of the movie at `ms` into it, drawn on the screen with its
 * caption, for --shot. Returns 0 when there is no such movie. */
int movie_shot(int number, int ms);

#endif /* SAN_MOVIE_H */
