/*
 * speech.h - Speech_: a spoken line, its sound and its subtitle.
 *
 * A line is a sound (pack 3 for Max, pack 4 for the others and the
 * scenes) and a text in pack 0. The text starts with "{" for the font of
 * WS_FONT1 and "/" or nothing for WS_FONT3; a text whose last character
 * is 1 is not spoken. The subtitle shows while the sound plays, at the top
 * when the player is in the lower half of the view, else at the bottom.
 */

#ifndef SAN_SPEECH_H
#define SAN_SPEECH_H

#include "resource.h"

/* "Interaction Subtitles" (cfgShowEncounterSubtitles, 0x45A3C4). */
extern int g_speech_subtitles;

/* sntrm.exe 0x4146D0 Speech_play: stops the line playing, starts this. */
void speech_play(resource_id sound, resource_id text);

/* sntrm.exe 0x414710 Speech_playIndexed: one of the player's stock
 * lines of kind `index` (0 .. 4), picked at random. Returns its sound. */
resource_id speech_play_indexed(int index);

/* sntrm.exe 0x414810 Speech_playPlayer: the player's line `n`. */
resource_id speech_play_player(int n);

/* sntrm.exe 0x4148E0 Speech_playScene: line `offset` of group `group`
 * (0 .. 19). */
resource_id speech_play_scene(int group, int offset);

/* sntrm.exe 0x414BB0 Reaction_play: the player's line `n`, unless it is
 * the one playing. */
void speech_reaction(int n);

/* Max's own lines: sound pack 3. */
#define SPEECH_MAX_SOUNDS 0x80030000u

/* sntrm.exe 0x414B90 Speech_playProxy */
void speech_play_proxy(int n);

/* sntrm.exe 0x409580 Scene_speak: keys 0x70 .. 0x7B (F1 .. F12) make
 * the player say a line, by key and player type. Returns 0 when a line
 * is already playing or the key has no line for this player. */
int speech_remark(int key);

/* The sound of the line under way (g_speech_soundResourceId), or 0. */
resource_id speech_sound(void);

/* sntrm.exe 0x414470 Scene_stopSpeech. Returns 1 when a line was
 * playing (Escape then does nothing else). */
int speech_stop(void);

/* Forgets the line, as Script_process 0x46 does. */
void speech_reset(void);

/* Each frame, from Scene_updateScreen (0x40AE30): a line that ended is
 * forgotten. */
void speech_update(void);

/* The subtitle (Speech_prepareSpeech, 0x4144C0), with the player at
 * screen height `player_y` of the 640 x 480 view. */
void speech_draw(int player_y);

#endif /* SAN_SPEECH_H */
