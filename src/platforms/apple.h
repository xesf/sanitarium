/*
 * apple.h - what the macOS and iOS backends share (apple.m): the gamepads
 * (GameController) and the sound (AudioToolbox).
 */

#ifndef SAN_APPLE_H
#define SAN_APPLE_H

#include "platform.h"

/* platform_pad_state. */
int apple_pad_state(int index, struct pad_state *out);

/* The rest of platform.h's sound is in apple.m. An app that goes to the
 * background pauses it (iOS); a stream opened meanwhile starts paused. */
void apple_audio_pause(int paused);

/* Opens the stream again, after the system's sound server restarted. */
void apple_audio_reopen(void);

#endif /* SAN_APPLE_H */
