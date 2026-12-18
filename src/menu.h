/*
 * menu.h - the main menu (Menu_*, sntrm.exe 0x4154F0 .. 0x41B260).
 *
 * The original's menu is an event handler (Menu_eventHandler, 0x41A500)
 * that takes over from the scene's: twelve icons around an eye, each
 * opening a screen of text lines that a click chooses. Here the game
 * loop (viewer.c) runs it instead of the scene while it is open, and
 * acts on what it asks for (menu_frame's return), in place of
 * Game_switchEventHandler (sntrm.exe 0x435BA0) between the two.
 *
 * Every screen works with a pad or the arrow keys too: the directions
 * move a highlight between the lines a click could choose, Confirm
 * chooses, and Cancel goes back (to the game, from the icons).
 */

#ifndef SAN_MENU_H
#define SAN_MENU_H

#include "sanitarium.h"

/* The icons and their screens, in the original's order
 * (g_menu_activeScreen). */
enum menu_screen {
    MENU_MAIN = -1,     /* the icons */
    MENU_NEW_GAME,
    MENU_LOAD_GAME,
    MENU_SAVE_GAME,
    MENU_DELETE_GAME,
    MENU_MOVIES,
    MENU_QUIT,
    MENU_TEXT_OPTIONS,
    MENU_AUDIO_OPTIONS,
    MENU_SETTINGS,
    MENU_KEYBOARD,
    MENU_RETURN_TO_GAME,
    MENU_CREDITS,
    MENU_ICONS
};

/* What the menu asks of the game loop. */
enum menu_request {
    MENU_STAY,          /* still open */
    MENU_NEW,           /* Game_restart: a new game */
    MENU_LOAD,          /* load the save slot in *arg */
    MENU_RESUME,        /* back to the game */
    MENU_EXIT,          /* Menu_exitGame: quit */
    MENU_PLAY_MOVIE     /* play movie *arg, then menu_after_movie */
};

/* sntrm.exe 0x41A500 Menu_eventHandler's WM_ASYLUM_INIT: opens the
 * icons. `game` says a game runs (g_menu_gameStarted): Return To Game
 * and Save Game work. */
void menu_open(int game);

/* sntrm.exe 0x4154F0 Menu_show: the end of the game. The credits roll
 * (in the end's colours when game flag 901 is set), then the icons, with
 * no game to return to. */
void menu_show(void);

/* Closes it: a game was loaded. */
void menu_close(void);

/* Whether the menu is open. */
int menu_active(void);

/* One frame at `now` ms: the input, the 55 ms ticks the original ran
 * at (Menu_event_update, 0x41AD90), and the drawing. Returns what the
 * loop should do; *arg is the slot or the movie. */
enum menu_request menu_frame(u32 now, int *arg);

/* Opens a screen directly (--menu, and the tests). */
void menu_open_screen(enum menu_screen screen);

/* The menu's colours, font and cursor again after a movie it played,
 * on the same screen. */
void menu_after_movie(void);

/* A load that failed: the screen says the save is from another
 * version (Menu_update_loadgame's message). */
void menu_load_failed(void);

/* Whether the loop should draw the pointer now. */
int menu_shows_cursor(void);

/* The screen's name for --menu, or -2. */
int menu_screen_from_name(const char *name);

/* Not in the original: the menu's fixed 640 x 480 screens and their
 * palettes, for the extension shots (extension_shots.c). `keyed`: drawn
 * with colour key 0 over black. */
void menu_fixed_screens(void (*add)(u32 image, int frame, u32 palette, int keyed));

#endif /* SAN_MENU_H */
