/*
 * input.c - game actions from every kind of input (see input.h).
 *
 * Each source keeps its own mask of held actions; an action is down while
 * any source holds it. Directions repeat while held, for menus and lists.
 * The default bindings are listed in docs/controls.md.
 */

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "input.h"
#include "screen.h"

#define BIT(a) (1u << (a))

#define STICK_DEADZONE 0.24f
#define STICK_DIRECTION 0.55f   /* a stick past this counts as a direction */
#define REPEAT_DELAY 380
#define REPEAT_RATE 110

#define DIRECTIONS (BIT(INPUT_UP) | BIT(INPUT_DOWN) | BIT(INPUT_LEFT) | BIT(INPUT_RIGHT))

struct input_state g_input;

static u8 s_key_down[KEY_COUNT];
static int s_modifiers;
static u32 s_mouse_mask;
/* Buttons, touches and keys that went down during this frame's events.
 * A trackpad tap (or a quick key tap) comes down and up between two
 * frames: without this the frame sees it up and the press is lost. */
static u32 s_tapped;
static u8 s_key_tapped[KEY_COUNT];
static u32 s_touch_mask;
static int s_touches;           /* fingers down */
static int s_touch_id = -1;     /* the finger that moves the pointer */
static u32 s_previous_down;
static u32 s_repeat_at[INPUT_ACTION_COUNT];
static u32 s_pad_buttons[PAD_MAX];
static float s_pad_magnitude[PAD_MAX];

/* ---- default bindings ------------------------------------------------- */

struct key_binding {
    int key;
    u32 actions;
};

static const struct key_binding s_default_keys[] = {
    { KEY_RETURN, BIT(INPUT_CONFIRM) },
    { KEY_SPACE, BIT(INPUT_CONFIRM) | BIT(INPUT_SKIP) },
    { 'e', BIT(INPUT_CONFIRM) },
    { KEY_ESCAPE, BIT(INPUT_CANCEL) | BIT(INPUT_MENU) | BIT(INPUT_SKIP) },
    { KEY_BACKSPACE, BIT(INPUT_CANCEL) | BIT(INPUT_ERASE) },
    { 'i', BIT(INPUT_INVENTORY) },
    { 'h', BIT(INPUT_SHOW_HOTSPOTS) },
    { 'q', BIT(INPUT_PREV_TARGET) },
    { 'r', BIT(INPUT_NEXT_TARGET) },
    { 't', BIT(INPUT_REMARK) },
    { KEY_UP, BIT(INPUT_UP) },
    { KEY_DOWN, BIT(INPUT_DOWN) },
    { KEY_LEFT, BIT(INPUT_LEFT) },
    { KEY_RIGHT, BIT(INPUT_RIGHT) },
    { KEY_F1, BIT(INPUT_DEBUG) },
    { KEY_F1 + 1, BIT(INPUT_TOGGLE_ASPECT) },      /* F2 */
    { KEY_F1 + 2, BIT(INPUT_WALKTHROUGH) },        /* F3 */
    { KEY_F1 + 4, BIT(INPUT_QUICK_SAVE) },         /* F5 */
    { KEY_F1 + 8, BIT(INPUT_QUICK_LOAD) },         /* F9 */
    { KEY_F1 + 10, BIT(INPUT_TOGGLE_FULLSCREEN) }, /* F11 */
    { KEY_F1 + 11, BIT(INPUT_SCREENSHOT) },        /* F12 */
    { KEY_PAGE_DOWN, BIT(INPUT_PAGE_NEXT) },
    { KEY_PAGE_UP, BIT(INPUT_PAGE_PREV) },
};

/* The bindings in use: the defaults, with the rebound keys. */
static struct key_binding s_key_bindings[SAN_ARRAY_SIZE(s_default_keys)];

/* The actions that can be given another key (the Keyboard Config
 * screen): each has one key of its own in the table. The rest (Return,
 * Space, Escape, Backspace, the F keys but F5, F9 and F12) stay fixed,
 * so that the menu can always be worked. */
static const struct {
    int action;
    const char *name;       /* config.ini's, and the menu's */
} s_rebindable[] = {
    { INPUT_UP, "Up" }, { INPUT_DOWN, "Down" }, { INPUT_LEFT, "Left" }, { INPUT_RIGHT, "Right" },
    { INPUT_INVENTORY, "Inventory" }, { INPUT_SHOW_HOTSPOTS, "Hotspots" },
    { INPUT_PREV_TARGET, "Previous Target" }, { INPUT_NEXT_TARGET, "Next Target" },
    { INPUT_REMARK, "Remark" }, { INPUT_QUICK_SAVE, "Quick Save" },
    { INPUT_QUICK_LOAD, "Quick Load" }, { INPUT_SCREENSHOT, "Screenshot" }
};

static int s_last_key;      /* the key that went down this frame */
static int s_keys_ready;    /* s_key_bindings set (the config may come first) */

static void keys_ready(void)
{
    if (!s_keys_ready) {
        input_reset_keys();
    }
}

int input_rebindable_count(void)
{
    return (int)SAN_ARRAY_SIZE(s_rebindable);
}

int input_rebindable_action(int i)
{
    return i >= 0 && i < input_rebindable_count() ? s_rebindable[i].action : -1;
}

const char *input_rebindable_name(int i)
{
    return i >= 0 && i < input_rebindable_count() ? s_rebindable[i].name : "";
}

/* The table entry that is `action`'s own key. */
static struct key_binding *own_key(int action)
{
    size_t i;

    keys_ready();
    for (i = 0; i < SAN_ARRAY_SIZE(s_key_bindings); i++) {
        if (s_key_bindings[i].actions == BIT(action)) {
            return &s_key_bindings[i];
        }
    }
    return NULL;
}

int input_key_of(int action)
{
    const struct key_binding *b = own_key(action);

    return b != NULL ? b->key : KEY_NONE;
}

static int rebindable(int action)
{
    int i;

    for (i = 0; i < input_rebindable_count(); i++) {
        if (s_rebindable[i].action == action) {
            return 1;
        }
    }
    return 0;
}

int input_set_key(int action, int key)
{
    struct key_binding *b = own_key(action);
    size_t i;

    if (b == NULL || !rebindable(action) || key <= KEY_NONE || key >= KEY_COUNT || key == KEY_SHIFT
        || key == KEY_CONTROL || key == KEY_ALT || key == KEY_COMMAND) {
        return 0;
    }
    for (i = 0; i < SAN_ARRAY_SIZE(s_key_bindings); i++) {
        struct key_binding *o = &s_key_bindings[i];

        if (o != b && o->key == key) {
            int a;

            /* Another action's own key: the two swap. A fixed key: no. */
            for (a = 0; a < INPUT_ACTION_COUNT && o->actions != BIT(a); a++) {
            }
            if (a == INPUT_ACTION_COUNT || !rebindable(a)) {
                return 0;
            }
            o->key = b->key;
        }
    }
    b->key = key;
    return 1;
}

void input_reset_keys(void)
{
    memcpy(s_key_bindings, s_default_keys, sizeof(s_key_bindings));
    s_keys_ready = 1;
}

int input_last_key(void)
{
    return s_last_key;
}

const char *input_key_name(int key)
{
    static const char *const special[] = {
        "Escape", "Return", "Tab", "Backspace", "Delete", "Up", "Down", "Left", "Right",
        "Home", "End", "Page Up", "Page Down", "Shift", "Control", "Alt", "Command"
    };
    static char name[8];

    if (key >= KEY_F1 && key <= KEY_F12) {
        snprintf(name, sizeof(name), "F%d", key - KEY_F1 + 1);
        return name;
    }
    if (key >= KEY_ESCAPE && key < KEY_ESCAPE + (int)SAN_ARRAY_SIZE(special)) {
        return special[key - KEY_ESCAPE];
    }
    if (key == KEY_SPACE) {
        return "Space";
    }
    /* Letters come as 'a' .. 'z' (platform.h): 'A' .. 'Z' are no keys. */
    if (key > ' ' && key < 127 && !(key >= 'A' && key <= 'Z')) {
        name[0] = (char)(key >= 'a' && key <= 'z' ? key - 'a' + 'A' : key);
        name[1] = 0;
        return name;
    }
    return "-";
}

int input_key_from_name(const char *name)
{
    char want[16];
    int key;

    /* input_key_name's buffer is reused: compare against a copy. */
    snprintf(want, sizeof(want), "%s", name);
    for (key = 1; key < KEY_COUNT; key++) {
        const char *n = input_key_name(key);
        size_t i;

        for (i = 0; n[i] != 0 && want[i] != 0 && tolower((unsigned char)n[i]) == tolower((unsigned char)want[i]);
             i++) {
        }
        if (n[i] == 0 && want[i] == 0 && strcmp(n, "-") != 0) {
            return key;
        }
    }
    return KEY_NONE;
}

const char *g_platform_confirm_name = "A";

static const u32 s_pad_bindings[PAD_BUTTON_COUNT] = {
    [PAD_A] = BIT(INPUT_CONFIRM) | BIT(INPUT_SKIP),
    [PAD_B] = BIT(INPUT_CANCEL) | BIT(INPUT_SKIP),
    [PAD_X] = BIT(INPUT_SHOW_HOTSPOTS) | BIT(INPUT_ERASE),
    [PAD_Y] = BIT(INPUT_INVENTORY),
    [PAD_L1] = BIT(INPUT_PREV_TARGET),
    [PAD_R1] = BIT(INPUT_NEXT_TARGET),
    [PAD_L2] = BIT(INPUT_SHOW_HOTSPOTS),
    [PAD_R2] = BIT(INPUT_RUN),
    [PAD_L3] = 0,
    [PAD_R3] = BIT(INPUT_REMARK),
    [PAD_START] = BIT(INPUT_MENU),
    [PAD_SELECT] = 0,   /* pad_select */
    [PAD_UP] = BIT(INPUT_UP),
    [PAD_DOWN] = BIT(INPUT_DOWN),
    [PAD_LEFT] = BIT(INPUT_LEFT),
    [PAD_RIGHT] = BIT(INPUT_RIGHT),
};

/* ---- sources ---------------------------------------------------------- */

void input_init(void)
{
    memset(&g_input, 0, sizeof(g_input));
    memset(s_key_down, 0, sizeof(s_key_down));
    s_modifiers = 0;
    s_mouse_mask = 0;
    s_touch_mask = 0;
    s_touches = 0;
    s_touch_id = -1;
    s_previous_down = 0;
    g_input.last_device = INPUT_DEVICE_MOUSE;
    keys_ready();   /* the rebound keys from config.ini stay */
}

/* The actions a key is bound to (the plain bindings). */
static u32 key_actions(int key)
{
    u32 mask = 0;
    size_t i;

    for (i = 0; i < SAN_ARRAY_SIZE(s_key_bindings); i++) {
        if (s_key_bindings[i].key == key) {
            mask |= s_key_bindings[i].actions;
        }
    }
    return mask;
}

static u32 keyboard_mask(void)
{
    u32 mask = 0;
    size_t i;

    for (i = 0; i < SAN_ARRAY_SIZE(s_key_bindings); i++) {
        if (s_key_down[s_key_bindings[i].key]) {
            mask |= s_key_bindings[i].actions;
        }
    }
    /* Shift held: run. */
    if (s_modifiers & PLATFORM_MOD_SHIFT) {
        mask |= BIT(INPUT_RUN);
    }
    /* Tab cycles the hotspots, Shift+Tab backwards. */
    if (s_key_down[KEY_TAB]) {
        mask |= (s_modifiers & PLATFORM_MOD_SHIFT) ? BIT(INPUT_PREV_TARGET) : BIT(INPUT_NEXT_TARGET);
    }
    /* Alt+Return and Command+F switch full screen, not confirm. */
    if (s_key_down[KEY_RETURN] && (s_modifiers & PLATFORM_MOD_ALT)) {
        mask &= ~BIT(INPUT_CONFIRM);
        mask |= BIT(INPUT_TOGGLE_FULLSCREEN);
    }
    if (s_key_down['f'] && (s_modifiers & PLATFORM_MOD_COMMAND)) {
        mask |= BIT(INPUT_TOGGLE_FULLSCREEN);
    }
    return mask;
}

/* The arrows walk the player; WASD moves the camera, as the right
 * stick does. */
static void keyboard_vector(float *x, float *y, float *look_x, float *look_y)
{
    *x = *y = *look_x = *look_y = 0.0f;
    /* The walking keys as bound (the arrows unless rebound). */
    if (s_key_down[input_key_of(INPUT_LEFT)]) *x -= 1.0f;
    if (s_key_down[input_key_of(INPUT_RIGHT)]) *x += 1.0f;
    if (s_key_down[input_key_of(INPUT_UP)]) *y -= 1.0f;
    if (s_key_down[input_key_of(INPUT_DOWN)]) *y += 1.0f;
    if (s_key_down['a']) *look_x -= 1.0f;
    if (s_key_down['d']) *look_x += 1.0f;
    if (s_key_down['w']) *look_y -= 1.0f;
    if (s_key_down['s']) *look_y += 1.0f;
}

static float stick(s16 value)
{
    float v = (float)value / 32767.0f;
    float m = v < 0.0f ? -v : v;

    if (m < STICK_DEADZONE) {
        return 0.0f;
    }
    /* Rescale so movement starts from zero at the dead zone's edge. */
    m = (m - STICK_DEADZONE) / (1.0f - STICK_DEADZONE);
    if (m > 1.0f) m = 1.0f;
    return v < 0.0f ? -m : m;
}

/* Select alone switches the view when it is let go; held with Start it
 * opens the debug menu instead (and Start does not open the menu), held
 * with Y the walkthrough checklist (and Y does not open the inventory). */
static u32 pad_select(int pad, u32 buttons, u32 mask)
{
    static int chord[PAD_MAX];
    int select = (buttons >> PAD_SELECT) & 1, was = (s_pad_buttons[pad] >> PAD_SELECT) & 1;

    if (select && !was) {
        chord[pad] = 0;
    }
    if (select && (buttons & (1u << PAD_START))) {
        chord[pad] = 1;
        mask |= BIT(INPUT_DEBUG);
    }
    if (select && (buttons & (1u << PAD_Y))) {
        chord[pad] = 1;
        mask |= BIT(INPUT_WALKTHROUGH);
        mask &= ~BIT(INPUT_INVENTORY);
    }
    if (chord[pad] && (buttons & (1u << PAD_START))) {
        mask &= ~BIT(INPUT_MENU);   /* until Start is let go */
    }
    if (!select && was && !chord[pad] && !(buttons & (1u << PAD_START))) {
        mask |= BIT(INPUT_TOGGLE_ASPECT);   /* down for this frame only */
    }
    if (!(buttons & (1u << PAD_START)) && !select) {
        chord[pad] = 0;
    }
    return mask;
}

static u32 pad_mask(float *move_x, float *move_y, float *look_x, float *look_y)
{
    u32 mask = 0;
    int i, b;

    g_input.pad_connected = 0;
    for (i = 0; i < PAD_MAX; i++) {
        struct pad_state pad;
        float lx, ly, rx, ry, magnitude;

        if (!platform_pad_state(i, &pad)) {
            s_pad_buttons[i] = 0;
            continue;
        }
        g_input.pad_connected = 1;
        for (b = 0; b < PAD_BUTTON_COUNT; b++) {
            if (pad.buttons & (1u << b)) {
                mask |= s_pad_bindings[b];
            }
        }
        lx = stick(pad.axes[PAD_AXIS_LX]);
        ly = stick(pad.axes[PAD_AXIS_LY]);
        rx = stick(pad.axes[PAD_AXIS_RX]);
        ry = stick(pad.axes[PAD_AXIS_RY]);
        mask = pad_select(i, pad.buttons, mask);
        if (pad.buttons & (1u << PAD_LEFT)) lx = -1.0f;
        if (pad.buttons & (1u << PAD_RIGHT)) lx = 1.0f;
        if (pad.buttons & (1u << PAD_UP)) ly = -1.0f;
        if (pad.buttons & (1u << PAD_DOWN)) ly = 1.0f;
        if (lx < -STICK_DIRECTION) mask |= BIT(INPUT_LEFT);
        if (lx > STICK_DIRECTION) mask |= BIT(INPUT_RIGHT);
        if (ly < -STICK_DIRECTION) mask |= BIT(INPUT_UP);
        if (ly > STICK_DIRECTION) mask |= BIT(INPUT_DOWN);

        /* Any pad in use makes the pad the current device. */
        magnitude = (lx < 0 ? -lx : lx) + (ly < 0 ? -ly : ly) + (rx < 0 ? -rx : rx)
                    + (ry < 0 ? -ry : ry);
        if ((pad.buttons & ~s_pad_buttons[i]) != 0 || (magnitude > 0.0f && s_pad_magnitude[i] == 0.0f)) {
            g_input.last_device = INPUT_DEVICE_PAD;
        }
        s_pad_buttons[i] = pad.buttons;
        s_pad_magnitude[i] = magnitude;

        *move_x += lx;
        *move_y += ly;
        *look_x += rx;
        *look_y += ry;
    }
    return mask;
}

/* Platform positions are in output pixels; the game wants view pixels.
 * In the 4:3 view the bars are outside. */
static void set_pointer(int x, int y)
{
    x -= g_screen.view_x;
    if (x != g_input.pointer_x || y != g_input.pointer_y) {
        g_input.pointer_moved = 1;
    }
    g_input.pointer_x = x;
    g_input.pointer_y = y;
    g_input.pointer_inside = x >= 0 && x < g_screen.width;
}

static u32 mouse_button_action(int button)
{
    switch (button) {
    case 1: return BIT(INPUT_POINTER_PRIMARY);
    case 2: return BIT(INPUT_POINTER_SECONDARY);
    case 3: return BIT(INPUT_SHOW_HOTSPOTS);
    default: return 0;
    }
}

static void handle_event(const struct platform_event *ev)
{
    switch (ev->kind) {
    case PLATFORM_EVENT_QUIT:
        g_input.pressed |= BIT(INPUT_QUIT);
        g_input.down |= BIT(INPUT_QUIT);
        break;
    case PLATFORM_EVENT_KEY_DOWN:
        if (ev->code > 0 && ev->code < KEY_COUNT) {
            s_key_down[ev->code] = 1;
            s_key_tapped[ev->code] = 1;
            s_last_key = ev->code;
        }
        s_modifiers = ev->modifiers;
        g_input.last_device = INPUT_DEVICE_KEYBOARD;
        break;
    case PLATFORM_EVENT_KEY_UP:
        if (ev->code > 0 && ev->code < KEY_COUNT) {
            s_key_down[ev->code] = 0;
        }
        s_modifiers = ev->modifiers;
        break;
    case PLATFORM_EVENT_TEXT:
        if (g_input.text_count < (int)SAN_ARRAY_SIZE(g_input.text)) {
            g_input.text[g_input.text_count++] = ev->code;
        }
        break;
    case PLATFORM_EVENT_MOUSE_MOVE:
        /* A small jiggle of the mouse does not take over from the pad. */
        if (ev->x - g_screen.view_x - g_input.pointer_x > 2
            || g_input.pointer_x - (ev->x - g_screen.view_x) > 2
            || ev->y - g_input.pointer_y > 2 || g_input.pointer_y - ev->y > 2) {
            g_input.last_device = INPUT_DEVICE_MOUSE;
        }
        set_pointer(ev->x, ev->y);
        break;
    case PLATFORM_EVENT_MOUSE_DOWN:
        set_pointer(ev->x, ev->y);
        s_mouse_mask |= mouse_button_action(ev->code);
        s_tapped |= mouse_button_action(ev->code);
        g_input.last_device = INPUT_DEVICE_MOUSE;
        break;
    case PLATFORM_EVENT_MOUSE_UP:
        set_pointer(ev->x, ev->y);
        s_mouse_mask &= ~mouse_button_action(ev->code);
        break;
    case PLATFORM_EVENT_MOUSE_WHEEL:
        g_input.wheel += ev->code;
        break;
    case PLATFORM_EVENT_TOUCH_DOWN:
        s_touches++;
        g_input.last_device = INPUT_DEVICE_TOUCH;
        if (s_touches == 1) {
            s_touch_id = ev->code;
            set_pointer(ev->x, ev->y);
            s_touch_mask = BIT(INPUT_POINTER_PRIMARY);
        } else {
            /* A second finger turns the touch into a secondary click. */
            s_touch_mask = BIT(INPUT_POINTER_SECONDARY);
        }
        s_tapped |= s_touch_mask;
        break;
    case PLATFORM_EVENT_TOUCH_MOVE:
        if (ev->code == s_touch_id) {
            set_pointer(ev->x, ev->y);
        }
        break;
    case PLATFORM_EVENT_TOUCH_UP:
        if (s_touches > 0) {
            s_touches--;
        }
        if (s_touches == 0) {
            s_touch_mask = 0;
            s_touch_id = -1;
        }
        break;
    case PLATFORM_EVENT_FOCUS_LOST:
        memset(s_key_down, 0, sizeof(s_key_down));
        s_modifiers = 0;
        s_mouse_mask = 0;
        s_touch_mask = 0;
        s_touches = 0;
        s_touch_id = -1;
        break;
    case PLATFORM_EVENT_BACK:
        s_tapped |= key_actions(KEY_ESCAPE);
        break;
    case PLATFORM_EVENT_VIEW:
        s_tapped |= BIT(INPUT_TOGGLE_ASPECT);
        break;
    default:
        break;
    }
}

void input_update(void)
{
    struct platform_event ev;
    float kx, ky, mx = 0.0f, my = 0.0f, lx = 0.0f, ly = 0.0f;
    u32 now = platform_ticks();
    u32 down, quit;
    int a;

    quit = g_input.down & BIT(INPUT_QUIT);
    g_input.pressed = 0;
    g_input.released = 0;
    g_input.pointer_moved = 0;
    g_input.wheel = 0;
    g_input.text_count = 0;

    s_tapped = 0;
    s_last_key = KEY_NONE;
    memset(s_key_tapped, 0, sizeof(s_key_tapped));
    while (platform_poll_event(&ev)) {
        handle_event(&ev);
    }
    /* Keys already up again (still down, keyboard_mask has them). Not
     * Return with Alt, which switches full screen. */
    for (a = 1; a < KEY_COUNT; a++) {
        if (s_key_tapped[a] && !s_key_down[a] && !(a == KEY_RETURN && (s_modifiers & PLATFORM_MOD_ALT))) {
            s_tapped |= key_actions(a);
        }
    }
    quit |= g_input.pressed & BIT(INPUT_QUIT);

    /* What went down this frame counts as down, even if it is up again:
     * pressed now, released on the next frame. */
    down = keyboard_mask() | s_mouse_mask | s_touch_mask | s_tapped | pad_mask(&mx, &my, &lx, &ly)
           | quit;

    {
        float klx, kly;

        keyboard_vector(&kx, &ky, &klx, &kly);
        mx += kx;
        my += ky;
        lx += klx;
        ly += kly;
    }
    g_input.move_x = SAN_CLAMP(mx, -1.0f, 1.0f);
    g_input.move_y = SAN_CLAMP(my, -1.0f, 1.0f);
    g_input.look_x = SAN_CLAMP(lx, -1.0f, 1.0f);
    g_input.look_y = SAN_CLAMP(ly, -1.0f, 1.0f);

    g_input.pressed |= down & ~s_previous_down;
    g_input.released |= s_previous_down & ~down;
    g_input.down = down;

    for (a = 0; a < INPUT_ACTION_COUNT; a++) {
        u32 bit = BIT(a);

        if (!(DIRECTIONS & bit) || !(down & bit)) {
            continue;
        }
        if (g_input.pressed & bit) {
            s_repeat_at[a] = now + REPEAT_DELAY;
        } else if ((s32)(now - s_repeat_at[a]) >= 0) {
            g_input.pressed |= bit;
            s_repeat_at[a] = now + REPEAT_RATE;
        }
    }
    s_previous_down = down;
}
