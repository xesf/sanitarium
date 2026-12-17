/*
 * script.h - the scene scripts ("action lists") and the queue that runs
 * them.
 *
 * A script is a record of SCRIPT_RECORD_SIZE bytes: 161 commands of
 * SCRIPT_COMMAND_SIZE bytes (a line count in the first, the opcode, nine
 * parameters), then a variable (opcodes 0x54 and 0x55) and a counter.
 * Commands keep their own state in their parameters (a wait started, a
 * sound playing), so the records are changed as they run.
 *
 * The queue holds up to 9 scripts, each with the line it is at and the
 * actor it runs for, linked in the order they were queued. Every scene
 * frame runs each queued script until it ends or waits; one that waits
 * goes on at the same line next frame.
 */

#ifndef SAN_SCRIPT_H
#define SAN_SCRIPT_H

#include "sanitarium.h"

#define SCRIPT_QUEUE_SIZE 10    /* entry 0 is never used */
#define SCRIPT_COMMAND_SIZE 0x2C
#define CMD_OPCODE 4                    /* a command's opcode */
#define CMD_PARAM(n) (4 + 4 * (n))      /* and its parameter n (1 .. 9) */
#define SCRIPT_LINES 161
#define SCRIPT_VARIABLE 0x1BB0  /* field_1BB0 */

struct script_entry {
    int script;                 /* -1: free */
    int line;
    int actor;
    int next, prev;             /* entry indices, 0: none */
};

struct script_queue {
    struct script_entry entries[SCRIPT_QUEUE_SIZE];
    int first, last;
    int skip;                   /* g_skipProcessing: nothing is queued */
};

extern struct script_queue g_scripts;

/* Set by --shot: there is no window, so the blocking palette fades of
 * the scripts are skipped. */
extern int g_script_headless;

/* g_flag2: a script's line plays that a click cuts (Scene_handleEvent
 * 0x40F5A0 then only stops the speech). */
int script_line_cut(void);

/* sntrm.exe 0x401020 Script_resetQueue */
void script_reset(void);
/* sntrm.exe 0x401050 Script_queueScript */
void script_queue(int script, int actor);
/* sntrm.exe 0x401100 Script_updateQueue: takes queue entry `entry`
 * off the queue. */
void script_unlink(int entry);

/* sntrm.exe 0x401000 Script_isInQueue */
int script_in_queue(int script);
/* sntrm.exe 0x402120 Script_process: runs the queue for one frame.
 * Returns 1 when a script left the scene. */
int script_process(void);

/* The actor's 8 item slots (Actor_process_41BDB0 / 41BC00 / 41BCC0). */
int script_has_item(int actor, int item, int count);
void script_add_item(int actor, int item, int count);
void script_remove_item(int actor, int item, int count);
/* sntrm.exe 0x40A230 Actor_hide and 0x40A210 Actor_show */
void script_actor_hide(int actor);
void script_actor_show(int actor);

/* Print each command run (SAN_SCRIPT_TRACE, the debug menu). */
extern int g_script_trace;

/* Not in the original: a watcher of the queue, for the walkthrough's
 * log; NULL (a test per command) when none. `entry` is the queue entry,
 * `line` the command's line, `cmd` the command (NULL but for COMMAND and
 * WAITS). */
enum script_event {
    SCRIPT_EVENT_QUEUED,
    SCRIPT_EVENT_COMMAND,       /* a command is about to run */
    SCRIPT_EVENT_WAITS,         /* ... and it left the script waiting there */
    SCRIPT_EVENT_ENDED
};
extern void (*g_script_watch)(enum script_event event, int entry, int script, int actor, int line,
                              const u8 *cmd);

/* The scripts' opcodes (each script line's second dword). Names after
 * decomp/scripts/sanityscene.py where it has them. */
enum script_op {
    SCRIPT_RETURN0 = 0x00,                  /* the end of the script */
    SCRIPT_SET_GAME_FLAG = 0x01,            /* param1 */
    SCRIPT_CLEAR_GAME_FLAG = 0x02,          /* param1 */
    SCRIPT_TOGGLE_GAME_FLAG = 0x03,         /* param1 */
    SCRIPT_JUMP_IF_GAME_FLAG = 0x04,        /* param1, to param2 (param3 0: when set) */
    SCRIPT_HIDE_CURSOR = 0x05,
    SCRIPT_SHOW_CURSOR = 0x06,              /* and frees the player */
    SCRIPT_PLAY_ANIM = 0x07,                /* an object's animation */
    SCRIPT_MOVE_SCENE_POS = 0x08,           /* the camera to a point */
    SCRIPT_HIDE_ACTOR = 0x09,
    SCRIPT_SHOW_ACTOR = 0x0A,
    SCRIPT_SET_ACTOR_POSITION = 0x0B,       /* actor, x, y, frame, direction */
    SCRIPT_SET_SCENE_MOTION = 0x0C,         /* the camera's mode */
    SCRIPT_DISABLE_ACTOR = 0x0D,
    SCRIPT_ENABLE_ACTOR = 0x0E,
    SCRIPT_FADE_BARRIERS = 0x0F,            /* objects fade in or out */
    SCRIPT_RETURN = 0x10,
    SCRIPT_DESTROY_OBJECT = 0x11,
    SCRIPT_JUMP_IF_NO_PATH = 0x12,          /* an actor walks there, or to param4 */
    SCRIPT_WALK_ACTOR = 0x13,               /* and waits */
    SCRIPT_WAIT_ACTOR_WALK = 0x14,
    SCRIPT_RESET_ANIM = 0x16,               /* an object to its first or last frame */
    SCRIPT_DISABLE_OBJECT = 0x17,
    SCRIPT_PLAY_SOUND = 0x18,               /* waiting with param2 */
    SCRIPT_JUMP_IF_FLAG_1 = 0x19,           /* an object's, area's or actor's flag bit 1 clear */
    SCRIPT_SET_FLAG_1 = 0x1A,
    SCRIPT_CLEAR_FLAG_1 = 0x1B,
    SCRIPT_JUMP_IF_FLAG_4 = 0x1C,
    SCRIPT_SET_FLAG_4 = 0x1D,
    SCRIPT_CLEAR_FLAG_4 = 0x1E,
    SCRIPT_JUMP_IF_FLAG_2 = 0x1F,
    SCRIPT_SET_FLAG_2 = 0x20,
    SCRIPT_CLEAR_FLAG_2 = 0x21,
    SCRIPT_ADD_ITEM = 0x22,
    SCRIPT_REMOVE_ITEM = 0x23,
    SCRIPT_JUMP_IF_NO_ITEM = 0x24,
    SCRIPT_RUN_ENCOUNTER = 0x25,
    SCRIPT_JUMP_IF_FLAG_16 = 0x26,
    SCRIPT_SET_FLAG_16 = 0x27,
    SCRIPT_CLEAR_FLAG_16 = 0x28,
    SCRIPT_SET_HELD_ITEM = 0x29,            /* ACTOR_FIELD_638 */
    SCRIPT_JUMP_IF_NOT_HELD = 0x2A,         /* param2 not in hand: to param3 */
    SCRIPT_CHANGE_SCENE = 0x2B,
    SCRIPT_ACTOR_ANIM = 0x2C,               /* an actor's animation */
    SCRIPT_PLAY_MOVIE = 0x2D,
    SCRIPT_STOP_OBJECT_SOUNDS = 0x2E,
    SCRIPT_SKIP_ON = 0x2F,                  /* a click skips the script */
    SCRIPT_SKIP_OFF = 0x30,
    SCRIPT_SET_SCENE_RECT = 0x31,           /* and fades to black */
    SCRIPT_CHANGE_MUSIC = 0x32,
    SCRIPT_STOP_MUSIC = 0x33,
    SCRIPT_WAIT_2_FRAMES = 0x34,
    SCRIPT_SET_AMBIENT_VOLUME = 0x35,
    SCRIPT_JUMP = 0x36,                     /* to param1 */
    SCRIPT_RUN_PUZZLE = 0x37,
    SCRIPT_JUMP_IF_FLAG_8 = 0x38,
    SCRIPT_SET_FLAG_8 = 0x39,
    SCRIPT_CLEAR_FLAG_8 = 0x3A,
    SCRIPT_PALETTE_TO_GREY = 0x3B,          /* over 22 frames */
    SCRIPT_WAIT_FRAMES = 0x3C,
    SCRIPT_WAIT_OBJECT_FRAME = 0x3D,
    SCRIPT_CLOSE_MATTE_BARS = 0x3E,         /* over 22 frames */
    SCRIPT_JUMP_IF_NOT_ACTOR = 0x3F,        /* the script's actor is not param1 */
    SCRIPT_SPEECH_INDEXED = 0x40,
    SCRIPT_SPEECH_PLAYER = 0x41,
    SCRIPT_SPEECH_ACTOR = 0x42,
    SCRIPT_MOVE_SCENE_POS_TO_ACTOR = 0x43,
    SCRIPT_FADE_BLACK = 0x44,
    SCRIPT_FADE_TO_PALETTE = 0x45,
    SCRIPT_PROXY_LINE = 0x46,               /* a line with an actor talking or objects swapped */
    SCRIPT_FACE_OBJECT = 0x47,
    SCRIPT_MATTE_ONCE = 0x48,
    SCRIPT_MATTE = 0x49,
    SCRIPT_JUMP_IF_SOUND = 0x4A,            /* playing (param3 1) or not */
    SCRIPT_CHANGE_PLAYER = 0x4B,
    SCRIPT_ACTOR_STATUS_14 = 0x4C,          /* or back */
    SCRIPT_STOP_SOUND = 0x4D,
    SCRIPT_JUMP_RANDOM = 0x4E,
    SCRIPT_DRAW_GAME = 0x4F,
    SCRIPT_QUIT = 0x50,
    SCRIPT_JUMP_IF_OBJECT_FRAME = 0x51,     /* to param9 */
    SCRIPT_FREE_ACTOR_GRAPHICS = 0x52,
    SCRIPT_SET_ACTOR_KIND = 0x53,
    SCRIPT_SET_VARIABLE = 0x54,             /* param1, or a random number below it */
    SCRIPT_JUMP_IF_VARIABLE = 0x55,         /* to param8 */
    SCRIPT_WALK_TO_ACTOR = 0x56,
    SCRIPT_SET_PALETTE = 0x57,
    SCRIPT_SET_OBJECT_FRAME = 0x58,
    SCRIPT_OBJECT_ANIMATING = 0x59,
    SCRIPT_SET_WANDER_AREA = 0x5A,
    SCRIPT_SET_TRANSPARENCY = 0x5B,
    SCRIPT_QUEUE_AREA_SCRIPT = 0x5C,
    SCRIPT_REFLECTION = 0x5D,
    SCRIPT_CLEAR_REFLECTION = 0x5E,
    SCRIPT_WAIT_OBJECT_END = 0x5F,
    SCRIPT_SET_AREA_FLAG = 0x60,
    SCRIPT_CHANGE_PLAYER_CHAPTER9 = 0x61,
    SCRIPT_SHOW_MENU = 0x62,
    SCRIPT_WAIT_SPEECH = 0x63,
    SCRIPT_OP_COUNT
};

#endif /* SAN_SCRIPT_H */
