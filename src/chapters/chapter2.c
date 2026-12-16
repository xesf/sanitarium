/*
 * chapter2.c - chapter 2's own code (SCN.006): the creatures that swarm
 * the player (actors 13 .. 20, their shadows 22 .. 29), the big one
 * (actor 11), the player's blows, and the villagers' sounds.
 *
 * The original keeps their state in one block of globals, read through
 * several names: dword_543540, g_data (0x543564), g_actorData (0x543598)
 * and g_actorData2 (0x543660). They overlap, so here they are views of
 * one array (see NOTES.md, "Chapter 2").
 */

#include <math.h>
#include <stdlib.h>

#include "chapter_int.h"
#include "chapter2.h"
#include "actor.h"
#include "cursor.h"
#include "game.h"
#include "graphic.h"
#include "scene.h"
#include "script.h"
#include "sound.h"
#include "speech.h"
#include "world.h"

static int s_mem[128];          /* 0x543540 .. */

#define AT(addr) s_mem[((addr) - 0x543540) / 4]
#define D540(i) s_mem[(i)]                      /* dword_543540[i] */
#define GDATA(i) s_mem[9 + (i)]                 /* g_data[i] */
#define DATA(i) s_mem[22 + (i)]                 /* g_actorData[i] */
#define DATA2(i) s_mem[72 + (i)]                /* g_actorData2[i] */
#define ROUND AT(0x54368C)                      /* actorUpdateEnabledCounter */

/* g_actorUpdateCounter and g_actorUpdateStatus15Check */
static int s_update_counter, s_status15_check;

static int get(int i, int off) { return rd_s32(scene_actor(&g_world.file, i) + off); }
static void set(int i, int off, int v) { wr_s32(scene_actor(&g_world.file, i) + off, v); }
static int player(void) { return g_world.player; }
static int visible(int i) { return (get(i, ACTOR_FLAGS) & ACTOR_VISIBLE) != 0; }
static int status(int i) { return get(i, ACTOR_STATUS); }
static int fold(int d) { return d > 4 ? 8 - d : d; }
static int feet_x(int i) { return get(i, ACTOR_X1) + get(i, ACTOR_X2); }
static int feet_y(int i) { return get(i, ACTOR_Y1) + get(i, ACTOR_Y2); }

static resource_id scene_sound(int n)
{
    return rd_u32(g_world.file.world + WS_SOUNDS + 4 * (u32)n);
}

static void sfx(int n)
{
    sound_play(scene_sound(n), 0, g_sound_sfx_volume - 10, 0);
}

static void sfx_loop(int n)
{
    sound_play(scene_sound(n), 1, g_sound_sfx_volume - 10, 0);
}

static void sfx_stop(int n)
{
    if (sound_is_playing(scene_sound(n))) {
        sound_stop(scene_sound(n));
    }
}

static void face_actor(int i, int target)
{
    world_face(i, target, 2);   /* kDirectionFromActor */
}

/* sntrm.exe 0x420040 Actor_distance */
static int distance(int x1, int y1, int x2, int y2)
{
    return (int)sqrt((double)((y1 - y2) * (y1 - y2) + (x1 - x2) * (x1 - x2)));
}

/* Chapter 2's part of sntrm.exe 0x4234C0 Puzzle_Lock_reset (the lock's
 * wheels are in puzzles/lock.c). */
void chapter2_reset(void)
{
    int i;

    for (i = 0; i < 128; i++) {
        s_mem[i] = 0;
    }
    s_update_counter = s_status15_check = 0;
    DATA(37) = 1;
    for (i = 0; i < 9; i++) {
        DATA(i) = 160;
    }
}

void chapter2_fight_start(void)
{
    DATA(40) = 0;
}

/* sntrm.exe 0x41FDF0 Actor_enableActorsChapter2: the creatures back to
 * their holes. */
static void enable_actors(void)
{
    static const int to[9][2] = {
        { 2300, 671 }, { 2600, 1300 }, { 2742, 615 }, { 2700, 1200 }, { 2751, 347 },
        { 2420, 284 }, { 2800, 370 },  { 1973, 1 },   { 2541, 40 }
    };
    int i;

    for (i = 438; i <= 442; i++) {
        game_flag_clear(i);
    }
    for (i = 18; i < 27; i++) {
        DATA(i + 44) = 0;
        DATA(i) = 0;
        DATA(i - 18) = 160;
    }
    for (i = 0; i < 9; i++) {
        actor_update_status(13 + i, ACTOR_STATUS_ENABLED);
        actor_walk_to(13 + i, to[i][0], to[i][1], 0);
    }
}

/* sntrm.exe 0x424000 Actor_rect: the box the big one strikes in front of
 * it. */
static void strike_rect(int direction, int x, int y, int *l, int *t, int *r, int *b)
{
    static const int off[8][2] = {
        { -9, -84 }, { -84, -55 }, { -93, -34 }, { -94, 27 },
        { -9, 41 },  { 54, 27 },   { 53, -34 },  { 44, -55 }
    };

    *l = x + off[direction & 7][0];
    *t = y + off[direction & 7][1];
    *r = *l + 40;
    *b = *t + 40;
}

/* sntrm.exe 0x424120 Actor_compareX and 0x424150 Actor_compareY: 3 past
 * the box's far edge, -3 before its near one, else 0. */
static int compare_edge(int v, int lo, int hi)
{
    if (v > hi) return 3;
    return v >= lo ? 0 : -3;
}

/* sntrm.exe 0x41FF90 Actor_compare: inside the box, edges in. */
static int in_box(int l, int t, int r, int b, int x, int y)
{
    return y <= b && y >= t && x <= r && x >= l;
}

/* sntrm.exe 0x41FFD0 Actor_angle: degrees, 0 to the north, clockwise. */
static int angle(int x1, int y1, int x2, int y2)
{
    double d = sqrt((double)((y2 - y1) * (y2 - y1) + (x2 - x1) * (x2 - x1)));
    int a;

    if (d == 0.0) {
        a = (int)(-2147483647 - 1) % 360;   /* the x87's NaN to int */
    } else {
        a = (int)(180.0 - acos((double)(y2 - y1) / d) * 180.0 * -0.3183098861837697) % 360;
    }
    return x1 < x2 ? 360 - a : a;
}

/* sntrm.exe 0x423A20 Actor_compareAngles: whether the way to (2289, 171)
 * lies more than half a turn past the way to (x2, y2). */
static int turn_left(int x1, int y1, int x2, int y2)
{
    int a = angle(x1, y1, 2289, 171) - angle(x1, y1, x2, y2);

    if (a < 0) {
        a += 359;
    }
    return a > 180;
}

/* Actor_canMove then Actor_move in the first of `turns` (added to the
 * direction) that is free. Returns 1 when it moved. */
static int move_first(int i, const int *turns, int n, int step)
{
    int k, dir = get(i, ACTOR_DIRECTION);

    for (k = 0; k < n; k++) {
        int d = (dir + turns[k]) % 8;

        if (actor_can_move(i, feet_x(i), feet_y(i), d, step, 0)) {
            actor_move(i, d, step);
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The player's blows                                                  */

/* sntrm.exe 0x4250C0 Actor_updateStatus15_Chapter2_Helper: the player is
 * hit. The third blow ends the fight. */
static void player_hit(int amount)
{
    set(39, ACTOR_FRAME, 0);
    set(39, ACTOR_X1, get(player(), ACTOR_X1));
    set(39, ACTOR_Y1, get(player(), ACTOR_Y1));
    if (game_flag_get(169)) {
        set(39, ACTOR_Y1, get(39, ACTOR_Y1) + 80);
    }
    if (DATA(40) == 0) {
        game_flag_set(369);
        sfx_stop(5);
        if (!sound_is_playing(scene_sound(6))) {
            sfx_loop(6);
        }
    } else if (DATA(40) == 1) {
        game_flag_set(370);
        sfx_stop(6);
        if (!sound_is_playing(scene_sound(7))) {
            sfx_loop(7);
        }
    } else if (DATA(40) == 2) {
        sfx_stop(7);
    }
    DATA(40) += amount;
    if (DATA(40) > 2) {
        enable_actors();
        cursor_hide();
    }
    if (DATA(40) == 1) {
        game_flag_set(369);
    } else if (DATA(40) == 2) {
        game_flag_set(370);
    }
}

/* sntrm.exe 0x425530 Actor_updateStatus15_IsNotVisibleOrStatus17 */
static int gone(int i)
{
    return !visible(i) || status(i) == 17;
}

/* sntrm.exe 0x422190 Actor_updateStatus15_Chapter2_Player_Helper: a blow
 * at the big one. */
static void strike_big_one(void)
{
    int d = distance(feet_x(player()), feet_y(player()), feet_x(11), feet_y(11));

    if (status(11) == 15 && d < 100) {
        script_actor_show(40);
        set(40, ACTOR_FRAME, 0);
        set(40, ACTOR_X1, get(DATA(38), ACTOR_X1));
        set(40, ACTOR_Y1, get(DATA(38), ACTOR_Y1));
        if (get(11, ACTOR_FRAME) <= 7 || DATA(36) <= 6) {
            sfx(9);
        } else {
            actor_update_status(11, ACTOR_STATUS_17);
            sfx(10);
        }
    }
}

/* sntrm.exe 0x424E40 Actor_updateStatus15_Chapter2_Player: a blow. A
 * creature it lands on dies; the last of a group sets a flag. */
static void update15_player(int i)
{
    int frame = get(i, ACTOR_FRAME) + 1;

    set(i, ACTOR_FRAME, frame);
    if (frame == 1) {
        sfx(3);
    }
    if (get(player(), ACTOR_FRAME) == 3) {
        int t = DATA(38);

        if (t > 12 && distance(feet_x(i), feet_y(i), feet_x(player()), feet_y(player())) < 50
            && status(t) == 14) {
            int flag = 0;

            set(38, ACTOR_FRAME, 0);
            set(38, ACTOR_X1, get(t, ACTOR_X1));
            set(38, ACTOR_Y1, get(t, ACTOR_Y1));
            switch (t) {
            case 21: flag = gone(17) ? 322 : 0; break;
            case 17: flag = gone(21) ? 322 : 0; break;
            case 14: flag = 320; break;
            case 13: flag = 319; break;
            case 15: flag = gone(16) ? 321 : 0; break;
            case 16: flag = gone(15) ? 321 : 0; break;
            case 18: flag = gone(19) && gone(20) ? 323 : 0; break;
            case 19: flag = gone(18) && gone(20) ? 323 : 0; break;
            case 20: flag = gone(19) && gone(18) ? 323 : 0; break;
            default: break;
            }
            if (flag) {
                game_flag_set(flag);
                game_flag_clear(235);
            }
            actor_update_status(t, ACTOR_STATUS_17);
            sfx(2);
        }
        if (t == 11) {
            strike_big_one();
        }
    }
    if (get(i, ACTOR_FRAME) >= get(i, ACTOR_FRAME_COUNT)) {
        set(i, ACTOR_FRAME, 0);
        actor_update_status(player(), ACTOR_STATUS_14);
    }
}

/* sntrm.exe 0x425250 Actor_updateStatus16_Chapter2: the player struck;
 * after the third blow, down. */
static void update16(void)
{
    int p = player(), frame = get(p, ACTOR_FRAME) + 1;

    set(p, ACTOR_FRAME, frame);
    if (frame <= get(p, ACTOR_FRAME_COUNT) - 1) {
        return;
    }
    if (DATA(40) <= 2) {
        set(p, ACTOR_FRAME, 0);
        actor_update_status(p, ACTOR_STATUS_14);
        return;
    }
    for (frame = 438; frame <= 442; frame++) {
        game_flag_clear(frame);
    }
    speech_play_player(53);
    game_flag_set(219);
    set(p, ACTOR_FRAME, 0);
    actor_update_status(p, ACTOR_STATUS_17);
    game_flag_clear(369);
    game_flag_clear(370);
    sfx_stop(5);
    sfx_stop(6);
    sfx_stop(7);
    if (game_flag_get(235)) {
        enable_actors();
        game_flag_clear(235);
    }
}

/* ------------------------------------------------------------------ */
/* The creatures (13 .. 20)                                            */

/* sntrm.exe 0x423580 Actor_updateStatus12_Chapter2: runs at the player;
 * close, it jumps (18). */
static void update12(int i)
{
    int p = player(), step = actor_frame_step(i), dx, dy, d;

    face_actor(i, p);
    if (DATA(i + 14) > 0) {
        set(i, ACTOR_DIRECTION, get(i, ACTOR_DIRECTION) + 4);
        DATA(i + 14)--;
    }
    dx = abs(feet_x(i) - feet_x(p));
    dy = abs(feet_y(i) - feet_y(p));
    d = SAN_MAX(dx, dy);
    if (feet_y(i) < feet_y(p)) {
        d += 20;
    }
    if (d >= 50) {
        actor_move(i, get(i, ACTOR_DIRECTION), step);
    } else {
        set(i, ACTOR_FRAME, 0);
        DATA(2 * i + 19) = get(p, ACTOR_X1) - get(i, ACTOR_X1);
        DATA(2 * i + 20) = get(p, ACTOR_Y1) - get(i, ACTOR_Y1);
        actor_update_status(i, ACTOR_STATUS_18);
    }
}

/* sntrm.exe 0x423700 Actor_updateStatus14_Chapter2: on the player,
 * biting; then off (15), or away when the player is down. */
static void update14(int i)
{
    static const int home[8][2] = {
        { 2300, 671 }, { 2600, 1300 }, { 2742, 615 }, { 2700, 1400 },
        { 2751, 347 }, { 2420, 284 },  { 2800, 370 }, { 1973, 1 }
    };
    int p = player();

    if (status(p) == 17 || !visible(10)) {
        actor_update_status(i, ACTOR_STATUS_ENABLED);
        D540(i) = 160;  /* sic: not g_data[i] */
    }
    if (status(p) != 16) {
        set(i, ACTOR_X1, get(p, ACTOR_X1) - DATA(2 * i + 19));
        set(i, ACTOR_Y1, get(p, ACTOR_Y1) - DATA(2 * i + 20) + 54);
    }
    if (get(i, ACTOR_FRAME) == get(i, ACTOR_FRAME_COUNT) - 1) {
        int n = DATA(i + 6);

        set(i, ACTOR_FRAME, 0);
        if (n <= 1 || status(p) == 16 || status(p) == 17) {
            DATA(i + 6) = n + 1;
        } else {
            actor_update_status(i, ACTOR_STATUS_15);
            DATA(i + 6) = 0;
            set(i, ACTOR_Y1, get(i, ACTOR_Y1) - 54);
            GDATA(i) += 54;
        }
    }
    if (status(p) == 17 && DATA(i + 6) < 100) {
        DATA(i + 6) = 100;
        set(i, ACTOR_Y1, get(i, ACTOR_Y1) - 6);
        GDATA(i) += 6;
    }
    if (DATA(i + 6) > 99) {
        set(i, ACTOR_Y1, get(i, ACTOR_Y1) - 6);
        GDATA(i) += 6;
        if (++DATA(i + 6) > 108) {
            DATA(i + 6) = 0;
            actor_update_status(i, ACTOR_STATUS_ENABLED);
            if (i >= 13 && i <= 20) {
                actor_walk_to(i, home[i - 13][0], home[i - 13][1], 0);
            }
            /* The original walks any other to an uninitialised point. */
        }
    }
}

/* sntrm.exe 0x4253D0 Actor_updateStatus14_Chapter2_Helper */
static void update14_creature(int i)
{
    if (DATA2(i)) {
        update14(i);
    } else {
        actor_update_status(i, ACTOR_STATUS_12);
    }
}

/* sntrm.exe 0x423510 Actor_updateStatus18_Chapter2_Helper: landed on the
 * player. */
static void landed(int i)
{
    DATA2(i) = 1;
    actor_update_status(i, ACTOR_STATUS_14);
    set(i, ACTOR_Y1, get(i, ACTOR_Y1) + 54);
    sfx(1);
    GDATA(i) -= 54;
}

/* sntrm.exe 0x424DC0 Actor_updateStatus18_Chapter2: the jump. */
static void update18(int i)
{
    int p = player();

    set(i, ACTOR_X1, get(p, ACTOR_X1) - DATA(2 * i + 19));
    set(i, ACTOR_Y1, get(p, ACTOR_Y1) - DATA(2 * i + 20));
    set(i, ACTOR_FRAME, get(i, ACTOR_FRAME) + 1);
    if (get(i, ACTOR_FRAME) > get(i, ACTOR_FRAME_COUNT) - 1) {
        landed(i);
    }
}

/* sntrm.exe 0x424A90 Actor_updateStatus15_Chapter2: thrown off, it comes
 * back; touching the player, it strikes. */
static void update15(int i)
{
    int p, px, py, x, y, d, speed, frame;

    if (status(10) == 17 || !visible(10)) {
        actor_update_status(i, ACTOR_STATUS_ENABLED);
        D540(i) = 160;
    }
    if (get(i, ACTOR_FRAME) == 1) {
        sfx(1);
    }
    p = player();
    if (status(p) == 17 && get(i, ACTOR_FRAME) < 6) {
        actor_update_status(i, ACTOR_STATUS_ENABLED);
    }
    px = feet_x(p);
    py = feet_y(p);
    x = feet_x(i);
    y = feet_y(i);
    d = distance(px, py, x, y);
    if (d > 20) {
        face_actor(i, p);
        set(i + 9, ACTOR_DIRECTION, get(i, ACTOR_DIRECTION));
    }
    frame = get(i, ACTOR_FRAME);
    speed = d <= 10 ? 7 : 12;
    if (frame < 5 || !DATA2(i)) {
        set(i, ACTOR_FRAME, frame + 1);
    }
    if (px > x) set(i, ACTOR_X1, get(i, ACTOR_X1) + speed);
    if (px < x) set(i, ACTOR_X1, get(i, ACTOR_X1) - speed);
    if (py > y) set(i, ACTOR_Y1, get(i, ACTOR_Y1) + speed);
    if (py < y) set(i, ACTOR_Y1, get(i, ACTOR_Y1) - speed);
    if (d < speed + 1 && status(p) != 16 && status(p) != 17 && get(i, ACTOR_FRAME) < 6) {
        set(i, ACTOR_X1, feet_x(p) - get(i, ACTOR_X2));
        set(i, ACTOR_Y1, feet_y(p) - get(i, ACTOR_Y2));
        player_hit(1);
        speech_play_player(51);
        game_flag_set(219);
        actor_update_from_direction(player(), (get(i, ACTOR_DIRECTION) + 4) & 7);
        actor_update_status(player(), ACTOR_STATUS_16);
        DATA2(i) = 0;
    }
    if (get(i, ACTOR_FRAME) > get(i, ACTOR_FRAME_COUNT) - 1) {
        int r = game_rand() % 4;

        if (r == 0) y -= 200;
        else if (r == 1) y += 200;
        else if (r == 2) x -= 200;
        else x += 200;
        set(i, ACTOR_FRAME, 0);
        if (DATA(40) <= 2) {
            actor_walk_to(i, x, y, 0);
        } else {
            actor_update_status(i, ACTOR_STATUS_ENABLED);
        }
        DATA2(i) = 0;
    }
}

/* ------------------------------------------------------------------ */
/* The big one (11)                                                    */

/* sntrm.exe 0x423A80 Actor_updateStatus12_Chapter2_Actor11: comes at the
 * player round what is in the way; close, it strikes (15). */
static void update12_big(int i)
{
    static const int ahead[5] = { 0, 1, 2, 7, 6 };
    static const int right[4] = { 1, 2, 3, 4 }, left[4] = { 7, 6, 5, 4 };
    int p = player(), step = actor_frame_step(i), clear = 1;
    int px, py, x, y, mx, my, x1, y1, x2, y2;

    if (status(p) == 17 || !visible(10)) {
        actor_update_status(i, ACTOR_STATUS_ENABLED);
        D540(i) = 160;
    }
    face_actor(i, p);
    px = feet_x(p);
    py = feet_y(p);
    x = feet_x(i);
    y = feet_y(i);
    mx = (px + x) / 2;
    my = (y + py) / 2;
    x1 = (mx + x) / 2;
    y1 = (my + y) / 2;
    x2 = (mx + px) / 2;
    y2 = (my + py) / 2;
    if (world_find_action_area(1, mx, my) == -1 || world_find_action_area(1, x1, y1) == -1
        || world_find_action_area(1, x2, y2) == -1) {
        clear = 0;
        move_first(i, turn_left(x, y, px, py) ? left : right, 4, step);
    } else {
        move_first(i, ahead, 5, step);
    }
    if (clear && status(player()) != 17 && status(player()) != 16
        && sqrt((double)((y - py) * (y - py) + (x - px) * (x - px))) < 80.0) {
        set(i, ACTOR_FRAME, 0);
        face_actor(i, p);
        actor_update_status(i, ACTOR_STATUS_15);
    }
}

/* sntrm.exe 0x425400 Actor_updateStatus15_Chapter2_Actor11_Helper:
 * whether the feet boxes of a and b meet. */
static int feet_meet(int a, int b)
{
    int bx = feet_x(b), by = feet_y(b);
    int aw = get(a, ACTOR_HALF_WIDTH), ah = get(a, ACTOR_HALF_HEIGHT);
    int bw = get(b, ACTOR_HALF_WIDTH), bh = get(b, ACTOR_HALF_HEIGHT);
    int l1 = bx - aw - 10, t1 = by - ah - 10;

    return get(a, ACTOR_KIND) == 0 && get(b, ACTOR_KIND) == 0
           && world_rects_meet(l1, t1, l1 + 2 * aw + 20, t1 + 2 * ah + 20, bx - bw - 25,
                               by - bh - 20, bx + 2 * bw + 25, by + 2 * bh + 20);
}

/* sntrm.exe 0x424180 Actor_updateStatus15_Chapter2_Actor11: the strike,
 * swaying three times at frames 9 .. 11 before it comes down. */
static void update15_big(int i, int p)
{
    int x = feet_x(i), y = feet_y(i), px = feet_x(p), py = feet_y(p);
    int l, t, r, b, nx, ny, frame;

    strike_rect(get(i, ACTOR_DIRECTION), x, y, &l, &t, &r, &b);
    if (get(i, ACTOR_FRAME) == 1) {
        sfx(4);
    }
    frame = get(i, ACTOR_FRAME);
    if (frame == 9) {
        DATA(37) = 1;
        DATA(42)++;
    } else if (frame == 11) {
        if (DATA(42) >= 3) {
            DATA(42) = 0;
        } else {
            DATA(37) = -1;
        }
    }
    set(i, ACTOR_FRAME, frame + DATA(37));
    nx = x + compare_edge(px, l, r);
    ny = y + compare_edge(py, t, b);
    if (get(11, ACTOR_FRAME) < 8 && world_find_action_area(2, nx, ny) != -1 && !feet_meet(10, 11)) {
        set(i, ACTOR_X1, nx - get(i, ACTOR_X2));
        set(i, ACTOR_Y1, ny - get(i, ACTOR_Y2));
    }
    frame = get(i, ACTOR_FRAME);
    if (frame != 8 || status(i) == 16) {
        if (frame > get(i, ACTOR_FRAME_COUNT) - 1) {
            set(i, ACTOR_FRAME, 0);
            if (s_status15_check == 0) {
                actor_update_status(i, ACTOR_STATUS_12);
            } else {
                s_status15_check = 0;
                actor_update_status(11, ACTOR_STATUS_18);
            }
        }
    } else if (in_box(l, t, r, b, px, py)) {
        for (l = 263; l <= 269; l++) {
            game_flag_clear(l);
        }
        actor_stop(p);
        actor_update_status(p, ACTOR_STATUS_16);
        player_hit(1);
        speech_play_player(52);
        game_flag_set(219);
    } else if (abs(y - py) + abs(x - px) < 100) {
        DATA(41) = 5;
        s_status15_check = 1;
    }
}

/* sntrm.exe 0x4244D0 Actor_updateStatus18_Chapter2_Actor11: backs off,
 * for 15 frames. */
static void update18_big(int p, int i)
{
    static const int back[5] = { 4, 5, 3, 6, 2 };
    int step = actor_frame_step(i);

    if (++DATA(41) > 15) {
        DATA(41) = 0;
        actor_update_status(i, ACTOR_STATUS_12);
    }
    face_actor(i, p);
    if (move_first(i, back, 5, step)) {
        set(i, ACTOR_FRAME, get(i, ACTOR_FRAME) - 1);
    }
    if (get(i, ACTOR_FRAME) < 0) {
        set(i, ACTOR_FRAME, get(i, ACTOR_FRAME_COUNT) - 1);
    }
}

/* The big one falls (Actor_update, status 17, actor 11). */
static void update17_big(void)
{
    if (get(11, ACTOR_FRAME) <= get(11, ACTOR_FRAME_COUNT) - 1) {
        if (s_update_counter <= 0) {
            s_update_counter++;
        } else {
            s_update_counter = 0;
            set(11, ACTOR_FRAME, get(11, ACTOR_FRAME) + 1);
        }
        return;
    }
    if (game_flag_get(556)) {
        int p = player(), area;

        speech_play_player(453);
        script_actor_hide(11);
        actor_update_status(p, ACTOR_STATUS_3);
        set(p, ACTOR_RESOURCE, get(p, ACTOR_GRAPHICS + 4 * 35));
        set(p, ACTOR_DIRECTION, 4);
        set(p, ACTOR_FRAME_COUNT, graphic_frame_count((resource_id)get(p, ACTOR_RESOURCE)));
        cursor_hide();
        actor_update_from_direction(0, 4);
        area = world_action_index(2696);
        if (area >= 0) {
            script_queue(rd_s32(scene_action(&g_world.file, area) + ACTION_SCRIPT), player());
        }
        game_flag_set(279);
        game_flag_clear(368);
        set(player(), ACTOR_FRAME, 0);
        set(0, ACTOR_LAST_UPDATE, (int)g_world.tick);
        if (resource_pack_exists(2)) {
            sound_play_music(0x80020001u, g_sound_music_volume);
        }
        wr_s32(g_world.file.world + WS_MUSIC_CURRENT, 1);
        sfx_stop(7);
        sfx_stop(6);
        sfx_stop(5);
        game_flag_set(1131);
    } else {
        set(11, ACTOR_RESOURCE, get(11, ACTOR_GRAPHICS + 4 * (fold(get(11, ACTOR_DIRECTION)) + 25)));
        set(11, ACTOR_FRAME_COUNT, graphic_frame_count((resource_id)get(11, ACTOR_RESOURCE)));
        set(11, ACTOR_FRAME, 0);
        game_flag_set(556);
    }
}

/* ------------------------------------------------------------------ */
/* From Actor_update and Actor_updateStatus                            */

int chapter2_update(int i)
{
    int p = player();
    switch (status(i)) {
    case 12:
        if (i > 12) {
            update12(i);
            return 1;
        }
        if (i == 11) {
            update12_big(i);
            return 1;
        }
        return 0;
    case 14:
        if (i > 12) {
            update14_creature(i);
        } else if (i == 11) {
            actor_update_status(11, ACTOR_STATUS_12);
        }
        return 0;
    case 15:
        if (i > 12) update15(i);
        if (i == p) update15_player(i);
        if (i == 11) update15_big(11, p);
        return 0;
    case 16:
        update16();
        return 0;
    case 17:
        if (i > 12) {
            if (get(i, ACTOR_FRAME) <= get(i, ACTOR_FRAME_COUNT) - 1) {
                set(i, ACTOR_FRAME, get(i, ACTOR_FRAME) + 1);
            } else {
                script_actor_hide(i);
                script_actor_hide(i + 9);
            }
        }
        if (i == 11) {
            update17_big();
        }
        if (i == p) {
            if (get(i, ACTOR_FRAME) <= get(i, ACTOR_FRAME_COUNT) - 1) {
                set(i, ACTOR_FRAME, get(i, ACTOR_FRAME) + 1);
            } else {
                int area;

                game_flag_clear(239);
                actor_update_status(10, ACTOR_STATUS_14);
                script_actor_hide(i);
                game_flag_set(238);
                area = world_action_index(1000);
                if (area >= 0) {
                    script_queue(rd_s32(scene_action(&g_world.file, area) + ACTION_SCRIPT), player());
                }
            }
        }
        return 0;
    case 18:
        if (i > 12) update18(i);
        if (i == 11) update18_big(p, 11);
        return 0;
    default:
        return 0;
    }
}

void chapter2_status18(int i)
{
    set(i, ACTOR_FRAME, 0);
    if (i > 12) {
        set(i, ACTOR_RESOURCE, get(i, ACTOR_GRAPHICS + 4 * (get(i, ACTOR_DIRECTION) + 30)));
    }
    if (i == player()) {
        set(i, ACTOR_FRAME, graphic_frame_count((resource_id)get(i, ACTOR_RESOURCE)) - 1);
    }
    if (i == 11) {
        /* g_globalDirection (0x45599C) is never written: 0. */
        set(11, ACTOR_RESOURCE, get(11, ACTOR_GRAPHICS));
    }
    set(i, ACTOR_FRAME_COUNT, graphic_frame_count((resource_id)get(i, ACTOR_RESOURCE)));
}

int chapter2_no_walk(int i)
{
    return i == player() && DATA(40) > 2;
}

/* Actor_updateStatus, status 7: back to Max once the fight is over. */
void chapter2_status7(int i)
{
    if (i == 10 && game_flag_get(279)) {
        set(0, ACTOR_X1, feet_x(10) - get(0, ACTOR_X2));
        set(0, ACTOR_Y1, feet_y(10) - get(0, ACTOR_Y2));
        set(0, ACTOR_DIRECTION, 4);
        g_world.player = 0;
        script_actor_hide(10);
        script_actor_show(0);
        game_flag_clear(279);
        cursor_show();
    }
}

/* sntrm.exe 0x4246F0 Actor_updateStatus19_Player: a stroke at one of the
 * seven eggs. */
void chapter2_status19_player(void)
{
    static const int egg[7] = { 1531, 1532, 1533, 1534, 1535, 1536, 1530 };
    static const int nest[7] = { 1524, 1525, 1526, 1527, 1528, 1529, 1523 };
    int k;

    for (k = 0; k < 7; k++) {
        if (game_flag_get(263 + k)) {
            game_flag_set(270 + k);
            DATA(36)++;
            game_flag_clear(263 + k);
            world_object_start(egg[k], 8);
            sfx(17);
            {
                u8 *o = world_object_by_id(nest[k]);

                if (o != NULL) {
                    wr_u32(o + OBJ_FLAGS, rd_u32(o + OBJ_FLAGS) & ~1u);
                }
            }
        }
    }
}

/* Actor_updateStatusEnabled for actor 8: a round of six points. */
void chapter2_round(void)
{
    static const int point[6][2] = {
        { 1055, 989 }, { 1088, 956 }, { 1088, 900 }, { 1018, 830 }, { 970, 830 }, { 912, 936 }
    };
    int x = feet_x(8), y = feet_y(8), k = ROUND, tx, ty;

    if (k < 0 || k > 5) {
        return;     /* the original walks to its name's address */
    }
    if (x == point[k][0] && y == point[k][1]) {
        k = (k + 1) % 6;
        ROUND = k;
    }
    tx = point[k][0];
    ty = point[k][1];
    if (game_rand() % 1000 < 5) {
        actor_walk_to(8, tx, ty, 0);
    }
}

/* sntrm.exe 0x40EB40 Scene_hitTestActor, chapter 2's part: the creatures
 * by a box round actor 12's first frame (the same for all), the big one
 * by its rect less its top 50 pixels. x, y in the background. */
int chapter2_hit_actor(int x, int y)
{
    struct graphic_frame f;
    int i;

    for (i = 13; i < 21; i++) {
        const u8 *a = scene_actor(&g_world.file, i);
        int dx = x - rd_s32(a + ACTOR_X1) - rd_s32(a + ACTOR_X);
        int dy = y - rd_s32(a + ACTOR_Y) - rd_s32(a + ACTOR_Y1);

        if (!actor_on_screen(i, 1) || rd_u32(a + ACTOR_ACTION_FLAGS) == 0
            || !graphic_frame((resource_id)get(12, ACTOR_RESOURCE), 0, &f)) {
            continue;
        }
        if (f.x - 20 < dx && dx < f.width + f.x + 20 && f.y - 20 < dy && dy < f.height + f.y + 20) {
            return i;
        }
    }
    if (actor_on_screen(11, 1) && get(11, ACTOR_ACTION_FLAGS)) {
        int dx = x - get(11, ACTOR_X1), dy = y - get(11, ACTOR_Y1);

        if (get(11, ACTOR_RECT) < dx && dx < get(11, ACTOR_RECT + 8) && get(11, ACTOR_RECT + 12) > dy
            && dy > get(11, ACTOR_RECT + 4) + 50) {
            return 11;
        }
    }
    return -1;
}

/* sntrm.exe 0x422050 Scene_hitActorChapter2: a click on a creature or
 * the big one strikes at it. */
void chapter2_hit_actor_script(int index)
{
    int p = player();

    if (index > 12 && (status(p) == 14 || status(p) == 12)) {
        world_face(p, index + 9, 2);
        actor_update_status(p, ACTOR_STATUS_15);
        DATA(38) = index;
    }
    if (index == 11 && (status(p) == 14 || status(p) == 12)) {
        int d = distance(feet_x(p), feet_y(p), feet_x(11), feet_y(11));

        face_actor(p, 11);
        actor_update_status(player(), ACTOR_STATUS_15);
        if (d < 150 && status(11) == 12) {
            actor_update_status(11, ACTOR_STATUS_18);
        }
        if (status(11) == ACTOR_STATUS_ENABLED && d < 150) {
            actor_update_status(11, ACTOR_STATUS_14);
        }
        DATA(38) = 11;
    }
}

/* sntrm.exe 0x4216C0 Scene_hitAreaChapter2 */
void chapter2_hit_area(int id)
{
    if (id == 783) {
        set(player(), ACTOR_FIELD_638, 6);
    }
}

/* sntrm.exe 0x4222C0 Reaction_chapter2: the line for item `n`. */
void chapter2_reaction(int n)
{
    static const int line[11] = { 107, 134, 104, 113, 110, 112, 117, 109, 108, 111, 106 };

    if (n == 4 && game_flag_get(186)) {
        speech_reaction(362);
    } else {
        speech_reaction(n >= 0 && n < 11 ? line[n] : 0);
    }
}

/* ------------------------------------------------------------------ */
/* Spec_chapter2                                                       */

/* sntrm.exe 0x421D40 Spec_playSoundChapter2 */
static void sound_chapter2(const u8 *o, int actor)
{
    static const u32 villagers[6] = {
        0x80040738u, 0x80040739u, 0x8004073Au, 0x80040734u, 0x80040735u, 0x80040736u
    };
    int id, k, busy = 0;

    if (actor != -1) {
        if (actor == 1) {
            if (rarely()) chapter_play_sound(0x8004073Fu, 18, 1, 1);
        } else if (actor == 5) {
            if (rarely()) chapter_play_sound(0x80040743u, 15, 5, 1);
        } else if (actor == 2) {
            (void)rarely();
        }
        return;
    }
    id = rd_s32(o + OBJ_ID);
    if (id == 984 || id == 391) {
        if (!rarely()) {
            return;
        }
        for (k = 0; k < 6; k++) {
            busy |= sound_is_playing(villagers[k]);
        }
        if (!busy) {
            u32 base = id == 984 ? 0x80040738u : 0x80040734u;

            chapter_play_sound(base + (u32)(game_rand() % 3), id == 984 ? 13 : 19, id, 0);
        }
    } else if (id == 1011 || id == 1580) {
        if (rarely()) chapter_play_sound(0x80040740u, 16, id, 0);
    } else if (id == 1013 || id == 1021 || id == 1096) {
        if (rarely()) chapter_play_sound(0x80040742u, 19, id, 0);
    } else if (id == 1084) {
        if (rarely()) chapter_play_sound(0x80040743u, 15, id, 0);
    } else if (id == 1001) {
        if (rarely()) chapter_play_sound(0x80040744u, 19, id, 0);
    } else if (id == 991) {
        chapter_play_sound(0x8004073Eu, 15, 991, 0);
    } else if (id == 993 || id == 994 || id == 1019) {
        if (rarely()) chapter_play_sound(0x80040741u, 28, id, 0);
    } else if (id == 1199) {
        (void)rarely();
    }
}

/* The villagers' heads: now and then one turns (object a starts b). */
static int frame_of(int id)
{
    const u8 *o = world_object_by_id(id);

    return o != NULL ? rd_s32(o + OBJ_FRAME) : -1;
}

static void heads(u8 *o, int id, int a, int b, int chance, int clear, int set_flag)
{
    if (id == a && game_rand() % chance < 3 && frame_of(b) == 0 && rd_s32(o + OBJ_FRAME) == 0) {
        game_flag_clear(clear);
        game_flag_set(set_flag);
        world_object_start(b, 8);
    }
}

/* sntrm.exe 0x4216F0 Spec_chapter2 */
void chapter2_spec(u8 *o, int actor)
{
    resource_id sound = actor == -1 ? rd_u32(o + OBJ_SOUND) : (resource_id)get(actor, ACTOR_SOUND);

    if (actor == -1) {
        int id = rd_s32(o + OBJ_ID);

        if (id == 485) {
            if (game_flag_get(1137)) {
                game_flag_clear(1137);
                enable_actors();
            }
            if (game_flag_get(1131) && !sound_is_playing(speech_sound())) {
                game_flag_clear(219);
                game_flag_set(1131);
            }
        }
        heads(o, id, 1485, 1486, 75, 447, 448);
        if (id == 1486 && rd_s32(o + OBJ_FRAME) == 15) {
            game_flag_set(447);
            game_flag_clear(448);
            /* sic: object 0's frame, not this one's */
            wr_s32(scene_object(&g_world.file, 0) + OBJ_FRAME, 0);
        }
        if (id == 1500 && game_rand() % 50 < 3 && rd_s32(o + OBJ_FRAME) == 0 && frame_of(1495) == 0) {
            game_flag_clear(450);
            game_flag_set(451);
            world_object_start(1495, 8);
        }
        if (id == 1495 && rd_s32(o + OBJ_FRAME) == 15) {
            game_flag_set(450);
            game_flag_clear(451);
            wr_s32(o + OBJ_FRAME, 0);
        }
        heads(o, id, 1502, 1503, 50, 452, 453);
        if (id == 1503 && rd_s32(o + OBJ_FRAME) == 15) {
            game_flag_set(452);
            game_flag_clear(453);
            wr_s32(o + OBJ_FRAME, 0);
        }
        heads(o, id, 1506, 1507, 50, 454, 455);
        if (id == 1507 && rd_s32(o + OBJ_FRAME) == 15) {
            game_flag_set(454);
            game_flag_clear(455);
            wr_s32(o + OBJ_FRAME, 0);
        }
    }
    if (game_flag_get(371)) {
        int k;

        game_flag_clear(371);
        for (k = 13; k < 22; k++) {
            if (visible(k)) {
                DATA(40) = 2;
                break;
            }
        }
        for (k = 13; k < 22; k++) {
            actor_update_status(k, ACTOR_STATUS_15);
        }
    }
    if (!g_world.encounter && (sound == 0 || !sound_is_playing(sound))) {
        sound_chapter2(o, actor);
    }
    if (actor >= 22 && actor < 30 && visible(actor)) {
        /* The shadows follow their creature (actor - 9). */
        int c = actor - 9;

        set(actor, ACTOR_X1, get(c, ACTOR_X1));
        set(actor, ACTOR_Y1, get(c, ACTOR_Y1) + D540(actor));
        set(actor, ACTOR_FRAME, get(c, ACTOR_FRAME));
        set(actor, ACTOR_DIRECTION, get(c, ACTOR_DIRECTION));
        /* sic: actor 13's direction for all */
        set(actor, ACTOR_RESOURCE, get(actor, ACTOR_GRAPHICS + 4 * fold(get(13, ACTOR_DIRECTION))));
    }
    if (actor == 13 || actor == 15 || actor == 17 || actor == 18) {
        /* Walking, they turn every fifth frame; standing, they walk. */
        int *n = &DATA(actor == 13 ? 9 : actor == 15 ? 10 : actor == 17 ? 11 : 12);

        if (status(actor) == 1) {
            if (++*n > 5) {
                *n = 0;
                actor_update_from_direction(actor, (get(actor, ACTOR_DIRECTION) + 1) % 8);
            }
        } else if (status(actor) == 4) {
            actor_update_status(actor, ACTOR_STATUS_WALKING);
        }
    }
    if ((actor == 38 || actor == 39 || actor == 40) && get(actor, ACTOR_FRAME) == 9) {
        set(actor, ACTOR_X1, -1000);
        set(actor, ACTOR_FRAME, 0);
        if (actor == 40) {
            if (visible(10) && DATA(36) < 7) {
                speech_play_player(452);
            }
            game_flag_set(219);
            script_actor_hide(40);
        }
    }
}
