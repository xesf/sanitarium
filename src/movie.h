/*
 * movie.h - Movie_: the Smacker movies in Vids/, with their captions.
 */

#ifndef SAN_MOVIE_H
#define SAN_MOVIE_H

/* "Movie Subtitles" (cfgShowMovieSubtitles, 0x45A3C0). */
extern int g_movie_subtitles;

/* "Cinematic Volume" (cfgMovieVolume), -500 by default. */
extern int g_movie_volume;

/* sntrm.exe 0x410990 Movie_play: plays Vids/MOV<number>.SMK to its end,
 * or until the player skips it. Returns 0 when the window was closed. */
int movie_play(int number);

/* A frame of the movie at `ms` into it, drawn on the screen with its
 * caption, for --shot. Returns 0 when there is no such movie. */
int movie_shot(int number, int ms);

#endif /* SAN_MOVIE_H */
