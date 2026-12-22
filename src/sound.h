/*
 * sound.h - Sound_: sound effects, speech and music.
 *
 * The original gives each sound its own DirectSound buffer (up to 511,
 * the table at 0x457948, 12 bytes each) and streams the music through one
 * more. Here one mixer plays them all into the host's output
 * (platform_audio_open). Volumes keep DirectSound's scale: hundredths of a
 * decibel, 0 the loudest and -10000 silence. Pans go from -10000 (left
 * only) to 10000 (right only).
 *
 * Without an output (--shot) sounds still last as long as they would
 * play, by the clock that sound_clock is given, so the scripts that wait
 * on them behave the same.
 */

#ifndef SAN_SOUND_H
#define SAN_SOUND_H

#include "resource.h"

enum { SOUND_SILENCE = -10000 };

/* The engine's own sounds, in resource pack 18 (0x12). */
#define SOUND_ITEM_ADDED 0x80120000u    /* an item into the inventory */
#define SOUND_COMMON_1 0x80120001u      /* objects fade (opcode 0x0F, param 3 clear) */
#define SOUND_COMMON_2 0x80120002u      /* the inventory toggled while open */
#define SOUND_ITEM_HOVER 0x80120003u    /* the focus on another item */
#define SOUND_ITEM_CHOSEN 0x80120004u
#define SOUND_COMMON_5 0x80120005u      /* the inventory toggled while shut, or put away */
#define SOUND_COMMON_6 0x80120006u      /* objects fade (opcode 0x0F, param 3 set) */
#define SOUND_INTRO_VOICE 0x80120007u   /* Game_playIntro's line after the movie */

/* The settings, from Config_load (sntrm.exe 0x41A970) and its defaults. */
extern int g_sound_music_volume;    /* "Music Volume", -1500 */
extern int g_sound_ambient_volume;  /* "Ambient Volume", -2000 */
extern int g_sound_sfx_volume;      /* "SFX Volume", -1000 */
extern int g_sound_voice_volume;   /* "Voice Volume", -750 */
extern int g_sound_muted;          /* the debug menu: silence, time runs */

/* sntrm.exe 0x4311F0 Sound_init. With `output` 0 nothing is heard. */
void sound_init(int output);
/* sntrm.exe 0x4365D0 Sound_exit */
void sound_shutdown(void);

/* The game's clock in ms, once a frame. Without an output, sounds advance
 * by it. Enhanced's long sounds are decoded further here (clip.h). */
void sound_clock(u32 tick);

/* sntrm.exe 0x431590 Sound_playSound: a WAVE resource. A volume at or
 * below SOUND_SILENCE does not play. Returns 1 when it plays. */
int sound_play(resource_id id, int loop, int volume, int pan);

/* sntrm.exe 0x431520 Sound_isPlaying */
int sound_is_playing(resource_id id);

/* sntrm.exe 0x431430 Sound_stopResourceId: the first one playing. */
int sound_stop(resource_id id);

/* sntrm.exe 0x4314B0 Sound_stopAllResourceId */
int sound_stop_every(resource_id id);

/* sntrm.exe 0x4314F0 Sound_stopAll: every sound, not the music. */
int sound_stop_all(void);

/* sntrm.exe 0x431A70 Sound_setVolume and 0x431AE0 Sound_setPanning: the
 * first one playing. */
int sound_set_volume(resource_id id, int volume);
int sound_set_pan(resource_id id, int pan);

/* Stops what plays from a pack before it is released. */
void sound_forget_pack(int pack);

/* Frees the loaded sounds and speech that do not play now; they are read
 * again when they are next played. The original maps its packs, and the
 * system drops what is not used. */
void sound_release_unused(void);

/* sntrm.exe 0x431BF0 Sound_playMusic: loops the WAVE resource; id 0
 * stops the music. A volume above 0 keeps the one set. */
int sound_play_music(resource_id id, int volume);

/* sntrm.exe 0x431B90 Sound_setMusicVolume, 0x431BC0 Sound_getMusicVolume */
int sound_set_music_volume(int volume);
int sound_music_volume(void);

/* A stream of 16 bit samples played in the order they come, for a
 * movie's sound (SmackSoundOnOff and the Smacker library's own
 * DirectSound buffer). `gain` is linear, 1 as recorded. */
void sound_stream_open(int rate, int channels, float gain);
void sound_stream_push(const s16 *samples, int count);
void sound_stream_close(void);

/* sntrm.exe 0x432CA0 Sound_getAdjustedVolume: the integer square root. */
int sound_isqrt(u32 value);

#endif /* SAN_SOUND_H */
