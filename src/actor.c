/*
 * actor.c - actors (see actor.h).
 */

#include "actor.h"
#include "graphic.h"
#include "world.h"

static u8 *actor(int index)
{
    return scene_actor(&g_world.file, index);
}

u32 actor_graphic(int index, int slot)
{
    int dir = rd_s32(actor(index) + ACTOR_DIRECTION);

    if (dir > 4) {
        dir = 8 - dir;
    }
    if (slot + dir < 0 || slot + dir >= 55) {
        return 0;
    }
    return rd_u32(actor(index) + ACTOR_GRAPHICS + 4 * (slot + dir));
}

/* Sets the actor's graphic to `slot` for its direction, its frame count
 * from the graphic, and its frame to 0 (LABEL_75 .. LABEL_76). The export
 * passes a garbage register to GraphicResource_getFrameCount; the
 * graphic just chosen is meant. */
static void set_animation(int index, int slot)
{
    u8 *a = actor(index);
    u32 id = actor_graphic(index, slot);

    wr_u32(a + ACTOR_RESOURCE, id);
    wr_s32(a + ACTOR_FRAME_COUNT, id != 0 ? graphic_frame_count(id) : 0);
    wr_s32(a + ACTOR_FRAME, 0);
}

/* sntrm.exe 0x4072A0 Actor_updateStatus. Statuses 2, 3, 5, 7, 9, 18 and
 * 19 are not written yet: they change the status only, and log. */
void actor_update_status(int index, enum actor_status status)
{
    u8 *a = actor(index);
    int old = rd_s32(a + ACTOR_STATUS);

    switch ((int)status) {
    case ACTOR_STATUS_ENABLED:
    case ACTOR_STATUS_6:
    case ACTOR_STATUS_14:
        set_animation(index, 5);
        break;
    case ACTOR_STATUS_15:
        set_animation(index, 10);
        break;
    case ACTOR_STATUS_16:
        set_animation(index, 15);
        break;
    case ACTOR_STATUS_8:
    case ACTOR_STATUS_10:
    case ACTOR_STATUS_17:
        set_animation(index, 20);
        break;
    case ACTOR_STATUS_WALKING:
    case ACTOR_STATUS_12:
        /* Only from a standing status; chapter 2's player has more rules
         * (not written yet). */
        if (old != 15 && old != 18 && old != 14 && old != 4 && old != 9) {
            return;
        }
        set_animation(index, 0);
        break;
    default:
        san_log("actor %d: status %d not written yet", index, (int)status);
        break;
    }
    wr_s32(a + ACTOR_STATUS, (s32)status);
}
