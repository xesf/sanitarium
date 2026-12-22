/*
 * walkthrough_int.h - the steps' format, for the chapters' tables in
 * src/walkthrough/ (see docs/walkthrough.md).
 */

#ifndef SAN_WALKTHROUGH_INT_H
#define SAN_WALKTHROUGH_INT_H

/* What proves a step happened: all of these state checks come from the
 * game's saved state, so a loaded game shows its ticks too. */
enum wt_cond_kind {
    WT_NONE,            /* never true (an unused alternative) */
    WT_FLAG,            /* game flag a is set */
    WT_FLAG_CLEAR,      /* game flag a is clear */
    WT_OBJECT_GONE,     /* object id a was destroyed (script opcode 0x11) */
    WT_ENCOUNTER,       /* encounter a ran at least once (its record's +0x6C) */
    WT_ITEM,            /* the player carries item a */
    WT_SCENE_PAST,      /* the game is past scene a (a later scene) */
    /* For bug checks (docs/bugs.md): the game did not lock up. */
    WT_PLAYER_FREE,     /* the player can act: cursor shown, no script holds him */
    WT_AREA_ON,         /* action area id a can still be used (its game flags hold) */
    WT_PLAYER_IN,       /* the player's feet are in walkable area id a */
    WT_PLAYER_AT,       /* the player's feet are at (a, b) */
    WT_ITEM_COUNT,      /* the player carries item a, at least b of it */
    WT_MENU_SHOWN       /* the menu is open (the end credits after the last scene) */
};

struct wt_cond {
    enum wt_cond_kind kind;
    int a, b;
};

/* What the autoplay does, in order; each waits until the player can act
 * (or the puzzle takes clicks), then is done once. */
enum wt_op_kind {
    WT_END,
    WT_USE_AREA,        /* use action area id a (the pad's Confirm on it) */
    WT_USE_OBJECT,      /* use object id a */
    WT_ITEM_ON_AREA,    /* item a from the inventory, used on area id b */
    WT_ITEM_ON_OBJECT,  /* item a on object id b */
    WT_WALK,            /* walk to (a, b) on the background (its path) */
    WT_OPEN_PUZZLE,     /* use action area id a until a puzzle opens (a first use may
                         * only remark on it) */
    WT_PART,            /* press the open puzzle's part a (the pad focus on it, A) */
    WT_WAIT,            /* a frames */
    WT_TAKE_STAIRS,     /* walk into link area id a; done once its script takes over */
    WT_HOLD,            /* hold actions mask a while a script holds the player (the
                         * cursor hidden), from the next frame until he is free */
    WT_USE_ACTOR,       /* use actor a (a talk with someone who walks about) */
    WT_ASK_ALL,         /* the step's talks ask about every keyword before leaving */
    WT_KEYWORD,         /* in the talk that opens, ask keyword number a (when none
                         * opens, as a first use may only remark, the try ends) */
    WT_STRIKE,          /* from now to the step's end, use actors a .. b (they
                         * attack) whenever one is shown in reach of the player */
    WT_AREA_WAIT,       /* wait until action area id a can be used (its flags hold) */
    WT_LEAVE,           /* leave the open puzzle, as B does (one with nothing to
                         * solve, or one that hides the pointer) */
    WT_CHOOSE_ITEM,     /* in the items that the game opened for a choice, take
                         * item a (as the pad's A on it) */
    WT_OBJECT_EDGE,     /* wait until object id a turns shown (b 1) or put away
                         * (b 0) from the other state: the moment a trap starts or
                         * stops firing, for the next walk to go then */
    WT_USE_ITEM,        /* open the items (as a click on the player) and take item
                         * a: an item used on its own (chapter 9's doll, comic and
                         * statue change the player) */
    WT_USE_SHOWN        /* use object id a if it is shown, else nothing (chapter 4's
                         * lost tickets, there only for a player without any) */
};

struct wt_op {
    enum wt_op_kind kind;
    int a, b;
};

/* The tables' words. */
#define FLAG(n)             { WT_FLAG, (n), 0 }
#define FLAG_CLEAR(n)       { WT_FLAG_CLEAR, (n), 0 }
#define OBJECT_GONE(id)     { WT_OBJECT_GONE, (id), 0 }
#define ENCOUNTER_RAN(n)    { WT_ENCOUNTER, (n), 0 }
#define HAS_ITEM(n)         { WT_ITEM, (n), 0 }
#define SCENE_PAST(n)       { WT_SCENE_PAST, (n), 0 }
#define PLAYER_FREE         { WT_PLAYER_FREE, 0, 0 }
#define AREA_ON(id)         { WT_AREA_ON, (id), 0 }
#define PLAYER_IN(id)       { WT_PLAYER_IN, (id), 0 }
#define PLAYER_AT(x, y)     { WT_PLAYER_AT, (x), (y) }
#define ITEM_COUNT(i, n)    { WT_ITEM_COUNT, (i), (n) }
#define MENU_SHOWN          { WT_MENU_SHOWN, 0, 0 }
#define USE_AREA(id)        { WT_USE_AREA, (id), 0 }
#define USE_OBJECT(id)      { WT_USE_OBJECT, (id), 0 }
#define ITEM_ON_AREA(i, id) { WT_ITEM_ON_AREA, (i), (id) }
#define ITEM_ON_OBJECT(i, id) { WT_ITEM_ON_OBJECT, (i), (id) }
#define WALK(x, y)          { WT_WALK, (x), (y) }
#define OPEN_PUZZLE(id)     { WT_OPEN_PUZZLE, (id), 0 }
#define PART(n)             { WT_PART, (n), 0 }
#define PRESS(n, k)         { WT_PART, (n), (k) }  /* part n, k times, each followed by
                                                    * PRESS_GAP frames */
#define WAIT(frames)        { WT_WAIT, (frames), 0 }
#define TAKE_STAIRS(id)     { WT_TAKE_STAIRS, (id), 0 }
#define HOLD(mask)          { WT_HOLD, (mask), 0 }
#define USE_ACTOR(n)        { WT_USE_ACTOR, (n), 0 }
#define ASK_ALL             { WT_ASK_ALL, 0, 0 }
#define KEYWORD(n)          { WT_KEYWORD, (n), 0 }
#define STRIKE(a, b)        { WT_STRIKE, (a), (b) }
#define AREA_WAIT(id)       { WT_AREA_WAIT, (id), 0 }
#define LEAVE               { WT_LEAVE, 0, 0 }
#define CHOOSE_ITEM(n)      { WT_CHOOSE_ITEM, (n), 0 }
#define WHEN_SHOWN(id)      { WT_OBJECT_EDGE, (id), 1 }
#define WHEN_HIDDEN(id)     { WT_OBJECT_EDGE, (id), 0 }
#define USE_ITEM(n)         { WT_USE_ITEM, (n), 0 }
#define USE_SHOWN(id)       { WT_USE_SHOWN, (id), 0 }

#define WT_CONDS 3      /* any of them (all of them for a bug check) */
#define WT_OPS 32       /* chapter 6's hive control takes 31 presses */

/* A step's kind. A bug check tries the trigger of one of the original's
 * known lock ups (docs/bugs.md) in the order that caused it; it passes
 * only when every one of its conditions holds (all, not any) once its
 * actions are done, typically PLAYER_FREE and the hotspot still there. */
enum {
    WT_REQUIRED = 0,
    WT_OPTIONAL = 1,            /* talks and extras: the chapter goes on without it */
    WT_BUG_CHECK = 2,
    WT_REPEAT = 3               /* required, and its actions run until its condition
                                 * holds (a game of chance), up to REPEAT_TRIES times */
};

struct wt_step {
    const char *text;           /* our own short words */
    int kind;                   /* WT_REQUIRED, WT_OPTIONAL or WT_BUG_CHECK */
    struct wt_cond done[WT_CONDS];
    struct wt_op ops[WT_OPS];
};

/* A link between levels (stairs): walking into area `area` at (from_x,
 * from_y) runs its script, which puts the player at (to_x, to_y). The
 * autoplay's walks go through them. */
struct wt_link {
    int area;                   /* its id */
    int from_x, from_y;
    int to_x, to_y;
};

struct wt_chapter {
    int number;                 /* 1 .. 9 */
    const char *name;
    int scene;                  /* where it starts */
    const struct wt_step *steps;
    int count;
    const struct wt_link *links;
    int link_count;
};

extern const struct wt_chapter g_wt_chapter1;
extern const struct wt_chapter g_wt_chapter2;
extern const struct wt_chapter g_wt_chapter3;
extern const struct wt_chapter g_wt_chapter4;
extern const struct wt_chapter g_wt_chapter5;
extern const struct wt_chapter g_wt_chapter6;
extern const struct wt_chapter g_wt_chapter7;
extern const struct wt_chapter g_wt_chapter8;
extern const struct wt_chapter g_wt_chapter9;

#endif /* SAN_WALKTHROUGH_INT_H */
