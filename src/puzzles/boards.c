/*
 * boards.c - puzzles 6, 7 and 8, the boards (chapter 5): "salvation",
 * "the youth" and "key hides to".
 *
 * Letters lie about a board, under a riddle that a voice reads. A click
 * on a letter puts it in the next slot under the board; once every
 * letter is down, a click on a slot picks it and a click on another
 * swaps the two. The right word sets the board's flag (281 to 283).
 *
 * The three are the same routines over different data (Puzzle_Board-
 * Salvation_*, Puzzle_BoardYouth_*, Puzzle_BoardKeyHidesTo_*). Their
 * differences are in struct board. Each routine below stands for its
 * three copies:
 *
 *   salvation           youth               key hides to
 *   0x427680 handleEvent 0x427E60          0x4285D0
 *   0x4278D0 activate   0x428010            0x428780
 *   0x427920 drawText   0x428060            0x4287D0
 *   0x4279A0 mouseLeftDown 0x4280E0         0x428850
 *   0x427A60 findRect   0x4281C0            0x428940
 *   0x427AD0 mouseLeftDownSlots 0x428230    0x4289B0
 *   0x427B60 update     0x4282D0            0x428A50
 *   0x427C50 playSound  0x4283C0            0x428B40
 *   0x427CC0 updateCursor 0x428430          0x428BB0
 *   0x427DF0 checkMouse 0x428560            0x428CE0
 *
 * (sntrm.exe 0x427E60 Puzzle_BoardYouth_handleEvent, sntrm.exe 0x4285D0
 * Puzzle_BoardKeyHidesTo_handleEvent and the others above.)
 */

#include <string.h>

#include "puzzle.h"
#include "puzzle_int.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "screen.h"
#include "sound.h"
#include "speech.h"
#include "text.h"
#include "world.h"

/* A letter on the board: 12 x 18 from (x, y). */
struct letter {
    char c;
    int x, y;
};

struct board {
    int background;             /* the graphic */
    int flag;                   /* set when solved */
    const char *answer;         /* what the slots must read */
    int max;                    /* the text's length, two bytes a slot */
    int right;                  /* the slots end before this x */
    int gap1, gap2;             /* a word ends here: two spaces */
    const struct letter *letters;
    int letter_count;
    const int *lines;           /* the riddle: text and voice, by index */
    int line_count;
};

/* sntrm.exe 0x442850, 0x4428C0 and 0x442930 g_puzzle_board*_charMap:
 * { c, x, y } a letter. The youth's map ends with an empty entry at
 * (0, 0), and "key hides to"'s with two: a click there put a 0 into the
 * slots, cutting the text short. They are left out. */
static const struct letter salvation_letters[] = {
    { 'I', 61, 53 }, { 'S', 322, 53 }, { 'A', 529, 86 }, { 'L', 256, 117 }, { 'V', 251, 151 },
    { 'A', 66, 199 }, { 'T', 436, 229 }, { 'O', 172, 262 }, { 'N', 393, 296 }
};
static const struct letter youth_letters[] = {
    { 'E', 64, 55 }, { 'U', 26, 69 }, { 'T', 135, 102 }, { 'O', 57, 134 }, { 'H', 417, 152 },
    { 'T', 223, 181 }, { 'H', 497, 198 }, { 'Y', 435, 231 }
};
static const struct letter key_letters[] = {
    { 'I', 30, 53 }, { 'E', 212, 71 }, { 'D', 31, 103 }, { 'H', 447, 134 }, { 'S', 240, 151 },
    { 'E', 95, 167 }, { 'O', 372, 182 }, { 'K', 210, 215 }, { 'Y', 440, 247 }, { 'T', 479, 262 }
};

/* sntrm.exe 0x446B30, 0x446B50 and 0x446B68 g_puzzleBoard*_sound-
 * Resources: { index, played }. Text 0x8000042C + index, voice
 * 0x80040961 + index. */
#define BOARD_TEXTS 0x8000042Cu
#define BOARD_VOICES 0x80040961u
#define SOLVED_LINE (SPEECH_MAX_SOUNDS + 1u)    /* Max, as a word is right */

static const int salvation_lines[] = { 0, 1, 2 };
static const int youth_lines[] = { 3, 4 };
static const int key_lines[] = { 5, 6, 7 };

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static const struct board boards[3] = {
    { 31, 281, "S A L V A T I O N ", 18, 431, -1, -1, salvation_letters,
      COUNT(salvation_letters), salvation_lines, COUNT(salvation_lines) },
    { 55, 282, "T H E   Y O U T H ", 18, 431, 6, -1, youth_letters, COUNT(youth_letters),
      youth_lines, COUNT(youth_lines) },
    { 56, 283, "K E Y   H I D E S   T O ", 24, 503, 6, 18, key_letters, COUNT(key_letters),
      key_lines, COUNT(key_lines) }
};

/* Each board's state: g_puzzle_board*_charsUsed, _solvedText and
 * _textPos (0x45A8D8, 0x45A914, 0x45A958 ...), kept between visits. */
static struct {
    int used[12];
    char text[28];
    int pos;
} s_state[3];

/* sntrm.exe 0x442820 g_puzzleBoardSalvation_soundResourceIndex: Max's
 * comments on the word "A N A L ", 0x80030000 + n. */
static const int anal_sounds[11] = { 5, 6, 7, 10, 11, 28, 29, 30, 31, 32, 36 };

/* Shared: g_puzzleBoard_selectedSlot (0x456958), _solved (0x4569B8),
 * g_puzzle_board_data_text (0x4569C0), g_puzzle_Board_soundResourceId,
 * the cursor's rectangle (g_puzzleBoard*_rectIndex) and which lines
 * were heard. */
static struct {
    int b;
    int selected;
    int solved;
    char riddle[1024];
    resource_id voice;
    int rect;
    int played[3];
} s;

static const struct board *board(void)
{
    return &boards[s.b];
}

/* sntrm.exe 0x427830 Puzzle_stopSound: the voice cut short. Returns 1
 * when it was playing. */
static int stop_voice(void)
{
    if (s.voice != 0 && sound_is_playing(s.voice)) {
        sound_stop_every(s.voice);
        return 1;
    }
    return 0;
}

/* sntrm.exe 0x427A60 Puzzle_BoardSalvation_findRect: a letter not used
 * yet, or -1. */
static int find_letter(int x, int y)
{
    const struct board *b = board();
    int i;

    for (i = 0; i < b->letter_count; i++) {
        const struct letter *l = &b->letters[i];

        if (x >= l->x && x < l->x + 12 && y >= l->y && y < l->y + 18 && !s_state[s.b].used[i]) {
            return i;
        }
    }
    return -1;
}

/* The slot under (x, y): a letter's place (an even byte) holding a
 * letter, or -1 (Puzzle_Board*_checkMouse, _mouseLeftDownSlots). */
static int find_slot(int x, int y)
{
    int k;
    char c;

    if (y < 360 || y >= 376 || x < 215 || x >= board()->right) {
        return -1;
    }
    k = (x - 215) / 12;
    if (k % 2 != 0) {
        return -1;
    }
    c = s_state[s.b].text[k];
    return c != 0 && c != ' ' ? k : -1;
}

/* sntrm.exe 0x427CC0 Puzzle_BoardSalvation_updateCursor: graphic 33
 * bouncing over a letter or a slot (with 34 elsewhere on the board), 34
 * over the slots once solved. */
static void update_cursor(void)
{
    struct cursor_info info;
    resource_id c33 = puzzle_graphic(33), c34 = puzzle_graphic(34);
    int index;

    cursor_get_info(&info);
    if (g_puzzle_y <= 350) {
        index = find_letter(g_puzzle_x, g_puzzle_y);
        if (index == -1) {
            if (info.id != c34) {
                s.rect = -1;
                cursor_set(c34, 0, graphic_frame_count(c34), 0, CURSOR_ANIM_BOUNCE);
            }
            return;
        }
    } else if (game_flag_get(board()->flag)) {
        if (info.id != c34) {
            cursor_set(c34, 0, graphic_frame_count(c34), 0, CURSOR_ANIM_BOUNCE);
        }
        return;
    } else {
        index = find_slot(g_puzzle_x, g_puzzle_y) >= 0 ? -3 : -1;
        if (index == -1) {
            if (info.id != c33 || s.rect != -1) {
                s.rect = -1;
                cursor_set(c33, 0, graphic_frame_count(c33), 0, CURSOR_ANIM_NONE);
            }
            return;
        }
    }
    if (info.id != c33 || index != s.rect) {
        s.rect = index;
        cursor_set(c33, 0, graphic_frame_count(c33), 0, CURSOR_ANIM_BOUNCE);
    }
}

/* sntrm.exe 0x427C50 Puzzle_BoardSalvation_playSound: the riddle's
 * lines, one after the other, each once a visit. */
static void play_lines(void)
{
    const struct board *b = board();
    int i;

    for (i = 0; i < b->line_count && s.played[i]; i++) {
    }
    if (i == b->line_count) {
        return;
    }
    if (s.voice == 0 || !sound_is_playing(s.voice)) {
        s.voice = BOARD_VOICES + (u32)b->lines[i];
        sound_play(s.voice, 0, g_sound_voice_volume, 0);
        s.played[i] = 1;
    }
}

/* sntrm.exe 0x427B60 Puzzle_BoardSalvation_update */
static void board_frame(void)
{
    update_cursor();
    if (!s.solved) {
        play_lines();
    }
    if (!game_flag_get(board()->flag) && strcmp(s_state[s.b].text, board()->answer) == 0) {
        if (s.solved) {
            if (!sound_is_playing(SOLVED_LINE)) {
                game_flag_set(board()->flag);
                cursor_show();
                puzzle_exit();
            }
        } else {
            s.solved = 1;
            cursor_hide();
            stop_voice();
            sound_play(SOLVED_LINE, 0, g_sound_voice_volume, 0);
        }
    }
}

/* sntrm.exe 0x4278D0 Puzzle_BoardSalvation_activate and 0x427920
 * _drawText: the board, the riddle, and the slots (the one picked 10
 * lower). */
static void board_draw(void)
{
    int k, x;

    screen_draw_opaque(puzzle_graphic(board()->background), 0, g_screen.origin_x, 0, 0);
    text_load_font(puzzle_graphic(35));
    text_draw_wrapped(0, 99, TEXT_ALIGN_CENTER, g_screen.origin_x + 25, 50, 16, 590, s.riddle);
    for (k = 0, x = 215; x < board()->right && s_state[s.b].text[k] != 0; k += 2, x += 24) {
        text_set_position(g_screen.origin_x + x, s.selected != k ? 360 : 370);
        text_draw_char((u8)s_state[s.b].text[k]);
    }
}

/* WM_ASYLUM_INIT (Puzzle_BoardSalvation_handleEvent 0x427680): the
 * riddle's text, all of its lines. */
static void board_init(int b)
{
    int i;

    s.b = b;
    s.rect = -2;
    s.selected = -1;
    s.solved = 0;
    screen_load_palette(puzzle_graphic(32));
    text_load_font(puzzle_graphic(35));
    s.riddle[0] = 0;
    for (i = 0; i < boards[b].line_count; i++) {
        const char *t = text_get(BOARD_TEXTS + (u32)boards[b].lines[i]);
        size_t n = strlen(s.riddle);

        s.played[i] = 0;
        if (t != NULL && n + strlen(t) + 2 < sizeof(s.riddle)) {
            strcpy(s.riddle + n, t);
            strcat(s.riddle, " ");
        }
    }
    s.voice = 0;
    cursor_show();
}

static void salvation_init(void) { board_init(0); }
static void youth_init(void) { board_init(1); }
static void key_init(void) { board_init(2); }

/* sntrm.exe 0x4279A0 Puzzle_BoardSalvation_mouseLeftDown and 0x427AD0
 * _mouseLeftDownSlots. A letter goes into the next slot; a word's end
 * takes a slot of its own. Under the board, until solved, a slot is
 * picked, and a second one swaps with it. */
static void board_mouse_down(int x, int y)
{
    const struct board *b = board();
    char *text = s_state[s.b].text;
    int *pos = &s_state[s.b].pos;

    if (y <= 350) {
        int i = find_letter(x, y);

        if (i != -1 && *pos < b->max) {
            s_state[s.b].used[i] = 1;
            s.selected = -1;
            text[(*pos)++] = b->letters[i].c;
            text[(*pos)++] = ' ';
            if (*pos == b->gap1 || *pos == b->gap2) {
                text[(*pos)++] = ' ';
                text[(*pos)++] = ' ';
            }
        }
    } else if (!game_flag_get(b->flag)) {
        int k = find_slot(x, y);

        if (k >= 0) {
            if (s.selected == -1) {
                s.selected = k;
            } else {
                char c = text[k];

                text[k] = text[s.selected];
                text[s.selected] = c;
                s.selected = -1;
            }
        }
    }
}

static void board_mouse_up(void)
{
}

/* The right button: the voice stops first; then back to the scene.
 * Salvation's board has Max comment on one word (sntrm.exe 0x427860
 * Puzzle_BoardSalvation_checkANAL). */
static void board_leave(void)
{
    if (stop_voice()) {
        return;
    }
    if (s.b == 0 && strcmp(s_state[0].text, "A N A L ") == 0) {
        sound_play(SPEECH_MAX_SOUNDS + (u32)anal_sounds[game_rand() % 11], 0, g_sound_voice_volume, 0);
    }
    puzzle_exit();
}

/* The pad's focus: the letters (absent once used), then the slots. */
static void board_target(int i, int *x, int *y)
{
    const struct board *b = board();

    if (i < b->letter_count) {
        if (s_state[s.b].used[i]) {
            *x = *y = PUZZLE_NO_TARGET;
        } else {
            *x = b->letters[i].x + 6;
            *y = b->letters[i].y + 9;
        }
        return;
    }
    i = 2 * (i - b->letter_count);
    if (i >= b->max || s_state[s.b].text[i] == 0 || s_state[s.b].text[i] == ' '
        || game_flag_get(b->flag)) {
        *x = *y = PUZZLE_NO_TARGET;
        return;
    }
    *x = 215 + 12 * i + 6;
    *y = 368;
}

const struct puzzle g_puzzle_board_salvation = {
    "the salvation board", salvation_init, board_frame, board_draw, board_mouse_down,
    board_mouse_up, board_leave, board_target, 9 + 9
};
const struct puzzle g_puzzle_board_youth = {
    "the youth board", youth_init, board_frame, board_draw, board_mouse_down, board_mouse_up,
    board_leave, board_target, 8 + 9
};
const struct puzzle g_puzzle_board_key = {
    "the key hides to board", key_init, board_frame, board_draw, board_mouse_down,
    board_mouse_up, board_leave, board_target, 10 + 12
};

/* Puzzle_Wheel_reset's part (0x428D50): the boards empty. */
void puzzle_boards_reset(void)
{
    memset(s_state, 0, sizeof(s_state));
}

/* The boards in the save files' puzzle block: for each, charsUsed (one
 * int per entry of its charMap: 9, 9 and 12), solvedText (20, 20 and
 * 28 bytes) and textPos. Salvation from 0x45A8D8, youth from 0x45A914,
 * "key hides to" from 0x45A958; the textPos symbols are at 0x45A910,
 * 0x45A94C and 0x45A9A4. */
static const struct {
    int used, used_count, text, text_size, pos;
} s_block[3] = {
    { PUZZLE_AT(0x45A8D8), 9, PUZZLE_AT(0x45A8FC), 20, PUZZLE_AT(0x45A910) },
    { PUZZLE_AT(0x45A914), 9, PUZZLE_AT(0x45A938), 20, PUZZLE_AT(0x45A94C) },
    { PUZZLE_AT(0x45A958), 12, PUZZLE_AT(0x45A988), 28, PUZZLE_AT(0x45A9A4) }
};
SAN_STATIC_ASSERT(sizeof(s_state[0].text) >= 28, boards_text_fits);

void puzzle_boards_save(u8 *b)
{
    int i, j;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < s_block[i].used_count; j++) {
            wr_s32(b + s_block[i].used + 4 * j, s_state[i].used[j]);
        }
        memcpy(b + s_block[i].text, s_state[i].text, (size_t)s_block[i].text_size);
        wr_s32(b + s_block[i].pos, s_state[i].pos);
    }
}

void puzzle_boards_load(const u8 *b)
{
    int i, j;

    memset(s_state, 0, sizeof(s_state));
    for (i = 0; i < 3; i++) {
        for (j = 0; j < s_block[i].used_count; j++) {
            s_state[i].used[j] = rd_s32(b + s_block[i].used + 4 * j);
        }
        memcpy(s_state[i].text, b + s_block[i].text, (size_t)s_block[i].text_size);
        s_state[i].text[s_block[i].text_size - 1] = 0;
        s_state[i].pos = rd_s32(b + s_block[i].pos);
        if (s_state[i].pos < 0 || s_state[i].pos >= s_block[i].text_size) {
            s_state[i].pos = 0;
        }
    }
}
