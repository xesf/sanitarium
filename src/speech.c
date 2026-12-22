/*
 * speech.c - Speech_: a spoken line, its sound and its subtitle
 * (speech.h).
 */

#include "speech.h"

#include <string.h>

#include "game.h"
#include "scene.h"
#include "sound.h"
#include "text.h"
#include "world.h"

int g_speech_subtitles = 1;

static resource_id s_sound;     /* 0x455C00 g_speech_soundResourceId */
static resource_id s_text;      /* 0x455C04 g_speechTextResourceId */
static const char *s_line1;     /* 0x455BBC, in WS_FONT1 */
static const char *s_line3;     /* 0x455B40, in WS_FONT3 */

static resource_id world_font(int offset)
{
    return rd_u32(g_world.file.world + offset);
}

/* sntrm.exe 0x414580 Speech_process, with 0x414630 Speech_playResource
 * (the sound always plays: Global_getConstantOne). */
static void speech_process(void)
{
    const char *t = s_text != 0 ? (const char *)resource_try_get(s_text, NULL) : NULL;
    size_t n = t != NULL ? strlen(t) : 0;

    if (n > 0 && t[n - 1] == 1) {
        s_text = 0;
        s_line1 = s_line3 = NULL;
        return;
    }
    s_line1 = s_line3 = NULL;
    if (t != NULL && t[0] == '{') {
        s_line1 = n >= 3 ? t + 3 : t + n;
    } else if (t != NULL) {
        s_line3 = t[0] == '/' ? t + SAN_MIN(n, 2u) : t;
    }
    sound_play(s_sound, 0, g_sound_voice_volume, 0);
}

void speech_play(resource_id sound, resource_id text)
{
    if (s_sound != 0 && sound_is_playing(s_sound)) {
        sound_stop_every(s_sound);
    }
    s_sound = sound;
    s_text = text;
    /* Speech_prepareSpeech: nothing plays yet, so the line starts. */
    if (s_sound != 0 && !sound_is_playing(s_sound)) {
        speech_process();
    }
}

static const u32 s_player_sounds[4] = { SPEECH_MAX_SOUNDS, 0x80040087u, 0x80040124u, 0x800401BAu };
static const u32 s_player_texts[4] = { 0x80000053u, 0x8000014Au, 0x800001E7u, 0x8000027Du };

/* The sound and text of the player's line n, per player type (Max's
 * lines from 259 skip 9). Speech_playIndexed and Speech_playPlayer. */
static resource_id player_line(int n, int adjust)
{
    int type = rd_s32(g_world.file.world + WS_PLAYER_TYPE);

    if (type < 0 || type > 3) {
        return 0;
    }
    if (type == 0 && adjust && n >= 259) {
        n -= 9;
    }
    speech_play(s_player_sounds[type] + (u32)n, s_player_texts[type] + (u32)n);
    return s_player_sounds[type] + (u32)n;
}

resource_id speech_play_indexed(int index)
{
    /* 0x441350 and 0x441300: the first line and how many, 5 kinds for
     * each of the 4 player types. */
    static const int first[20] = { 17, 22, 27, 37, 45, 12, 16, 19, 25, 29,
                                   14, 18, 23, 29, 35, 6, 9, 13, 19, 27 };
    static const int count[20] = { 5, 5, 10, 8, 6, 4, 3, 6, 4, 4,
                                   4, 5, 6, 6, 6, 3, 4, 6, 8, 4 };
    int type = rd_s32(g_world.file.world + WS_PLAYER_TYPE), n;

    if (type < 0 || type > 3 || index < 0 || index > 4) {
        return 0;
    }
    if (type == 0 && index == 1) {
        static const int lines[3] = { 23, 400, 401 };

        return player_line(lines[game_rand() % 3], 1);
    }
    n = first[index + 5 * type] + game_rand() % count[index + 5 * type];
    return player_line(n, 0);
}

resource_id speech_play_player(int n)
{
    return player_line(n, 1);
}

/* rand() & 1 as the original tests it: 1 for an odd draw. */
static int odd(void)
{
    return game_rand() & 1;
}

int speech_remark(int key)
{
    /* The line of each key for Max (type 0) and for the players of
     * chapter 9 (1 .. 3); -2 draws one of two (below), -1 is none. */
    static const signed char max[12] = { -2, -2, 4, 5, 6, 7, 8, 9, 10, 11, -2, -2 };
    static const signed char other[3][12] = {
        { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, -1 },
        { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, -2 },
        { 0, 1, 2, 3, 4, -1, -1, -1, -1, -1, -1, -1 }
    };
    int type = rd_s32(g_world.file.world + WS_PLAYER_TYPE), k = key - 0x70, index = -1;

    if (k < 0 || k > 11 || type < 0 || type > 3) {
        return 0;
    }
    index = type == 0 ? max[k] : other[type - 1][k];
    if (index == -2) {
        switch (k) {
        case 0: index = odd() ? 0 : 1; break;   /* 'p' */
        case 1: index = 3 - odd(); break;       /* 'q' */
        case 10: index = 13 - odd(); break;     /* 'z' */
        default: index = type == 0 ? 15 - odd() : 12 - odd(); break; /* '{' */
        }
    }
    if (s_sound != 0 && sound_is_playing(s_sound)) {
        return 0;
    }
    if (index != -1) {
        speech_play_player(index);
    }
    return index != -1;
}

resource_id speech_play_scene(int group, int offset)
{
    static const u32 sounds[20] = {
        0x8004093Bu, 0x8004093Eu, 0x80040943u, 0x8004095Eu, 0x800301F7u,
        0x80040961u, 0x80040969u, 0x8004096Fu, 0x800301FFu, 0x80040971u,
        0x80040971u, 0x80040978u, 0x80040978u, 0x8004097Eu, 0x80040980u,
        0x80040982u, 0x80040983u, 0x80040984u, 0x80040986u, 0x80040987u
    };
    static const u32 texts[20] = {
        0x800003FEu, 0x80000401u, 0x80000406u, 0x80000421u, 0x80000424u,
        0x8000042Cu, 0x80000434u, 0x8000043Au, 0x8000043Cu, 0x80000440u,
        0x80000445u, 0x8000044Cu, 0x8000044Eu, 0x80000454u, 0x80000456u,
        0x80000458u, 0x80000459u, 0x8000045Au, 0x8000045Cu, 0x8000045Du
    };

    if (group < 0 || group > 19) {
        speech_play(0, 0);
        return 0;
    }
    speech_play(sounds[group] + (u32)offset, texts[group] + (u32)offset);
    return sounds[group] + (u32)offset;
}

void speech_reaction(int n)
{
    int type = rd_s32(g_world.file.world + WS_PLAYER_TYPE);
    resource_id id = (resource_id)n;

    if (type >= 0 && type <= 3) {
        id = s_player_sounds[type] + (u32)(type == 0 && n >= 259 ? n - 9 : n);
    }
    if (s_sound != id || !sound_is_playing(id)) {
        speech_play_player(n);
    }
}

#define PROXY_SOUNDS (SPEECH_MAX_SOUNDS + 0x203u)  /* line n: this + n */
#define PROXY_TEXTS 0x8000050Au

void speech_play_proxy(int n)
{
    speech_play(PROXY_SOUNDS + (u32)n, text_own(PROXY_TEXTS + (u32)n));
}

resource_id speech_sound(void)
{
    return s_sound;
}

/* sntrm.exe 0x414470 Scene_stopSpeech: Escape cuts the line short,
 * unless GAME_FLAG_SPEECH_HELD is set. Lines without a sound wait for their
 * time, which this engine does not keep (g_speech_tick). */
int speech_stop(void)
{
    if (s_sound == 0 || !sound_is_playing(s_sound)) {
        return 0;
    }
    if (!game_flag_get(GAME_FLAG_SPEECH_HELD)) {
        sound_stop_every(s_sound);
    }
    return 1;
}

void speech_reset(void)
{
    s_sound = 0;
    s_text = 0;
    s_line1 = s_line3 = NULL;
}

void speech_update(void)
{
    if (s_sound != 0 && !sound_is_playing(s_sound)) {
        speech_reset();
    }
}

void speech_draw(int player_y)
{
    int y = player_y >= 240 ? 40 : 320;

    if (s_sound == 0 || !g_speech_subtitles) {
        return;
    }
    text_draw_subtitles(s_line3, world_font(WS_FONT3), y);
    text_draw_subtitles(s_line1, world_font(WS_FONT1), y);
}
