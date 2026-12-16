/*
 * cursor.c - the animated mouse cursor (see cursor.h).
 */

#include "cursor.h"
#include "graphic.h"
#include "platform.h"
#include "screen.h"

#define CURSOR_FRAME_MS 100     /* cursorUpdateTicks */

static struct {
    resource_id id;         /* g_cursorResourceId */
    int first, last;        /* g_cursor_value_0, g_cursor_lastFrameIndex */
    int frame;              /* g_cursor_currentFrame */
    int step;               /* g_cursor_frameStep */
    int counter;            /* g_cursor_counter */
    enum cursor_anim anim;  /* g_cursor_animation */
    u32 next_tick;          /* g_cursor_nextTick */
    int hotspot_x, hotspot_y;
    int display;            /* g_cursorDisplay_count */
    int finished;
} s_cursor;

/* sntrm.exe 0x435400 Cursor_set. The original reads the frame count
 * through an uninitialised register (Resource_getData(always0) in the
 * export); it meant the cursor graphic. */
void cursor_set(resource_id id, int first, int last, int counter, enum cursor_anim anim)
{
    int count;

    s_cursor.next_tick = platform_ticks() + CURSOR_FRAME_MS;
    s_cursor.id = id;
    s_cursor.first = first;
    s_cursor.last = last;
    s_cursor.anim = anim;
    s_cursor.step = 1;
    s_cursor.counter = counter;
    s_cursor.finished = 0;
    if (first == last) {
        s_cursor.anim = CURSOR_ANIM_NONE;
    }
    if (s_cursor.anim == CURSOR_ANIM_NONE) {
        s_cursor.last = first;
    }
    count = id != 0 ? graphic_frame_count(id) : 1;
    s_cursor.first = SAN_MAX(SAN_MIN(s_cursor.first, count - 1), 0);
    s_cursor.last = SAN_MAX(SAN_MIN(s_cursor.last, count - 1), 0);
    s_cursor.frame = s_cursor.first;
    graphic_hotspot(id, s_cursor.frame, &s_cursor.hotspot_x, &s_cursor.hotspot_y);
}

/* sntrm.exe 0x435590 Cursor_show */
void cursor_show(void)
{
    if (s_cursor.display <= 0) {
        s_cursor.display++;
    }
}

/* sntrm.exe 0x435530 Cursor_hide */
void cursor_hide(void)
{
    s_cursor.display--;
}

/* sntrm.exe 0x435610 Cursor_isHidden */
int cursor_hidden(void)
{
    return s_cursor.display != 1;
}

/* sntrm.exe 0x435180 Cursor_updateFrame */
void cursor_update(void)
{
    u32 now = platform_ticks();
    int stop = 0;

    if (s_cursor.display <= 0 || s_cursor.anim == CURSOR_ANIM_NONE
        || (s32)(now - s_cursor.next_tick) < 0) {
        return;
    }
    if (s_cursor.anim == CURSOR_ANIM_LOOP) {
        if (s_cursor.frame == s_cursor.last) {
            s_cursor.frame = s_cursor.first;
        } else {
            s_cursor.frame += s_cursor.step;
        }
    } else if (s_cursor.anim == CURSOR_ANIM_BOUNCE) {
        s_cursor.frame += s_cursor.step;
        if (s_cursor.frame == s_cursor.first || s_cursor.frame == s_cursor.last) {
            s_cursor.step = -s_cursor.step;
        }
    }
    if (s_cursor.frame == s_cursor.first && s_cursor.counter != -1) {
        if (--s_cursor.counter == 0) {
            s_cursor.anim = CURSOR_ANIM_NONE;
            stop = 1;
        }
    }
    s_cursor.next_tick = now + CURSOR_FRAME_MS;
    graphic_hotspot(s_cursor.id, s_cursor.frame, &s_cursor.hotspot_x, &s_cursor.hotspot_y);
    if (stop) {
        s_cursor.finished = 1;
    }
}

/* sntrm.exe 0x435350 Cursor_draw_anim, which draws through Cursor_blit
 * (0x434030) clipped to the whole screen, not to the clip rectangle. */
void cursor_draw(int x, int y)
{
    struct screen_clip saved = g_screen.clip;

    if (s_cursor.display <= 0 || s_cursor.id == 0) {
        return;
    }
    cursor_update();
    if (s_cursor.frame < s_cursor.first) {
        s_cursor.frame = s_cursor.first;
    } else if (s_cursor.frame > s_cursor.last) {
        s_cursor.frame = s_cursor.last;
    }
    screen_reset_clip();
    screen_draw(s_cursor.id, s_cursor.frame, x - s_cursor.hotspot_x, y - s_cursor.hotspot_y, 0);
    g_screen.clip = saved;
}

int cursor_take_finished(void)
{
    int finished = s_cursor.finished;

    s_cursor.finished = 0;
    return finished;
}

/* sntrm.exe 0x435060 Cursor_getCursorGfxInfo */
void cursor_get_info(struct cursor_info *info)
{
    info->id = s_cursor.id;
    info->first = s_cursor.first;
    info->last = s_cursor.last;
    info->counter = s_cursor.counter;
    info->anim = s_cursor.anim;
}
