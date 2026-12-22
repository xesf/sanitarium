/*
 * encounter.c - conversations (see encounter.h).
 *
 * The original draws and advances its state in the same functions
 * (Encounter_drawBackground moves the box's frame on, and so on). Here
 * those functions run in encounter_frame and record what they would
 * draw in a list; encounter_draw draws the list over the scene, 640 x
 * 480 coordinates moved to g_screen.origin_x.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actor.h"
#include "cursor.h"
#include "encounter.h"
#include "game.h"
#include "graphic.h"
#include "hd.h"
#include "input.h"
#include "platform.h"
#include "release.h"
#include "resource.h"
#include "scene.h"
#include "screen.h"
#include "script.h"
#include "sound.h"
#include "text.h"
#include "world.h"

#define ITEM_SIZE ENCOUNTER_ITEM_SIZE
#define KEYWORDS 50
#define KEYWORD_GOODBYE 10          /* "Goodbye" */
#define SPEECH_SOUNDS 0x80040000u   /* line n of the texts: sound pack 4 */

/* Keyword flags, in the high byte of each 16 bit keyword. */
enum {
    KEYWORD_SHOWN = 0x8000,
    KEYWORD_SEEN = 0x4000,
    KEYWORD_CHOSEN = 0x2000,
    KEYWORD_NUMBER = 0x0FFF
};

/* The encounters with their own code here, their objects (by their
 * names in the scene) and the flags they read. */
enum {
    ENCOUNTER_MARIA = 5,            /* SCN.006 */
    ENCOUNTER_NPC_026 = 37,         /* SCN.007 */
    ENCOUNTER_59 = 59,              /* SCN.008: its portrait by flags 353 .. 355 */
    OBJ_MARIA_POINTS_LEFT = 1200,
    OBJ_MARIA_POINTS_RIGHT = 1201,
    OBJ_NPC_026_TALKING = 862,
    OBJ_NPC_026_TALK_SQ = 1038,
    OBJ_CAVE = 1763,                /* SCN.012 */
    FLAG_MARIA_POINTS_LEFT = 262,
    FLAG_353 = 353,                 /* set by SCN.008's script 150 */
    FLAG_354 = 354,                 /* script 127 */
    FLAG_355 = 355,                 /* script 153 */
    FLAG_470 = 470,                 /* set by SCN.007's scripts 44 and 45: no swap of NPC 026 */
    FLAG_IN_CAVE = 528              /* chapter8.c's FLAG_ACTORS_QUIET: drawn over the cave */
};

/* sntrm.exe 0x411CA0 Config_EncounterSubtitlesEnabled */
int g_encounter_subtitles = 1;

/* A portrait (0x455B50 the player's, 0x455A70 the other's). */
struct portrait {
    int anim;               /* never set: no animation */
    int table, table_max;   /* fading in (to 3) or out (to 0) */
    int frame, frame_count; /* the frame is the expression (N H E S) */
    int height, width;
    resource_id id;
};

/* g_encounter_drawingStructs (0x455B78): the scroll arrows. */
struct arrow {
    resource_id id;
    int frame;
    int height, width;
    int x, y;
    int status;             /* 1 fading in, 2 fading out */
    int table;              /* -1 .. 3 */
};

/* What a frame draws. */
enum op_kind { OP_DRAW, OP_TRANS, OP_CROSSFADE, OP_FILL, OP_KEYWORD, OP_LINE, OP_PORTRAIT };

struct op {
    enum op_kind kind;
    resource_id id, under, font;
    int frame, x, y, table, under_x, under_y, w, h;
    const char *text;
    int first, width;
};

static struct {
    s16 *vars;
    int var_count;
    u8 *items;
    int item_count;

    u8 item[ITEM_SIZE];     /* encounterItem01: the running one's copy */
    int index;              /* g_encounter_index */
    u32 text_base;          /* g_encounter_KeywordIndex: item 0's texts */
    int object1, object2, actor, object3;
    int player_back;        /* g_encounter_flag1 */
    int was_disabled;       /* g_encounter_flag2 */
    int exit_disabled;      /* g_encounterFlag5 */
    int exiting;            /* g_encounter_flag3 */
    int script_running;     /* g_encounter_flag4 */

    int keywords[KEYWORDS]; /* g_encounter_keywordIndexes */
    int top;                /* 0x455BF8: the first keyword shown */
    int last_shown;         /* 0x455B14 */
    int rect;               /* g_encounter_rectIndex: the arrow held */
    int button_down;        /* 0x455BD8 */
    int ready;              /* 0x455BD0 */
    int quit;               /* 0x455BD4 */
    int player_line;        /* 0x455BDC */
    int play_line;          /* 0x455BE0 */
    int closing;            /* 0x455BE4 */
    int matte_wait;         /* 0x455BE8 */
    int object_wait;        /* 0x455BF4 */
    int text_started;       /* 0x455BCC */
    int text_pages;         /* 0x455B3C */
    int text_lines;         /* 0x455B70 */
    int text_first;         /* 0x455BF0 */
    u32 text_tick;          /* g_encounter_tick */
    int chosen;             /* g_encounter_value_1 */

    resource_id script_id;  /* g_encounter_script_resourceId */
    int offset, counter;
    int script_vars[10];

    resource_id bg_id;
    int bg_frame, bg_count, bg_width, bg_height;
    int x, y;               /* g_encounter_point: the box */
    struct portrait portrait[2];
    struct arrow arrows[2];

    const char *line_player;    /* speech_textData */
    const char *line_other;     /* speech_textDataPos */
    u32 line_text;              /* speech_textResId */
    resource_id line_sound;     /* speech_soundResId */
    u32 line_tick;              /* g_speech_tick */

    int pointer_x, pointer_y;   /* -1: none (the pad) */
    int focus;                  /* without a pointer: the keyword slot */

    struct op ops[96];
    int op_count;
} s;

static void run_script(void);
static void exit_encounter(void);

/* ------------------------------------------------------------------ */
/* Data                                                                */

/* sntrm.exe 0x411A50 Encounter_load */
int encounter_load(void)
{
    char path[1024];
    FILE *f;
    u8 head[2];
    long size;
    u8 *data;
    int o;

    free(s.vars);
    free(s.items);
    s.vars = NULL;
    s.items = NULL;
    if (!release_find(RELEASE_FILES_ENCOUNTERS, "SNTRM.DAT", path, sizeof(path)) || (f = fopen(path, "rb")) == NULL) {
        return 0;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = malloc((size_t)size);
    if (data == NULL || fread(data, 1, (size_t)size, f) != (size_t)size || size < 6) {
        san_fatal("Unable to open file '%s'", "SNTRM.DAT");
    }
    fclose(f);
    (void)head;
    s.var_count = rd_u16(data);
    o = 2;
    s.vars = calloc((size_t)s.var_count + 1, sizeof(s16));
    for (int i = 0; i < s.var_count; i++) {
        s.vars[i] = (s16)rd_u16(data + o + 2 * i);
    }
    o += 2 * s.var_count;
    if (rd_u16(data + o) != 0) {
        san_fatal("Data file has Anvil-style outside data, not supported");
    }
    s.item_count = rd_u16(data + o + 2);
    o += 4;
    if (o + (long)ITEM_SIZE * s.item_count > size) {
        san_fatal("SNTRM.DAT: %d encounters do not fit", s.item_count);
    }
    s.items = malloc((size_t)ITEM_SIZE * (size_t)s.item_count + 1);
    memcpy(s.items, data + o, (size_t)ITEM_SIZE * (size_t)s.item_count);
    free(data);
    return 1;
}

static u32 item_text_base(const u8 *item) { return rd_u32(item); }
static u32 item_script(const u8 *item) { return rd_u32(item + 4); }

static int keyword(const u8 *item, int i)
{
    return rd_u16(item + 8 + 2 * i);
}

static void set_keyword(u8 *item, int i, int value)
{
    wr_u16(item + 8 + 2 * i, (u16)value);
}

/* sntrm.exe 0x411BF0 Encounter_getItem / 0x411C20 Encounter_setItem */
static void get_item(int index, u8 *out)
{
    if (index < 0 || index >= s.item_count) {
        san_fatal("encounter %d does not exist", index);
    }
    memcpy(out, s.items + (size_t)ITEM_SIZE * (size_t)index, ITEM_SIZE);
}

static void set_item(const u8 *item, int index)
{
    memcpy(s.items + (size_t)ITEM_SIZE * (size_t)index, item, ITEM_SIZE);
}

/* sntrm.exe 0x411C70 Encounter_getVariable, 0x411C50 setVariable */
/* SNTRM.DAT, read the first time something needs it (the original
 * reads it at the game's start, 0x41B750 and Game_startGame). */
static int ready(void)
{
    return s.items != NULL || encounter_load();
}

int encounter_variable_count(void)
{
    return ready() ? s.var_count : 0;
}

int encounter_item_count(void)
{
    return ready() ? s.item_count : 0;
}

u8 *encounter_items(void)
{
    return ready() ? s.items : NULL;
}

int encounter_variable(int index)
{
    return ready() && index >= 0 && index < s.var_count ? s.vars[index] : 0;
}

void encounter_set_variable(int index, int value)
{
    if (ready() && index >= 0 && index < s.var_count) {
        s.vars[index] = (s16)value;
    }
}

/* sntrm.exe 0x411C80 Encounter_getVariableInv: a negative number names a
 * variable. */
static int value_of(s16 n)
{
    return n < 0 ? encounter_variable(-n) : n;
}

/* sntrm.exe 0x412FE0 Encounter_findKeyword */
static int find_keyword(const u8 *item, int number, int index)
{
    int i;

    for (i = 0; i < KEYWORDS; i++) {
        if ((keyword(item, i) & KEYWORD_NUMBER) == number) {
            return i;
        }
    }
    san_fatal("Unable to find encounter keyword %d '%s' in encounter %d", number,
              text_get(text_keyword(number)), index);
    return 0;
}

/* ------------------------------------------------------------------ */
/* The draw list                                                       */

static struct op *op_add(enum op_kind kind)
{
    struct op *o;

    if (s.op_count >= (int)SAN_ARRAY_SIZE(s.ops)) {
        return &s.ops[SAN_ARRAY_SIZE(s.ops) - 1];
    }
    o = &s.ops[s.op_count++];
    memset(o, 0, sizeof(*o));
    o->kind = kind;
    return o;
}

static void op_draw(resource_id id, int frame, int x, int y, int table)
{
    struct op *o = op_add(table < 0 ? OP_DRAW : OP_TRANS);

    o->id = id;
    o->frame = frame;
    o->x = x;
    o->y = y;
    o->table = table;
}

/* ------------------------------------------------------------------ */
/* Who speaks                                                          */

/* sntrm.exe 0x4130A0 Encounter_setupEntities: 4 the other party stops
 * talking, 8 starts (an actor's status, or an object pair's frames). */
static void setup_entities(int type)
{
    if (s.actor != 0) {
        if (actor_has_animation(s.actor, 20)) {
            actor_update_status(s.actor, type == 4 ? ACTOR_STATUS_DISABLED : ACTOR_STATUS_8);
        }
        return;
    }
    if (s.object1 == s.object2) {
        return;
    }
    if (type == 4) {
        if (s.index == ENCOUNTER_NPC_026) {
            int v = encounter_variable(3);

            if (v == 0) {
                world_object_disable(s.object1);
                world_object_start(s.object2, rd_u32(world_object_by_id(s.object2) + OBJ_FLAGS));
            } else if (v == 1 && !game_flag_get(FLAG_470)) {
                world_object_disable(OBJ_NPC_026_TALKING);
                world_object_start(OBJ_NPC_026_TALK_SQ, rd_u32(world_object_by_id(OBJ_NPC_026_TALK_SQ) + OBJ_FLAGS));
            }
        } else {
            world_object_disable(s.object1);
            world_object_start(s.object2, rd_u32(world_object_by_id(s.object2) + OBJ_FLAGS));
        }
    } else if (type == 8) {
        if (s.index == ENCOUNTER_NPC_026) {
            int v = encounter_variable(3);

            if (v == 0) {
                world_object_disable(s.object2);
                world_object_start(s.object1, rd_u32(world_object_by_id(s.object1) + OBJ_FLAGS));
            } else if (v == 1 && !game_flag_get(FLAG_470)) {
                world_object_disable(OBJ_NPC_026_TALK_SQ);
                world_object_start(OBJ_NPC_026_TALKING, rd_u32(world_object_by_id(OBJ_NPC_026_TALKING) + OBJ_FLAGS));
            }
        } else if (s.index == ENCOUNTER_MARIA) {
            if (!game_flag_get(FLAG_MARIA_POINTS_LEFT)) {
                s.object1 = OBJ_MARIA_POINTS_RIGHT;
                world_object_disable(s.object2);
                world_object_disable(OBJ_MARIA_POINTS_LEFT);
                world_object_start(s.object1, rd_u32(world_object_by_id(s.object1) + OBJ_FLAGS));
                return;
            }
            world_object_disable(s.object2);
            world_object_disable(s.object1);
            s.object1 = OBJ_MARIA_POINTS_LEFT;
            world_object_start(s.object1, rd_u32(world_object_by_id(OBJ_MARIA_POINTS_LEFT) + OBJ_FLAGS));
        } else {
            world_object_disable(s.object2);
            world_object_start(s.object1, rd_u32(world_object_by_id(s.object1) + OBJ_FLAGS));
        }
    }
}

/* sntrm.exe 0x413450 Encounter_setupSpeechData: the portrait's
 * expression. */
static void expression(char c, struct portrait *p)
{
    switch (c) {
    case 'N': p->frame = 0; break;
    case 'H': p->frame = 1; break;
    case 'S': p->frame = 3; break;
    case 'E': p->frame = 2; break;
    default: break;
    }
}

/* sntrm.exe 0x413410 Encounter_setupPortraits */
static void setup_portraits(void)
{
    s.portrait[0].table_max = 3;
    s.portrait[1].table_max = 0;
    expression('N', &s.portrait[0]);
    expression('N', &s.portrait[1]);
}

/* sntrm.exe 0x413580 Encounter_setupSpeech: "{" lines are the player's,
 * "/" lines the other party's with their expressions; the line's sound
 * is pack 4 at the line's place among the texts. */
static void setup_speech(u32 id, resource_id font)
{
    const char *text = text_get(id);

    text_load_font(font);
    if (text[0] == '{') {
        s.player_line = 1;
        setup_entities(4);
        expression(text[1], &s.portrait[0]);
    } else {
        s.player_line = 0;
        setup_entities(8);
        if (text[0] == '/') {
            const char *c = text + 1;

            while (*c != ' ' && *c != '\0') {
                expression(c[1], &s.portrait[1]);
                c++;
            }
        }
    }
    s.play_line = 1;
    s.line_sound = SPEECH_SOUNDS + (id - s.text_base);
}

/* sntrm.exe 0x4134C0 Encounter_setupSpeechText */
static void setup_speech_text(void)
{
    const char *text;
    resource_id font;

    expression('N', &s.portrait[0]);
    expression('N', &s.portrait[1]);
    text = text_get(s.line_text);
    if (text[0] == '{') {
        s.portrait[0].table_max = 3;
        s.portrait[1].table_max = 0;
        s.line_player = text + 3;
        s.line_other = NULL;
        font = rd_u32(g_world.file.world + WS_FONT1);
    } else {
        s.portrait[1].table_max = 3;
        s.portrait[0].table_max = 0;
        s.line_player = NULL;
        s.line_other = text[0] == '/' ? text + 2 : text;
        font = rd_u32(g_world.file.world + WS_FONT3);
    }
    setup_speech(s.line_text, font);
    s.text_started = 0;
    s.text_pages = 1;
}

/* sntrm.exe 0x4133C0 Encounter_resetSpeech */
static void reset_speech(u32 base, int offset)
{
    s.line_player = NULL;
    s.line_other = NULL;
    setup_portraits();
    s.text_started = 0;
    s.text_pages = 1;
    if (base != 0) {
        s.line_text = base + (u32)offset;
        setup_speech_text();
    }
}

/* sntrm.exe 0x413870 Encounter_setupSpeechTest: after a line, the next
 * one, unless the line ends in character 1. Returns 0 at the end. */
static int next_line(void)
{
    const char *text = text_get(s.line_text);
    size_t n = strlen(text);

    s.line_tick = 0;
    s.line_sound = 0;
    setup_entities(8);
    if (n > 0 && text[n - 1] == 1) {
        setup_entities(4);
        s.line_text = 0;
        s.line_player = NULL;
        s.line_other = NULL;
        s.text_started = 0;
        s.text_pages = 1;
        setup_portraits();
        return 0;
    }
    s.line_text++;
    setup_speech_text();
    return 1;
}

/* sntrm.exe 0x4142C0 Encounter_isSpeaking: a line under way is cut
 * short. */
static int speaking(void)
{
    if (!s.script_running) {
        return 0;
    }
    if (s.line_sound != 0 && sound_is_playing(s.line_sound)) {
        sound_stop_every(s.line_sound);
        return 1;
    }
    if (s.line_tick != 0) {
        s.line_tick = g_world.tick;
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The script                                                          */

/* sntrm.exe 0x412A20 Encounter_initScript */
static void init_script(resource_id id)
{
    memset(s.script_vars, 0, sizeof(s.script_vars));
    s.offset = 0;
    s.counter = 0;
    s.script_id = id;
    s.exiting = 0;
}

/* sntrm.exe 0x413030 Encounter_script_opcode_12: marks a keyword of
 * another encounter shown and seen. */
static void show_keyword_in(int index, int number)
{
    u8 item[ITEM_SIZE];
    int k;

    get_item(index, item);
    k = find_keyword(item, number, index);
    set_keyword(item, k, keyword(item, k) | KEYWORD_SEEN | KEYWORD_SHOWN);
    set_item(item, index);
}

static void object_wait_start(int id, u32 flags)
{
    world_object_start(id, flags);
    s.object_wait = 1;
}

/* sntrm.exe 0x412A50 Encounter_runScript: runs commands until one waits
 * (a line, an animation, a movie) or the script ends. */
static void run_script(void)
{
    int done = 0, guard = 0;

    s.script_running = 1;
    while (!done && guard++ < 100000) {
        u32 size;
        const u8 *data = resource_get(s.script_id, &size);
        const u8 *e;
        int op, p1, next;
        s16 p2;

        if (data == NULL || (u32)(4 * s.offset + 4) > size) {
            san_log("encounter script %08X: no command %d\n", (unsigned)s.script_id, s.offset);
            s.script_running = 0;
            return;
        }
        e = data + 4 * s.offset;    /* sntrm.exe 0x413080 Encounter_getScriptEntry */
        op = e[0];
        p1 = e[1];
        p2 = (s16)rd_u16(e + 2);
        next = s.offset + 1;
        switch (op) {
        case 0:     /* end */
            s.script_running = 0;
            done = 1;
            s.chosen = 0;
            break;
        case 1: s.script_vars[p1 % 10] = value_of(p2); break;
        case 2: s.counter = s.script_vars[p1 % 10] - value_of(p2); break;
        case 3: next = p2; break;
        case 4: if (s.counter < 0) next = p2; break;
        case 5: if (s.counter <= 0) next = p2; break;
        case 6: if (s.counter == 0) next = p2; break;
        case 7: if (s.counter != 0) next = p2; break;
        case 8: if (s.counter >= 0) next = p2; break;
        case 9: if (s.counter > 0) next = p2; break;
        case 10: {  /* show a keyword, or take its "chosen" mark away */
            int k = find_keyword(s.item, p2, s.index);

            set_keyword(s.item, k, p1 ? keyword(s.item, k) & ~KEYWORD_CHOSEN
                                      : keyword(s.item, k) | KEYWORD_SHOWN);
            break;
        }
        case 11: {  /* mark a keyword chosen, or hide it */
            int k = find_keyword(s.item, p2, s.index);

            set_keyword(s.item, k, p1 ? keyword(s.item, k) | KEYWORD_CHOSEN
                                      : keyword(s.item, k) & ~KEYWORD_SHOWN);
            break;
        }
        case 12: show_keyword_in(p1, p2); break;
        case 13:    /* close the encounter */
            if (!s.exiting) {
                s.quit = 1;
            }
            done = 1;
            break;
        case 14:    /* say a line */
            reset_speech(item_text_base(s.item), value_of(p2));
            done = 1;
            break;
        case 15: encounter_set_variable(p2, s.script_vars[p1 % 10]); break;
        case 16: s.script_vars[p1 % 10] += p2; break;
        case 17:    /* an animation, by encounter variable 3 */
            switch (encounter_variable(3)) {
            case 13:
                if (s.actor != 0) {
                    script_actor_hide(s.actor);
                } else {
                    world_object_disable(s.object1);
                    world_object_disable(s.object2);
                }
                break;
            case 15:
                if (s.actor != 0) {
                    script_actor_hide(s.actor);
                } else {
                    world_object_disable(s.object1);
                    world_object_disable(s.object2);
                }
                script_actor_hide(g_world.player);
                break;
            case 14:
                script_actor_hide(g_world.player);
                break;
            case 16:
                object_wait_start(value_of(p2), rd_u32(world_object_by_id(value_of(p2)) + OBJ_FLAGS));
                done = 1;
                break;
            case 17:
                object_wait_start(value_of(p2), 32);
                done = 1;
                break;
            case 18:
                object_wait_start(value_of(p2), 512);
                done = 1;
                break;
            default:
                break;
            }
            if (!done) {
                s.object3 = value_of(p2);
                world_object_start(s.object3, 8);
                cursor_hide();
                done = 1;
            }
            break;
        case 18:    /* give or take an item */
            if (p1) {
                script_remove_item(g_world.player, value_of(p2), s.script_vars[1]);
            } else {
                script_add_item(g_world.player, value_of(p2), s.script_vars[1]);
            }
            break;
        case 21: s.counter = !script_has_item(g_world.player, value_of(p2), s.script_vars[1]); break;
        case 23:    /* a movie, in the matte bars */
            if (g_world.matte < 170 && g_world.matte == 0) {
                memcpy(g_world.matte_grey, g_screen.palette, sizeof(g_world.matte_grey));
                screen_grey_of(world_scene_palette(), g_world.matte_grey);
                g_world.matte = 1;
                g_world.movie = value_of(p2);
                g_world.matte_movie = 1;
                g_world.matte_sound = 1;
                g_world.matte_init = 1;
                g_world.matte_var2 = 0;
                done = 1;
            }
            if (!s.matte_wait) {
                s.matte_wait = 1;
                cursor_hide();
            }
            break;
        case 24:
            if (p1) {
                game_flag_set(value_of(p2));
            } else {
                game_flag_clear(value_of(p2));
            }
            break;
        case 25: s.counter = game_flag_get(value_of(p2)) != 0; break;
        default: break;
        }
        s.offset = next;
    }
}

/* ------------------------------------------------------------------ */
/* Starting and ending                                                 */

/* sntrm.exe 0x413FC0 Encounter_initData: the keywords in order, those
 * already chosen last. */
static void init_data(void)
{
    int i, n = 0;

    for (i = 0; i < KEYWORDS; i++) {
        s.keywords[i] = -1;
    }
    for (i = 0; i < KEYWORDS; i++) {
        if ((keyword(s.item, i) & KEYWORD_NUMBER) && !(keyword(s.item, i) & KEYWORD_CHOSEN)) {
            s.keywords[n++] = i;
        }
    }
    for (i = 0; i < KEYWORDS; i++) {
        if ((keyword(s.item, i) & KEYWORD_NUMBER) && (keyword(s.item, i) & KEYWORD_CHOSEN)) {
            s.keywords[n++] = i;
        }
    }
}

/* sntrm.exe 0x413C50 Encounter_initBackground: at the bottom when the
 * player stands in the upper half, else at the top. */
static void init_background(void)
{
    struct graphic_frame f;
    const u8 *p = scene_actor(&g_world.file, g_world.player);
    int player_y = rd_s32(p + ACTOR_Y1) - world_camera_y();

    s.bg_id = rd_u32(g_world.file.world + WS_ENCOUNTER_FRAME);
    s.bg_frame = 0;
    s.bg_count = graphic_frame_count(s.bg_id);
    s.bg_width = s.bg_height = 0;
    if (graphic_frame(s.bg_id, s.bg_count - 1, &f)) {
        s.bg_height = f.height;
        s.bg_width = f.width;
    }
    s.x = 15;
    s.y = player_y < 240 ? 464 - s.bg_height : 15;
}

static resource_id scene_graphic(int n)
{
    return rd_u32(g_world.file.world + WS_RESOURCES + 4 * (u32)n);
}

static int missing(resource_id id)
{
    return id == 0 || id == 0xFFFFFFFFu;
}

static void init_portrait(struct portrait *p, resource_id id, int table_max)
{
    struct graphic_frame f;

    p->id = id;
    p->frame = 0;
    p->frame_count = graphic_frame_count(id);
    p->table = 0;
    p->table_max = table_max;
    p->anim = 0;
    p->width = p->height = 0;
    if (graphic_frame(id, 0, &f)) {
        p->width = f.width;
        p->height = f.height;
    }
}

/* sntrm.exe 0x413D10 Encounter_initPortraits, with the tables at
 * 0x4413A0 (by chapter, or by the player in chapter 9) and 0x4413E0
 * (by encounter): which of the scene's graphics are the portraits. */
static void init_portraits(void)
{
    static const int player[16] = { -1, 36, 20, 31, 1, 37, 7, 0, 0, 0, 1, 2, 3, 0, 0, 0 };
    static const int other[80] = {
        32, 33, 34, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 1, 2, 3, 1, 2,
        3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 19, 20, 21, 22, 23, 24, 25, 26,
        27, 28, 29, 30, 2, 0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
        17, 18, 19, 20, 21, 22, 0, 1, 2, 3, 4, 5, 6, 35, 33, 34, 35, 36, 37, 36
    };
    int chapter = (int)rd_u32(g_world.file.world + WS_CHAPTER);
    int k = chapter == 9 ? rd_s32(g_world.file.world + WS_PLAYER_TYPE) + 9 : chapter;
    int slot = k >= 0 && k < 16 ? player[k] : -1;
    resource_id one = slot >= 0 ? scene_graphic(slot) : 0, two = 0;

    if (s.index == 18) {
        one = scene_graphic(51);
    }
    if (slot < 0 || missing(scene_graphic(slot))) {
        if (chapter == 1) {
            one = scene_graphic(36);
        } else {
            san_log("encounter %d: no portrait for the player\n", s.index);
        }
    }
    init_portrait(&s.portrait[0], one, 3);
    slot = s.index >= 0 && s.index < 80 ? other[s.index] : 0;
    two = scene_graphic(slot);
    if (s.index == ENCOUNTER_59) {
        if (game_flag_get(FLAG_353)) two = scene_graphic(16);
        else if (game_flag_get(FLAG_354)) two = scene_graphic(23);
        else if (game_flag_get(FLAG_355)) two = scene_graphic(24);
    }
    if (missing(scene_graphic(slot))) {
        if (chapter == 1) {
            two = scene_graphic(36);
        } else {
            san_log("encounter %d: no portrait\n", s.index);
        }
    }
    init_portrait(&s.portrait[1], two, 0);
}

/* sntrm.exe 0x413F00 Encounter_initDrawingStructs: the arrows at the
 * box's top and bottom, right of the player's portrait. */
static void init_arrows(void)
{
    int i;

    for (i = 0; i < 2; i++) {
        struct arrow *a = &s.arrows[i];
        struct graphic_frame f;

        a->id = rd_u32(g_world.file.world + WS_ENCOUNTER_ARROWS + 4 * (u32)i);
        a->frame = 0;
        a->status = 0;
        a->table = -1;
        a->height = a->width = 0;
        if (graphic_frame(a->id, 0, &f)) {
            a->height = f.height;
            a->width = f.width;
        }
        a->x = s.x + s.portrait[0].width + 10;
        a->y = i != 0 ? s.bg_height + s.y - a->height - 6 : s.y + 5;
    }
}

/* sntrm.exe 0x414370 Encounter_run with Encounter_handleEvent's
 * WM_ASYLUM_INIT (0x413AA0). */
void (*g_encounter_watch)(enum encounter_event event, int index, int keyword, const char *text);

int encounter_run(int index, int object1, int object2, int actor, int exit_disabled)
{
    u8 first[ITEM_SIZE];
    int status;

    if (s.items == NULL && !encounter_load()) {
        san_log("encounter %d: no SNTRM.DAT\n", index);
        return 0;
    }
    if (s.text_base == 0) {
        get_item(0, first);
        s.text_base = item_text_base(first);
    }
    if (index < 0) {
        return 0;
    }
    s.exit_disabled = exit_disabled;
    s.index = index;
    get_item(index, s.item);
    s.object1 = object1;
    s.object2 = object2;
    s.actor = actor;
    /* Scene_EXPLODED_stopSound (0x414C30) */
    if (actor != 0) {
        resource_id id = rd_u32(scene_actor(&g_world.file, actor) + ACTOR_SOUND);

        if (id != 0 && sound_is_playing(id)) {
            sound_stop(id);
        }
    } else {
        int o = world_object_index(object2);

        if (o > 0 && rd_u32(scene_object(&g_world.file, o) + OBJ_SOUND) != 0
            && sound_is_playing(rd_u32(scene_object(&g_world.file, o) + OBJ_SOUND))) {
            sound_stop(rd_u32(scene_object(&g_world.file, o) + OBJ_SOUND));
        }
    }
    encounter_set_variable(1, 0);
    encounter_set_variable(2, s.item[0x6C]);
    status = rd_s32(scene_actor(&g_world.file, g_world.player) + ACTOR_STATUS);
    if (status == ACTOR_STATUS_DISABLED) {
        s.was_disabled = 1;
    } else {
        s.was_disabled = 0;
        actor_update_status(g_world.player, ACTOR_STATUS_DISABLED);
    }
    s.player_back = 0;
    san_log("encounter %d (objects %d, %d, actor %d)\n", index, object1, object2, actor);
    if (g_encounter_watch != NULL) {
        g_encounter_watch(ENCOUNTER_EVENT_START, index, actor, NULL);
    }

    /* WM_ASYLUM_INIT */
    sound_set_music_volume(g_sound_music_volume - 500);
    if (g_world.matte == 0) {
        g_world.encounter = 1;
        s.quit = s.button_down = s.player_line = s.play_line = s.closing = 0;
        s.text_started = 0;
        s.text_pages = 1;
        s.rect = -1;
        s.chosen = 0;
        s.object_wait = 0;
        s.top = 0;
        s.last_shown = -1;
        s.line_player = s.line_other = NULL;
        s.focus = 0;
        init_data();
        text_load_font(rd_u32(g_world.file.world + WS_FONT1));
        init_background();
        init_portraits();
        init_arrows();
    }
    s.ready = 0;
    {
        resource_id c = rd_u32(g_world.file.world + WS_CURSORS + 4 * 10);

        cursor_set(c, 0, graphic_frame_count(c), -1, CURSOR_ANIM_BOUNCE);
    }
    if (g_world.matte == 0) {
        init_script(item_script(s.item));
    }
    return 1;
}

/* sntrm.exe 0x412940 Encounter_exit: the script runs once more with
 * variable 1 at 32767, the encounter counts one more time, and the
 * scene takes over. */
static void exit_encounter(void)
{
    encounter_set_variable(1, 32767);
    init_script(item_script(s.item));
    s.exiting = 1;
    run_script();
    setup_entities(4);
    s.item[0x6C]++;
    set_item(s.item, s.index);
    g_world.encounter = 0;
    if (s.was_disabled) {
        s.was_disabled = 0;
    } else {
        s.player_back = 1;
    }
    if (s.exit_disabled) {
        actor_update_status(g_world.player, ACTOR_STATUS_DISABLED);
    }
    s.exit_disabled = 0;
    sound_set_music_volume(g_sound_music_volume);
    s.op_count = 0;
    san_log("encounter %d over\n", s.index);
    if (g_encounter_watch != NULL) {
        g_encounter_watch(ENCOUNTER_EVENT_END, s.index, 0, NULL);
    }
}

void encounter_scene_frame(void)
{
    if (s.player_back) {
        s.player_back = 0;
        actor_update_status(g_world.player, ACTOR_STATUS_ENABLED);
    }
}

/* ------------------------------------------------------------------ */
/* The keyword list                                                    */

static int keyword_ok(int k)
{
    return k >= 0 && (keyword(s.item, k) & KEYWORD_NUMBER) && (keyword(s.item, k) & KEYWORD_SHOWN);
}

static u32 keyword_text(int k)
{
    return text_keyword(keyword(s.item, k) & KEYWORD_NUMBER);
}

/* Slot n of the list (3 columns, 8 rows): its top left corner. */
static void slot_place(int n, int *x, int *y)
{
    *x = s.arrows[0].width + 145 * (n % 3) + s.x + s.portrait[0].width + 15;
    *y = s.y + 16 * (n / 3);
}

/* sntrm.exe 0x413900 Encounter_getKeywordIndex: the keyword under the
 * pointer, or (without a pointer) in focus; -1 for none. */
static int keyword_at(void)
{
    int n = 0, i;

    for (i = s.top; i < KEYWORDS && n / 3 < 8; i++) {
        int k = s.keywords[i];

        if (!keyword_ok(k)) {
            continue;
        }
        if (s.pointer_x < 0) {
            if (n == s.focus) {
                return k;
            }
        } else {
            int x, y;

            slot_place(n, &x, &y);
            y += 5;
            if (s.pointer_x >= x && s.pointer_x <= x + text_width(text_get(keyword_text(k)))
                && s.pointer_y >= y && s.pointer_y <= y + 16) {
                return k;
            }
        }
        n++;
    }
    return -1;
}

static int shown_count(void)
{
    int n = 0, i;

    for (i = s.top; i < KEYWORDS && n / 3 < 8; i++) {
        n += keyword_ok(s.keywords[i]);
    }
    return n;
}

/* sntrm.exe 0x4123B0 Encounter_drawDialog */
static void draw_dialog(void)
{
    int n = 0, i, hover = keyword_at();

    for (i = s.top; i < KEYWORDS && n / 3 < 8; i++) {
        int k = s.keywords[i], x, y;
        struct op *o;

        if (!keyword_ok(k)) {
            continue;
        }
        slot_place(n, &x, &y);
        o = op_add(OP_KEYWORD);
        o->font = rd_u32(g_world.file.world + ((keyword(s.item, k) & KEYWORD_CHOSEN) ? WS_FONT2 : WS_FONT1));
        o->id = keyword_text(k);
        o->x = x;
        o->y = y;
        o->table = hover == k;
        n++;
        s.last_shown = i;
    }
}

/* sntrm.exe 0x412130 Encounter_checkKeywords: more below the list. */
static int more_below(void)
{
    int i;

    if (s.last_shown == -1) {
        return 0;
    }
    for (i = s.last_shown + 1; i < KEYWORDS; i++) {
        if (keyword_ok(s.keywords[i])) {
            return 1;
        }
    }
    return 0;
}

/* sntrm.exe 0x4120E0 Encounter_checkKeywords2: more above it. */
static int more_above(void)
{
    int i;

    for (i = 0; i < s.top && i < KEYWORDS; i++) {
        if (keyword_ok(s.keywords[i])) {
            return 1;
        }
    }
    return 0;
}

/* sntrm.exe 0x411F40 Encounter_updateFromRect: scroll by a row. */
static void scroll(int down)
{
    int i, n = 0;

    if (!down) {
        for (i = s.top - 1; i > -1 && n < 3; i--) {
            if (keyword_ok(s.keywords[i])) {
                s.top = i;
                n++;
            }
        }
        return;
    }
    if (!more_below()) {
        return;
    }
    for (i = s.top + 1; i < KEYWORDS && n < 3; i++) {
        if (keyword_ok(s.keywords[i])) {
            s.top = i;
            n++;
        }
    }
}

/* sntrm.exe 0x412040 Encounter_updateDrawingStatus: the arrows fade in
 * when there is more to see that way, and out when not. */
static void update_arrows(void)
{
    if (more_above()) {
        if (s.rect != 0 && s.arrows[0].table == -1) {
            s.arrows[0].status = 1;
            s.arrows[0].table = 0;
        }
    } else if (s.arrows[0].table == 3) {
        s.arrows[0].status = 2;
        s.arrows[0].table = 2;
    }
    if (more_below()) {
        if (s.rect != 1 && s.arrows[1].table == -1) {
            s.arrows[1].status = 1;
            s.arrows[1].table = 0;
        }
    } else if (s.arrows[1].table == 3) {
        s.arrows[1].status = 2;
        s.arrows[1].table = 2;
    }
}

/* sntrm.exe 0x412180 Encounter_drawStructs, for one arrow. */
static void draw_arrow(struct arrow *a, int more)
{
    int t = a->table;

    if (!more && a->table <= -1) {
        return;
    }
    if (s.quit && a->status != 2 && a->table > -1) {
        t = a->table - 1;
        a->status = 2;
        a->table--;
    }
    switch (t) {
    case -1:
        op_draw(a->id, a->frame, a->x, a->y, 0);
        a->status = 0;
        break;
    case 0:
    case 1:
    case 2:
        op_draw(a->id, a->frame, a->x, a->y, t);
        if (a->status == 1) {
            a->table++;
        } else if (a->status == 2) {
            a->table--;
        }
        break;
    case 3:
        op_draw(a->id, a->frame, a->x, a->y, -1);
        a->status = 0;
        break;
    default:
        break;
    }
}

static void draw_arrows(void)
{
    draw_arrow(&s.arrows[0], more_above());
    draw_arrow(&s.arrows[1], more_below());
}

/* sntrm.exe 0x413A40 Encounter_findRect: the arrow under the pointer. */
static int arrow_at(void)
{
    int i;

    for (i = 0; i < 2 && s.pointer_x >= 0; i++) {
        const struct arrow *a = &s.arrows[i];

        if (s.pointer_x >= a->x && s.pointer_x < a->x + a->width && s.pointer_y >= a->y
            && s.pointer_y < a->y + a->height) {
            return i;
        }
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* The box and the portraits                                           */

/* Not in the original: the portraits stand on black, which the box,
 * see through over the scene, shows as a black rectangle. The black
 * that reaches a frame's edge (colours of r + g + b below
 * PORTRAIT_BLACK) is left out; black inside the face stays. Frames are
 * kept once made, a few at a time. */
#define PORTRAIT_BLACK 28
#define PORTRAIT_CACHE 16

static const u8 *portrait_pixels(resource_id id, int frame, struct graphic_frame *f)
{
    static struct {
        resource_id id;
        int frame;
        u8 *pixels;
    } cache[PORTRAIT_CACHE];
    static int next;
    int i, n, w, h, top = 0;
    int *stack;
    u8 *out;

    if (!graphic_frame(id, frame, f)) {
        return NULL;
    }
    for (i = 0; i < PORTRAIT_CACHE; i++) {
        if (cache[i].pixels != NULL && cache[i].id == id && cache[i].frame == frame) {
            return cache[i].pixels;
        }
    }
    w = f->width;
    h = f->height;
    n = w * h;
    out = (u8 *)malloc((size_t)n);
    stack = (int *)malloc(sizeof(int) * (size_t)n);
    if (out == NULL || stack == NULL) {
        free(out);
        free(stack);
        return f->pixels;
    }
    memcpy(out, f->pixels, (size_t)n);
#define DARK(k) (out[k] == 0 || g_screen.palette[3 * out[k]] + g_screen.palette[3 * out[k] + 1] \
                                      + g_screen.palette[3 * out[k] + 2] < PORTRAIT_BLACK)
    /* From every edge pixel, over the dark ones (4-connected). */
    for (i = 0; i < n; i++) {
        int x = i % w, y = i / w;

        if ((x == 0 || y == 0 || x == w - 1 || y == h - 1) && DARK(i)) {
            out[i] = 0;
            stack[top++] = i;
        }
    }
    while (top > 0) {
        int k = stack[--top], x = k % w, y = k / w, d;
        static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };

        for (d = 0; d < 4; d++) {
            int nx = x + dx[d], ny = y + dy[d], m = ny * w + nx;

            if (nx >= 0 && ny >= 0 && nx < w && ny < h && out[m] != 0 && DARK(m)) {
                out[m] = 0;
                stack[top++] = m;
            }
        }
    }
#undef DARK
    free(stack);
    free(cache[next].pixels);
    cache[next].id = id;
    cache[next].frame = frame;
    cache[next].pixels = out;
    next = (next + 1) % PORTRAIT_CACHE;
    return out;
}

/* sntrm.exe 0x412830 Encounter_drawBackground: the box opens frame by
 * frame, see through over the scene's background, and closes the same
 * way at the end. Returns 1 once it is open. */
static int draw_background(void)
{
    struct op *o = op_add(OP_CROSSFADE);

    o->id = s.bg_id;
    o->frame = s.bg_frame;
    o->x = s.x;
    o->y = s.y;
    o->table = 1;
    if (game_flag_get(FLAG_IN_CAVE)) {
        o->under = rd_u32(world_object_by_id(OBJ_CAVE) + OBJ_RESOURCE);
        o->under_x = o->under_y = 0;
    } else {
        o->under = rd_u32(g_world.file.world + WS_BACKGROUND);
        o->under_x = world_camera_x();
        o->under_y = world_camera_y();
        o->w = 1;   /* under_x / under_y are the camera: see encounter_draw */
    }
    if (s.closing) {
        if (--s.bg_frame < 0) {
            s.bg_frame = 0;
            exit_encounter();
            return 0;
        }
        return 0;
    }
    if (s.bg_frame < s.bg_count - 1) {
        s.bg_frame++;
        return 0;
    }
    return 1;
}

static int step_portrait(struct portrait *p, int x, int y)
{
    int busy = 0;
    struct op *o = op_add(OP_PORTRAIT);

    o->id = p->id;
    o->frame = p->frame;
    o->x = x;
    o->y = y;
    o->table = p->table == 3 ? -1 : p->table;
    if (p->table != p->table_max) {
        p->table += p->table <= p->table_max ? 1 : -1;
        busy = 1;
    }
    if (p->anim != 0 && p->frame_count > 0) {
        p->frame = (p->anim == 1 ? p->frame + 1 : p->frame + p->frame_count - 1) % p->frame_count;
    }
    return busy;
}

/* sntrm.exe 0x412650 Encounter_drawPortraits: the one who speaks fades
 * in, the other out. Returns 1 when neither changes. */
static int draw_portraits(void)
{
    struct graphic_frame f;
    int busy, w = 0;

    if (s.quit) {
        s.portrait[0].table_max = 0;
        s.portrait[1].table_max = 0;
    }
    busy = step_portrait(&s.portrait[0], s.x + 5, s.y + 5);
    if (graphic_frame(s.portrait[1].id, s.portrait[1].frame, &f)) {
        w = f.width;
    }
    busy |= step_portrait(&s.portrait[1], s.x - w + s.bg_width - 6, s.y + 5);
    if (s.quit && s.portrait[0].table == s.portrait[0].table_max
        && s.portrait[1].table == s.portrait[1].table_max) {
        s.closing = 1;
    }
    return !busy;
}

/* sntrm.exe 0x412500 Encounter_drawText: the line, centred between the
 * portraits, a page of 8 lines at a time, the pages spread over the
 * sound's length (11025 bytes a second). */
static void draw_text(const char *text, resource_id font, int y)
{
    int width = s.bg_width - s.portrait[0].width - s.portrait[1].width - 20;
    int x = s.x + s.portrait[0].width + 10;
    u32 size = 0;
    struct op *o;

    if (text == NULL) {
        return;
    }
    text_load_font(font);
    if (s.line_sound != 0) {
        resource_try_get(s.line_sound, &size);
    }
    if (s.text_started) {
        if (s.text_pages != 1 && s.text_tick < g_world.tick) {
            s.text_tick = (u32)(1000u * size / 11025u / (u32)s.text_pages) + g_world.tick;
            if (s.text_first + 8 < s.text_lines) {
                s.text_first += 8;
            }
        }
    } else {
        s.text_started = 1;
        s.text_lines = text_draw_wrapped(0, 1000, TEXT_ALIGN_NONE, x, y, 16, width, text);
        s.text_pages = s.text_lines / 8 + 1;
        s.text_first = 0;
        s.text_tick = (u32)(1000u * size / 11025u / (u32)s.text_pages) + g_world.tick;
    }
    o = op_add(OP_LINE);
    o->font = font;
    o->text = text;
    o->first = s.text_first;
    o->x = x;
    o->y = y;
    o->width = width;
}

/* sntrm.exe 0x411D90 Encounter_updateScreen, after the scene's frame. */
static void update_screen(void)
{
    s.op_count = 0;
    text_load_font(rd_u32(g_world.file.world + WS_FONT1));
    if (!draw_background()) {
        s.ready = 0;
        return;
    }
    if (!draw_portraits()) {
        s.ready = 0;
        if (s.quit) {
            draw_arrows();
        }
        return;
    }
    if (s.ready) {
        if (s.line_other == NULL && s.line_player == NULL) {
            draw_dialog();
            update_arrows();
            draw_arrows();
            if (s.rect != -1 && arrow_at() == s.rect) {
                scroll(s.rect);
            }
            return;
        }
        if (g_encounter_subtitles) {
            draw_text(s.line_other, rd_u32(g_world.file.world + WS_FONT3), s.y);
            draw_text(s.line_player, rd_u32(g_world.file.world + WS_FONT1), s.y);
        }
        if (s.play_line) {
            s.play_line = 0;
            sound_play(s.line_sound, 0, g_sound_voice_volume, 0);
        }
        return;
    }
    if (s.object3 != 0 || s.matte_wait) {
        return;
    }
    if (!s.object_wait) {
        s.object_wait = 1;
    }
    s.ready = 1;
}

/* sntrm.exe 0x413650 Encounter_event_update */
void encounter_frame(void)
{
    int line_over = 0;

    if (!g_world.encounter) {
        return;
    }
    if (s.object3 != 0) {
        const u8 *o = world_object_by_id(s.object3);

        s.ready = 0;
        if (o != NULL && rd_s32(o + OBJ_FRAME) == rd_s32(o + OBJ_FRAME_COUNT) - 1) {
            switch (encounter_variable(3)) {
            case 13:
                if (s.actor != 0) script_actor_show(s.actor);
                else setup_entities(4);
                break;
            case 14:
                script_actor_show(g_world.player);
                break;
            case 15:
                if (s.actor != 0) script_actor_show(s.actor);
                else setup_entities(4);
                script_actor_show(g_world.player);
                break;
            default:
                break;
            }
            world_object_disable(s.object3);
            s.object3 = 0;
            s.object_wait = 0;
            cursor_show();
        }
    }
    if (s.matte_wait) {
        if (g_world.matte != 0) {
            s.ready = 0;
        } else {
            cursor_show();
            s.matte_wait = 0;
            s.object_wait = 0;
        }
    }
    if (s.ready) {
        if (s.object_wait == 1) {
            s.object_wait = 2;
            run_script();
        }
        if ((s.line_sound != 0 && !sound_is_playing(s.line_sound) && !s.play_line)
            || (s.line_tick != 0 && g_world.tick >= s.line_tick)) {
            line_over = 1;
        }
        if (g_world.matte == 0 && line_over && s.script_running && !next_line()) {
            run_script();
        }
    }
    if (g_world.encounter) {
        update_screen();
    }
}

/* ------------------------------------------------------------------ */
/* Input                                                               */

/* sntrm.exe 0x414120 Encounter_choose */
static void choose(int k)
{
    int number;

    if (s.script_running || k == -1) {
        return;
    }
    number = keyword(s.item, k) & KEYWORD_NUMBER;
    if (number == 0 || !(keyword(s.item, k) & KEYWORD_SHOWN)) {
        return;
    }
    s.chosen = number;
    encounter_set_variable(1, number);
    if (g_encounter_watch != NULL) {
        g_encounter_watch(ENCOUNTER_EVENT_KEYWORD, s.index, number, text_get(keyword_text(k)));
    }
    /* "Goodbye" never counts as chosen. The original compares the English
     * word; its number holds in every language. */
    if (number != KEYWORD_GOODBYE && s.index != 79) {
        set_keyword(s.item, k, keyword(s.item, k) | KEYWORD_CHOSEN);
    }
    init_script(item_script(s.item));
    run_script();
}

/* Not in the original: not either in the one frame between a script's
 * command for an animation or a movie, which hides the cursor, and the
 * update that sees it. Left just then, the talk never showed the cursor
 * again, and the game was locked. */
static int idle(void)
{
    return s.ready && s.line_other == NULL && s.line_player == NULL && s.object3 == 0 && !s.matte_wait;
}

/* sntrm.exe 0x414270 / 0x414200 Encounter_updateDrawingStatus1 and 2:
 * an arrow pressed fades and scrolls; let go, it comes back. */
static void arrow_press(int i)
{
    if (i == 0 ? more_above() : more_below()) {
        s.arrows[i].status = 2;
        s.arrows[i].table--;
        scroll(i);
    }
}

static void arrow_release(int i)
{
    if (i == 0 ? more_above() : more_below()) {
        s.arrows[i].status = 1;
        s.arrows[i].table++;
    }
}

/* Not in the original: for the walkthrough's autoplay, which asks one
 * keyword as a player picks it. Puts the pad's focus on keyword `number`
 * (its number, as the scripts name it), scrolling the list to it. 1: in
 * focus (Confirm asks it); 0: not shown; -1: not now (a line, the box
 * opening or closing, the script due, or it scrolled). */
int encounter_focus_keyword(int number)
{
    int i, n = 0, at = -1;

    if (!g_world.encounter) {
        return 0;
    }
    /* The script's first run, or its next after an animation, is due
     * (object_wait 1) until object_wait is 2. */
    if (s.script_running || s.quit || s.object_wait != 2 || !idle()) {
        return -1;
    }
    for (i = 0; i < KEYWORDS && at < 0; i++) {
        if (keyword_ok(s.keywords[i]) && (keyword(s.item, s.keywords[i]) & KEYWORD_NUMBER) == number) {
            at = i;
        }
    }
    if (at < 0) {
        return 0;
    }
    if (at < s.top) {
        scroll(0);
        return -1;
    }
    for (i = s.top; i < at; i++) {
        n += keyword_ok(s.keywords[i]);
    }
    if (n / 3 >= 8) {
        scroll(1);
        return -1;
    }
    s.focus = n;
    return 1;
}

/* Without a pointer: the directions move the focus over the keywords
 * shown, scrolling at the list's ends; A chooses (or cuts a line short),
 * B leaves as the right button does. */
static void pad_input(void)
{
    int n = shown_count(), dx = 0, dy = 0;

    if (input_pressed(INPUT_LEFT)) dx = -1;
    if (input_pressed(INPUT_RIGHT)) dx = 1;
    if (input_pressed(INPUT_UP)) dy = -1;
    if (input_pressed(INPUT_DOWN)) dy = 1;
    if (idle() && n > 0 && (dx != 0 || dy != 0)) {
        int f = s.focus + dx + 3 * dy;

        if (f < 0 && more_above()) {
            scroll(0);
            f += 3;
        } else if (f >= n && dy > 0 && more_below()) {
            scroll(1);
            f -= 3;
        }
        s.focus = SAN_CLAMP(f, 0, SAN_MAX(shown_count() - 1, 0));
    }
    if (s.focus >= n && n > 0) {
        s.focus = n - 1;
    }
    if (input_pressed(INPUT_CONFIRM)) {
        if (!speaking()) {
            choose(keyword_at());
        }
    } else if (input_pressed(INPUT_CANCEL)) {
        if (!speaking() && idle()) {
            s.quit = 1;
        }
    }
}

int encounter_script_due(void)
{
    return g_world.encounter && s.object_wait != 2;
}

/* Not in the original: for the walkthrough's autoplay, which asks about
 * everything as a thorough player does. Puts the pad's focus on the
 * first keyword shown that was never chosen (but "Goodbye"), scrolling
 * down to it. 1: in focus (Confirm asks it); 0: none left; -1: not now
 * (the box opens, or it scrolled); -2: a line is under way. */
int encounter_focus_unasked(void)
{
    int n = 0, i;

    if (!g_world.encounter) {
        return 0;
    }
    if (s.script_running) {
        return -2;
    }
    if (!idle()) {
        return -1;
    }
    for (i = s.top; i < KEYWORDS && n / 3 < 8; i++) {
        int k = s.keywords[i];

        if (!keyword_ok(k)) {
            continue;
        }
        if (!(keyword(s.item, k) & KEYWORD_CHOSEN) && (keyword(s.item, k) & KEYWORD_NUMBER) != KEYWORD_GOODBYE) {
            s.focus = n;
            return 1;
        }
        n++;
    }
    if (more_below()) {
        scroll(1);
        return -1;
    }
    return 0;
}

void encounter_input(int pointer_x, int pointer_y)
{
    if (!g_world.encounter) {
        return;
    }
    s.pointer_x = pointer_x;
    s.pointer_y = pointer_y;
    if (pointer_x < 0) {
        pad_input();
        return;
    }
    /* sntrm.exe 0x414030 Encounter_event_mouse and 0x414310
     * Encounter_event_key (Escape) */
    if (input_pressed(INPUT_POINTER_PRIMARY) && !s.button_down) {
        s.button_down = 1;
        s.rect = arrow_at();
        if (s.rect != -1) {
            arrow_press(s.rect);
        }
    }
    if (input_released(INPUT_POINTER_PRIMARY)) {
        if (s.rect == -1) {
            if (!speaking()) {
                choose(keyword_at());
            }
        } else {
            arrow_release(s.rect);
            s.rect = -1;
        }
        s.button_down = 0;
    }
    if (input_released(INPUT_POINTER_SECONDARY) || input_pressed(INPUT_CANCEL)) {
        if (!speaking() && idle()) {
            s.quit = 1;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */

static u8 bright(void)
{
    int i, best = 0, best_v = -1;

    for (i = 1; i < 256; i++) {
        int v = g_screen.palette[3 * i] + g_screen.palette[3 * i + 1] + g_screen.palette[3 * i + 2];

        if (v > best_v) {
            best_v = v;
            best = i;
        }
    }
    return (u8)best;
}

void encounter_draw(void)
{
    int i, ox = g_screen.origin_x;

    if (!g_world.encounter) {
        return;
    }
    for (i = 0; i < s.op_count; i++) {
        const struct op *o = &s.ops[i];

        switch (o->kind) {
        case OP_DRAW:
            screen_draw(o->id, o->frame, ox + o->x, o->y, 0);
            break;
        case OP_TRANS:
            screen_draw_trans(o->id, o->frame, ox + o->x, o->y, 0, o->table);
            break;
        case OP_PORTRAIT: {
            struct graphic_frame f;
            const u8 *px = portrait_pixels(o->id, o->frame, &f);

            if (px != NULL) {
                screen_draw_pixels_of(o->id, o->frame, &f, px, ox + o->x, o->y, o->table);
            }
            break;
        }
        case OP_CROSSFADE:
            if (!hd_enabled()) {
                /* Not in the original's default: without HD the box is
                 * drawn opaque, black, as the original does at the
                 * lowest performance settings (cfgPerformance <= 1). */
                screen_draw(o->id, o->frame, ox + o->x, o->y, 0);
                break;
            }
            /* The scene's background under the box: the camera's pixel
             * at the view's top left, less the view's own offset. */
            screen_draw_crossfade(o->id, o->frame, ox + o->x, o->y, o->under,
                                  o->w ? o->under_x - g_world.view_x : o->under_x - ox,
                                  o->w ? o->under_y - g_world.view_y : o->under_y, 0, o->table);
            break;
        case OP_FILL:
            screen_fill_rect(ox + o->x, o->y, o->w, o->h, 0);
            break;
        case OP_KEYWORD:
            text_load_font(o->font);
            if (o->table) {
                int w = text_width(text_get(o->id));

                screen_fill_rect(ox + o->x - 1, o->y + 5, w + 2, 18, 0);
                if (s.pointer_x < 0) {
                    /* Not in the original: without a pointer, the
                     * focus is also underlined. */
                    screen_fill_rect(ox + o->x - 1, o->y + 22, w + 2, 2, bright());
                }
            }
            text_set_position(ox + o->x, o->y);
            text_draw_resource(o->id);
            break;
        case OP_LINE:
            text_load_font(o->font);
            text_draw_wrapped(o->first, 7, TEXT_ALIGN_CENTER, ox + o->x, o->y, 16, o->width, o->text);
            break;
        }
    }
}
