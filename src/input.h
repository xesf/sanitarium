/*
 * input.h - game actions from every kind of input.
 *
 * The original reads the mouse and a few keys through its window procedure
 * (Game_MainWindowWndProc, sntrm.exe 0x4367C0) and routes them to the
 * current event handler (Scene_handleEvent 0x40F5A0, Menu_eventHandler 0x41A500,
 * Encounter_handleEvent 0x413AA0, Puzzle_*_handleEvent). Here every device feeds
 * one set of actions, and each handler reads those:
 *
 *   - Pointer devices (mouse, touch) give a position and the two pointer
 *     buttons: the original way to play.
 *   - Direct devices (gamepad, keyboard) give a movement vector and verbs.
 *     The game walks the player with the vector and picks the nearest
 *     hotspot itself (see docs/controls.md). No pointer is emulated.
 *
 * `last_device` tells the game which of the two to show: the cursor, or
 * the hotspot highlight and button prompts.
 */

#ifndef SAN_INPUT_H
#define SAN_INPUT_H

#include "platform.h"

enum input_device {
    INPUT_DEVICE_MOUSE,
    INPUT_DEVICE_TOUCH,
    INPUT_DEVICE_KEYBOARD,
    INPUT_DEVICE_PAD
};

enum input_action {
    /* Pointer buttons, at pointer_x / pointer_y. */
    INPUT_POINTER_PRIMARY,      /* left click, tap */
    INPUT_POINTER_SECONDARY,    /* right click, two finger tap */

    /* Verbs, from keys and pad buttons. */
    INPUT_CONFIRM,              /* use or talk to the focused hotspot, choose */
    INPUT_CANCEL,               /* back, drop the held item, skip */
    INPUT_INVENTORY,            /* open and close the inventory */
    INPUT_MENU,                 /* the main menu (pause) */
    INPUT_NEXT_TARGET,          /* focus the next hotspot in reach */
    INPUT_PREV_TARGET,
    INPUT_SHOW_HOTSPOTS,        /* held: mark every hotspot on screen */
    INPUT_SKIP,                 /* skip a line of speech or a movie */
    INPUT_RUN,                  /* held: the player walks twice as fast */
    INPUT_ERASE,                /* the last letter of a save's name */
    INPUT_QUICK_SAVE,
    INPUT_QUICK_LOAD,
    INPUT_REMARK,           /* the player says one of his lines */

    /* Directions, for menus, dialogue and puzzles (also repeat when held). */
    INPUT_UP,
    INPUT_DOWN,
    INPUT_LEFT,
    INPUT_RIGHT,

    /* Engine. */
    INPUT_TOGGLE_ASPECT,        /* 4:3, 16:10, 16:9 */
    INPUT_TOGGLE_FULLSCREEN,
    INPUT_QUIT,                 /* the window was closed */

    /* Debug and viewer. */
    INPUT_DEBUG,                /* the debug menu (F1, Select + Start) */
    INPUT_WALKTHROUGH,          /* the walkthrough checklist, in debug (F3, Select + Y) */
    INPUT_PAGE_NEXT,
    INPUT_PAGE_PREV,
    INPUT_SCREENSHOT,

    INPUT_ACTION_COUNT
};

SAN_STATIC_ASSERT(INPUT_ACTION_COUNT <= 32, input_actions_fit_a_mask);

struct input_state {
    u32 down;       /* bit (1 << enum input_action): held now */
    u32 pressed;    /* went down this frame (or repeated, for directions) */
    u32 released;   /* went up this frame */

    int pointer_x, pointer_y;   /* frame pixels */
    int pointer_moved;          /* this frame */
    int pointer_inside;         /* the pointer is over the frame */
    int wheel;                  /* notches this frame, + up */

    /* Movement, -1..1, from the left stick, the d-pad or the arrows. */
    float move_x, move_y;
    /* Camera pan, -1..1, from the right stick or WASD. */
    float look_x, look_y;

    enum input_device last_device;
    int pad_connected;

    /* Characters typed this frame, for save names. */
    int text[16];
    int text_count;
};

extern struct input_state g_input;

void input_init(void);

/* Drains the platform's events and reads the pads. Call once a frame. */
void input_update(void);

static inline int input_down(enum input_action a)
{
    return (g_input.down >> a) & 1;
}

static inline int input_pressed(enum input_action a)
{
    return (g_input.pressed >> a) & 1;
}

static inline int input_released(enum input_action a)
{
    return (g_input.released >> a) & 1;
}

/* Whether the player is using a pointer (show the cursor) or a direct
 * device (show the focus highlight). */
static inline int input_pointer_mode(void)
{
    return g_input.last_device == INPUT_DEVICE_MOUSE || g_input.last_device == INPUT_DEVICE_TOUCH;
}

/* Rebinding the keyboard (the Keyboard Config screen, config.ini): the
 * actions that have a key of their own, by index; a key's name. Setting
 * a key another of them has swaps the two; fixed keys are refused (0).
 * input_last_key is the key that went down this frame, for the screen
 * that waits for one. */
int input_rebindable_count(void);
int input_rebindable_action(int i);
const char *input_rebindable_name(int i);
int input_key_of(int action);
int input_set_key(int action, int key);
void input_reset_keys(void);
int input_last_key(void);
const char *input_key_name(int key);
int input_key_from_name(const char *name);

#endif /* SAN_INPUT_H */
