/*
 * tictactoe.c - puzzle 2, tic tac toe (chapter 2, script 24).
 *
 * The player is X and the machine O; the field is 3 x 3 seen in
 * perspective, field 0 at the bottom left. Flag 114: X won; flag 215:
 * O won.
 */

#include <stdlib.h>
#include <string.h>

#include "puzzle.h"
#include "puzzle_int.h"
#include "cursor.h"
#include "game.h"
#include "screen.h"
#include "sound.h"
#include "world.h"

enum { FLAG_X_WON = 114, FLAG_O_WON = 215 };

/* 0x45A2A0 .. 0x45A2D8 and around (g_puzzle_tictactoe_*). */
static struct {
    int ticker;
    int frame_index;
    int frame_count;
    int last_marked;            /* the field whose mark is drawn in, or -1 */
    int need_init;              /* the game is over */
    int strike;                 /* which line is struck out, or -1 */
    int counter;                /* frames until the puzzle ends */
    int counter2;               /* the diagonals' parts drawn */
    char field[9];
    int moves[24];              /* g_puzzle_tictactoe_field: where O may go */
    int move_count;             /* g_puzzle_tictactoe_emptyCount */
} s;

/* What this frame draws over the background, in order. */
static struct {
    int n, frame, x, y;
} s_draws[16];
static int s_draw_count;

static void draw(int n, int frame, int x, int y)
{
    if (s_draw_count < (int)(sizeof(s_draws) / sizeof(s_draws[0]))) {
        s_draws[s_draw_count].n = n;
        s_draws[s_draw_count].frame = frame;
        s_draws[s_draw_count].x = x;
        s_draws[s_draw_count].y = y;
        s_draw_count++;
    }
}

static void play(int n)
{
    sound_play(puzzle_sound(n), 0, g_sound_sfx_volume - 100, 0);
}

/* sntrm.exe 0x456478: set by WM_ASYLUM_INIT, four points a field. */
static const int field_points[9 * 4][2] = {
    { 27, 381 },  { 172, 368 }, { 190, 474 }, { 36, 476 },
    { 176, 362 }, { 294, 328 }, { 331, 456 }, { 191, 472 },
    { 304, 327 }, { 426, 306 }, { 457, 440 }, { 340, 460 },
    { 26, 257 },  { 151, 238 }, { 169, 356 }, { 27, 373 },
    { 162, 234 }, { 275, 214 }, { 299, 321 }, { 173, 355 },
    { 283, 210 }, { 403, 173 }, { 437, 294 }, { 305, 317 },
    { 22, 120 },  { 132, 126 }, { 146, 223 }, { 25, 247 },
    { 144, 119 }, { 247, 87 },  { 268, 205 }, { 159, 222 },
    { 259, 84 },  { 380, 73 },  { 405, 169 }, { 281, 201 }
};

/* sntrm.exe 0x420090 Puzzle_TicTacToe_initPositions: where the marks
 * are drawn. */
static const int field_positions[9][2] = {
    { 62, 367 }, { 193, 343 }, { 329, 319 },
    { 38, 247 }, { 167, 217 }, { 296, 193 },
    { 19, 121 }, { 147, 98 },  { 269, 70 }
};

/* sntrm.exe 0x420140 Puzzle_TicTacToe_initField */
static void init_field(void)
{
    s.counter2 = 0;
    memset(s.field, ' ', sizeof(s.field));
}

/* sntrm.exe 0x420160 Puzzle_TicTacToe_countEmptyFields */
static int count_empty_fields(void)
{
    int i;

    s.move_count = 0;
    for (i = 0; i < 9; i++) {
        if (s.field[i] == ' ') {
            s.moves[s.move_count++] = i;
        }
    }
    return s.move_count != 0;
}

/* sntrm.exe 0x4201A0 Puzzle_TicTacToe_placeOpponentMark */
static void place_opponent_mark(void)
{
    int r = game_rand();

    s.frame_index = 0;
    s.last_marked = s.moves[r % s.move_count];
    s.field[s.last_marked] = 'O';
    play(12);
}

/* sntrm.exe 0x4201F0 Puzzle_TicTacToe_checkField: the X and O on a
 * line. Status 1: only one of `mark`'s; 2: two of the other's, none of
 * `mark`'s. */
static void check_field(int a, int b, int c, char mark, int *count_x, int *count_o, int *status)
{
    *count_x = (s.field[a] == 'X') + (s.field[b] == 'X') + (s.field[c] == 'X');
    *count_o = (s.field[a] == 'O') + (s.field[b] == 'O') + (s.field[c] == 'O');
    *status = 0;
    if (mark == 'O' ? *count_o == 1 && *count_x == 0 : mark == 'X' && *count_o == 0 && *count_x == 1) {
        *status = 1;
    }
    if (mark == 'O' ? *count_o == 0 && *count_x == 2 : mark == 'X' && *count_o == 2 && *count_x == 0) {
        *status = 2;
    }
}

/* The eight lines, in the order Puzzle_TicTacToe_checkWinning* look at
 * them; checkWinnerHelper and checkFields go down the columns the other
 * way (2, 5, 8) and checkFields takes the last diagonal as 2, 4, 6. */
static const int lines[8][3] = {
    { 0, 1, 2 }, { 3, 4, 5 }, { 6, 7, 8 }, { 0, 3, 6 },
    { 8, 5, 2 }, { 0, 4, 8 }, { 4, 1, 7 }, { 4, 6, 2 }
};

/* sntrm.exe 0x4202D0 Puzzle_TicTacToe_checkWinnerHelper: 1 when X has a
 * line, -1 when O has, 0 otherwise. */
static int check_winner_helper(void)
{
    /* The lines as it checks them, the strike for X (O's is 8 more), and
     * how many frames the strike has. */
    static const struct {
        int a, b, c, strike, frames;
    } wins[8] = {
        { 0, 1, 2, 1, 14 }, { 3, 4, 5, 2, 14 }, { 6, 7, 8, 3, 14 }, { 0, 3, 6, 4, 10 },
        { 1, 4, 7, 5, 10 }, { 2, 5, 8, 6, 10 }, { 0, 4, 8, 8, 4 },  { 6, 4, 2, 7, 4 }
    };
    int i, count_x, count_o, status;

    for (i = 0; i < 8; i++) {
        check_field(wins[i].a, wins[i].b, wins[i].c, 'O', &count_x, &count_o, &status);
        if (count_x == 3 || count_o == 3) {
            s.strike = wins[i].strike + (count_o == 3 ? 8 : 0);
            s.frame_count = wins[i].frames;
            s.frame_index = 0;
            return count_x == 3 ? 1 : -1;
        }
    }
    return 0;
}

/* sntrm.exe 0x420610 Puzzle_TicTacToe_checkWinner */
static int check_winner(void)
{
    int w;

    if (s.need_init == 1) {
        return 1;
    }
    w = check_winner_helper();
    if (w == 0) {
        return 0;
    }
    game_flag_set(w == 1 ? FLAG_X_WON : FLAG_O_WON);
    s.ticker = 30;
    return 1;
}

/* sntrm.exe 0x421160 Puzzle_TicTacToe_checkPosition: the first empty
 * one, else the last. */
static int check_position(int a, int b, int c)
{
    if (s.field[a] == ' ') return a;
    return s.field[b] == ' ' ? b : c;
}

/* sntrm.exe 0x4213F0 Puzzle_TicTacToe_checkWinningX (mark 'X': where O
 * completes a line) and 0x421180 Puzzle_TicTacToe_checkWinningO (mark
 * 'O': where X would). */
static int check_winning(char mark)
{
    int i, count_x, count_o, status;

    s.move_count = 0;
    for (i = 0; i < 8; i++) {
        check_field(lines[i][0], lines[i][1], lines[i][2], mark, &count_x, &count_o, &status);
        if (status == 2) {
            s.moves[s.move_count++] = check_position(lines[i][0], lines[i][1], lines[i][2]);
        }
    }
    return s.move_count != 0;
}

/* sntrm.exe 0x420F10 Puzzle_TicTacToe_updatePositions: on a line with
 * one O, the two fields beside each mark. */
static void update_positions(int a, int b, int c)
{
    if (s.field[a] != ' ') {
        s.moves[s.move_count++] = b;
        s.moves[s.move_count++] = c;
    }
    if (s.field[b] != ' ') {
        s.moves[s.move_count++] = a;
        s.moves[s.move_count++] = c;
    }
    if (s.field[c] != ' ') {
        s.moves[s.move_count++] = b;
        s.moves[s.move_count++] = a;
    }
}

/* sntrm.exe 0x420F80 Puzzle_TicTacToe_checkFieldsUpdatePositions */
static int check_fields_update_positions(void)
{
    int i, count_x, count_o, status;

    s.move_count = 0;
    for (i = 0; i < 8; i++) {
        check_field(lines[i][0], lines[i][1], lines[i][2], 'O', &count_x, &count_o, &status);
        if (status == 1) {
            update_positions(lines[i][0], lines[i][1], lines[i][2]);
        }
    }
    return s.move_count != 0;
}

/* sntrm.exe 0x420C20 Puzzle_TicTacToe_checkFields: every field of the
 * empty lines. */
static int check_fields(void)
{
    static const int empty_lines[8][3] = {
        { 0, 1, 2 }, { 3, 4, 5 }, { 6, 7, 8 }, { 0, 3, 6 },
        { 1, 4, 7 }, { 2, 5, 8 }, { 0, 4, 8 }, { 6, 4, 2 }
    };
    int i, count_x, count_o, status;

    s.move_count = 0;
    for (i = 0; i < 8; i++) {
        check_field(empty_lines[i][0], empty_lines[i][1], empty_lines[i][2], 'O', &count_x, &count_o,
                    &status);
        if (count_x == 0 && count_o == 0) {
            s.moves[s.move_count++] = empty_lines[i][0];
            s.moves[s.move_count++] = empty_lines[i][1];
            s.moves[s.move_count++] = empty_lines[i][2];
        }
    }
    return s.move_count != 0;
}

/* sntrm.exe 0x421660 Puzzle_TicTacToe_check: where O may go (win, block,
 * add to its own line, start an empty one, any field). 0 when the field
 * is full. */
static int check(void)
{
    if (s.need_init == 1) {
        return 0;
    }
    if (check_winning('X') || check_winning('O') || check_fields_update_positions() || check_fields()
        || count_empty_fields()) {
        return 1;
    }
    if (s.counter == 0) {
        cursor_show();
    }
    s.need_init = 1;
    return 0;
}

/* sntrm.exe 0x420660 Puzzle_TicTacToe_drawField's strike: the graphic
 * and its places (three for the diagonals, drawn one after the other). */
static void draw_strike(void)
{
    static const struct {
        int n, x, y;
    } rows[16] = {
        { 5, 38, 345 }, { 5, 17, 226 },  { 5, 1, 104 },    { 6, 43, 117 },
        { 6, 176, 104 }, { 6, 299, 85 }, { 8, 30, 149 },   { 10, 69, 66 },
        { 4, 38, 345 }, { 4, 17, 226 },  { 4, 1, 104 },    { 11, 43, 117 },
        { 11, 176, 104 }, { 11, 299, 85 }, { 7, 30, 149 }, { 9, 69, 66 }
    };
    static const int diagonal[2][3][2] = {
        { { 30, 149 }, { 180, 249 }, { 330, 349 } },    /* 7, 15 */
        { { 69, 66 }, { -22, 220 }, { -110, 370 } }     /* 8, 16 */
    };
    int k = s.strike, diag = k == 7 || k == 15 ? 0 : k == 8 || k == 16 ? 1 : -1;

    if (k >= 1 && k <= 16) {
        int n = rows[k - 1].n;

        if (diag < 0) {
            draw(n, s.frame_index, rows[k - 1].x, rows[k - 1].y);
        } else {
            int part = SAN_MIN(s.counter2, 2), i;

            for (i = 0; i < part; i++) {
                draw(n, 6, diagonal[diag][i][0], diagonal[diag][i][1]);
            }
            draw(n, s.frame_index, diagonal[diag][part][0], diagonal[diag][part][1]);
        }
    }
    if (s.frame_index >= s.frame_count) {
        if (diag >= 0 && s.counter2 < 2) {
            s.frame_index = 0;
            s.counter2++;
        }
    } else {
        s.frame_index++;
    }
    if (s.counter == 0) {
        s.counter = 30;
    }
}

/* sntrm.exe 0x420660 Puzzle_TicTacToe_drawField. 1 when the puzzle
 * ended. */
static int draw_field(void)
{
    int i;

    if (s.counter > 0) {
        s.counter--;
        if (s.counter < 2) {
            cursor_show();
            puzzle_exit();
            s.counter = 0;
            return 1;
        }
    }
    for (i = 0; i < 9; i++) {
        char mark = s.field[i];

        if (s.last_marked == i) {
            if (mark == 'O' || mark == 'X') {
                draw(mark == 'O' ? 2 : 1, s.frame_index, field_positions[i][0], field_positions[i][1]);
            }
            if (s.frame_index++ > 13 && s.field[i] == 'X') {
                s.last_marked = -1;
                s.frame_index = 0;
                s.ticker = 1;
                if (check_winner()) {
                    s.need_init = 1;
                }
            }
            if (s.frame_index > 12 && s.field[i] == 'O') {
                s.last_marked = -1;
                s.frame_index = 0;
                if (!check_winner() || !check_winner_helper()) {
                    cursor_show();
                }
            }
        } else if (mark == 'O' || mark == 'X') {
            draw(mark == 'O' ? 2 : 1, mark == 'O' ? 12 : 14, field_positions[i][0], field_positions[i][1]);
        }
    }
    if (s.last_marked == -1 && check_winner()) {
        s.need_init = 1;
    }
    if (s.strike > 0 && s.ticker == 0) {
        draw_strike();
    }
    draw(17, 0, 0, 0);
    return 0;
}

/* sntrm.exe 0x4223C0 Puzzle_TicTacToe_update */
static void ttt_frame(void)
{
    s_draw_count = 0;
    if (s.ticker != 0) {
        s.ticker++;
        if (s.ticker <= 25) {
            if (s.ticker > 20) {
                if (check() == 1) {
                    place_opponent_mark();
                }
                s.ticker = 0;
            }
        } else if (s.ticker > 40) {
            play(13);
            s.ticker = 0;
        }
    }
    if (draw_field()) {
        return;
    }
    world_update_ambient();
}

static void ttt_draw(void)
{
    int i;

    screen_draw_opaque(puzzle_graphic(0), 0, g_screen.origin_x, 0, 0);
    for (i = 0; i < s_draw_count; i++) {
        puzzle_draw_graphic(s_draws[i].n, s_draws[i].frame, s_draws[i].x, s_draws[i].y);
    }
}

/* sntrm.exe 0x422570 Puzzle_TicTacToe_handleEvent's WM_ASYLUM_INIT */
static void ttt_init(void)
{
    s.ticker = 0;
    game_flag_clear(FLAG_X_WON);
    game_flag_clear(FLAG_O_WON);
    s.frame_index = 0;
    s.last_marked = -1;
    s.need_init = 0;
    s.strike = -1;
    screen_load_palette(puzzle_graphic(3));
    cursor_show();
    cursor_show();
    cursor_set(puzzle_graphic(12), 0, 4, 4, CURSOR_ANIM_LOOP);
    init_field();
    s_draw_count = 0;
}

/* sntrm.exe 0x422460 Puzzle_TicTacToe_mouseLeft. (No click arrives
 * while a mark is drawn in: the cursor is hidden.) */
static void ttt_mouse_down(int x, int y)
{
    int i;

    if (game_flag_get(FLAG_O_WON) || game_flag_get(FLAG_X_WON)) {
        cursor_show();
        cursor_show();
        puzzle_exit();
        return;
    }
    if (s.need_init) {
        s.need_init = 0;
        s.frame_index = 0;
        s.last_marked = -1;
        s.strike = -1;
        init_field();
        return;
    }
    for (i = 0; i < 9; i++) {
        if (puzzle_hit_test(field_points, x, y, 4 * i) == 1 && s.field[i] == ' ') {
            play(11);
            s.field[i] = 'X';
            s.last_marked = i;
            s.frame_index = 0;
            cursor_hide();
        }
    }
}

static void ttt_mouse_up(void)
{
}

/* The right button (Puzzle_exit) or a key (straight back to the scene). */
static void ttt_leave(void)
{
    puzzle_exit();
}

/* The pad's focus: each field's centre. */
static void ttt_target(int i, int *x, int *y)
{
    int k;

    *x = *y = 0;
    for (k = 0; k < 4; k++) {
        *x += field_points[4 * i + k][0];
        *y += field_points[4 * i + k][1];
    }
    *x /= 4;
    *y /= 4;
}

const struct puzzle g_puzzle_tictactoe = {
    "tic tac toe", ttt_init, ttt_frame, ttt_draw, ttt_mouse_down, ttt_mouse_up, ttt_leave, ttt_target, 9
};
