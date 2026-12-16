/*
 * game.c - the game state (see game.h).
 */

#include <string.h>

#include "game.h"
#include "cursor.h"

static u32 s_flags[GAME_FLAG_COUNT / 32];

static int flag_ok(int flag)
{
    if (flag < 0 || flag >= GAME_FLAG_COUNT) {
        /* SCN.012's ambient sound 1 asks for flag 99999 each frame: told
         * once per flag, read as clear. */
        static int told[8], count;
        int i;

        for (i = 0; i < count && told[i] != flag; i++) {
        }
        if (i == count && count < 8) {
            told[count++] = flag;
            san_log("game flag %d out of range (read as clear)\n", flag);
        }
        return 0;
    }
    return 1;
}

/* sntrm.exe 0x407C90 Game_setGameFlag */
void game_flag_set(int flag)
{
    if (flag_ok(flag)) {
        s_flags[flag / 32] |= 1u << (flag % 32);
    }
}

/* sntrm.exe 0x407CD0 Game_clearGameFlag */
void game_flag_clear(int flag)
{
    if (flag_ok(flag)) {
        s_flags[flag / 32] &= ~(1u << (flag % 32));
    }
}

/* sntrm.exe 0x407D10 Game_toggleGameFlag */
void game_flag_toggle(int flag)
{
    if (flag_ok(flag)) {
        s_flags[flag / 32] ^= 1u << (flag % 32);
    }
}

/* sntrm.exe 0x407D50 Game_isGameFlagSet */
int game_flag_get(int flag)
{
    return flag_ok(flag) ? (int)((s_flags[flag / 32] >> (flag % 32)) & 1) : 0;
}

void game_flags_reset(void)
{
    memset(s_flags, 0, sizeof(s_flags));
}

void game_flags_save(u8 *block)
{
    u32 i;

    for (i = 0; i < GAME_FLAG_SAVED / 4; i++) {
        wr_u32(block + 4 * i, s_flags[i]);
    }
    for (; i < GAME_FLAG_COUNT / 32; i++) {
        if (s_flags[i] != 0) {
            san_log("game flags %u .. %u: not in the save\n", (unsigned)(32 * i),
                    (unsigned)(32 * i + 31));
        }
    }
}

void game_flags_load(const u8 *block)
{
    u32 i;

    game_flags_reset();
    for (i = 0; i < GAME_FLAG_SAVED / 4; i++) {
        s_flags[i] = rd_u32(block + 4 * i);
    }
}

/* The loop of sntrm.exe 0x40AD10 Object_isVisible. The negative case calls
 * code at 0x407D90, inside Game_isGameFlagSet's range in the export, that
 * tests the flag is clear. */
int game_flags_match(const s32 *flags, int count)
{
    int i;

    for (i = 0; i < count && flags[i] != 0; i++) {
        int set = flags[i] > 0 ? game_flag_get(flags[i]) : !game_flag_get(-flags[i]);

        if (!set) {
            return 0;
        }
    }
    return 1;
}

static u32 s_rand_seed = 1;

void game_srand(u32 seed)
{
    s_rand_seed = seed;
}

static int s_global_flag1;

void game_global_flag1_set(int on)
{
    s_global_flag1 = on != 0;
}

int game_global_flag1(void)
{
    return s_global_flag1;
}

int game_takes_clicks(void)
{
    return !cursor_hidden() || s_global_flag1;
}

int game_rand(void)
{
    s_rand_seed = s_rand_seed * 214013u + 2531011u;
    return (int)((s_rand_seed >> 16) & 0x7FFF);
}
