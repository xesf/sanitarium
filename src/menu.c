/*
 * menu.c - the main menu (see menu.h).
 *
 * The original draws each screen in one routine (Menu_update_*) and hit
 * tests the same lines again in another (Menu_click_*). Here one routine
 * per screen draws the lines and records each choice with its rectangle
 * (item); a click or Confirm then acts on the recorded choice. The
 * rectangles are the original's: the text's width and 24 pixels down
 * from its top, at the positions of the exe's tables (0x441650 ..
 * 0x4417F0, checked against the values IDA named them after).
 *
 * The menu is a fixed 640 x 480 screen, drawn at g_screen.origin_x.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "menu.h"
#include "config.h"
#include "cursor.h"
#include "encounter.h"
#include "game.h"
#include "graphic.h"
#include "hd.h"
#include "input.h"
#include "movie.h"
#include "savegame.h"
#include "scene.h"
#include "screen.h"
#include "sound.h"
#include "text.h"
#include "world.h"

#define MENU_RES(n) (0x80010000u + (u32)(n))    /* pack 1 */
#define TEXT(n) text_own(0x80000000u + (u32)(n))   /* the text pack */

#define MENU_BACKGROUND MENU_RES(0x00)  /* frame 1 with the icons, 0 behind a screen */
#define MENU_EYE MENU_RES(0x01)
#define MENU_CURSOR MENU_RES(0x02)
#define MENU_CURSOR_EYE MENU_RES(0x03)  /* inside a screen, and after a movie */
#define MENU_ICON(i) MENU_RES(0x04 + (i))
#define MENU_FONT MENU_RES(0x10)
#define MENU_PALETTE MENU_RES(0x11)
#define MENU_TABLES MENU_RES(0x12)      /* 4 translucency tables */
#define MENU_FONT_LIT MENU_RES(0x16)    /* the line under the pointer */
#define CREDITS_BACKGROUND MENU_RES(0x17)
#define CREDITS_ANIMATION MENU_RES(0x18)
#define CREDITS_FONT MENU_RES(0x19)
#define CREDITS_PALETTE MENU_RES(0x1A)
#define CREDITS_TABLES MENU_RES(0x1B)
#define END_PALETTE MENU_RES(0x1F)      /* the credits after the end */
#define END_FONT MENU_RES(0x20)
#define END_BACKGROUND MENU_RES(0x21)
#define END_TABLES MENU_RES(0x22)
#define CREDITS_MUSIC MENU_RES(0x26)
#define MENU_MUSIC MENU_RES(0x27)
#define END_MUSIC MENU_RES(0x28)
#define TEST_SFX MENU_RES(0x29)
#define TEST_AMBIENT MENU_RES(0x2A)
#define TEST_VOICE MENU_RES(0x2B)
#define ICON_SOUND(i) MENU_RES(0x2C + (i))
#define END_VOICE MENU_RES(0x38)

#define TEXT_ICON(i) TEXT(0x51D + (i))  /* the icons' names */
#define TEXT_MOVIE(n) TEXT(0x54F + (n)) /* the movies' names */
#define CREDITS_START 480               /* the first line's y */

#define FLAG_FINISHED 901               /* kGameFlagFinishGame */

#define TICK_MS 55          /* g_nextScreenUpdate's step */
#define LINE_H 24           /* a line's hit height */
#define ROW_STEP 29         /* between the lines of a list */
#define LIST_TOP 150
#define LIST_BOTTOM 324     /* rows start above it: 6 a column */
#define LIST_LEFT 30
#define LIST_RIGHT 350
#define LIST_PAGE 12        /* two columns of 6 */
#define TITLE_Y 100
#define LABEL_X 320         /* labels end here; values start at 350 */
#define VALUE_X 350
#define FOCUS_NONE (-1)

/* The icons' hot rectangles, g_menu_rects (0x4418C0). */
static const struct {
    int left, top, right, bottom;
} s_rects[MENU_ICONS] = {
    { 40, 19, 93, 68 },   { 140, 19, 193, 68 },  { 239, 19, 292, 68 },
    { 340, 19, 393, 68 }, { 439, 19, 492, 68 },  { 538, 19, 591, 68 },
    { 40, 400, 93, 449 }, { 140, 400, 193, 449 }, { 239, 400, 292, 449 },
    { 340, 400, 393, 449 }, { 538, 400, 591, 449 }, { 439, 400, 492, 449 },
};

/* The eye's rectangle (0x4418B0) and the frame per direction,
 * g_eyeFrameIndex (0x441560). */
enum { EYE_LEFT = 260, EYE_TOP = 229, EYE_RIGHT = 379, EYE_BOTTOM = 245 };
static const int s_eye_frames[8] = { 3, 5, 1, 7, 4, 8, 2, 6 };

/* g_chapterIndexes (0x441520): the number a save's default name has. */
static const int s_chapter_numbers[14] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 4, 4, 8, 9 };

/* The choices a screen records (actions). */
enum {
    ACT_ICON = 0,           /* + icon */
    ACT_YES = 16,
    ACT_NO,
    ACT_PREV,
    ACT_NEXT,
    ACT_BACK,               /* Main Menu */
    ACT_TEST,
    ACT_RESET,              /* Restore Defaults (the keys) */
    ACT_ROW = 32,           /* + list row, 0 .. 11 */
    ACT_MINUS = 64,         /* + setting row */
    ACT_PLUS = 80,
    ACT_TOGGLE = 96
};

struct item {
    int x, y, w, h;
    int action;
};

static struct {
    int open;
    int screen;             /* g_menu_activeScreen */
    int game;               /* g_menu_gameStarted */
    u32 next_tick;
    int ticking;            /* this frame is a 55 ms tick */
    int icon_frames[MENU_ICONS];    /* g_menu_iconFrames */
    int current_icon;       /* g_menu_currentIcon */
    int hovering;           /* g_menu_dword_455C74 */
    resource_id sound;      /* g_menu_soundResourceId */
    resource_id music;      /* g_menu_musicResourceId */
    int music_changed;      /* the menu played its own music */
    int start;              /* g_menu_startIndex: the page, or the credits' y */
    int credits_frame;      /* g_menu_creditsFrameIndex */
    float credits_part;     /* the scroll's fraction of a pixel (ours) */
    int end_music;          /* g_menu_dword_455D4C */
    int confirm;            /* g_menu_dword_455C80: the Yes / No question */
    int message;            /* g_menu_dword_455C78 */
    int message_ticks;      /* g_menu_dword_456288 */
    int typing;             /* g_menu_dword_455DD8: a save's name */
    int osk_x, osk_y;       /* the on-screen keyboard's focused key */
    int osk_lower;          /* its letters in lower case */
    int rebinding;          /* Keyboard Config: 1 + the action waiting for a key */
    int blink;              /* g_menu_dword_4562C0 */
    int slot;               /* g_savegame_index */
    int prefix_width;       /* g_menu_savegame_prefix_width */
    int test_sounds;        /* g_menu_testSoundsPlaying */
    int used[SAVEGAME_SLOTS];               /* g_menu_savegames */
    char names[SAVEGAME_SLOTS][SAVEGAME_NAME_SIZE];   /* g_savegame_names */
    char previous[SAVEGAME_NAME_SIZE];      /* g_previous_name */
    int movies[CONFIG_MOVIES], movie_count; /* g_moviesList */
    int movie;              /* the movie chosen */
    /* Not in the original. */
    struct item items[48];
    int item_count;
    int focus;              /* the action in focus, without a pointer */
    int px, py;             /* the pointer, 640 x 480; -1 without one */
    enum menu_request request;
    int request_arg;
} s;

/* ---- drawing ---------------------------------------------------------- */

static int ox(int x)
{
    return g_screen.origin_x + x;
}

static void at(int x, int y)
{
    text_set_position(ox(x), y);
}

static int width(resource_id text)
{
    resource_id old = text_load_font(MENU_FONT);
    int w = text_width(text_get(text));

    text_load_font(old);
    return w;
}

static int width_of(const char *s_)
{
    resource_id old = text_load_font(MENU_FONT);
    int w = text_width(s_);

    text_load_font(old);
    return w;
}

/* Records a choice; returns whether it is lit: under the pointer, or in
 * focus without one. */
static int item(int x, int y, int w, int h, int action)
{
    if (s.item_count < (int)SAN_ARRAY_SIZE(s.items)) {
        struct item *it = &s.items[s.item_count++];

        it->x = x;
        it->y = y;
        it->w = w;
        it->h = h;
        it->action = action;
    }
    if (input_pointer_mode()) {
        return !cursor_hidden() && s.px >= x && s.px <= x + w && s.py >= y && s.py <= y + h;
    }
    return s.focus == action;
}

static void lit_font(int lit)
{
    text_load_font(lit ? MENU_FONT_LIT : MENU_FONT);
}

/* A line of text that can be chosen. */
static void button(int x, int y, resource_id text, int action)
{
    lit_font(item(x, y, width(text), LINE_H, action));
    at(x, y);
    text_draw_resource(text);
}

/* button and label for text of our own (the game's text has none). */
static void button_text(int x, int y, const char *text, int action)
{
    lit_font(item(x, y, width_of(text), LINE_H, action));
    at(x, y);
    text_draw(text);
}

static void label_text(int y, const char *text)
{
    text_load_font(MENU_FONT);
    text_draw_right(ox(LABEL_X), y, text);
}

static void title(resource_id text)
{
    text_load_font(MENU_FONT);
    text_draw_centered(ox(10), TITLE_Y, 620, text_get(text));
}

static void label(int y, resource_id text)
{
    text_load_font(MENU_FONT);
    text_draw_right(ox(LABEL_X), y, text_get(text));
}

/* Menu_setup's palette, with the gamma level (screen_load_palette). */
static void menu_palette(resource_id id)
{
    screen_load_palette(id);
}

static void menu_tables(resource_id first)
{
    resource_id tables[4];
    int i;

    for (i = 0; i < 4; i++) {
        tables[i] = first + (u32)i;
    }
    screen_setup_trans_tables(4, tables);
    screen_select_trans_table(1);
}

static void set_cursor(resource_id id)
{
    cursor_set(id, 0, graphic_frame_count(id), 0, CURSOR_ANIM_BOUNCE);
}

/* The menu's own colours, font and translucency (Menu_eventHandler's
 * WM_ASYLUM_INIT, 0x41A500, and Menu_closeCredits, 0x41A400). */
static void menu_look(void)
{
    text_load_font(MENU_FONT);
    menu_palette(MENU_PALETTE);
    menu_tables(MENU_TABLES);
}

/* ---- saves and movies -------------------------------------------------- */

/* sntrm.exe 0x41B2E0 Savegame_loadList */
static void load_list(void)
{
    int i, chapter;

    for (i = 0; i < SAVEGAME_SLOTS; i++) {
        s.used[i] = savegame_info(i, &chapter, s.names[i]);
        if (!s.used[i]) {
            snprintf(s.names[i], SAVEGAME_NAME_SIZE, "%s", text_get(TEXT(0x52C)));
        }
        s.names[i][SAVEGAME_NAME_SIZE - 1] = 0;
    }
}

/* sntrm.exe 0x41B3D0 Savegame_getMoviesViewed */
static void movie_list(void)
{
    int i;

    s.movie_count = 0;
    for (i = 0; i < CONFIG_MOVIES; i++) {
        s.movies[i] = -1;
    }
    for (i = 0; i < CONFIG_MOVIES; i++) {
        if (config_movie_viewed(i)) {
            s.movies[s.movie_count++] = i;
        }
    }
}

/* sntrm.exe 0x416EA0 Menu_getChapterName: "Chapter" and the chapter's
 * number, a save's first name. */
static void chapter_name(char *out)
{
    u32 chapter = g_world.file.world != NULL ? rd_u32(g_world.file.world + WS_CHAPTER) : 0;

    snprintf(out, SAVEGAME_NAME_SIZE, "%s%2d", text_get(TEXT(0x536)),
             s_chapter_numbers[chapter < 14 ? chapter : 0]);
}

static void slot_text(char *out, size_t size, int slot)
{
    snprintf(out, size, "%d. %s", slot + 1, s.names[slot]);
}

/* ---- leaving a screen -------------------------------------------------- */

/* sntrm.exe 0x4157F0 Menu_leave */
static void menu_leave(void)
{
    s.screen = MENU_MAIN;
    set_cursor(MENU_CURSOR);
    text_load_font(MENU_FONT);
}

/* sntrm.exe 0x419620 Menu_stopTestSounds */
static void stop_test_sounds(void)
{
    s.test_sounds = 0;
    sound_stop(TEST_AMBIENT);
    sound_stop(TEST_SFX);
    sound_stop(TEST_VOICE);
}

/* sntrm.exe 0x419390 Menu_playTestSounds */
static void play_test_sounds(void)
{
    s.test_sounds = 1;
    sound_play(TEST_AMBIENT, 1, g_sound_ambient_volume, 0);
    sound_play(TEST_SFX, 1, g_sound_sfx_volume, 0);
    sound_play(TEST_VOICE, 1, g_sound_voice_volume, 0);
}

/* sntrm.exe 0x415540 Menu_setup: the credits' colours and music, or the
 * end's, with its last line spoken. */
static void credits_setup(void)
{
    screen_clear(0);
    cursor_hide();
    game_global_flag1_set(1);
    if (game_flag_get(FLAG_FINISHED)) {
        text_load_font(END_FONT);
        menu_palette(END_PALETTE);
        menu_tables(END_TABLES);
        s.end_music = 0;
        sound_play(END_VOICE, 0, g_sound_voice_volume, 0);
    } else {
        text_load_font(CREDITS_FONT);
        menu_palette(CREDITS_PALETTE);
        menu_tables(CREDITS_TABLES);
        sound_play_music(0, 0);
        if (g_config.music_on) {
            sound_play_music(CREDITS_MUSIC, g_sound_music_volume);
        }
        s.music_changed = 1;
    }
}

/* sntrm.exe 0x41A400 Menu_closeCredits, and 0x41A4F0 Menu_key_showcredits
 * (any key) and 0x41A4E0 (a click). */
static void close_credits(void)
{
    screen_clear(0);
    game_global_flag1_set(0);
    cursor_show();
    menu_look();
    sound_play_music(0, 0);
    if (g_config.music_on && s.music != 0) {
        sound_play_music(s.music, g_sound_music_volume);
    }
    if (game_flag_get(FLAG_FINISHED) && !s.end_music) {
        s.end_music = 1;
        sound_stop(END_VOICE);
    }
    menu_leave();
}

/* ---- the icons: Menu_event_updateScreen and Menu_event_click ----------- */

/* The eye looks at the pointer, or at the line in focus. */
static int eye_frame(void)
{
    int x = s.px, y = s.py, i;

    if (!input_pointer_mode()) {
        x = -1;
        for (i = 0; i < s.item_count; i++) {
            if (s.items[i].action == s.focus) {
                x = s.items[i].x + s.items[i].w / 2;
                y = s.items[i].y + s.items[i].h / 2;
            }
        }
    }
    if (x < 0 || cursor_hidden()) {
        return 0;
    }
    if (x < EYE_LEFT - 30 || x > EYE_RIGHT + 30 || y < EYE_TOP - 30 || y > EYE_TOP + 30) {
        return s_eye_frames[world_direction(320, 240, x, y) & 7];
    }
    {
        int cx = EYE_LEFT + (EYE_RIGHT - EYE_LEFT) / 2, cy = EYE_TOP + (EYE_BOTTOM - EYE_TOP) / 2;

        if (x >= cx - 5 && x <= cx + 5 && y >= cy + 20 && y <= cy + 35) {
            return 9;
        }
    }
    return 0;
}

static void animate_icon(int i)
{
    screen_draw(MENU_ICON(i), s.icon_frames[i], ox(0), 0, 0);
    if (s.ticking) {
        int n = graphic_frame_count(MENU_ICON(i));

        s.icon_frames[i] = n > 0 ? (s.icon_frames[i] + 1) % n : 0;
    }
}

/* The icon under the pointer (sntrm.exe 0x41B0B0 Menu_findMousePosition):
 * animated, named, and its sound once. */
static void draw_icons(void)
{
    int i, hover = -1;

    for (i = 0; i < MENU_ICONS; i++) {
        int lit = item(s_rects[i].left, s_rects[i].top, s_rects[i].right - s_rects[i].left,
                       s_rects[i].bottom - s_rects[i].top, ACT_ICON + i);

        if (lit) {
            hover = i;
        }
    }
    if (hover < 0) {
        s.hovering = 0;
        return;
    }
    animate_icon(hover);
    text_load_font(MENU_FONT);
    text_draw_centered(ox(s_rects[hover].left - 5), s_rects[hover].bottom + 5,
                       s_rects[hover].right - s_rects[hover].left, text_get(TEXT_ICON(hover)));
    if (!s.hovering || s.current_icon != hover) {
        resource_id sound = ICON_SOUND(hover);

        s.hovering = 1;
        s.current_icon = hover;
        if (s.sound != 0 && sound_is_playing(s.sound) && s.sound != sound) {
            sound_stop_every(s.sound);
        }
        if (s.sound != sound || !sound_is_playing(s.sound)) {
            s.sound = sound;
            sound_play(sound, 0, g_sound_voice_volume, 0);
        }
    }
}

/* sntrm.exe 0x41B100 Menu_event_click, on an icon: its screen opens. */
static void choose_icon(int i)
{
    s.screen = i;
    set_cursor(MENU_CURSOR_EYE);
    text_load_font(MENU_FONT);
    s.confirm = s.message = s.message_ticks = s.rebinding = 0;
    s.start = 0;
    s.focus = FOCUS_NONE;
    switch (i) {
    case MENU_SAVE_GAME:
        s.typing = 0;
        load_list();
        break;
    case MENU_LOAD_GAME:
    case MENU_DELETE_GAME:
        load_list();
        break;
    case MENU_MOVIES:
        movie_list();
        break;
    case MENU_RETURN_TO_GAME:
        if (s.game) {
            s.request = MENU_RESUME;    /* Menu_click_returntogame */
        }
        break;
    case MENU_CREDITS:
        s.start = CREDITS_START;
        s.credits_part = 0.0f;
        s.credits_frame = 0;
        credits_setup();
        break;
    default:
        break;
    }
}

/* ---- the screens ------------------------------------------------------- */

/* A Yes / No question. */
static void question(resource_id text, const char *line, resource_id yes, resource_id no)
{
    title(text);
    if (line != NULL) {
        text_draw_centered(ox(10), 134, 620, line);
    }
    button(247, 273, yes, ACT_YES);
    button(369, 273, no, ACT_NO);
}

/* sntrm.exe 0x415670 Menu_update_newgame, 0x415770 Menu_click_newgame */
static void new_game_screen(void)
{
    question(TEXT(0x529), NULL, TEXT(0x52A), TEXT(0x52B));
}

static void new_game_choose(int action)
{
    if (action == ACT_YES) {
        s.request = MENU_NEW;   /* Game_restart */
    } else if (action == ACT_NO) {
        menu_leave();
    }
}

/* The two columns of a page of slots (or movies). `text(i)` is row i's
 * line, NULL for none; `lit_slot` lights a row besides the pointer. */
static void list_rows(int count, void (*text)(int index, char *out, size_t size), int lit_slot,
                      int typing_slot)
{
    int row;

    for (row = 0; row < LIST_PAGE; row++) {
        int index = s.start + row, x = row < 6 ? LIST_LEFT : LIST_RIGHT;
        int y = LIST_TOP + ROW_STEP * (row % 6);
        char line[96];
        int lit;

        if (index >= count) {
            continue;
        }
        text(index, line, sizeof(line));
        if (line[0] == 0) {
            continue;
        }
        lit = item(x, y, width_of(line), LINE_H, ACT_ROW + row) || index == lit_slot;
        lit_font(lit);
        at(x, y);
        text_draw(line);
        if (index == typing_slot) {
            if (s.blink < 6) {
                text_draw_char('_');
            }
            if (s.ticking) {
                s.blink = (s.blink + 1) % 12;
            }
        }
    }
}

#define PAGER_MARGIN 4

static void list_pager(resource_id prev, resource_id back, resource_id next)
{
    button(30, 340, prev, ACT_PREV);
    /* Not in the original: further left when a longer text (Enhanced's
     * German and French) would pass the 4:3 screen's edge. */
    button(SAN_MIN(550, SCREEN_BASE_WIDTH - PAGER_MARGIN - width(next)), 340, next, ACT_NEXT);
    button(300, 340, back, ACT_BACK);
}

static void slot_line(int index, char *out, size_t size)
{
    slot_text(out, size, index);
}

static void page(int action, int count)
{
    if (action == ACT_PREV && s.start != 0) {
        s.start = SAN_MAX(s.start - LIST_PAGE, 0);
    } else if (action == ACT_NEXT && s.start + LIST_PAGE < count) {
        s.start += LIST_PAGE;
    }
    s.focus = FOCUS_NONE;
}

/* The message under a list for 60 ticks (load) or 30 (save). */
static void message_tick(int ticks)
{
    if (s.ticking && ++s.message_ticks >= ticks) {
        s.message_ticks = 0;
        s.message = 0;
        cursor_show();
    }
}

/* sntrm.exe 0x415920 Menu_update_loadgame, 0x415EE0 Menu_click_loadgame */
static void load_screen(void)
{
    if (s.confirm) {
        char line[SAVEGAME_NAME_SIZE + 4];

        snprintf(line, sizeof(line), "%s ?", s.names[s.slot]);
        text_load_font(MENU_FONT);
        question(TEXT(0x531), line, TEXT(0x532), TEXT(0x533));
        return;
    }
    title(TEXT(0x52D));
    if (s.message) {
        text_draw_centered(ox(10), 190, 620, text_get(TEXT(0x534)));
        text_draw_centered(ox(10), 190 + 29, 620, text_get(TEXT(0x535)));
        text_draw_centered(ox(10), 190 + 53, 620, s.names[s.slot]);
        message_tick(60);
    } else {
        list_rows(SAVEGAME_SLOTS, slot_line, -1, -1);
    }
    list_pager(TEXT(0x52E), TEXT(0x530), TEXT(0x52F));
}

static void load_choose(int action)
{
    if (s.confirm) {
        if (action == ACT_YES) {
            s.confirm = 0;
            s.request = MENU_LOAD;      /* Game_startGame(chapter + 4, 1) */
            s.request_arg = s.slot;
        } else if (action == ACT_NO) {
            s.confirm = 0;
        }
        return;
    }
    if (s.message) {
        return;
    }
    if (action == ACT_BACK) {
        menu_leave();
    } else if (action == ACT_PREV || action == ACT_NEXT) {
        page(action, SAVEGAME_SLOTS);
    } else if (action >= ACT_ROW && action < ACT_ROW + LIST_PAGE) {
        int slot = s.start + action - ACT_ROW;

        if (slot < SAVEGAME_SLOTS && s.used[slot]) {
            s.confirm = 1;
            s.slot = slot;
            s.focus = FOCUS_NONE;
        }
    }
}

/* Not in the original: an on-screen keyboard for a save's name, shown
 * while the last device used is a pad or a touch screen (the keyboard
 * types as before). The directions move over the keys and Confirm types
 * one, or a tap types the key under it; the last row switches case,
 * types a space, erases a letter or saves. Cancel brings the old name
 * back and Erase (X) takes a letter off, as when typing. */
#define OSK_COLUMNS 10
#define OSK_ROWS 5          /* 4 rows of keys and the commands' row */
#define OSK_MARGIN 15       /* left of the keys */
#define OSK_TOP 36          /* above them: the name */
#define OSK_GAP 8           /* above the commands' row */

/* The box in the 640 x 480 menu, and its keys; a touch screen's are
 * large enough for a finger. */
struct osk_layout {
    int x, y, w, h;
    int key_w, key_h, command_w;
    int text_y;             /* a key's text, below its top */
};

static const struct osk_layout s_osk_pad = { 165, 146, 310, 184, 28, 25, 70, 0 };
static const struct osk_layout s_osk_touch = { 25, 96, 610, 280, 56, 46, 140, 12 };

static const char *const s_osk_keys[4] = { "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ.,'-", "0123456789" };

enum { OSK_CASE, OSK_SPACE, OSK_ERASE, OSK_DONE, OSK_COMMANDS };

static const char *const s_osk_commands[OSK_COMMANDS] = { "Aa", "Space", "Erase", "Done" };

static int osk_shown(void)
{
    return s.typing && (g_input.last_device == INPUT_DEVICE_PAD || g_input.last_device == INPUT_DEVICE_TOUCH);
}

static const struct osk_layout *osk_layout(void)
{
    return g_input.last_device == INPUT_DEVICE_TOUCH ? &s_osk_touch : &s_osk_pad;
}

/* The character of a key, or 0 for the commands' row. */
static int osk_char(int x, int y)
{
    int c;

    if (y >= 4) {
        return 0;
    }
    c = (unsigned char)s_osk_keys[y][x];
    return s.osk_lower && c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

static void osk_draw(void)
{
    const struct osk_layout *k = osk_layout();
    int x0 = ox(k->x), y0 = k->y, kx, ky;
    char line[SAVEGAME_NAME_SIZE + 2];

    screen_fill_rect(x0, y0, k->w, k->h, 0);
    text_load_font(MENU_FONT);
    snprintf(line, sizeof(line), "%s_", s.names[s.slot]);
    text_draw_centered(x0, y0 + 6, k->w, line);
    for (ky = 0; ky < 4; ky++) {
        for (kx = 0; kx < OSK_COLUMNS; kx++) {
            char key[2];

            key[0] = (char)osk_char(kx, ky);
            key[1] = 0;
            lit_font(s.osk_x == kx && s.osk_y == ky);
            text_draw_centered(x0 + OSK_MARGIN + kx * k->key_w, y0 + OSK_TOP + ky * k->key_h + k->text_y, k->key_w,
                               key);
        }
    }
    for (kx = 0; kx < OSK_COMMANDS; kx++) {
        lit_font(s.osk_y == 4 && s.osk_x == kx);
        text_draw_centered(x0 + OSK_MARGIN + kx * k->command_w, y0 + OSK_TOP + 4 * k->key_h + OSK_GAP + k->text_y,
                           k->command_w, s_osk_commands[kx]);
    }
}

static void osk_type(int c)
{
    char *name = s.names[s.slot];
    size_t n = strlen(name);
    int right = s.slot % LIST_PAGE >= 6;

    if (n >= SAVEGAME_NAME_SIZE - 1) {
        return;
    }
    /* As Menu_key_savegame: only while the name fits its column. */
    if (width_of(name) + s.prefix_width + (right ? LIST_RIGHT : LIST_LEFT) < (right ? 630 : 340)) {
        name[n] = (char)c;
        name[n + 1] = 0;
    }
}

static void save_now(void);

/* The key under the pointer in focus; 0 when there is none. */
static int osk_point(void)
{
    const struct osk_layout *k = osk_layout();
    int x = s.px - k->x - OSK_MARGIN, y = s.py - k->y - OSK_TOP;

    if (s.px < 0 || x < 0 || y < 0) {
        return 0;
    }
    if (y < 4 * k->key_h) {
        if (x >= OSK_COLUMNS * k->key_w) {
            return 0;
        }
        s.osk_x = x / k->key_w;
        s.osk_y = y / k->key_h;
        return 1;
    }
    if (y >= 5 * k->key_h + OSK_GAP || x >= OSK_COMMANDS * k->command_w) {
        return 0;
    }
    s.osk_x = x / k->command_w;
    s.osk_y = 4;
    return 1;
}

/* Returns 1 when it took the input. */
static int osk_input(void)
{
    const struct osk_layout *k = osk_layout();
    int columns;

    if (!osk_shown()) {
        return 0;
    }
    columns = s.osk_y == 4 ? OSK_COMMANDS : OSK_COLUMNS;
    if (input_pressed(INPUT_LEFT)) {
        s.osk_x = (s.osk_x + columns - 1) % columns;
    } else if (input_pressed(INPUT_RIGHT)) {
        s.osk_x = (s.osk_x + 1) % columns;
    } else if (input_pressed(INPUT_UP) || input_pressed(INPUT_DOWN)) {
        int from = s.osk_y;

        s.osk_y = (s.osk_y + (input_pressed(INPUT_UP) ? OSK_ROWS - 1 : 1)) % OSK_ROWS;
        /* Between the keys and the wider commands: the nearest one. */
        if (from == 4 && s.osk_y != 4) {
            s.osk_x = SAN_MIN(s.osk_x * k->command_w / k->key_w + 1, OSK_COLUMNS - 1);
        } else if (from != 4 && s.osk_y == 4) {
            s.osk_x = SAN_MIN(s.osk_x * k->key_w / k->command_w, OSK_COMMANDS - 1);
        }
    } else if (input_pressed(INPUT_CONFIRM)
               || (input_pressed(INPUT_POINTER_PRIMARY) && input_pointer_mode() && osk_point())) {
        if (s.osk_y < 4) {
            osk_type(osk_char(s.osk_x, s.osk_y));
        } else if (s.osk_x == OSK_CASE) {
            s.osk_lower ^= 1;
        } else if (s.osk_x == OSK_SPACE) {
            osk_type(' ');
        } else if (s.osk_x == OSK_ERASE) {
            size_t n = strlen(s.names[s.slot]);

            if (n > 0) {
                s.names[s.slot][n - 1] = 0;
            }
        } else {
            save_now();
        }
    } else {
        return 0;
    }
    return 1;
}

/* Typing a save's name (Menu_click_savegame's LABEL_63). */
static void start_typing(int with_chapter)
{
    char prefix[16];

    s.typing = 1;
    s.osk_x = 0;
    s.osk_y = 0;
    memcpy(s.previous, s.names[s.slot], SAVEGAME_NAME_SIZE);
    if (with_chapter) {
        chapter_name(s.names[s.slot]);
    }
    snprintf(prefix, sizeof(prefix), "%d. %c", s.slot + 1, '_');
    s.prefix_width = width_of(prefix);
    cursor_hide();
}

/* sntrm.exe 0x4151A0 Savegame_save, from the menu */
static void save_now(void)
{
    s.typing = 0;
    if (savegame_save(s.slot, s.names[s.slot])) {
        s.message = 1;
        s.confirm = 0;
        s.used[s.slot] = 1;
    } else {
        fprintf(stderr, "WARNING: Could not save game.\n");
        load_list();
        s.confirm = 0;
    }
    cursor_show();
}

/* sntrm.exe 0x416F40 Menu_key_savegame: the name's letters. Return, A:
 * save; Escape, B: the old name back; Backspace, X: a letter less. */
static void typing_input(void)
{
    char *name = s.names[s.slot];
    int k, text = g_input.text_count > 0;

    if (osk_input()) {
        return;
    }
    if (input_pressed(INPUT_ERASE)) {
        size_t n = strlen(name);

        if (n > 0) {
            name[n - 1] = 0;
        }
        return;
    }
    if (input_pressed(INPUT_CONFIRM) && !text) {
        save_now();
        return;
    }
    if (input_pressed(INPUT_CANCEL)) {
        s.confirm = 0;
        s.typing = 0;
        memcpy(name, s.previous, SAVEGAME_NAME_SIZE);
        cursor_show();
        return;
    }
    for (k = 0; k < g_input.text_count; k++) {
        int c = g_input.text[k];
        size_t n = strlen(name);
        int right = s.slot % LIST_PAGE >= 6;

        if (c < 32 || c > 255 || n >= SAVEGAME_NAME_SIZE - 1) {
            continue;
        }
        if (width_of(name) + s.prefix_width + (right ? LIST_RIGHT : LIST_LEFT)
            < (right ? 630 : 340)) {
            name[n] = (char)c;
            name[n + 1] = 0;
        }
    }
}

/* sntrm.exe 0x4162B0 Menu_update_savegame, 0x416980 Menu_click_savegame */
static void save_screen(void)
{
    if (s.confirm) {
        text_load_font(MENU_FONT);
        question(TEXT(0x53B), s.names[s.slot], TEXT(0x53C), TEXT(0x53D));
        return;
    }
    title(TEXT(0x537));
    if (s.message) {
        text_draw_centered(ox(10), 220, 620, text_get(TEXT(0x53F)));
        text_draw_centered(ox(10), 220 + 29, 620, s.names[s.slot]);
        message_tick(30);
    } else {
        list_rows(SAVEGAME_SLOTS, slot_line, s.typing ? s.slot : -1, s.typing ? s.slot : -1);
    }
    if (s.typing) {
        text_load_font(MENU_FONT);
        at(30, 340);
        text_draw_resource(TEXT(0x538));
        at(550, 340);
        text_draw_resource(TEXT(0x539));
        at(300, 340);
        text_draw_resource(TEXT(0x53A));
        if (osk_shown()) {
            osk_draw();
        }
    } else {
        list_pager(TEXT(0x538), TEXT(0x53A), TEXT(0x539));
    }
}

static void save_choose(int action)
{
    if (s.confirm) {
        if (action == ACT_YES) {
            s.confirm = 0;
            start_typing(0);
        } else if (action == ACT_NO) {
            s.confirm = 0;
        }
        return;
    }
    if (s.typing || s.message) {
        return;
    }
    if (action == ACT_BACK) {
        menu_leave();
    } else if (action == ACT_PREV || action == ACT_NEXT) {
        page(action, SAVEGAME_SLOTS);
    } else if (action >= ACT_ROW && action < ACT_ROW + LIST_PAGE) {
        int slot = s.start + action - ACT_ROW;

        if (slot >= SAVEGAME_SLOTS || !s.game) {
            return;
        }
        s.slot = slot;
        if (s.used[slot]) {
            s.confirm = 1;
            s.focus = FOCUS_NONE;
        } else {
            start_typing(1);
        }
    }
}

/* sntrm.exe 0x417150 Menu_update_deletegame, 0x417680 Menu_click_deletegame */
static void delete_screen(void)
{
    if (s.confirm) {
        char line[SAVEGAME_NAME_SIZE + 4];

        snprintf(line, sizeof(line), "%s ?", s.names[s.slot]);
        text_load_font(MENU_FONT);
        question(TEXT(0x545), line, TEXT(0x546), TEXT(0x547));
        return;
    }
    title(TEXT(0x541));
    list_rows(SAVEGAME_SLOTS, slot_line, -1, -1);
    list_pager(TEXT(0x542), TEXT(0x544), TEXT(0x543));
}

static void delete_choose(int action)
{
    if (s.confirm) {
        if (action == ACT_YES) {
            savegame_remove(s.slot);    /* Savegame_remove, 0x417A40 */
            load_list();
            s.confirm = 0;
        } else if (action == ACT_NO) {
            s.confirm = 0;
        }
        return;
    }
    if (action == ACT_BACK) {
        menu_leave();
    } else if (action == ACT_PREV || action == ACT_NEXT) {
        page(action, SAVEGAME_SLOTS);
    } else if (action >= ACT_ROW && action < ACT_ROW + LIST_PAGE) {
        int slot = s.start + action - ACT_ROW;

        if (slot < SAVEGAME_SLOTS && s.used[slot]) {
            s.confirm = 1;
            s.slot = slot;
            s.focus = FOCUS_NONE;
        }
    }
}

static void movie_line(int index, char *out, size_t size)
{
    if (s.movies[index] < 0) {
        out[0] = 0;
        return;
    }
    snprintf(out, size, "%d. %s", index + 1, text_get(TEXT_MOVIE(s.movies[index])));
}

/* sntrm.exe 0x417AC0 Menu_update_movies, 0x4181E0 Menu_click_movies.
 * Every movie is on the one disc here: the "not on current CD" message
 * (0x54D, 0x54E) never shows. */
static void movies_screen(void)
{
    title(TEXT(0x548));
    list_rows(s.movie_count, movie_line, -1, -1);
    list_pager(TEXT(0x549), TEXT(0x54B), TEXT(0x54A));
}

static void movies_choose(int action)
{
    if (action == ACT_BACK) {
        menu_leave();
    } else if (action == ACT_PREV || action == ACT_NEXT) {
        page(action, s.movie_count);
    } else if (action >= ACT_ROW && action < ACT_ROW + LIST_PAGE) {
        int index = s.start + action - ACT_ROW;

        if (index < s.movie_count) {
            s.request = MENU_PLAY_MOVIE;    /* Movie_play(n, Menu_eventHandler) */
            s.request_arg = s.movies[index];
        }
    }
}

/* sntrm.exe 0x418670 Menu_update_quitgame, 0x418770 Menu_click_quitgame */
static void quit_screen(void)
{
    question(TEXT(0x580), NULL, TEXT(0x581), TEXT(0x582));
}

static void quit_choose(int action)
{
    if (action == ACT_YES) {
        s.request = MENU_EXIT;  /* Menu_exitGame, 0x4187F0 */
    } else if (action == ACT_NO) {
        menu_leave();
    }
}

static resource_id on_off(int on, resource_id on_text)
{
    return on ? on_text : on_text + 1;
}

/* A line that switches on and off. */
static void toggle(int row, int y, resource_id name, int on, resource_id on_text)
{
    label(y, name);
    button(VALUE_X, y, on_off(on, on_text), ACT_TOGGLE + row);
}

/* sntrm.exe 0x418810 Menu_update_textoptions, 0x4189E0 Menu_click_textoptions */
static void text_screen(void)
{
    title(TEXT(0x583));
    toggle(0, 150, TEXT(0x584), g_movie_subtitles, TEXT(0x586));
    toggle(1, 179, TEXT(0x585), g_encounter_subtitles, TEXT(0x586));
    /* Not in the original: how movies are shown (movie.h). */
    {
        static const char *const views[4] = { "Original", "Lines Doubled", "Fit", "Fill" };

        label_text(208, "Movie View");
        button_text(VALUE_X, 208, views[g_movie_view & 3], ACT_TOGGLE + 2);
    }
    button(300, 340, TEXT(0x588), ACT_BACK);
}

static void text_choose(int action)
{
    if (action == ACT_TOGGLE) {
        g_movie_subtitles ^= 1;
    } else if (action == ACT_TOGGLE + 1) {
        g_encounter_subtitles ^= 1;
    } else if (action == ACT_TOGGLE + 2) {
        g_movie_view = (enum movie_view)((g_movie_view + 1) % 4);
    } else if (action == ACT_BACK) {
        config_save();
        menu_leave();
    }
}

/* "-", "+" and the bars of a setting. */
static void stepper(int row, int y, int bars, int star, resource_id none)
{
    int minus = width_of("-"), plus = width_of("+"), i;

    lit_font(item(VALUE_X, y, minus, LINE_H, ACT_MINUS + row));
    at(VALUE_X, y);
    text_draw("-");
    lit_font(item(VALUE_X + 10 + minus, y, plus, LINE_H, ACT_PLUS + row));
    at(VALUE_X + 10 + minus, y);
    text_draw("+");
    text_load_font(MENU_FONT);
    at(VALUE_X + 15 + minus + plus, y);
    for (i = 0; i < bars; i++) {
        text_draw_char(']');
    }
    if (bars <= 0 && none != 0) {
        text_draw_resource(none);
    } else if (star) {
        text_draw_char('*');
    }
}

static int *volume(int row)
{
    switch (row) {
    case 1: return &g_sound_music_volume;
    case 2: return &g_sound_ambient_volume;
    case 3: return &g_sound_sfx_volume;
    case 4: return &g_sound_voice_volume;
    case 5: return &g_movie_volume;
    default: return NULL;
    }
}

/* A volume's step: 250 hundredths of a decibel, from -5000 (-9999,
 * off) to 0. */
static void volume_step(int *v, int delta)
{
    if (delta < 0) {
        if (*v > -5000) {
            *v -= 250;
            if (*v <= -5000) {
                *v = -9999;
            }
        }
    } else if (*v < 0) {
        if (*v == -9999) {
            *v = -5000;
        }
        *v += 250;
        if (*v > 0) {
            *v = 0;
        }
    }
}

/* sntrm.exe 0x4194A0 Menu_audio_adjustTestVolume: the music and the
 * test sounds at the new volumes; the music stops at no bars, and comes
 * back with one. */
static void adjust_test_volume(void)
{
    static const struct {
        resource_id id;
        int *volume;
    } tests[3] = {
        { TEST_AMBIENT, &g_sound_ambient_volume },
        { TEST_SFX, &g_sound_sfx_volume },
        { TEST_VOICE, &g_sound_voice_volume },
    };
    int i;

    sound_set_music_volume(g_sound_music_volume);
    if (g_sound_music_volume / 250 + 20 <= 0) {
        if (g_config.music_on) {
            g_config.music_on = 0;
            sound_play_music(0, 0);
        }
    } else if (!g_config.music_on && resource_pack_exists(2)) {  /* 0x419610 Utils_isGlobalResource2Open */
        g_config.music_on = 1;
        if (s.music != 0) {
            sound_play_music(s.music, g_sound_music_volume);
        }
    }
    for (i = 0; i < 3; i++) {
        if (sound_is_playing(tests[i].id)) {
            sound_set_volume(tests[i].id, *tests[i].volume);
        } else if (s.test_sounds) {
            sound_play(tests[i].id, 1, *tests[i].volume, 0);
        }
    }
}

/* sntrm.exe 0x418C60 Menu_update_audiooptions, 0x419050
 * Menu_click_audiooptions */
static void audio_screen(void)
{
    int row;

    title(TEXT(0x58C));
    for (row = 0; row < 6; row++) {
        int y = LIST_TOP + ROW_STEP * row, bars = 0;

        label(y, TEXT(0x58D + row));
        if (volume(row) != NULL) {
            bars = *volume(row) / 250 + 20;
        }
        stepper(row, y, bars, bars == 20, row == 0 ? 0 : TEXT(0x595));
    }
    toggle(6, LIST_TOP + ROW_STEP * 6, TEXT(0x593), g_config.reverse_stereo, TEXT(0x594));
    button(220, 360, TEXT(0x596), ACT_BACK);
    {
        int lit = item(360, 360, width(TEXT(0x597)), LINE_H, ACT_TEST) || s.test_sounds;

        lit_font(lit);
        at(360, 360);
        text_draw_resource(TEXT(0x597));
    }
}

static void audio_choose(int action)
{
    if (action == ACT_BACK) {
        stop_test_sounds();
        config_save();
        menu_leave();
    } else if (action == ACT_TEST) {
        if (s.test_sounds) {
            stop_test_sounds();
        } else {
            play_test_sounds();
        }
    } else if (action == ACT_TOGGLE + 6) {
        g_config.reverse_stereo ^= 1;
        world_update_reverse_stereo();
    } else if (action == ACT_MINUS || action == ACT_PLUS) {
        /* sntrm.exe 0x4193F0 Menu_audio_adjustMasterVolume */
        int row;

        for (row = 1; row < 6; row++) {
            volume_step(volume(row), action == ACT_MINUS ? -1 : 1);
        }
        adjust_test_volume();
    } else if (action > ACT_MINUS && action < ACT_MINUS + 6) {
        volume_step(volume(action - ACT_MINUS), -1);
        adjust_test_volume();
    } else if (action > ACT_PLUS && action < ACT_PLUS + 6) {
        volume_step(volume(action - ACT_PLUS), 1);
        adjust_test_volume();
    }
}

/* sntrm.exe 0x419670 Menu_update_settings, 0x419A30 Menu_click_settings */
static void settings_screen(void)
{
    title(TEXT(0x598));
    label(150, TEXT(0x599));
    stepper(0, 150, g_config.gamma, g_config.gamma == 8, TEXT(0x59B));
    label(179, TEXT(0x59A));
    stepper(1, 179, 5 - g_config.performance, g_config.performance == 0, TEXT(0x59C));
    /* Not in the original: the HD mode (hd.h), the frame twice the size
     * from the HD pack; offered when there is one. */
    if (hd_pack_count() > 0 || hd_enabled()) {
        label_text(208, "HD Art");
        button_text(VALUE_X, 208, hd_enabled() ? "On" : "Off", ACT_TOGGLE + 2);
    }
    button(300, 340, TEXT(0x59D), ACT_BACK);
}

/* The performance level chose the sound's rate (Sound_init 22050 Hz 16
 * bit, or 11025 Hz 8 bit at 0); the mixer here has one rate, so it is
 * only kept. */
static void settings_choose(int action)
{
    if (action == ACT_BACK) {
        config_save();
        menu_leave();
    } else if (action == ACT_MINUS && g_config.gamma > 0) {
        g_config.gamma--;
        menu_palette(MENU_PALETTE);
    } else if (action == ACT_PLUS && g_config.gamma < 8) {
        g_config.gamma++;
        menu_palette(MENU_PALETTE);
    } else if (action == ACT_TOGGLE + 2) {
        g_config.hd = !hd_enabled();
        hd_set_enabled(g_config.hd);
    } else if (action == ACT_MINUS + 1 && g_config.performance < 5) {
        g_config.performance++;
    } else if (action == ACT_PLUS + 1 && g_config.performance > 0) {
        g_config.performance--;
    }
}

/* sntrm.exe 0x419CB0 Menu_update_keyboardconfig, 0x419ED0
 * Menu_click_keyboardconfig. The original chose its quick save and
 * quick load keys here. Ours lists every action that has a key of its
 * own (input.c), in two columns: choosing one waits for a key (Escape or
 * Cancel leaves it), a key another action has swaps the two. The pad's
 * buttons are fixed (controls.md). Restore Defaults is new. */
#define KEYS_PER_COLUMN 6

static void keyboard_screen(void)
{
    int i, n = input_rebindable_count();

    title(TEXT(0x59E));
    for (i = 0; i < n; i++) {
        int column = i / KEYS_PER_COLUMN, y = LIST_TOP + ROW_STEP * (i % KEYS_PER_COLUMN);
        int right = column ? 500 : 200;     /* the labels' right edge */
        const char *key = s.rebinding == i + 1
                              ? "Press a key"
                              : input_key_name(input_key_of(input_rebindable_action(i)));

        text_load_font(MENU_FONT);
        text_draw_right(ox(right), y, input_rebindable_name(i));
        button_text(right + 12, y, key, ACT_ROW + i);
    }
    button_text(30, 340, "Restore Defaults", ACT_RESET);
    button(300, 340, TEXT(0x5A6), ACT_BACK);
}

static void keyboard_choose(int action)
{
    if (s.rebinding) {
        return;
    }
    if (action == ACT_BACK) {
        config_save();
        menu_leave();
    } else if (action == ACT_RESET) {
        input_reset_keys();
    } else if (action >= ACT_ROW && action < ACT_ROW + input_rebindable_count()) {
        s.rebinding = action - ACT_ROW + 1;
    }
}

/* Waiting for a key: it binds the action; Escape, or the pad's Cancel,
 * leaves it as it was. Returns 1 while waiting. */
static int keyboard_rebind_input(void)
{
    int key;

    if (!s.rebinding) {
        return 0;
    }
    key = input_last_key();
    if (key == KEY_ESCAPE || (key == KEY_NONE && input_pressed(INPUT_CANCEL))) {
        s.rebinding = 0;
    } else if (key != KEY_NONE) {
        input_set_key(input_rebindable_action(s.rebinding - 1), key);
        s.rebinding = 0;
    }
    return 1;
}

/* sntrm.exe 0x41A120 Menu_update_returntogame, 0x41A1C0
 * Menu_click_returntogame: only seen when no game runs. */
static void return_screen(void)
{
    title(TEXT(0x712));
    button(285, 273, TEXT(0x713), ACT_BACK);
}

static void return_choose(int action)
{
    if (s.game) {
        s.request = MENU_RESUME;
    } else if (action == ACT_BACK) {
        menu_leave();
    }
}

/* Not in the original, whose credits always scroll at 2 pixels a tick:
 * the speed from the stick, the d-pad or the arrows (down or right
 * faster, up to CREDITS_FAST times; up or left slower, then back), and
 * Confirm held (A, Enter, Space) at least CREDITS_HOLD times. */
#define CREDITS_STEP 2.0f   /* pixels a tick, the original's */
#define CREDITS_FAST 6.0f
#define CREDITS_BACK (-0.5f)
#define CREDITS_HOLD 4.0f
#define CREDITS_DEAD 0.2f

static float credits_speed(void)
{
    float ay = g_input.move_y < 0.0f ? -g_input.move_y : g_input.move_y;
    float ax = g_input.move_x < 0.0f ? -g_input.move_x : g_input.move_x;
    float v = ay >= ax ? g_input.move_y : g_input.move_x;
    float speed = 1.0f;

    if (v > CREDITS_DEAD) {
        speed = 1.0f + (CREDITS_FAST - 1.0f) * (v - CREDITS_DEAD) / (1.0f - CREDITS_DEAD);
    } else if (v < -CREDITS_DEAD) {
        speed = 1.0f + (CREDITS_BACK - 1.0f) * (-v - CREDITS_DEAD) / (1.0f - CREDITS_DEAD);
    }
    if (input_down(INPUT_CONFIRM)) {
        speed = SAN_MAX(speed, CREDITS_HOLD);
    }
    return speed;
}

/* sntrm.exe 0x41A240 Menu_update_showcredits: the lines scroll up 2
 * pixels a tick, fading in and out through the translucency tables at
 * the top and bottom 32 pixels. */
static void credits_screen(void)
{
    int i, lines;
    resource_id first = text_credits(&lines);

    if (game_flag_get(FLAG_FINISHED)) {
        screen_draw_opaque(END_BACKGROUND, 0, ox(0), 0, 0);
    } else {
        int n = graphic_frame_count(CREDITS_ANIMATION);

        screen_draw_opaque(CREDITS_BACKGROUND, 0, ox(0), 0, 0);
        screen_draw(CREDITS_ANIMATION, s.credits_frame / 2, ox(0), 0, 0);
        if (s.ticking) {
            s.credits_frame = n > 0 ? (s.credits_frame + 1) % (2 * n) : 0;
        }
    }
    for (i = 0; i < lines; i++) {
        int y = s.start + LINE_H * i;

        if (y < -24) {
            continue;
        }
        if (y > 480) {
            break;
        }
        if (y + 24 >= 0 && y + 24 < 32) {
            text_set_trans_table(3 - (y + 24) / 8);
        }
        if (y < 480 && y > 448) {
            text_set_trans_table(3 - (479 - y) / 8);
        }
        at(320, y);
        text_draw_resource(first + (u32)i);
        text_set_trans_table(0);
    }
    if (game_flag_get(FLAG_FINISHED) && !s.end_music && !sound_is_playing(END_VOICE)) {
        s.end_music = 1;
        sound_play_music(0, 0);
        if (g_config.music_on) {
            sound_play_music(END_MUSIC, g_sound_music_volume);
        }
        s.music_changed = 1;
    }
    if (s.ticking) {
        s.credits_part += CREDITS_STEP * credits_speed();
        while (s.credits_part >= 1.0f) {
            s.start--;
            s.credits_part -= 1.0f;
        }
        while (s.credits_part <= -1.0f) {
            s.start++;
            s.credits_part += 1.0f;
        }
        if (s.start > CREDITS_START) {
            /* Back no further than where they began. */
            s.start = CREDITS_START;
            s.credits_part = 0.0f;
        }
        if (s.start + LINE_H * lines < -24) {
            close_credits();
        }
    }
}

/* ---- the frame --------------------------------------------------------- */

static void choose(int action)
{
    switch (s.screen) {
    case MENU_MAIN:
        if (action >= ACT_ICON && action < ACT_ICON + MENU_ICONS) {
            choose_icon(action - ACT_ICON);
        }
        break;
    case MENU_NEW_GAME: new_game_choose(action); break;
    case MENU_LOAD_GAME: load_choose(action); break;
    case MENU_SAVE_GAME: save_choose(action); break;
    case MENU_DELETE_GAME: delete_choose(action); break;
    case MENU_MOVIES: movies_choose(action); break;
    case MENU_QUIT: quit_choose(action); break;
    case MENU_TEXT_OPTIONS: text_choose(action); break;
    case MENU_AUDIO_OPTIONS: audio_choose(action); break;
    case MENU_SETTINGS: settings_choose(action); break;
    case MENU_KEYBOARD: keyboard_choose(action); break;
    case MENU_RETURN_TO_GAME: return_choose(action); break;
    default: break;
    }
}

/* Back: Cancel, Escape or B. */
static void back(void)
{
    if (s.screen == MENU_MAIN) {
        if (s.game) {
            s.request = MENU_RESUME;
        }
    } else if (s.confirm) {
        choose(ACT_NO);
    } else if (!s.message) {
        choose(ACT_BACK);
    }
}

/* The choice in the direction pressed, from the one in focus: the
 * nearest ahead, lines across counting double. */
static void move_focus(int dx, int dy)
{
    const struct item *cur = NULL;
    int i, best = -1, best_score = 0;

    for (i = 0; i < s.item_count; i++) {
        if (s.items[i].action == s.focus) {
            cur = &s.items[i];
        }
    }
    if (cur == NULL) {
        if (s.item_count > 0) {
            s.focus = s.items[0].action;
        }
        return;
    }
    for (i = 0; i < s.item_count; i++) {
        const struct item *it = &s.items[i];
        int ddx = (it->x + it->w / 2) - (cur->x + cur->w / 2);
        int ddy = (it->y + it->h / 2) - (cur->y + cur->h / 2);
        int along = dx != 0 ? ddx * dx : ddy * dy;
        int across = dx != 0 ? abs(ddy) : abs(ddx);
        int score;

        if (it == cur || along <= 0) {
            continue;
        }
        score = along + 2 * across;
        if (best < 0 || score < best_score) {
            best = i;
            best_score = score;
        }
    }
    if (best >= 0) {
        s.focus = s.items[best].action;
    }
}

/* The first choice of a screen, for the focus: the first save there is,
 * No in a question, else the first line. */
static int first_focus(void)
{
    int i;

    for (i = 0; i < s.item_count; i++) {
        int a = s.items[i].action;

        if (s.confirm && a == ACT_NO) {
            return a;
        }
        if (!s.confirm && a >= ACT_ROW && a < ACT_ROW + LIST_PAGE
            && (s.screen == MENU_MOVIES || s.screen == MENU_SAVE_GAME
                || s.used[s.start + a - ACT_ROW])) {
            return a;
        }
    }
    if (s.screen == MENU_MAIN && s.current_icon >= 0) {
        return ACT_ICON + s.current_icon;
    }
    return s.item_count > 0 ? s.items[0].action : FOCUS_NONE;
}

static void input(void)
{
    int i;

    if (s.screen == MENU_CREDITS) {
        /* The original leaves on any click or key. Not in the original:
         * Confirm (A, Enter, Space) and the directions set the speed
         * instead (credits_speed); a click, Cancel, the menu button, Skip
         * or another key still leave. */
        int typed = 0;

        for (i = 0; i < g_input.text_count; i++) {
            typed |= g_input.text[i] != ' ';
        }
        if (input_pressed(INPUT_POINTER_PRIMARY) || input_pressed(INPUT_POINTER_SECONDARY)
            || input_pressed(INPUT_CANCEL) || input_pressed(INPUT_MENU)
            || (input_pressed(INPUT_SKIP) && !input_down(INPUT_CONFIRM)) || typed) {
            close_credits();
        }
        return;
    }
    if (s.typing) {
        typing_input();
        return;
    }
    if (keyboard_rebind_input()) {
        return;
    }
    if (input_pointer_mode()) {
        if (input_pressed(INPUT_POINTER_PRIMARY) && s.px >= 0) {
            for (i = s.item_count - 1; i >= 0; i--) {
                const struct item *it = &s.items[i];

                if (s.px >= it->x && s.px <= it->x + it->w && s.py >= it->y
                    && s.py <= it->y + it->h) {
                    choose(it->action);
                    return;
                }
            }
        }
    } else {
        if (input_pressed(INPUT_UP)) move_focus(0, -1);
        if (input_pressed(INPUT_DOWN)) move_focus(0, 1);
        if (input_pressed(INPUT_LEFT)) move_focus(-1, 0);
        if (input_pressed(INPUT_RIGHT)) move_focus(1, 0);
        if (input_pressed(INPUT_CONFIRM) && s.focus != FOCUS_NONE) {
            choose(s.focus);
            return;
        }
    }
    if (input_pressed(INPUT_CANCEL) || input_pressed(INPUT_MENU)) {
        back();
    }
}

/* sntrm.exe 0x41ADE0 Menu_event_updateScreen */
static void draw(void)
{
    s.item_count = 0;
    screen_clear(0);
    if (s.screen == MENU_CREDITS) {
        credits_screen();
        return;
    }
    screen_fill_rect(ox(EYE_LEFT), EYE_TOP, EYE_RIGHT - EYE_LEFT, EYE_BOTTOM - EYE_TOP, 0);
    screen_draw(MENU_BACKGROUND, s.screen == MENU_MAIN, ox(0), 0, 0);
    if (s.screen == MENU_MAIN) {
        draw_icons();
        screen_draw(MENU_EYE, eye_frame(), ox(0), 0, 0);
        return;
    }
    animate_icon(s.screen);
    switch (s.screen) {
    case MENU_NEW_GAME: new_game_screen(); break;
    case MENU_LOAD_GAME: load_screen(); break;
    case MENU_SAVE_GAME: save_screen(); break;
    case MENU_DELETE_GAME: delete_screen(); break;
    case MENU_MOVIES: movies_screen(); break;
    case MENU_QUIT: quit_screen(); break;
    case MENU_TEXT_OPTIONS: text_screen(); break;
    case MENU_AUDIO_OPTIONS: audio_screen(); break;
    case MENU_SETTINGS: settings_screen(); break;
    case MENU_KEYBOARD: keyboard_screen(); break;
    case MENU_RETURN_TO_GAME: return_screen(); break;
    default: break;
    }
    screen_draw_trans(MENU_EYE, eye_frame(), ox(0), 0, 0, 3);
}

enum menu_request menu_frame(u32 now, int *arg)
{
    int screen = s.screen, confirm = s.confirm;

    if (!s.open) {
        return MENU_RESUME;
    }
    s.request = MENU_STAY;
    s.px = s.py = -1;
    if (input_pointer_mode() && g_input.pointer_inside) {
        s.px = g_input.pointer_x - g_screen.origin_x;
        s.py = g_input.pointer_y;
    }
    if (input_pressed(INPUT_TOGGLE_ASPECT) && s.screen != MENU_KEYBOARD) {
        /* Not in the original: the view toggle, as in the game; not where
         * a key is being chosen. The screen is drawn again below. */
        screen_cycle_view();
        if (input_pointer_mode() && g_input.pointer_inside) {
            s.px = g_input.pointer_x - g_screen.origin_x;
        }
    }
    input();
    s.ticking = 0;
    if (now >= s.next_tick) {
        s.ticking = 1;
        s.next_tick = now + TICK_MS;
    }
    if (s.screen != screen || s.confirm != confirm) {
        s.focus = FOCUS_NONE;
    }
    draw();
    if (!input_pointer_mode()) {
        int i, found = 0;

        for (i = 0; i < s.item_count; i++) {
            found |= s.items[i].action == s.focus;
        }
        if (!found) {
            s.focus = first_focus();
            s.item_count = 0;
            draw();     /* lit at once */
        }
    }
    if (s.request == MENU_RESUME || s.request == MENU_NEW || s.request == MENU_EXIT) {
        stop_test_sounds();
    }
    if (s.request == MENU_RESUME || s.request == MENU_NEW) {
        s.open = 0;
        s.screen = MENU_MAIN;
        if (s.music_changed && s.request == MENU_RESUME) {
            sound_play_music(0, 0);
            world_play_music();
        }
    }
    if (arg != NULL) {
        *arg = s.request_arg;
    }
    return s.request;
}

/* sntrm.exe 0x419C50 Menu_setupMusic: the menu's own music when no game
 * runs, else the scene's goes on. */
static void setup_music(void)
{
    sound_stop_all();
    s.sound = 0;
    if (!s.game) {
        s.music = MENU_MUSIC;
        if (g_config.music_on) {
            sound_play_music(MENU_MUSIC, g_sound_music_volume);
        }
        s.music_changed = 1;
    } else {
        s.music = 0;    /* the scene's, playing */
        s.music_changed = 0;
    }
}

void menu_open(int game)
{
    s.open = 1;
    s.game = game;
    s.blink = 0;
    s.screen = MENU_MAIN;
    s.current_icon = -1;
    s.hovering = 0;
    s.confirm = s.message = s.typing = 0;
    s.focus = FOCUS_NONE;
    s.next_tick = 0;
    setup_music();
    set_cursor(MENU_CURSOR);
    screen_clear(0);
    menu_look();
    cursor_show();
}

void menu_close(void)
{
    stop_test_sounds();
    s.open = 0;
    s.screen = MENU_MAIN;
}

void menu_show(void)
{
    menu_open(0);
    s.screen = MENU_CREDITS;
    s.start = CREDITS_START;
    s.credits_part = 0.0f;
    s.credits_frame = 0;
    credits_setup();
}

void menu_open_screen(enum menu_screen screen)
{
    if (screen >= 0 && screen < MENU_ICONS) {
        choose_icon(screen);
    }
}

int menu_active(void)
{
    return s.open;
}

void menu_after_movie(void)
{
    set_cursor(MENU_CURSOR_EYE);
    screen_clear(0);
    menu_look();
    cursor_show();
}

void menu_load_failed(void)
{
    s.message = 1;
    s.message_ticks = 0;
}

int menu_shows_cursor(void)
{
    return s.open && !cursor_hidden() && s.screen != MENU_CREDITS && !s.typing;
}

int menu_screen_from_name(const char *name)
{
    static const char *const names[MENU_ICONS] = {
        "new", "load", "save", "delete", "movies", "quit",
        "text", "audio", "settings", "keyboard", "return", "credits",
    };
    int i;

    if (strcmp(name, "main") == 0) {
        return MENU_MAIN;
    }
    for (i = 0; i < MENU_ICONS; i++) {
        if (strcmp(name, names[i]) == 0) {
            return i;
        }
    }
    return -2;
}

void menu_fixed_screens(void (*add)(u32 image, int frame, u32 palette, int keyed))
{
    add(MENU_BACKGROUND, 0, MENU_PALETTE, 1);   /* behind a screen */
    add(MENU_BACKGROUND, 1, MENU_PALETTE, 1);   /* the main menu, with the icons */
    add(CREDITS_BACKGROUND, 0, CREDITS_PALETTE, 0);
    add(END_BACKGROUND, 0, END_PALETTE, 0);
}
