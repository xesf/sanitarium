/*
 * walkthrough.c - the checklist and its autoplay (see walkthrough.h).
 * Not in the original.
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "walkthrough.h"
#include "walkthrough_int.h"

#include "actor.h"
#include "cursor.h"
#include "debug.h"
#include "encounter.h"
#include "game.h"
#include "input.h"
#include "menu.h"
#include "platform.h"
#include "puzzles/puzzle.h"
#include "scene.h"
#include "screen.h"
#include "script.h"
#include "text.h"
#include "polygon.h"
#include "walk.h"
#include "world.h"

#define PANEL_FONT RESOURCE_ID(1, 0x20)     /* the debug menu's font */
#define PANEL_COLOURS RESOURCE_ID(1, 0x11)      /* the menu's palette */
#define LINE_H 16
#define ENCOUNTER_RUNS 0x6C                 /* an encounter record's run count */

static const struct wt_chapter *const s_chapters[] = {
    &g_wt_chapter1, &g_wt_chapter2, &g_wt_chapter3, &g_wt_chapter4, &g_wt_chapter5,
    &g_wt_chapter6, &g_wt_chapter7, &g_wt_chapter8, &g_wt_chapter9
};

/* The walkthrough chapter of each scene, from the scenes' object names
 * and the scenes' order (each one's opcode 0x2B: 5, 6, 7, 8, 15, 14, 9,
 * 10, 11, 12, 16, 13, 17): 1 the tower (5), 2 the town (6), 3 the
 * courtyard and chapel (7), 4 the circus (8) with the cave below it (15)
 * and the mansion (14), 5 the laboratory (9), 6 the hive (10), 7 the
 * morgue and cemetery (11), 8 the village and maze (12), 9 the gauntlet
 * to the end (16, 13, 17). */
static const int s_scene_chapter[SCENE_LAST - SCENE_FIRST + 1] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 4, 4, 9, 9
};

int walkthrough_chapter_of_scene(int scene)
{
    if (scene < SCENE_FIRST || scene > SCENE_LAST) {
        return 0;
    }
    return s_scene_chapter[scene - SCENE_FIRST];
}

int walkthrough_chapter_count(void)
{
    return (int)SAN_ARRAY_SIZE(s_chapters);
}

static const struct wt_chapter *chapter_steps(int number)
{
    size_t i;

    for (i = 0; i < SAN_ARRAY_SIZE(s_chapters); i++) {
        if (s_chapters[i]->number == number) {
            return s_chapters[i];
        }
    }
    return NULL;
}

int walkthrough_chapter_scene(int chapter)
{
    const struct wt_chapter *ch = chapter_steps(chapter);

    return ch != NULL ? ch->scene : 0;
}

/* ---- conditions ------------------------------------------------------- */

static u8 *player(void)
{
    return scene_actor(&g_world.file, g_world.player);
}

static int player_ready(void);

/* Whether action area `id` can be used: its game flags hold (as
 * Scene_findActionArea tests them). */
static int area_on(int id)
{
    int i = world_action_index(id), k;
    const u8 *a;

    if (i < 0) {
        return 0;
    }
    a = scene_action(&g_world.file, i);
    for (k = 0; k < 10; k++) {
        s32 flag = rd_s32(a + ACTION_GAME_FLAGS + 4 * k);

        if (flag != 0 && (flag > 0 ? !game_flag_get(flag) : game_flag_get(-flag))) {
            return 0;
        }
    }
    return 1;
}

static int cond_true(const struct wt_cond *c)
{
    switch (c->kind) {
    case WT_FLAG:
        return game_flag_get(c->a) != 0;
    case WT_FLAG_CLEAR:
        return game_flag_get(c->a) == 0;
    case WT_OBJECT_GONE: {
        int i = world_object_index(c->a);

        return i >= 0 && (rd_u32(scene_object(&g_world.file, i) + OBJ_FLAGS) & OBJECT_DESTROYED) != 0;
    }
    case WT_ENCOUNTER: {
        u8 *items = encounter_items();

        return items != NULL && c->a >= 0 && c->a < encounter_item_count()
               && items[ENCOUNTER_ITEM_SIZE * c->a + ENCOUNTER_RUNS] != 0;
    }
    case WT_ITEM:
        return script_has_item(g_world.player, c->a, 0);
    case WT_SCENE_PAST:
        return g_world.scene > c->a;
    case WT_PLAYER_FREE:
        return player_ready();
    case WT_AREA_ON:
        return area_on(c->a);
    case WT_PLAYER_IN: {
        const u8 *p = player();
        int i = world_find_action_area(1, rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2),
                                       rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2));

        return i >= 0 && rd_s32(scene_action(&g_world.file, i) + ACTION_ID) == c->a;
    }
    case WT_PLAYER_AT: {
        const u8 *p = player();

        return rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2) == c->a
               && rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2) == c->b;
    }
    case WT_ITEM_COUNT:
        return script_has_item(g_world.player, c->a, SAN_MAX(c->b, 1));
    case WT_MENU_SHOWN:
        return menu_active();
    case WT_NONE:
    default:
        return 0;
    }
}

/* A step is done when any of its conditions holds. A WT_SCENE_PAST step
 * of an earlier chapter is done in any later scene, and every step of
 * an earlier chapter is taken as done there (its state is gone with its
 * scene). */
static int step_done(const struct wt_chapter *ch, const struct wt_step *s)
{
    int i;

    if (g_world.file.world == NULL) {
        return 0;
    }
    if (walkthrough_chapter_of_scene(g_world.scene) > ch->number) {
        return 1;
    }
    if (s->kind == WT_BUG_CHECK) {
        for (i = 0; i < WT_CONDS; i++) {
            if (s->done[i].kind != WT_NONE && !cond_true(&s->done[i])) {
                return 0;
            }
        }
        return 1;
    }
    for (i = 0; i < WT_CONDS; i++) {
        if (s->done[i].kind != WT_NONE && cond_true(&s->done[i])) {
            return 1;
        }
    }
    return 0;
}

/* ---- the panel -------------------------------------------------------- */

/* Bug checks that passed in this run's autoplay: their conditions hold
 * only for a moment, so the panel shows the verdict. */
#define LATCH_STEPS 64
static u8 s_bug_passed[10][LATCH_STEPS];

static int panel_done(const struct wt_chapter *ch, int i)
{
    if (ch->steps[i].kind == WT_BUG_CHECK) {
        return i < LATCH_STEPS && s_bug_passed[ch->number][i];
    }
    return step_done(ch, &ch->steps[i]);
}

int g_walkthrough_panel;
static int s_panel_chapter;     /* the chapter shown, 0: the scene's */
static int s_panel_scroll;

void walkthrough_panel_open(int open)
{
    g_walkthrough_panel = open;
    s_panel_chapter = 0;
    s_panel_scroll = 0;
}

static int shown_chapter(void)
{
    return s_panel_chapter ? s_panel_chapter : SAN_MAX(walkthrough_chapter_of_scene(g_world.scene), 1);
}

int walkthrough_panel_update(void)
{
    int ch;

    if (!g_walkthrough_panel) {
        return 0;
    }
    if (input_pressed(INPUT_CANCEL)) {
        walkthrough_panel_open(0);
        return 1;
    }
    ch = shown_chapter();
    if (input_pressed(INPUT_LEFT) && ch > 1) {
        s_panel_chapter = ch - 1;
        s_panel_scroll = 0;
    }
    if (input_pressed(INPUT_RIGHT) && ch < 9) {
        s_panel_chapter = ch + 1;
        s_panel_scroll = 0;
    }
    if (input_pressed(INPUT_UP)) {
        s_panel_scroll = SAN_MAX(s_panel_scroll - 1, 0);
    }
    if (input_pressed(INPUT_DOWN)) {
        s_panel_scroll++;
    }
    return 1;
}

static u8 nearest(int r, int g, int b)
{
    int i, best = 0, best_d = 1 << 30;

    for (i = 0; i < 256; i++) {
        int dr = g_screen.palette[3 * i] - r, dg = g_screen.palette[3 * i + 1] - g;
        int db = g_screen.palette[3 * i + 2] - b, d = dr * dr + dg * dg + db * db;

        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return (u8)best;
}

void walkthrough_panel_draw(void)
{
    const struct wt_chapter *ch;
    int number, x, y, w = SCREEN_BASE_WIDTH - 24, rows, i, first, next = -1, done = 0;
    char s[160];

    if (!g_walkthrough_panel || g_world.file.world == NULL) {
        return;
    }
    number = shown_chapter();
    ch = chapter_steps(number);
    x = g_screen.origin_x + (SCREEN_BASE_WIDTH - w) / 2;
    y = 24;
    rows = (g_screen.height - y - 2 * LINE_H - 24) / LINE_H;
    if (ch != NULL) {
        for (i = 0; i < ch->count; i++) {
            if (panel_done(ch, i)) {
                done++;
            } else if (next < 0 && ch->steps[i].kind != WT_OPTIONAL) {
                next = i;
            }
        }
    }
    s_panel_scroll = SAN_MIN(s_panel_scroll, ch != NULL ? SAN_MAX(ch->count - rows, 0) : 0);
    first = s_panel_scroll;
    {
        int n = ch != NULL ? SAN_MIN(ch->count - first, rows) : 1;

        screen_fill_rect(x - 8, y - 6, w + 16, LINE_H * (n + 2) + 12, nearest(0, 0, 0));
    }
    text_load_font(PANEL_FONT);
    text_set_own_colours(PANEL_COLOURS);
    if (ch == NULL) {
        snprintf(s, sizeof(s), "Walkthrough %d: not written yet   (< > chapter)", number);
        text_set_position(x, y);
        text_draw(s);
        text_set_own_colours(0);
        return;
    }
    snprintf(s, sizeof(s), "Walkthrough %d: %s   %d/%d   (< > chapter)", number, ch->name, done,
             ch->count);
    text_set_position(x, y);
    text_draw(s);
    for (i = first; i < ch->count && i < first + rows; i++) {
        const struct wt_step *st = &ch->steps[i];
        int line = y + LINE_H * (i - first + 1);

        snprintf(s, sizeof(s), "%s %s%s", panel_done(ch, i) ? "[x]" : "[ ]", st->text,
                 st->kind == WT_OPTIONAL ? "  (optional)" : st->kind == WT_BUG_CHECK ? "  (bug)" : "");
        text_set_position(x, line);
        text_draw(i == next ? ">" : " ");
        text_set_position(x + 14, line);
        text_draw(s);
    }
    if (ch->count > first + rows) {
        text_set_position(x + 14, y + LINE_H * (rows + 1));
        text_draw("...");
    }
    text_set_own_colours(0);
}

#define READY_TIMEOUT 4000      /* frames until the player can act */
#define STEP_TIMEOUT 9000       /* frames for a step's ops and its condition (the hive
                                 * queen's talk after the rope, chapter 6, takes 6100) */
#define SETTLE 6                /* frames after an op before the next */
#define TRIES 3                 /* a step's ops at most this many times */
#define BUG_WAIT 110            /* world frames (6 s) a bug check waits for the game to come back */
#define CANCEL_EVERY 12         /* frames between presses that leave an encounter */
#define REPEAT_TRIES 40         /* a WT_REPEAT step's ops at most this many times */
#define NO_TALK_WAIT 20         /* frames free with no talk before a KEYWORD gives up */
#define STEER_MAX 40            /* frames the stick holds into a link at most */
#define STRIKE_REACH 70         /* pixels: an attacker this near is struck (the cave's REACH is 75) */
#define STUCK_MAX 8             /* dead ends a step's routes keep out of */
#define CROW_NEAR 120           /* pixels: a crow this near makes him stand to strike */
#define SCARECROW_REACH 100     /* pixels (Actor_updateStatus15_Chapter2_Player_Helper) */
#define CH2_SCARECROW 11        /* chapter 2's fight: the big one, among the crows */
#define CH11_FLAG_BLOW 561      /* the cave: a blow is asked for (chapter11.c) */
#define PUZZLE_IDLE 150         /* frames before a puzzle with no presses left is left */
#define ASK_MAX 40              /* keywords one step's talks ask at most (ASK_ALL) */
#define PRESS_GAP 30            /* world frames after each of a PRESS's presses: the part's
                                 * animation (the morgue door's valve turns in 16) */

static struct {
    const struct wt_chapter *ch;
    int active;
    int step, op, phase, tries;
    int wait;           /* frames to let pass */
    int frame;          /* autoplay frames */
    int since;          /* frames in this step */
    int legs;           /* legs of the walk under way */
    int walking;        /* a leg under way */
    int approached;     /* near the hotspot used next */
    int blocked;        /* frames waited for a way to open */
    int waited;         /* frames stood back for someone in the way, this step */
    int leg_x, leg_y;   /* where the leg under way started */
    int ops_done;       /* the world frame + 1 when its actions were done; 0 not yet */
    u32 release;        /* actions to let go this frame */
    int goal_x, goal_y; /* where a USE_ACTOR walks (the actor moves) */
    int ask;            /* ASK_ALL: the talks ask every keyword before leaving */
    int asked;          /* keywords asked in this step */
    int puzzle_idle;    /* frames a puzzle is open with no presses left */
    int stuck_x[STUCK_MAX], stuck_y[STUCK_MAX]; /* where no leg started, this step */
    int stuck;          /* how many */
    int steer;          /* a direction + 1 the stick holds; 0 none */
    int steer_frames;   /* frames it has held it */
    int steer_tries;    /* TAKE_STAIRS: walks in by the stick */
    int strike_first, strike_last; /* STRIKE: the attackers; last 0 none */
    u32 struck;         /* the world frame of the last strike */
    int ready_frames;   /* how long the player could act, ops done */
    u32 pressed_at;     /* PRESS: the world frame of its last press */
    int script;         /* the last hotspot's script, or -1 */
    int failed;         /* the failed step + 1, 0 none */
    int stopping;       /* stopped in the window: -1 on the next frame */
    int from_menu;      /* started by the debug menu (debug_update runs it) */
} s_auto;

/* ---- the log ---------------------------------------------------------- */

/* Each run writes a log for analysis: one line per event, the world
 * frame first (docs/walkthrough.md). The steps' lines go to stdout as
 * well. The watchers below are set only while a run goes on; when none
 * does, script.c and encounter.c test a NULL pointer and nothing more. */
#define LOG_POSITION_EVERY 30   /* world frames between the player's positions */
#define LOG_NEAR 240            /* pixels: actors this near the player go in a failure's dump */
#define LOG_LOOP_QUIET 120      /* world frames a script line logged is not logged again (a loop) */
#define LOG_RECENT 16           /* lines a script entry remembers for that */
#define LOG_FLAG_BYTES GAME_FLAG_SAVED

static FILE *s_log;
static char s_log_path[1024];
static const char *s_log_choice;    /* --walkthrough-log, or NULL */

static struct {
    u8 flags[LOG_FLAG_BYTES];       /* as last seen */
    u8 step_flags[LOG_FLAG_BYTES];  /* as the step started */
    s32 items[8];
    int scene, encounter, status, direction, area, x, y;
    int hidden, cut, clicks, busy, puzzle, inventory;
    u32 position_at;
    struct {
        int script, waits;          /* the line it waits at, or -1 */
        int quiet;                  /* an empty script (a lone RETURN): not logged */
        int lines[LOG_RECENT];
        u32 at[LOG_RECENT];
        int next;
    } entry[SCRIPT_QUEUE_SIZE];
} s_watch;

void walkthrough_set_log(const char *path)
{
    s_log_choice = path;
}

static void log_vline(const char *format, va_list args)
{
    if (s_log == NULL) {
        return;
    }
    fprintf(s_log, "%7u ", (unsigned)g_world.frames);
    vfprintf(s_log, format, args);
    fputc('\n', s_log);
}

/* A line in the log only. */
static void wlog(const char *format, ...)
{
    va_list args;

    va_start(args, format);
    log_vline(format, args);
    va_end(args);
}

/* A line on stdout (as printed before the log came), and in the log
 * without its indent and newline. */
static void say(const char *format, ...)
{
    char s[512];
    size_t n;
    const char *p = s;
    va_list args;

    va_start(args, format);
    vsnprintf(s, sizeof(s), format, args);
    va_end(args);
    fputs(s, stdout);
    if (s_log != NULL) {
        n = strlen(s);
        if (n > 0 && s[n - 1] == '\n') {
            s[n - 1] = '\0';
        }
        while (*p == ' ') {
            p++;
        }
        if (strncmp(p, "frame ", 6) == 0 && strchr(p, ':') != NULL) {
            p = strchr(p, ':') + 1;     /* the log has its own frame */
            while (*p == ' ') {
                p++;
            }
        }
        fprintf(s_log, "%7u %s\n", (unsigned)g_world.frames, p);
    }
}

static const char *script_op_at(int script, int line, s32 *params)
{
    static char s[16];
    const u8 *cmd;
    int k;

    if (script < 0 || (u32)script >= g_world.file.script_count || line < 0 || line >= SCRIPT_LINES) {
        return "?";
    }
    cmd = g_world.file.scripts + (u32)script * SCRIPT_RECORD_SIZE + (u32)line * SCRIPT_COMMAND_SIZE;
    for (k = 0; k < 6; k++) {
        params[k] = rd_s32(cmd + CMD_PARAM(k + 1));
    }
    snprintf(s, sizeof(s), "%02X", (unsigned)rd_s32(cmd + CMD_OPCODE));
    return s;
}

static void watch_script(enum script_event event, int entry, int script, int actor, int line, const u8 *cmd)
{
    s32 p[6];
    const char *op;
    int k;

    (void)cmd;
    if (entry <= 0 || entry >= SCRIPT_QUEUE_SIZE) {
        return;
    }
    switch (event) {
    case SCRIPT_EVENT_QUEUED:
        memset(&s_watch.entry[entry], 0, sizeof(s_watch.entry[entry]));
        s_watch.entry[entry].script = script;
        s_watch.entry[entry].waits = -1;
        for (k = 0; k < LOG_RECENT; k++) {
            s_watch.entry[entry].lines[k] = -1;
        }
        s_watch.entry[entry].quiet = strcmp(script_op_at(script, 0, p), "00") == 0;
        if (!s_watch.entry[entry].quiet) {
            wlog("script %d queued (actor %d, entry %d)", script, actor, entry);
        }
        return;
    case SCRIPT_EVENT_ENDED:
        if (!s_watch.entry[entry].quiet) {
            wlog("script %d ended at line %d (actor %d)", script, line, actor);
        }
        s_watch.entry[entry].script = -1;
        return;
    case SCRIPT_EVENT_WAITS:
        if (s_watch.entry[entry].waits != line && !s_watch.entry[entry].quiet) {
            s_watch.entry[entry].waits = line;
            op = script_op_at(script, line, p);
            wlog("script %d waits at line %d: %s %d %d %d %d %d %d", script, line, op, p[0], p[1], p[2],
                 p[3], p[4], p[5]);
        }
        return;
    case SCRIPT_EVENT_COMMAND:
    default:
        break;
    }
    /* A command reached: not the one it waits at again, nor a line of a
     * loop logged a moment ago. */
    if (s_watch.entry[entry].script != script) {
        watch_script(SCRIPT_EVENT_QUEUED, entry, script, actor, 0, NULL);
    }
    if (s_watch.entry[entry].waits == line || s_watch.entry[entry].quiet) {
        return;
    }
    s_watch.entry[entry].waits = -1;
    for (k = 0; k < LOG_RECENT; k++) {
        if (s_watch.entry[entry].lines[k] == line && g_world.frames - s_watch.entry[entry].at[k] < LOG_LOOP_QUIET) {
            return;
        }
    }
    k = s_watch.entry[entry].next;
    s_watch.entry[entry].lines[k] = line;
    s_watch.entry[entry].at[k] = g_world.frames;
    s_watch.entry[entry].next = (k + 1) % LOG_RECENT;
    op = script_op_at(script, line, p);
    wlog("script %d line %d: %s %d %d %d %d %d %d", script, line, op, p[0], p[1], p[2], p[3], p[4], p[5]);
}

static void watch_encounter(enum encounter_event event, int index, int keyword, const char *text)
{
    switch (event) {
    case ENCOUNTER_EVENT_START:
        wlog("encounter %d started (actor %d)", index, keyword);
        break;
    case ENCOUNTER_EVENT_KEYWORD:
        wlog("encounter %d: keyword %d \"%s\"", index, keyword, text != NULL ? text : "");
        break;
    case ENCOUNTER_EVENT_END:
    default:
        wlog("encounter %d ended", index);
        break;
    }
}

static int feet_area(int x, int y)
{
    int i = world_find_action_area(1, x, y);

    return i >= 0 ? rd_s32(scene_action(&g_world.file, i) + ACTION_ID) : -1;
}

/* What changed since the last frame. */
static void watch_frame(void)
{
    u8 flags[LOG_FLAG_BYTES];
    const u8 *p;
    int i, k, x, y, status, changed;

    if (s_log == NULL || g_world.file.world == NULL) {
        return;
    }
    if (g_world.scene != s_watch.scene) {
        wlog("scene %d (was %d)", g_world.scene, s_watch.scene);
        s_watch.scene = g_world.scene;
        for (i = 0; i < SCRIPT_QUEUE_SIZE; i++) {
            s_watch.entry[i].script = -1;   /* the queue was emptied */
        }
    }
    game_flags_save(flags);
    if (memcmp(flags, s_watch.flags, sizeof(flags)) != 0) {
        char s[400];
        size_t n = 0;

        /* One line a frame: +n set, -n cleared. */
        for (i = 0; i < LOG_FLAG_BYTES; i++) {
            for (k = 0; k < 8 && flags[i] != s_watch.flags[i]; k++) {
                if ((((flags[i] ^ s_watch.flags[i]) >> k) & 1) && n + 8 < sizeof(s)) {
                    n += (size_t)snprintf(s + n, sizeof(s) - n, " %c%d", (flags[i] >> k) & 1 ? '+' : '-', 8 * i + k);
                }
            }
        }
        wlog("flags%s", s);
        memcpy(s_watch.flags, flags, sizeof(flags));
    }
    p = player();
    for (i = 0, changed = 0; i < 8; i++) {
        changed |= rd_s32(p + ACTOR_REACTIONS + 4 * i) != s_watch.items[i];
    }
    if (changed) {
        char s[160];
        size_t n = 0;

        for (i = 0; i < 8; i++) {
            s32 now = rd_s32(p + ACTOR_REACTIONS + 4 * i);

            n += (size_t)snprintf(s + n, sizeof(s) - n, " %d", now);
            if (now != s_watch.items[i] && s_watch.items[i] != 0 && !script_has_item(g_world.player, s_watch.items[i], 0)) {
                wlog("item %d removed", s_watch.items[i]);
            }
            if (now != s_watch.items[i] && now != 0) {
                for (k = 0; k < 8 && s_watch.items[k] != now; k++) {
                }
                if (k == 8) {
                    wlog("item %d added", now);
                }
            }
        }
        for (i = 0; i < 8; i++) {
            s_watch.items[i] = rd_s32(p + ACTOR_REACTIONS + 4 * i);
        }
        wlog("items now:%s", s);
    }
    if (g_world.encounter != s_watch.encounter) {
        s_watch.encounter = g_world.encounter;
    }
    if (puzzle_current() != s_watch.puzzle) {
        wlog("puzzle %d %s", puzzle_current() >= 0 ? puzzle_current() : s_watch.puzzle,
             puzzle_current() >= 0 ? "opened" : "closed");
        s_watch.puzzle = puzzle_current();
    }
    if (cursor_hidden() != s_watch.hidden || script_line_cut() != s_watch.cut
        || game_takes_clicks() != s_watch.clicks || g_world.busy != s_watch.busy
        || world_inventory_open() != s_watch.inventory) {
        s_watch.hidden = cursor_hidden();
        s_watch.cut = script_line_cut();
        s_watch.clicks = game_takes_clicks();
        s_watch.busy = g_world.busy;
        s_watch.inventory = world_inventory_open();
        wlog("cursor %s, line cut %d, takes clicks %d, busy %d, inventory %s", s_watch.hidden ? "hidden" : "shown",
             s_watch.cut, s_watch.clicks, s_watch.busy, s_watch.inventory ? "open" : "shut");
    }
    x = rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2);
    y = rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2);
    status = rd_s32(p + ACTOR_STATUS);
    if (status != s_watch.status || g_world.frames - s_watch.position_at >= LOG_POSITION_EVERY) {
        wlog("player (%d, %d) area %d status %d direction %d%s", x, y, feet_area(x, y), status,
             rd_s32(p + ACTOR_DIRECTION), status != s_watch.status ? " (status changed)" : "");
        s_watch.status = status;
        s_watch.position_at = g_world.frames;
    }
}

/* A step starts: the flags it may change are counted from here. */
static void watch_step(void)
{
    if (s_log != NULL && s_auto.ch != NULL && s_auto.step < s_auto.ch->count) {
        game_flags_save(s_watch.step_flags);
        wlog("step %d \"%s\" starts", s_auto.step + 1, s_auto.ch->steps[s_auto.step].text);
    }
}

static void log_open(void)
{
    if (s_log_choice != NULL) {
        snprintf(s_log_path, sizeof(s_log_path), "%s", s_log_choice);
    } else {
        snprintf(s_log_path, sizeof(s_log_path), "%s/walkthrough.log", platform_save_dir());
    }
    s_log = fopen(s_log_path, "w");
    if (s_log == NULL) {
        printf("walkthrough: cannot write the log %s\n", s_log_path);
        return;
    }
    printf("walkthrough: log %s\n", s_log_path);
    memset(&s_watch, 0, sizeof(s_watch));
    s_watch.scene = -1;
    s_watch.puzzle = -1;
    s_watch.status = -1;
    s_watch.hidden = -1;
    game_flags_save(s_watch.flags);     /* changes from here on */
    game_flags_save(s_watch.step_flags);
    if (g_world.file.world != NULL) {
        int i;

        for (i = 0; i < 8; i++) {
            s_watch.items[i] = rd_s32(player() + ACTOR_REACTIONS + 4 * i);
        }
    }
    g_script_watch = watch_script;
    g_encounter_watch = watch_encounter;
}

static void log_close(void)
{
    g_script_watch = NULL;
    g_encounter_watch = NULL;
    if (s_log != NULL) {
        fclose(s_log);
        s_log = NULL;
    }
}

/* A failure's state in the log: the player, the actors near him, the
 * flags the step changed, the scripts running, the puzzle and cursor. */
static void log_dump(void)
{
    const u8 *p = player();
    int i, k, px, py, n;
    u8 flags[LOG_FLAG_BYTES];

    if (s_log == NULL) {
        return;
    }
    px = rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2);
    py = rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2);
    wlog("  dump: scene %d, chapter %d (engine %u), player %d at (%d, %d) area %d, status %d, direction %d,"
         " holding %d, visible %d", g_world.scene, walkthrough_chapter_of_scene(g_world.scene),
         (unsigned)scene_world_u32(&g_world.file, WS_CHAPTER), g_world.player, px, py, feet_area(px, py),
         rd_s32(p + ACTOR_STATUS), rd_s32(p + ACTOR_DIRECTION), rd_s32(p + ACTOR_FIELD_638),
         (rd_u32(p + ACTOR_FLAGS) & ACTOR_VISIBLE) != 0);
    wlog("  dump: items %d %d %d %d %d %d %d %d", rd_s32(p + ACTOR_REACTIONS), rd_s32(p + ACTOR_REACTIONS + 4),
         rd_s32(p + ACTOR_REACTIONS + 8), rd_s32(p + ACTOR_REACTIONS + 12), rd_s32(p + ACTOR_REACTIONS + 16),
         rd_s32(p + ACTOR_REACTIONS + 20), rd_s32(p + ACTOR_REACTIONS + 24), rd_s32(p + ACTOR_REACTIONS + 28));
    n = scene_actor_count(&g_world.file);
    for (i = 0; i < n; i++) {
        const u8 *a = scene_actor(&g_world.file, i);
        int ax = rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2), ay = rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2);

        if (i != g_world.player && abs(ax - px) <= LOG_NEAR && abs(ay - py) <= LOG_NEAR) {
            wlog("  dump: actor %d \"%.20s\" at (%d, %d), status %d, direction %d, visible %d, script %d", i,
                 (const char *)(a + ACTOR_NAME), ax, ay, rd_s32(a + ACTOR_STATUS), rd_s32(a + ACTOR_DIRECTION),
                 (rd_u32(a + ACTOR_FLAGS) & ACTOR_VISIBLE) != 0, rd_s32(a + ACTOR_SCRIPT));
        }
    }
    game_flags_save(flags);
    for (i = 0; i < LOG_FLAG_BYTES; i++) {
        for (k = 0; k < 8 && flags[i] != s_watch.step_flags[i]; k++) {
            if (((flags[i] ^ s_watch.step_flags[i]) >> k) & 1) {
                wlog("  dump: flag %d %s since the step started", 8 * i + k, (flags[i] >> k) & 1 ? "set" : "cleared");
            }
        }
    }
    for (i = g_scripts.first, k = 0; i != 0 && k < SCRIPT_QUEUE_SIZE; i = g_scripts.entries[i].next, k++) {
        const struct script_entry *e = &g_scripts.entries[i];
        s32 q[6];
        const char *op = script_op_at(e->script, e->line, q);

        wlog("  dump: script %d (actor %d, entry %d) at line %d: %s %d %d %d %d %d %d", e->script, e->actor, i,
             e->line, op, q[0], q[1], q[2], q[3], q[4], q[5]);
    }
    wlog("  dump: puzzle %d, encounter %d, cursor %s, line cut %d, takes clicks %d, busy %d, matte %d,"
         " next scene %d, inventory %s", puzzle_current(), g_world.encounter, cursor_hidden() ? "hidden" : "shown",
         script_line_cut(), game_takes_clicks(), g_world.busy, g_world.matte, g_world.next_scene,
         world_inventory_open() ? "open" : "shut");
    fflush(s_log);
}

/* ---- routes ----------------------------------------------------------- */

/* The game's own walk finds only short paths (a line, two legs, or its
 * search along the areas); a player clicks along the way, and takes the
 * stairs, which are areas whose script moves him to another level. The
 * autoplay does the same: a search over a grid of the walkable areas
 * (world_find_action_area, as Actor_canMove tests) finds the way, through
 * the chapter's links (the stairs) when the goal is on another level, and
 * the player walks it in legs, each as far as the game's walk reaches.
 * The routes keep out of the links' areas but the one they go to. */
#define GRID 4
#define GRID_W (2880 / GRID)    /* the widest background (SCN.006) */
#define GRID_H (1320 / GRID)    /* the tallest (SCN.010) */
#define LEG_TRIES 32        /* route points tried for one leg */
#define ROUTE_LEGS 60       /* legs before a walk gives up */
#define NEAR 3              /* pixels: arrived */
#define REACHED 6           /* a route ends this near its goal: any point of a grid cell */
#define MAX_HOPS 4          /* links in one route */
#define DOORSTEP 12         /* pixels: the floor before a link's point */
#define LINK_DEEP 48        /* pixels: how far in its area a link's point may lie */
#define BLOCKED_WAIT 1500   /* frames to wait when no leg goes (an actor in the way) */
#define BLOCKED_RETRY 10    /* frames between tries then */
#define STEP_BACK 64        /* pixels to make room by when all the legs went nowhere */
#define STAND_STILL 250     /* and the frames to wait there, at a time */
#define STEP_ASIDE 24       /* pixels a player steps away from someone beside him */

enum { CELL_UNKNOWN, CELL_OPEN, CELL_LINK, CELL_SHUT };

static int s_from[GRID_W * GRID_H];     /* the node it came from + 1; 0 unseen, -1 the start */
static int s_queue[GRID_W * GRID_H];
static int s_route[GRID_W * GRID_H];    /* [0] the end, back to the start */
static int s_route_len;

static int s_optimistic;    /* areas count whatever their game flags */
static int s_actors;        /* the other actors where they stand block the way */
static int s_corners;       /* areas whose pixels meet only at corners join (pixels_meet) */

/* Whether an actor standing there stops the player's walk: a step from
 * (x, y), whichever way, meets another actor (Actor_canMoveCheckActors).
 * The game's walk stops there, so the routes go around them. */
static int actor_in_way(int x, int y)
{
    int d;

    for (d = 0; d < 8; d++) {
        if (!actor_clear_of_others(g_world.player, x, y, d)) {
            return 1;
        }
    }
    return 0;
}

/* The walkable area at (x, y), or -1: as Scene_findActionArea (type 1).
 * With s_optimistic, an area's "flag clear" conditions count as held:
 * past a link the floors one leaves turn those flags off again (the
 * cells' flags when the player walks out), while what has to be set (a
 * bridge out, a door open) still has to be. */
static int area_at(int x, int y)
{
    int i;

    if (!s_optimistic) {
        return world_find_action_area(1, x, y);
    }
    for (i = scene_action_count(&g_world.file) - 1; i >= 0; i--) {
        const u8 *a = scene_action(&g_world.file, i);
        const u8 *poly = scene_polygon(&g_world.file, rd_s32(a + ACTION_POLYGON));

        int k, ok = (rd_u32(a + ACTION_FLAGS) & 1) != 0;

        for (k = 0; k < 10 && ok; k++) {
            s32 flag = rd_s32(a + ACTION_GAME_FLAGS + 4 * k);

            if (flag == 0) {
                break;      /* type 1 stops at the first empty one */
            }
            ok = flag < 0 || game_flag_get(flag);
        }
        if (ok && poly != NULL && polygon_contains(poly, x, y)) {
            return i;
        }
    }
    return -1;
}

static int link_at(int x, int y)
{
    const struct wt_chapter *ch = s_auto.ch;
    int i, area = area_at(x, y);

    for (i = 0; ch != NULL && area >= 0 && i < ch->link_count; i++) {
        if (rd_s32(scene_action(&g_world.file, area) + ACTION_ID) == ch->links[i].area) {
            return i;
        }
    }
    return -1;
}

static u8 s_cells[2][GRID_W * GRID_H];  /* by s_optimistic */
static short s_area[2][GRID_W * GRID_H]; /* the area of a known cell */

/* Whether (x, y) is by a point where the player stood and no leg
 * started (a polygon's corner a grid cell hides). */
static int dead_end(int x, int y)
{
    int i;

    for (i = 0; i < s_auto.stuck; i++) {
        if (abs(x - s_auto.stuck_x[i]) <= GRID && abs(y - s_auto.stuck_y[i]) <= GRID) {
            return 1;
        }
    }
    return 0;
}

static int cell(int n)
{
    u8 *c = &s_cells[s_optimistic][n];

    if (*c == CELL_UNKNOWN) {
        int x = (n % GRID_W) * GRID, y = (n / GRID_W) * GRID;

        s_area[s_optimistic][n] = (short)area_at(x, y);
        /* Past a link the scene's rectangle may be another (the
         * mansion's floors): only the one he is in counts here. */
        if ((!s_optimistic && !world_in_scene_rect(x, y)) || s_area[s_optimistic][n] == -1) {
            *c = CELL_SHUT;
        } else {
            *c = link_at(x, y) >= 0 ? CELL_LINK
                 : (s_actors && actor_in_way(x, y)) || dead_end(x, y) ? CELL_SHUT : CELL_OPEN;
        }
    }
    return *c;
}

static int node_of(int x, int y)
{
    x = SAN_CLAMP((x + GRID / 2) / GRID, 0, GRID_W - 1);
    y = SAN_CLAMP((y + GRID / 2) / GRID, 0, GRID_H - 1);
    return y * GRID_W + x;
}

/* Whether floor pixels lead from (x0, y0) to (x1, y1) inside their
 * box, a pixel step at a time in the 8 directions, as Actor_canMove
 * steps: two areas whose edges run side by side with a gap between can
 * touch at the pixels' corners, and a diagonal step crosses there (the
 * bridge into chapter 5's lab, areas 0x224 and 0x379). Routes take such
 * a way only when there is no other (s_corners): elsewhere the walk's
 * straight legs mostly miss the corner. */
static int pixels_meet(int x0, int y0, int x1, int y1)
{
    enum { SIDE = GRID + 1 };
    int left = SAN_MIN(x0, x1), top = SAN_MIN(y0, y1), w = abs(x1 - x0) + 1, h = abs(y1 - y0) + 1;
    int seen[SIDE * SIDE] = { 0 }, queue[SIDE * SIDE], head = 0, tail = 0, d;

    if (w > SIDE || h > SIDE) {
        return 0;
    }
    seen[(y0 - top) * SIDE + x0 - left] = 1;
    queue[tail++] = (y0 - top) * SIDE + x0 - left;
    while (head < tail) {
        int p = queue[head++], px = p % SIDE, py = p / SIDE;

        if (px + left == x1 && py + top == y1) {
            return 1;
        }
        for (d = 0; d < 8; d++) {
            int nx = px + walk_delta[d][0], ny = py + walk_delta[d][1];

            if (nx >= 0 && ny >= 0 && nx < w && ny < h && !seen[ny * SIDE + nx]
                && area_at(nx + left, ny + top) != -1) {
                seen[ny * SIDE + nx] = 1;
                queue[tail++] = ny * SIDE + nx;
            }
        }
    }
    return 0;
}

/* Whether the pixels between the nodes c and n, in two areas, are floor
 * too: two areas that only touch at a corner leave a one pixel gap, which
 * no walk crosses (the church's front hall and the way to the tree). */
static int areas_meet(int c, int n)
{
    int x0 = (c % GRID_W) * GRID, y0 = (c / GRID_W) * GRID;
    int dx = (n % GRID_W) * GRID - x0, dy = (n / GRID_W) * GRID - y0, k;

    if (s_area[s_optimistic][c] == s_area[s_optimistic][n]) {
        return 1;
    }
    for (k = 1; k < GRID; k++) {
        if (area_at(x0 + dx * k / GRID, y0 + dy * k / GRID) == -1) {
            return s_corners && pixels_meet(x0, y0, x0 + dx, y0 + dy);
        }
    }
    return 1;
}

/* The search from (sx, sy): every node it reaches, s_from set. Link
 * nodes are reached but not gone through, but for those of the link the
 * player stands in. */
static void route_search(int sx, int sy)
{
    int head = 0, tail = 0, start = node_of(sx, sy), here = link_at(sx, sy), d;

    memset(s_from, 0, sizeof(s_from));
    s_from[start] = -1;
    s_queue[tail++] = start;
    while (head < tail) {
        int c = s_queue[head++];

        /* The stairs he stands on are left as a floor. */
        if (c != start && cell(c) == CELL_LINK
            && (here < 0 || link_at((c % GRID_W) * GRID, (c / GRID_W) * GRID) != here)) {
            continue;
        }
        for (d = 0; d < 8; d++) {
            int nx = c % GRID_W + walk_delta[d][0], ny = c / GRID_W + walk_delta[d][1], n;

            if (nx < 0 || ny < 0 || nx >= GRID_W || ny >= GRID_H) {
                continue;
            }
            n = ny * GRID_W + nx;
            if (s_from[n] != 0 || cell(n) == CELL_SHUT) {
                continue;
            }
            /* No corners cut on a diagonal. */
            if (walk_delta[d][0] != 0 && walk_delta[d][1] != 0
                && (cell(c / GRID_W * GRID_W + nx) == CELL_SHUT || cell(ny * GRID_W + c % GRID_W) == CELL_SHUT)) {
                continue;
            }
            if (!areas_meet(c, n)) {
                continue;
            }
            s_from[n] = c + 1;
            s_queue[tail++] = n;
        }
    }
}

/* The reached node nearest (x, y) within REACHED, or -1. */
static int route_reached(int x, int y)
{
    int gx = x / GRID, gy = y / GRID, r = REACHED / GRID + 1, best = -1, best_d = 0x7FFFFFFF, i, j;

    for (j = gy - r; j <= gy + r; j++) {
        for (i = gx - r; i <= gx + r; i++) {
            int n, d;

            if (i < 0 || j < 0 || i >= GRID_W || j >= GRID_H) {
                continue;
            }
            n = j * GRID_W + i;
            d = (i * GRID - x) * (i * GRID - x) + (j * GRID - y) * (j * GRID - y);
            if (s_from[n] != 0 && d < best_d && d <= REACHED * REACHED) {
                best_d = d;
                best = n;
            }
        }
    }
    return best;
}

/* Whether the search reached the edge of link i's area near its point:
 * a point deep in the area (the seer's stairs) is not reached itself, as
 * the search does not go through links. */
static int link_reached(int link)
{
    const struct wt_link *l = &s_auto.ch->links[link];
    int gx = l->from_x / GRID, gy = l->from_y / GRID, r = LINK_DEEP / GRID, i, j;

    for (j = SAN_MAX(gy - r, 0); j <= gy + r && j < GRID_H; j++) {
        for (i = SAN_MAX(gx - r, 0); i <= gx + r && i < GRID_W; i++) {
            int n = j * GRID_W + i;

            if (s_from[n] != 0 && cell(n) == CELL_LINK && link_at(i * GRID, j * GRID) == link) {
                return 1;
            }
        }
    }
    return 0;
}

/* The links a route may take: a chapter's first ones. */
#define ROUTE_LINKS 48

/* Whether (x, y) is reached from (sx, sy) in at most `hops` links; the
 * first link to take goes in *first (-1: none, walk straight there). */
static int route_plan(int sx, int sy, int x, int y, int hops, int *first)
{
    const struct wt_chapter *ch = s_auto.ch;
    int i, reach[ROUTE_LINKS], n = SAN_MIN(ch->link_count, ROUTE_LINKS);

    route_search(sx, sy);
    if (route_reached(x, y) >= 0) {
        *first = -1;
        return 1;
    }
    if (hops == 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        /* a chapter of several scenes has links of the others too */
        reach[i] = world_action_index(ch->links[i].area) >= 0
                   && (route_reached(ch->links[i].from_x, ch->links[i].from_y) >= 0 || link_reached(i));
    }
    for (i = 0; i < n; i++) {
        int next;

        int was = s_optimistic, ok;

        if (!reach[i]) {
            continue;
        }
        s_optimistic = 1;
        ok = route_plan(ch->links[i].to_x, ch->links[i].to_y, x, y, hops - 1, &next);
        s_optimistic = was;
        if (ok) {
            *first = i;
            return 1;
        }
    }
    return 0;
}

static void player_feet(int *x, int *y)
{
    const u8 *p = player();

    *x = rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2);
    *y = rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2);
}

/* Whether the path the game's walk just set keeps out of the links'
 * areas, but for link `allowed`. */
static int path_clear(int allowed)
{
    int count = rd_s32(scene_path(&g_world.file, g_world.player) + PATH_COUNT), i, k, x0, y0, here;

    player_feet(&x0, &y0);
    here = link_at(x0, y0);     /* the stairs he came up stay behind him */
    for (i = 0; i < count; i++) {
        int x1, y1, dir;

        walk_path_point(g_world.player, i, &x1, &y1, &dir);
        for (k = 1; k <= 16; k++) {
            int x = x0 + (x1 - x0) * k / 16, y = y0 + (y1 - y0) * k / 16, l = link_at(x, y);

            if (l >= 0 && l != allowed && l != here) {
                return 0;
            }
            if (s_actors && (i > 0 || k > 2) && actor_in_way(x, y)) {
                return 0;
            }
        }
        x0 = x1;
        y0 = y1;
    }
    return 1;
}

/* Starts the game's walk to (x, y), if it gets there without going
 * through another link's area. */
static int try_walk(int x, int y, int allowed)
{
    int ok;

    if (!walk_find_path(g_world.player, x, y)) {
        return 0;
    }
    /* Only a line or two legs, which Actor_canMove tested all along: the
     * walk's search can end a pixel off the areas, where no walk starts. */
    ok = rd_s32(scene_path(&g_world.file, g_world.player) + PATH_COUNT) <= 2 && path_clear(allowed);
    walk_path_set(g_world.player, 0, 0);
    if (!ok || !actor_walk_to(g_world.player, x, y, 0)) {
        return 0;
    }
    if (s_log != NULL) {
        int px, py;

        player_feet(&px, &py);
        wlog("leg (%d, %d) -> (%d, %d), %d path points%s", px, py, x, y,
             rd_s32(scene_path(&g_world.file, g_world.player) + PATH_COUNT), s_actors ? ", around the actors" : "");
    }
    return 1;
}

/* The floor next to the link point (*x, *y), on the side the player
 * comes from: a reached node outside the links, nearest the point. 1
 * and the point in (*x, *y) when the player has still to go there, 0
 * when he stands there (or there is none). */
static int doorstep(int sx, int sy, int *x, int *y)
{
    int gx = *x / GRID, gy = *y / GRID, best = -1, best_d = 0x7FFFFFFF, i, j, r = LINK_DEEP / GRID + 1;

    s_optimistic = 0;
    route_search(sx, sy);
    /* The nearest: within DOORSTEP for a point at the area's edge, up to
     * LINK_DEEP for one deep in it. */
    for (j = gy - r; j <= gy + r; j++) {
        for (i = gx - r; i <= gx + r; i++) {
            int n = j * GRID_W + i, d = (i * GRID - *x) * (i * GRID - *x) + (j * GRID - *y) * (j * GRID - *y);

            if (i >= 0 && j >= 0 && i < GRID_W && j < GRID_H && s_from[n] != 0 && cell(n) == CELL_OPEN
                && d < best_d && d <= LINK_DEEP * LINK_DEEP) {
                best_d = d;
                best = n;
            }
        }
    }
    if (best < 0 || (abs(sx - (best % GRID_W) * GRID) <= NEAR && abs(sy - (best / GRID_W) * GRID) <= NEAR)) {
        return 0;
    }
    *x = (best % GRID_W) * GRID;
    *y = (best / GRID_W) * GRID;
    return 1;
}

/* Holds the stick from (sx, sy) towards (x, y), in the nearest of the
 * 8 directions, until a script takes over (walkthrough_autoplay_frame). */
static int steer_into(int sx, int sy, int x, int y)
{
    int dx = x - sx, dy = y - sy, k;
    int ux = 2 * abs(dx) < abs(dy) ? 0 : dx > 0 ? 1 : dx < 0 ? -1 : 0;
    int uy = 2 * abs(dy) < abs(dx) ? 0 : dy > 0 ? 1 : dy < 0 ? -1 : 0;

    for (k = 0; k < 8; k++) {
        if ((ux != 0 || uy != 0) && walk_delta[k][0] == ux && walk_delta[k][1] == uy) {
            s_auto.steer = k + 1;
            s_auto.steer_frames = 0;
            wlog("steer from (%d, %d) towards (%d, %d), direction %d", sx, sy, x, y, k);
            g_input.move_x = (float)ux;     /* from this frame */
            g_input.move_y = (float)uy;
            return 1;
        }
    }
    return 0;
}

/* Starts the next leg towards (x, y), around the other actors where
 * they stand with `actors` (else through them: they move). */
static int route_leg_actors(int x, int y, int actors)
{
    int sx, sy, first, goal_x = x, goal_y = y, end, i, step;

    player_feet(&sx, &sy);
    /* The fewest stairs first, around the actors or through them: a
     * detour by the stairs around someone who walks about in a narrow
     * way (Like I among the flowers) only goes back and forth. Through
     * the corners only when nothing else goes. */
    for (s_corners = 0; s_corners <= 1; s_corners++) {
        for (i = 0; i <= MAX_HOPS; i++) {
            for (s_actors = actors; s_actors >= 0; s_actors--) {
                memset(s_cells, CELL_UNKNOWN, sizeof(s_cells));
                s_optimistic = 0;
                if (route_plan(sx, sy, x, y, i, &first)) {
                    break;
                }
            }
            if (s_actors >= 0) {
                break;
            }
        }
        if (i <= MAX_HOPS) {
            break;
        }
    }
    if (i > MAX_HOPS) {
        s_corners = 0;
        s_actors = 0;
        wlog("route (%d, %d) -> (%d, %d): none%s", sx, sy, x, y, actors ? " around the actors" : "");
        return 0;
    }
    if (first >= 0) {
        const struct wt_link *l = &s_auto.ch->links[first];

        wlog("route (%d, %d) -> (%d, %d): %d link(s), first link area %d (%d, %d) -> (%d, %d)", sx, sy, x, y, i,
             l->area, l->from_x, l->from_y, l->to_x, l->to_y);
    } else {
        wlog("route (%d, %d) -> (%d, %d): on this floor", sx, sy, x, y);
    }
    if (first >= 0) {
        goal_x = s_auto.ch->links[first].from_x;
        goal_y = s_auto.ch->links[first].from_y;
        /* To its doorstep first, as a stairs script started while the
         * player still walks gives up; then in by the stick, as a player
         * walks (status 1): the script's walk (opcode 0x13) goes on from
         * that one, where it does nothing while a path walk (status 2)
         * goes on. */
        if (doorstep(sx, sy, &goal_x, &goal_y)) {
            first = -1;
        } else {
            /* Towards the area's middle: its from point may lie on its
             * edge (the mansion's cellar stairs). */
            int a = world_action_index(s_auto.ch->links[first].area);

            if (a >= 0) {
                const u8 *poly = scene_polygon(&g_world.file,
                                               rd_s32(scene_action(&g_world.file, a) + ACTION_POLYGON));

                goal_x = (rd_s32(poly + POLYGON_RECT) + rd_s32(poly + POLYGON_RECT + 8)) / 2;
                goal_y = (rd_s32(poly + POLYGON_RECT + 4) + rd_s32(poly + POLYGON_RECT + 12)) / 2;
            }
            return steer_into(sx, sy, goal_x, goal_y);
        }
    } else {
        first = link_at(x, y);  /* a walk to the stairs themselves */
    }
    if (try_walk(goal_x, goal_y, first)) {
        return 1;
    }
    s_optimistic = 0;
    route_search(sx, sy);
    end = route_reached(goal_x, goal_y);
    if (end < 0) {
        return 0;
    }
    s_route_len = 0;
    for (i = end; i >= 0; i = s_from[i] - 1) {
        s_route[s_route_len++] = i;
        if (s_from[i] == -1) {
            break;
        }
    }
    step = SAN_MAX(s_route_len / LEG_TRIES, 1);
    for (i = 0; i < s_route_len - 1; i += step) {
        if (try_walk((s_route[i] % GRID_W) * GRID, (s_route[i] / GRID_W) * GRID, first)) {
            return 1;
        }
    }
    /* Then each point of the stretch before the first one tried from
     * the start: around a narrow corner only a short leg goes. */
    for (i = SAN_MAX(s_route_len - 1 - 2 * step, 0); step > 1 && i < s_route_len - 1; i++) {
        if (try_walk((s_route[i] % GRID_W) * GRID, (s_route[i] / GRID_W) * GRID, first)) {
            return 1;
        }
    }
    return 0;
}

/* The point nearest (x, y) the player can walk to, for someone who stands
 * outside the player's areas (Meg skips in a region of her own). */
static void nearest_reached(int *x, int *y)
{
    int sx, sy, n, best = -1, best_d = 0x7FFFFFFF;

    player_feet(&sx, &sy);
    memset(s_cells, CELL_UNKNOWN, sizeof(s_cells));
    s_optimistic = 0;
    route_search(sx, sy);
    for (n = 0; n < GRID_W * GRID_H; n++) {
        int dx = (n % GRID_W) * GRID - *x, dy = (n / GRID_W) * GRID - *y;

        if (s_from[n] != 0 && cell(n) == CELL_OPEN && dx * dx + dy * dy < best_d) {
            best_d = dx * dx + dy * dy;
            best = n;
        }
    }
    if (best >= 0) {
        *x = (best % GRID_W) * GRID;
        *y = (best / GRID_W) * GRID;
    }
}

/* Starts the next leg towards (x, y): around the other actors first;
 * through them when that finds none (one may stand at the goal or in a
 * narrow way, and they move). */
static int route_leg(int x, int y)
{
    return route_leg_actors(x, y, 1) || route_leg_actors(x, y, 0);
}

static int player_near(int x, int y)
{
    int px, py;

    player_feet(&px, &py);
    return abs(px - x) <= NEAR && abs(py - y) <= NEAR;
}

/* ---- autoplay --------------------------------------------------------- */

int walkthrough_autoplay_active(void)
{
    return s_auto.active;
}

int walkthrough_autoplay_start(int chapter)
{
    log_close();
    memset(&s_auto, 0, sizeof(s_auto));
    s_auto.ch = chapter_steps(chapter);
    if (s_auto.ch == NULL || s_auto.ch->count == 0) {
        s_auto.ch = NULL;
        say("walkthrough: chapter %d has no steps yet\n", chapter);
        return 0;
    }
    s_auto.active = 1;
    s_auto.script = -1;
    say("walkthrough: chapter %d, %s: %d steps\n", chapter, s_auto.ch->name, s_auto.ch->count);
    log_open();
    wlog("chapter %d \"%s\" starts in scene %d (%d steps)", chapter, s_auto.ch->name, g_world.scene,
         s_auto.ch->count);
    watch_frame();
    watch_step();
    return 1;
}

/* The run is over: the watchers go. */
static void end_run(void)
{
    s_auto.active = 0;
    s_auto.stopping = 0;
    s_auto.from_menu = 0;
    log_close();
}

/* Stops the run; the keys it holds are let go. */
static void stop(const char *why)
{
    say("walkthrough: chapter %d stopped at step %d of %d (%s)\n", s_auto.ch->number, s_auto.step + 1,
        s_auto.ch->count, why);
    g_input.down &= ~s_auto.release;
    s_auto.release = 0;
    s_auto.steer = 0;
    if (s_auto.from_menu) {
        end_run();
    } else {
        s_auto.stopping = 1;    /* the viewer's loop hears it next frame */
    }
}

void walkthrough_autoplay_toggle(void)
{
    if (s_auto.active) {
        if (!s_auto.stopping) {
            stop("the debug menu");
        }
        return;
    }
    if (g_world.file.world == NULL) {
        return;
    }
    if (walkthrough_autoplay_start(walkthrough_chapter_of_scene(g_world.scene))) {
        s_auto.from_menu = 1;
        g_input.last_device = INPUT_DEVICE_PAD;     /* as --direct */
    }
}

int walkthrough_autoplay_cancel(void)
{
    const u32 keys = (1u << INPUT_CANCEL) | (1u << INPUT_MENU);

    /* Only a player's press in the window: in --shot the autoplay's own. */
    if (!s_auto.active || s_auto.stopping || g_script_headless || g_debug.open || g_walkthrough_panel
        || (g_input.pressed & keys) == 0) {
        return 0;
    }
    g_input.pressed &= ~(keys | (1u << INPUT_SKIP));
    stop("Cancel");
    return 1;
}

static int player_status(void)
{
    return rd_s32(player() + ACTOR_STATUS);
}

/* The player can act as one would: no cut scene, script, encounter,
 * puzzle or movie holds him, and he stands. */
static int player_ready(void)
{
    int status;

    if (g_world.file.world == NULL || g_world.encounter || puzzle_current() >= 0 || cursor_hidden()
        || g_world.busy || g_world.next_scene != 0 || g_world.matte != 0) {
        return 0;
    }
    status = player_status();
    /* 14: standing, among the scene statuses (the cave's water). */
    return status == ACTOR_STATUS_ENABLED || status == ACTOR_STATUS_IDLE || status == ACTOR_STATUS_14;
}

static void press(int action)
{
    g_input.pressed |= 1u << action;
    g_input.down |= 1u << action;
    s_auto.release |= 1u << action;
    g_input.last_device = INPUT_DEVICE_PAD;
}

static int item_slot(int item)
{
    int i, n = world_item_count();

    for (i = 0; i < n; i++) {
        if (rd_s32(player() + ACTOR_REACTIONS + 4 * i) == item) {
            return i;
        }
    }
    return -1;
}

static void dump_state(void)
{
    const u8 *p = player();
    char items[96];
    size_t n = 0;
    int i;

    for (i = 0; i < 8; i++) {
        n += (size_t)snprintf(items + n, sizeof(items) - n, " %d", rd_s32(p + ACTOR_REACTIONS + 4 * i));
    }
    say("  scene %d, frame %u, player at (%d, %d), status %d, holding %d, items%s\n", g_world.scene,
        (unsigned)g_world.frames, rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2),
        rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2), rd_s32(p + ACTOR_STATUS),
        rd_s32(p + ACTOR_FIELD_638), items);
    say("  area %d, flags 3..6: %d %d %d %d\n", world_find_action_area(1, rd_s32(p + ACTOR_X1) + rd_s32(p + ACTOR_X2), rd_s32(p + ACTOR_Y1) + rd_s32(p + ACTOR_Y2)), game_flag_get(3), game_flag_get(4), game_flag_get(5), game_flag_get(6));
    say("  cursor %s, busy %d, encounter %d, puzzle %d, matte %d\n",
        cursor_hidden() ? "hidden" : "shown", g_world.busy, g_world.encounter, puzzle_current(),
        g_world.matte);
    log_dump();
}

static void fail(const char *why)
{
    const struct wt_step *st = &s_auto.ch->steps[s_auto.step];
    int i;

    say("walkthrough: step %d \"%s\" %s at frame %u: %s\n", s_auto.step + 1, st->text,
        st->kind == WT_OPTIONAL ? "MISSED (optional)" : "FAIL", (unsigned)g_world.frames, why);
    for (i = 0; i < WT_CONDS; i++) {
        if (st->done[i].kind != WT_NONE) {
            say("  expected: condition %d (%d) %s\n", st->done[i].kind, st->done[i].a,
                cond_true(&st->done[i]) ? "holds" : "does not hold");
        }
    }
    dump_state();
    if (st->kind != WT_OPTIONAL) {
        s_auto.failed = s_auto.step + 1;
    }
}

static void next_step(void)
{
    s_auto.step++;
    s_auto.op = s_auto.phase = s_auto.tries = s_auto.since = s_auto.ops_done = 0;
    s_auto.wait = 0;
    s_auto.ask = s_auto.asked = 0;
    s_auto.stuck = s_auto.waited = 0;
    s_auto.steer_tries = 0;
    s_auto.walking = s_auto.legs = s_auto.approached = 0;  /* a walk the last step left */
    s_auto.strike_first = s_auto.strike_last = 0;
    s_auto.ready_frames = 0;
    s_auto.script = -1;
    if (!s_auto.failed) {
        watch_step();
    }
}

static const char *op_name(enum wt_op_kind kind)
{
    static const char *const names[] = {
        "end", "use area", "use object", "item on area", "item on object", "walk",
        "open puzzle", "part", "wait", "take stairs", "hold", "use actor", "ask all", "keyword",
        "strike", "area wait", "leave", "choose item", "object edge", "use item",
        "use if shown"
    };

    return (unsigned)kind < SAN_ARRAY_SIZE(names) ? names[kind] : "?";
}

/* A short walk from (px, py) a way no one stands in: someone who stops
 * beside the player (Lumpy after his talk) keeps every step towards him
 * from starting (Actor_canMoveCheckActors), and the route may go by him. */
static int step_aside(int px, int py)
{
    int d;

    for (d = 0; d < 8; d++) {
        int x = px + walk_delta[d][0] * STEP_ASIDE, y = py + walk_delta[d][1] * STEP_ASIDE;

        if (actor_clear_of_others(g_world.player, px, py, d) && walk_find_path(g_world.player, x, y)
            && rd_s32(scene_path(&g_world.file, g_world.player) + PATH_COUNT) == 1) {
            walk_path_set(g_world.player, 0, 0);
            if (actor_walk_to(g_world.player, x, y, 0)) {
                s_auto.walking = 1;
                s_auto.leg_x = px;
                s_auto.leg_y = py;
                return 1;
            }
        }
    }
    return 0;
}

/* Walks from (px, py) to the reachable point STEP_BACK away that is the
 * farthest from the actor who stands nearest: someone who wanders (the
 * circus's clowns) cannot go on while the player stands in his way. */
static void step_back(int px, int py)
{
    int i, d, nx = px, ny = py, best_x = px, best_y = py;
    int nearest = STEP_BACK * STEP_BACK, best = 0;

    for (i = 0; i < scene_actor_count(&g_world.file); i++) {
        const u8 *a = scene_actor(&g_world.file, i);
        int x = rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2), y = rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2);
        int away = (x - px) * (x - px) + (y - py) * (y - py);

        if (i != g_world.player && (rd_u32(a + ACTOR_FLAGS) & ACTOR_VISIBLE) && away < nearest) {
            nearest = away;
            nx = x;
            ny = y;
        }
    }
    for (d = 0; d < 8; d++) {
        int x = px + walk_delta[d][0] * STEP_BACK, y = py + walk_delta[d][1] * STEP_BACK;
        int away = (x - nx) * (x - nx) + (y - ny) * (y - ny);

        if (away > best && walk_find_path(g_world.player, x, y)) {
            best = away;
            best_x = x;
            best_y = y;
        }
    }
    walk_path_set(g_world.player, 0, 0);
    if (best > 0) {
        actor_walk_to(g_world.player, best_x, best_y, 0);
    }
}

/* Walks towards (x, y) a leg at a time: 1 there, 0 under way, -1 no
 * way. */
static int walk_step(int x, int y)
{
    if (s_auto.walking) {
        int px, py, st = player_status();

        /* 12 and 13 are the scene statuses' walks (the cave's water). */
        if (st == ACTOR_STATUS_WALKING_PATH || st == ACTOR_STATUS_WALKING || st == ACTOR_STATUS_12
            || st == ACTOR_STATUS_13) {
            return 0;
        }
        s_auto.walking = 0;
        player_feet(&px, &py);
        if (px == s_auto.leg_x && py == s_auto.leg_y && s_auto.blocked < BLOCKED_WAIT) {
            /* The leg went nowhere: someone stands in the way. */
            s_auto.blocked += BLOCKED_RETRY;
            if (step_aside(px, py)) {
                return 0;
            }
            s_auto.legs--;
            s_auto.wait = BLOCKED_RETRY;
            return 0;
        }
        if (px != s_auto.leg_x || py != s_auto.leg_y) {
            s_auto.blocked = 0;
        }
    }
    if (!player_ready()) {
        return 0;
    }
    if (player_near(x, y)) {
        s_auto.legs = s_auto.blocked = 0;
        return 1;
    }
    if (++s_auto.legs > ROUTE_LEGS) {
        int px, py;

        /* Someone may have stood in the way the whole time, while the
         * player stepped about beside him: he makes room for a while,
         * and tries again. */
        player_feet(&px, &py);
        s_auto.legs = s_auto.blocked = 0;
        if (s_auto.waited < BLOCKED_WAIT && actor_in_way(px, py)) {
            s_auto.waited += STAND_STILL;
            s_auto.wait = STAND_STILL;
            step_back(px, py);
            return 0;
        }
        return -1;
    }
    if (!route_leg(x, y)) {
        int px, py;

        /* No leg starts: he may stand on an area's very edge, where only
         * a step inwards goes (knocked there in chapter 2's fight). */
        player_feet(&px, &py);
        if (s_auto.blocked == 0 && s_auto.stuck < STUCK_MAX) {
            s_auto.stuck_x[s_auto.stuck] = px;
            s_auto.stuck_y[s_auto.stuck++] = py;
        }
        if (s_auto.blocked == 0 && step_aside(px, py)) {
            s_auto.blocked = BLOCKED_RETRY;
            return 0;
        }
        /* Or someone may stand in a narrow way. He moves on now and
         * then; a player waits for him. */
        if (s_auto.blocked < BLOCKED_WAIT) {
            s_auto.blocked += BLOCKED_RETRY;
            s_auto.legs--;
            s_auto.wait = BLOCKED_RETRY;
            return 0;
        }
        s_auto.legs = s_auto.blocked = 0;
        return -1;
    }
    s_auto.walking = 1;
    player_feet(&s_auto.leg_x, &s_auto.leg_y);
    return 0;
}

/* Where a hotspot's script first walks the player (opcodes 0x12 .. 0x14),
 * which it does only when the game's walk gets there: the autoplay goes
 * there first, as a player clicks his way near. */
static int script_walk_target(int script, int *x, int *y)
{
    const u8 *cmd;
    int line;

    if (script < 0 || (u32)script >= g_world.file.script_count) {
        return 0;
    }
    cmd = g_world.file.scripts + (u32)script * SCRIPT_RECORD_SIZE;
    for (line = 0; line < SCRIPT_LINES; line++, cmd += SCRIPT_COMMAND_SIZE) {
        s32 op = rd_s32(cmd + CMD_OPCODE), actor = rd_s32(cmd + CMD_PARAM(1));

        if (op == SCRIPT_RETURN0) {
            return 0;
        }
        if ((op == SCRIPT_JUMP_IF_NO_PATH || op == SCRIPT_WALK_ACTOR || op == SCRIPT_WAIT_ACTOR_WALK)
            && (actor == -1 || actor == g_world.player)) {
            *x = rd_s32(cmd + CMD_PARAM(2));
            *y = rd_s32(cmd + CMD_PARAM(3));
            return 1;
        }
    }
    return 0;
}

/* The hotspot's index (area or object id), or -1 after a failure. */
static int hotspot(int area, int id)
{
    int index = area ? world_action_index(id) : world_object_index(id);

    if (index < 0) {
        fail("no such hotspot in the scene");
    }
    return index;
}

/* Whether an object is there to use: it is visible and its game flags
 * hold. */
static int object_shown(int id)
{
    int i = world_object_index(id), k;
    s32 flags[OBJECT_FLAG_COUNT];
    const u8 *o;

    if (i < 0) {
        return 0;
    }
    o = scene_object(&g_world.file, i);
    for (k = 0; k < OBJECT_FLAG_COUNT; k++) {
        flags[k] = rd_s32(o + OBJ_GAME_FLAGS + 4 * k);
    }
    return (rd_u32(o + OBJ_FLAGS) & OBJECT_VISIBLE) && game_flags_match(flags, OBJECT_FLAG_COUNT);
}

/* Goes near the hotspot first: 1 there (or its script walks by itself),
 * 0 under way. */
static int approach(int area, int index)
{
    int script, x, y;

    script = area ? rd_s32(scene_action(&g_world.file, index) + ACTION_SCRIPT)
                  : rd_s32(scene_object(&g_world.file, index) + OBJ_SCRIPT);
    s_auto.script = script;
    if (s_auto.approached) {
        return 1;
    }
    if (script_walk_target(script, &x, &y)) {
        int r = walk_step(x, y);

        if (r == 0) {
            return 0;
        }
        if (r < 0) {
            say("  frame %u: no way to (%d, %d), where the hotspot's script walks; used from here\n",
                   (unsigned)g_world.frames, x, y);
        }
    }
    s_auto.approached = 1;
    return 1;
}

/* Does op `o`: returns 1 when it is done (it may take a few frames). */
static int do_op(const struct wt_op *o)
{
    int index, area;

    switch (o->kind) {
    case WT_USE_AREA:
    case WT_USE_OBJECT:
    case WT_USE_SHOWN:
        area = o->kind == WT_USE_AREA;
        if (!player_ready() || (area && !area_on(o->a))) {
            return 0;   /* an area is there to pick only while its flags hold */
        }
        if (o->kind == WT_USE_SHOWN && !s_auto.approached && !s_auto.walking && s_auto.legs == 0
            && !object_shown(o->a)) {
            return 1;
        }
        if ((index = hotspot(area, o->a)) < 0) {
            return 1;
        }
        if (!approach(area, index)) {
            return 0;
        }
        world_use_hotspot(index, area ? WORLD_HIT_AREA : WORLD_HIT_OBJECT);
        s_auto.approached = 0;
        return 1;
    case WT_USE_ACTOR:
        if (!player_ready()) {
            return 0;
        }
        if (o->a < 0 || o->a >= scene_actor_count(&g_world.file)) {
            fail("no such actor in the scene");
            return 1;
        }
        if (!s_auto.approached) {
            /* Where its script walks the player, else to the actor: the
             * game's walk beside him (opcode 0x56) goes only so far. */
            const u8 *a = scene_actor(&g_world.file, o->a);
            int r;

            if (s_auto.legs == 0 && !s_auto.walking) {
                s_auto.goal_x = rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2);
                s_auto.goal_y = rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2);
                if (!script_walk_target(rd_s32(a + ACTOR_SCRIPT), &s_auto.goal_x, &s_auto.goal_y)) {
                    nearest_reached(&s_auto.goal_x, &s_auto.goal_y);
                }
            }
            r = walk_step(s_auto.goal_x, s_auto.goal_y);
            if (r == 0) {
                return 0;
            }
            s_auto.approached = 1;
        }
        world_use_hotspot(o->a, WORLD_HIT_ACTOR);
        s_auto.approached = 0;
        return 1;
    case WT_ASK_ALL:
        s_auto.ask = 1;
        return 1;
    case WT_OPEN_PUZZLE:
        if (puzzle_current() >= 0) {
            s_auto.approached = 0;
            s_auto.phase = 0;
            return 1;
        }
        if (!player_ready()) {
            return 0;
        }
        if ((index = hotspot(1, o->a)) < 0) {
            return 1;
        }
        if (!approach(1, index)) {
            return 0;
        }
        if (++s_auto.phase > TRIES) {
            fail("no puzzle opened");
            return 1;
        }
        world_use_hotspot(index, WORLD_HIT_AREA);
        s_auto.wait = SETTLE;
        return 0;
    case WT_ITEM_ON_AREA:
    case WT_ITEM_ON_OBJECT:
        area = o->kind == WT_ITEM_ON_AREA;
        if (s_auto.phase == 0) {
            if (!player_ready()) {
                return 0;
            }
            if ((index = hotspot(area, o->b)) < 0) {
                return 1;
            }
            if (item_slot(o->a) < 0) {
                fail("the item is not carried");
                return 1;
            }
            if (!approach(area, index)) {
                return 0;
            }
            world_toggle_inventory();   /* as a click on the player */
            s_auto.phase = 1;
            return 0;
        }
        if (s_auto.phase == 1) {
            if (!world_inventory_open()) {
                return 0;
            }
            world_pick_item(item_slot(o->a));
            s_auto.phase = 2;
            return 0;
        }
        if (!player_ready()) {
            return 0;
        }
        if ((index = hotspot(area, o->b)) < 0) {
            return 1;
        }
        world_use_hotspot(index, area ? WORLD_HIT_AREA : WORLD_HIT_OBJECT);
        s_auto.phase = 0;
        s_auto.approached = 0;
        return 1;
    case WT_WALK:
        switch (walk_step(o->a, o->b)) {
        case 0:
            return 0;
        case -1:
            fail("no way there");
            return 1;
        default:
            return 1;
        }
    case WT_TAKE_STAIRS: {
        const struct wt_chapter *ch = s_auto.ch;
        int i;

        if (s_auto.walking && cursor_hidden()) {
            /* Its script took over (each hides the cursor first). */
            s_auto.walking = 0;
            s_auto.legs = 0;
            return 1;
        }
        for (i = 0; i < ch->link_count && ch->links[i].area != o->a; i++) {
        }
        if (i == ch->link_count) {
            fail("no such link in the chapter");
            return 1;
        }
        if (s_auto.phase == 0) {
            int r = walk_step(ch->links[i].from_x, ch->links[i].from_y);

            if (r < 0) {
                fail("no way to the stairs");
                return 1;
            }
            if (r > 0) {
                s_auto.phase = 1;   /* there, and its script gave up */
            }
            return 0;
        }
        /* A script that walks the player on (opcode 0x13) gives up while
         * a path's walk goes on (chapter 2's portal): out to the
         * doorstep, then in by the stick, as a player walks. */
        if (s_auto.steer || !player_ready()) {
            return 0;
        }
        if (s_auto.phase == 1 || s_auto.phase == 3) {
            int px, py;

            if (s_auto.phase == 3 && ++s_auto.steer_tries > TRIES) {
                fail("the stairs' script never took over");
                return 1;
            }
            player_feet(&px, &py);
            s_auto.goal_x = ch->links[i].from_x;
            s_auto.goal_y = ch->links[i].from_y;
            if (!doorstep(px, py, &s_auto.goal_x, &s_auto.goal_y)) {
                /* He stands on its doorstep already (a thin stairs' area
                 * that the walk stops at): in by the stick from here. */
                if (abs(px - s_auto.goal_x) > LINK_DEEP || abs(py - s_auto.goal_y) > LINK_DEEP) {
                    fail("no doorstep to the stairs");
                    return 1;
                }
                s_auto.goal_x = px;
                s_auto.goal_y = py;
            }
            s_auto.phase = 2;
        }
        if (s_auto.phase == 2) {
            int r = walk_step(s_auto.goal_x, s_auto.goal_y), px, py;

            if (r < 0) {
                fail("no way to the stairs' doorstep");
                return 1;
            }
            if (r == 0) {
                return 0;
            }
            player_feet(&px, &py);
            steer_into(px, py, ch->links[i].from_x, ch->links[i].from_y);
            s_auto.walking = 1;
            s_auto.phase = 3;
        }
        return 0;
    }
    case WT_HOLD:
        if (s_auto.phase == 0) {
            if (player_ready()) {
                return 0;   /* until a script holds him */
            }
            s_auto.phase = 1;
            g_input.pressed |= (u32)o->a;
        }
        if (player_ready()) {
            s_auto.phase = 0;
            return 1;       /* let go now */
        }
        g_input.down |= (u32)o->a;
        s_auto.release |= (u32)o->a;
        g_input.last_device = INPUT_DEVICE_PAD;
        return 0;
    case WT_PART:
        if (puzzle_current() < 0 && (player_ready() || step_done(s_auto.ch, &s_auto.ch->steps[s_auto.step]))) {
            return 1;   /* it ended already (a game won or lost early) */
        }
        if (puzzle_current() < 0 || !game_takes_clicks()) {
            return 0;
        }
        /* PRESS(n, k): k presses, each followed by PRESS_GAP world frames
         * for its animation. */
        if (s_auto.phase > 0 && g_world.frames - s_auto.pressed_at < PRESS_GAP) {
            return 0;
        }
        if (o->b > 0 && s_auto.phase >= o->b) {
            return 1;
        }
        puzzle_focus_part(o->a);
        press(INPUT_CONFIRM);
        s_auto.pressed_at = g_world.frames;
        s_auto.phase++;
        return o->b == 0;
    case WT_LEAVE:
        if (puzzle_current() < 0) {
            return 0;
        }
        press(INPUT_CANCEL);
        return 1;
    case WT_USE_ITEM:
        /* The items opened as a click on the player does, then the
         * item taken: an item used on its own (chapter 9's three). */
        if (s_auto.phase == 0) {
            if (!player_ready()) {
                return 0;
            }
            if (item_slot(o->a) < 0) {
                fail("the item is not carried");
                return 1;
            }
            world_toggle_inventory();
            s_auto.phase = 1;
            return 0;
        }
        if (!world_inventory_open()) {
            return 0;
        }
        world_pick_item(item_slot(o->a));
        s_auto.phase = 0;
        return 1;
    case WT_CHOOSE_ITEM:
        if (!world_inventory_open()) {
            return 0;
        }
        if (item_slot(o->a) < 0) {
            fail("the item is not carried");
            return 1;
        }
        world_pick_item(item_slot(o->a));
        return 1;
    case WT_KEYWORD: {
        int r;

        if (!g_world.encounter) {
            /* No talk opened (a first use may only remark on it): this
             * try ends, and the step's next one uses it again. */
            if (player_ready() && ++s_auto.phase > NO_TALK_WAIT) {
                say("  frame %u: no talk opened for keyword %d\n", (unsigned)g_world.frames, o->a);
                s_auto.op = WT_OPS;
                s_auto.phase = 0;
                s_auto.wait = SETTLE;
            }
            return 0;
        }
        s_auto.phase = 0;
        if ((r = encounter_focus_keyword(o->a)) < 0) {
            return 0;
        }
        if (r == 0) {
            fail("the keyword is not shown in the talk");
            return 1;
        }
        press(INPUT_CONFIRM);
        return 1;
    }
    case WT_AREA_WAIT:
        return area_on(o->a);
    case WT_STRIKE:
        s_auto.strike_first = o->a;
        s_auto.strike_last = o->b;
        return 1;
    case WT_OBJECT_EDGE: {
        /* The moment object a is shown (b 1) or put away (b 0), from
         * the other state: a trap that starts or stops firing. */
        int i = world_object_index(o->a), shown;

        if (i < 0) {
            fail("no such object in the scene");
            return 1;
        }
        shown = (rd_u32(scene_object(&g_world.file, i) + OBJ_FLAGS) & OBJECT_VISIBLE) != 0;
        if (s_auto.phase == 0) {
            s_auto.phase = shown != o->b;
            return 0;
        }
        if (shown != o->b) {
            return 0;
        }
        s_auto.phase = 0;
        return 1;
    }
    case WT_WAIT:
        if (s_auto.phase < o->a) {
            s_auto.phase++;
            return 0;
        }
        s_auto.phase = 0;
        return 1;
    case WT_END:
    default:
        return 1;
    }
}

/* Whether one of actors first .. last runs (12) or jumps (18) at the
 * player, near. */
static int crow_coming(int first, int last)
{
    int px, py, i;

    player_feet(&px, &py);
    for (i = first; i <= last && i < scene_actor_count(&g_world.file); i++) {
        const u8 *a = scene_actor(&g_world.file, i);
        int dx = rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2) - px;
        int dy = rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2) - py;
        int s = rd_s32(a + ACTOR_STATUS);

        if ((rd_u32(a + ACTOR_FLAGS) & ACTOR_VISIBLE) && (s == ACTOR_STATUS_12 || s == ACTOR_STATUS_18)
            && dx * dx + dy * dy < CROW_NEAR * CROW_NEAR) {
            return 1;
        }
    }
    return 0;
}

/* STRIKE: one of the attackers shown in reach is used, as a player
 * picks it, while the player stands or walks under his control. 1 when
 * one was. */
static int strike(void)
{
    int px, py, i, st = player_status();
    int town = scene_world_u32(&g_world.file, WS_CHAPTER) == 2;

    /* The cave: the tentacle's script asks for the blow with a flag, which
     * starts it a frame later. The CD's cursor stays hidden until it is
     * done; Enhanced's scripts show it at once, and a walk begun in that
     * frame would lose the blow. */
    if (s_auto.strike_last > 0 && scene_world_u32(&g_world.file, WS_CHAPTER) == 11
        && game_flag_get(CH11_FLAG_BLOW)) {
        return 1;
    }
    if (s_auto.strike_last <= 0 || s_auto.struck == g_world.frames || cursor_hidden() || g_world.encounter
        || g_world.busy
        || (st != ACTOR_STATUS_ENABLED && st != ACTOR_STATUS_IDLE && st != ACTOR_STATUS_12
            && st != ACTOR_STATUS_13 && st != ACTOR_STATUS_14 && st != ACTOR_STATUS_WALKING_PATH)) {
        return 0;
    }
    /* Chapter 2's fight: the scythe swings from 12 and 14 only
     * (Scene_hitActorChapter2), not on a path's walk (13): he stops for
     * a crow that runs or jumps at him, as a player does. */
    if (town && st == ACTOR_STATUS_13 && crow_coming(s_auto.strike_first, s_auto.strike_last)) {
        actor_update_status(g_world.player, ACTOR_STATUS_14);
        s_auto.walking = s_auto.legs = 0;
        return 1;
    }
    if (town && st != ACTOR_STATUS_12 && st != ACTOR_STATUS_14) {
        return 0;
    }
    player_feet(&px, &py);
    for (i = s_auto.strike_first; i <= s_auto.strike_last && i < scene_actor_count(&g_world.file); i++) {
        const u8 *a = scene_actor(&g_world.file, i);
        int dx = rd_s32(a + ACTOR_X1) + rd_s32(a + ACTOR_X2) - px;
        int dy = rd_s32(a + ACTOR_Y1) + rd_s32(a + ACTOR_Y2) - py;
        int s = rd_s32(a + ACTOR_STATUS);

        /* There a blow kills a crow on the player (14), not one thrown
         * off (15), and meets the scarecrow as it swings (15). */
        int big = town && i == CH2_SCARECROW;
        int attacks = town && !big ? s == ACTOR_STATUS_14 : s == ACTOR_STATUS_14 || s == ACTOR_STATUS_15;
        int reach = big ? SCARECROW_REACH : STRIKE_REACH;

        if ((rd_u32(a + ACTOR_FLAGS) & ACTOR_VISIBLE) && attacks && dx * dx + dy * dy < reach * reach) {
            say("  frame %u: strike actor %d\n", (unsigned)g_world.frames, i);
            world_use_hotspot(i, WORLD_HIT_ACTOR);
            s_auto.struck = g_world.frames;
            s_auto.walking = s_auto.legs = 0;
            return 1;
        }
    }
    return 0;
}

/* Whether the step still has a puzzle's part to press (or a wait
 * between presses). */
static int presses_left(const struct wt_step *st)
{
    int i;

    for (i = s_auto.op; i < WT_OPS && st->ops[i].kind != WT_END; i++) {
        if (st->ops[i].kind == WT_PART || st->ops[i].kind == WT_OPEN_PUZZLE || st->ops[i].kind == WT_WAIT
            || st->ops[i].kind == WT_LEAVE) {
            return 1;
        }
    }
    return 0;
}

/* The step's next op, as far as it goes this frame. */
static void run_op(const struct wt_step *st)
{
    if (s_auto.since > STEP_TIMEOUT) {
        fail("timed out doing its actions");
        next_step();
        return;
    }
    if (do_op(&st->ops[s_auto.op])) {
        const struct wt_op *o = &st->ops[s_auto.op];

        say("  frame %u: %s %d %d\n", (unsigned)g_world.frames, op_name(o->kind), o->a, o->b);
        s_auto.op++;
        s_auto.phase = 0;
        s_auto.wait = SETTLE;
    }
}

static int autoplay_frame(void)
{
    const struct wt_step *st;

    if (!s_auto.active) {
        return 0;
    }
    if (s_auto.stopping) {
        end_run();
        return -1;
    }
    watch_frame();
    /* What was pressed last frame is let go now. */
    g_input.released |= s_auto.release;
    g_input.down &= ~s_auto.release;
    s_auto.release = 0;
    s_auto.frame++;
    if (s_auto.steer) {
        /* Let go once a script took over, or the walk stopped. */
        if (cursor_hidden() || ++s_auto.steer_frames > STEER_MAX
            || (s_auto.steer_frames > SETTLE && player_status() != ACTOR_STATUS_WALKING)) {
            s_auto.steer = 0;
        } else {
            g_input.move_x = (float)walk_delta[s_auto.steer - 1][0];
            g_input.move_y = (float)walk_delta[s_auto.steer - 1][1];
        }
    }
    if (s_auto.failed) {
        wlog("chapter %d FAIL at step %d", s_auto.ch->number, s_auto.failed);
        end_run();
        return -1;
    }
    if (s_auto.step >= s_auto.ch->count) {
        say("walkthrough: chapter %d done at frame %u, scene %d\n", s_auto.ch->number,
               (unsigned)g_world.frames, g_world.scene);
        end_run();
        return 1;
    }
    if (strike()) {
        s_auto.wait = SETTLE;
        return 0;
    }
    /* A KEYWORD op asks its keyword in the talk, in place of leaving it. */
    st = &s_auto.ch->steps[s_auto.step];
    if (g_world.encounter && s_auto.op < WT_OPS && st->ops[s_auto.op].kind == WT_KEYWORD) {
        s_auto.since++;
        if (s_auto.wait > 0) {
            s_auto.wait--;
        } else {
            run_op(st);
        }
        return 0;
    }
    /* An encounter the steps started (a talk, the files): leave it, as B
     * does, once its line ends. With ASK_ALL, every keyword is asked
     * first (A on it; A also cuts a line short). */
    if (g_world.encounter) {
        if (s_auto.frame % CANCEL_EVERY == 0 && !encounter_script_due()) {
            int r = s_auto.ask && s_auto.asked < ASK_MAX ? encounter_focus_unasked() : 0;

            if (r == 1) {
                s_auto.asked++;
                say("  frame %u: asks a keyword (%d)\n", (unsigned)g_world.frames, s_auto.asked);
                press(INPUT_CONFIRM);
            } else if (r == -2) {
                press(INPUT_CONFIRM);
            } else if (r == 0) {
                press(INPUT_CANCEL);
            }
        }
        return 0;
    }
    st = &s_auto.ch->steps[s_auto.step];
    /* A puzzle the step has no more presses for (a game drawn, or one a
     * talk opens again) is left, as B does; not while it hides the
     * cursor (the clock's hand turning to the hour pressed). */
    if (puzzle_current() >= 0 && !presses_left(st)) {
        /* (Only after a while: a puzzle solved closes by itself.) */
        if (++s_auto.puzzle_idle > PUZZLE_IDLE && s_auto.frame % (4 * CANCEL_EVERY) == 0 && !cursor_hidden()) {
            press(INPUT_CANCEL);
        }
        return 0;
    }
    s_auto.puzzle_idle = 0;
    s_auto.since++;
    if (s_auto.op == 0 && s_auto.phase == 0 && s_auto.tries == 0 && st->kind != WT_BUG_CHECK
        && step_done(s_auto.ch, st)) {
        say("walkthrough: step %d \"%s\" already done\n", s_auto.step + 1, st->text);
        next_step();
        return 0;
    }
    if (s_auto.wait > 0) {
        s_auto.wait--;
        return 0;
    }
    if (s_auto.op < WT_OPS && st->ops[s_auto.op].kind != WT_END) {
        if (st->kind == WT_REPEAT && s_auto.tries > 0 && step_done(s_auto.ch, st) && player_ready()) {
            /* A round that began before the last one's result showed. */
            say("walkthrough: step %d \"%s\" PASS at frame %u\n", s_auto.step + 1, st->text,
                   (unsigned)g_world.frames);
            next_step();
            return 0;
        }
        run_op(st);
        return 0;
    }
    /* Every op done: the step passes once its condition holds and the
     * player can act again (or the next scene came). A bug check has
     * BUG_WAIT frames for it, and no second try. */
    if (s_auto.ops_done == 0) {
        s_auto.ops_done = (int)g_world.frames + 1;
    }
    if (st->kind == WT_BUG_CHECK) {
        if (step_done(s_auto.ch, st)) {
            if (s_auto.step < LATCH_STEPS) {
                s_bug_passed[s_auto.ch->number][s_auto.step] = 1;
            }
            say("walkthrough: step %d \"%s\" PASS at frame %u (%d frames after its actions)\n",
                   s_auto.step + 1, st->text, (unsigned)g_world.frames, (int)g_world.frames + 1 - s_auto.ops_done);
            next_step();
        } else if ((int)g_world.frames + 1 - s_auto.ops_done > BUG_WAIT) {
            fail("the game did not come back in time");
            next_step();
        }
        return 0;
    }
    if (step_done(s_auto.ch, st) && (player_ready() || g_world.scene != s_auto.ch->scene
                                     || s_auto.step == s_auto.ch->count - 1)) {
        say("walkthrough: step %d \"%s\" PASS at frame %u\n", s_auto.step + 1, st->text,
               (unsigned)g_world.frames);
        next_step();
        return 0;
    }
    s_auto.ready_frames = player_ready() && puzzle_current() < 0
                          && (s_auto.script <= 0 || !script_in_queue(s_auto.script)) ? s_auto.ready_frames + 1 : 0;
    /* Not while the hotspot's script goes on with the cursor shown (the
     * clock's, after its puzzle, waits for a sound). */
    if (s_auto.ready_frames > SETTLE) {
        s_auto.ready_frames = 0;
        if (++s_auto.tries < (st->kind == WT_REPEAT ? REPEAT_TRIES : TRIES)) {
            s_auto.op = 0;
            s_auto.ops_done = 0;
            s_auto.wait = SETTLE;
            if (st->kind == WT_REPEAT) {
                s_auto.since = 0;   /* each round has the whole time */
            }
            return 0;
        }
        fail("its condition never held");
        next_step();
        return 0;
    }
    if (s_auto.since > STEP_TIMEOUT) {
        fail("timed out waiting for its condition");
        next_step();
    }
    return 0;
}

int walkthrough_autoplay_frame(void)
{
    return s_auto.from_menu ? 0 : autoplay_frame();
}

void walkthrough_autoplay_menu_frame(void)
{
    if (s_auto.active && s_auto.from_menu) {
        autoplay_frame();   /* it ends the run itself */
    }
}
