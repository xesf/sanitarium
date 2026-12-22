/*
 * platform.h - the host abstraction layer.
 *
 * sntrm.exe talks to Win32, DirectDraw and DirectSound directly. Every one
 * of those touch points goes through here, so the engine stays portable.
 * Each host has a backend in src/platforms/ (macos.m, ...). A backend uses
 * only the libraries that come with its system: no SDL, no third party code.
 *
 * Input arrives in two forms:
 *   - events, for keys, mouse buttons and touches, which must not be lost
 *     between two frames;
 *   - the state of each gamepad, polled once a frame, because sticks and
 *     triggers are continuous.
 * input.c turns both into game actions (input.h). The engine never sees a
 * key code or a pad button directly.
 */

#ifndef SAN_PLATFORM_H
#define SAN_PLATFORM_H

#include <stdio.h>

#include "sanitarium.h"

/* ---- keys ------------------------------------------------------------- */

/* Host independent key codes. A backend maps its own codes to these. */
enum key {
    KEY_NONE = 0,
    KEY_A = 'a', /* KEY_A .. KEY_Z are 'a' .. 'z' */
    KEY_Z = 'z',
    KEY_0 = '0', /* KEY_0 .. KEY_9 are '0' .. '9' */
    KEY_9 = '9',
    KEY_SPACE = ' ',
    KEY_ESCAPE = 0x100,
    KEY_RETURN,
    KEY_TAB,
    KEY_BACKSPACE,
    KEY_DELETE,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_HOME,
    KEY_END,
    KEY_PAGE_UP,
    KEY_PAGE_DOWN,
    KEY_SHIFT,
    KEY_CONTROL,
    KEY_ALT,     /* Option on macOS */
    KEY_COMMAND, /* Command on macOS, the Windows key elsewhere */
    KEY_F1,      /* KEY_F1 .. KEY_F12 are consecutive */
    KEY_F12 = KEY_F1 + 11,
    KEY_COUNT
};

/* ---- gamepad ---------------------------------------------------------- */

/* Named by position, as on an Xbox pad: PAD_A is the bottom face button
 * (Cross on a PlayStation pad, B on a Nintendo pad). */
enum pad_button {
    PAD_A,
    PAD_B,
    PAD_X,
    PAD_Y,
    PAD_L1,
    PAD_R1,
    PAD_L2, /* also reported as an axis */
    PAD_R2,
    PAD_L3,
    PAD_R3,
    PAD_START,
    PAD_SELECT, /* Back, View, Share, Minus */
    PAD_UP,
    PAD_DOWN,
    PAD_LEFT,
    PAD_RIGHT,
    PAD_BUTTON_COUNT
};

enum pad_axis {
    PAD_AXIS_LX,
    PAD_AXIS_LY, /* positive is down */
    PAD_AXIS_RX,
    PAD_AXIS_RY,
    PAD_AXIS_L2, /* 0 .. 32767 */
    PAD_AXIS_R2,
    PAD_AXIS_COUNT
};

struct pad_state {
    int connected;
    u32 buttons;                /* bit (1 << enum pad_button) */
    s16 axes[PAD_AXIS_COUNT];   /* -32768 .. 32767 */
};

#define PAD_MAX 4

/* ---- events ----------------------------------------------------------- */

enum platform_event_kind {
    PLATFORM_EVENT_NONE = 0,
    PLATFORM_EVENT_QUIT,
    PLATFORM_EVENT_KEY_DOWN,     /* code: enum key */
    PLATFORM_EVENT_KEY_UP,
    PLATFORM_EVENT_TEXT,         /* code: a Unicode character typed (save names) */
    PLATFORM_EVENT_MOUSE_MOVE,   /* x, y */
    PLATFORM_EVENT_MOUSE_DOWN,   /* code: 1 left, 2 right, 3 middle; x, y */
    PLATFORM_EVENT_MOUSE_UP,
    PLATFORM_EVENT_MOUSE_WHEEL,  /* code: +1 a notch up, -1 down */
    PLATFORM_EVENT_TOUCH_DOWN,   /* code: finger id; x, y */
    PLATFORM_EVENT_TOUCH_MOVE,
    PLATFORM_EVENT_TOUCH_UP,
    PLATFORM_EVENT_FOCUS_LOST,   /* release every key and button */
    /* A touch screen's own button, drawn by the backend (iOS). Not keys:
     * they do not end pointer mode. */
    PLATFORM_EVENT_BACK,         /* cancel, skip, or the menu, as Escape */
    PLATFORM_EVENT_VIEW          /* the view toggle */
};

struct platform_event {
    enum platform_event_kind kind;
    int code;
    int x, y;   /* frame pixels: the size given to platform_video_set_mode */
    int modifiers; /* PLATFORM_MOD_* held when the event came */
};

enum {
    PLATFORM_MOD_SHIFT = 1 << 0,
    PLATFORM_MOD_CONTROL = 1 << 1,
    PLATFORM_MOD_ALT = 1 << 2,
    PLATFORM_MOD_COMMAND = 1 << 3
};

/* Returns 1 and fills `out` while events are queued, 0 when the queue is
 * empty. Also runs the host's own event loop. Replaces the PeekMessageA
 * pump in WinMain (sntrm.exe 0x436EA0) and Game_MainWindowWndProc
 * (0x4367C0). */
int platform_poll_event(struct platform_event *out);

/* The state of gamepad `index` (0 .. PAD_MAX - 1) as of the last
 * platform_poll_event. Returns 0, with `out` cleared, when none is there. */
int platform_pad_state(int index, struct pad_state *out);

/* Rumble, strength 0..1 per motor, for `ms` milliseconds. Hosts without
 * it ignore the call. */
void platform_pad_rumble(int index, float low, float high, int ms);

/* What is written on the pad's PAD_A, for the prompt at the hotspot in
 * focus: "A" (input.c) unless a backend sets it (the Vita's "X"). */
extern const char *g_platform_confirm_name;

/* ---- video ------------------------------------------------------------ */

/* Opens the window. `width` x `height` is the frame size; the window keeps
 * the frame's shape at any size and fills the rest with black.
 * Replaces Screen_setVideoMode (sntrm.exe 0x435C90). */
int platform_video_init(const char *title, int width, int height);
void platform_video_shutdown(void);

/* Changes the frame size, for the 4:3 / 16:10 / 16:9 toggle. The window
 * keeps its size. */
void platform_video_set_mode(int width, int height);

/* Shows an 8 bit indexed frame of the size last set. `pitch` is the
 * distance between rows in bytes. Replaces Screen_blitScreen (0x436120). */
void platform_video_present(const u8 *pixels, int pitch);

/* Shows a true colour frame, 0x00RRGGBB a pixel, `pitch` pixels between
 * rows, of any size with the shape of the size last set (the HD mode's,
 * twice it). Event coordinates stay in the size last set. Not in the
 * original. */
void platform_video_present_rgb(const u32 *pixels, int width, int height, int pitch);

/* 256 colours, 3 bytes each, 0..255. Replaces the DirectDraw palette
 * set by Screen_setupPalette (0x4320E0). */
void platform_video_set_palette(const u8 *rgb);

/* The display's size in pixels when the output should follow its shape
 * (a handheld's or phone's screen), else 0 x 0: a desktop's window takes
 * the output's shape instead. */
void platform_display_size(int *width, int *height);

void platform_video_toggle_fullscreen(void);
int platform_video_is_fullscreen(void);

/* Shows or hides the host's own mouse pointer over the window. The game
 * draws its own cursor. */
void platform_show_system_cursor(int show);

/* ---- audio ------------------------------------------------------------ */

/* Fills `frames` frames of 16 bit stereo, interleaved, from the host's
 * audio thread. */
typedef void (*platform_audio_fn)(s16 *out, int frames, void *user);

/* Starts the output at `rate` Hz. Returns 0 when there is none; the game
 * then runs silent. Replaces DirectSound (Sound_init, sntrm.exe 0x4311F0). */
int platform_audio_open(int rate, platform_audio_fn fn, void *user);
void platform_audio_close(void);

/* Keeps the audio thread out while the engine changes what it mixes. */
void platform_audio_lock(void);
void platform_audio_unlock(void);

/* ---- time ------------------------------------------------------------- */

/* Milliseconds since platform_video_init. Replaces Game_getTick
 * (sntrm.exe 0x430DB0) and the timer thread Game_timerThread. */
u32 platform_ticks(void);
void platform_delay(u32 ms);

/* ---- files ------------------------------------------------------------ */

/* Folders that may hold the game, in order: the backend's (the program's
 * folder, the app bundle's resources, an SD card), then data/ and the
 * current folder. Writes up to `max` paths; returns how many. The
 * release layer (release.h) looks inside each for the game's layouts
 * and handles SANITARIUM_DATA_DIR. */
int platform_data_dir_candidates(char paths[][1024], int max);

/* `name` inside `dir`, matched without regard to case, written as a full
 * path to `out` (the name's case as on disk). `name` may hold folders
 * ("Vids/MOV001.SMK", ".." too). Returns 1 when found. The original
 * asked Windows, which ignores case; the GOG release mixes "Mov001.smk"
 * and "mov000.smk", Enhanced has "res.001" and "SCN.005". */
int platform_find_file(const char *dir, const char *name, char *out, size_t out_size);

/* The size of an open file (0 when it cannot be told), leaving it at its
 * start; and a move to `at` bytes from the start, 1 when done. For the
 * files that may pass 2 GB (HD.pak, Unity's .resource files): fseek's
 * `long` is 32 bits on Windows and on 32 bit systems. */
u64 platform_file_size(FILE *f);
int platform_file_seek(FILE *f, u64 at);

/* The folder for saves and settings, created if needed:
 * SANITARIUM_SAVE_DIR if set, else "Sanitarium" in the folder the
 * backend gives (backend_user_data_dir: ~/Library/Application Support
 * on macOS). */
const char *platform_save_dir(void);

/* ---- messages --------------------------------------------------------- */

void platform_error_box(const char *title, const char *message);

#endif /* SAN_PLATFORM_H */
