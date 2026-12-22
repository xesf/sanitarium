/*
 * text.c - bitmap fonts (see text.h).
 */

#include <string.h>

#include "graphic.h"
#include "screen.h"
#include "release.h"
#include "text.h"

static resource_id s_font;     /* currentFontResId */
static int s_spacing;          /* currentFontFlags */
static int s_trans;            /* currentFontTransTableNum */
static int s_x, s_y;           /* g_text_posX, g_text_posY (16 bit) */

/* sntrm.exe 0x435640 Text_loadFont with 0x435620 Text_getFontFlags. The
 * spacing is kept when the font is cleared. */
resource_id text_load_font(resource_id font)
{
    resource_id previous = s_font;

    s_font = font;
    if (font != 0) {
        s_spacing = (int)((graphic_flags(font) >> 4) & 0x0F);
    }
    return previous;
}

/* sntrm.exe 0x435670 Text_setPosition */
void text_set_position(int x, int y)
{
    s_x = (s16)x;
    s_y = (s16)y;
}

/* sntrm.exe 0x435690 Text_setFontTransTableNum */
void text_set_trans_table(int table)
{
    s_trans = table;
}

/* sntrm.exe 0x435890 Text_getWidthChar */
int text_char_width(u8 c)
{
    struct graphic_frame f;

    if (!graphic_frame(s_font, c, &f)) {
        return 0;
    }
    return f.x + f.width - s_spacing;
}

#define GLYPH_PIXELS (64 * 64)

static int s_own_colours;       /* draw through s_inks */
static u8 s_inks[256];

void text_set_own_colours(resource_id palette)
{
    u8 rgb[256 * 3];
    int i, k;

    s_own_colours = 0;
    memset(rgb, 0, sizeof(rgb));
    if (palette == 0 || !graphic_palette(palette, rgb)) {
        return;
    }
    s_inks[0] = 0;
    for (i = 1; i < 256; i++) {
        int best = 1, best_d = 1 << 30;

        for (k = 1; k < 256; k++) {
            int dr = g_screen.palette[3 * k] - rgb[3 * i], dg = g_screen.palette[3 * k + 1] - rgb[3 * i + 1];
            int db = g_screen.palette[3 * k + 2] - rgb[3 * i + 2], d = dr * dr + dg * dg + db * db;

            if (d < best_d) {
                best_d = d;
                best = k;
            }
        }
        s_inks[i] = (u8)best;
    }
    s_own_colours = 1;
}

static void draw_own_colours(u8 c)
{
    static u8 pixels[GLYPH_PIXELS];
    struct graphic_frame f;
    int i, n;

    if (!graphic_frame(s_font, c, &f) || (n = f.width * f.height) > GLYPH_PIXELS) {
        return;
    }
    for (i = 0; i < n; i++) {
        pixels[i] = s_inks[f.pixels[i]];
    }
    screen_draw_pixels(&f, pixels, s_x, s_y, -1);
}

/* sntrm.exe 0x4356A0 Text_drawChar */
void text_draw_char(u8 c)
{
    screen_hd_block(1);
    if (s_own_colours) {
        draw_own_colours(c);
    } else if (s_trans) {
        screen_draw_trans(s_font, c, s_x, s_y, 0, s_trans);
    } else {
        screen_draw(s_font, c, s_x, s_y, 0);
    }
    screen_hd_block(0);
    s_x = (s16)(s_x + text_char_width(c));
}

/* sntrm.exe 0x435730 Text_draw */
void text_draw(const char *s)
{
    if (s == NULL) {
        return;
    }
    for (; *s != '\0'; s++) {
        text_draw_char((u8)*s);
    }
}

/* sntrm.exe 0x435780 Text_drawString */
void text_draw_n(const char *s, int length)
{
    if (s == NULL) {
        return;
    }
    for (; *s != '\0' && length != 0; s++, length--) {
        text_draw_char((u8)*s);
    }
}

/* sntrm.exe 0x4357C0 Text_getWidth */
int text_width(const char *s)
{
    int w = 0;

    if (s == NULL) {
        return 0;
    }
    for (; *s != '\0'; s++) {
        w += text_char_width((u8)*s);
    }
    return w;
}

/* sntrm.exe 0x435830 Text_getWidthString */
int text_width_n(const char *s, int length)
{
    int w = 0;

    if (s == NULL) {
        return 0;
    }
    for (; *s != '\0' && length != 0; s++, length--) {
        w += text_char_width((u8)*s);
    }
    return w;
}

/* sntrm.exe 0x4358D0 Text_drawCentered */
void text_draw_centered(int x, int y, int width, const char *s)
{
    text_set_position(san_sar(width - text_width(s), 1) + x, y);
    text_draw(s);
}

/* sntrm.exe 0x435940 Text_drawCenteredString */
static void text_draw_centered_n(int x, int y, int width, int length, const char *s)
{
    text_set_position(san_sar(width - text_width_n(s, length), 1) + x, y);
    text_draw_n(s, length);
}

/* sntrm.exe 0x435980 Text_drawPosition */
void text_draw_right(int x, int y, const char *s)
{
    text_set_position(x - (s16)text_width(s), y);
    text_draw(s);
}

/* sntrm.exe 0x435760 Text_drawResource */
void text_draw_resource(resource_id id)
{
    text_draw(text_get(id));
}

/* ---- the engine's own resources in each release ------------------------- */

#define TEXT_KEYWORDS 0x80000E61u       /* keyword n is text n + this */
#define TEXT_CREDITS 0x800005A7u        /* the first of the credits' lines */
#define CREDITS_LINES 362

/* Enhanced: from text `first` on (the CD's id), its id is `moved` more.
 * The same in English, German and French; matched entry by entry with
 * GOG's packs (NOTES.md): pack 0 (the texts), 1 and 18 are the only ones
 * renumbered. The texts of the talks, after the last of pack 0's, are
 * named only by the game's own files. */
static const struct {
    resource_id first;
    int moved;
} s_enhanced[] = {
    { 0x800004B7u, 2 },         /* a caption of MOV029 cut in three */
    { 0x800004D2u, 3 },         /* an empty caption */
    { 0x80000540u, 5 },         /* "Auto-Save" and its warning */
    { 0x80000581u, 6 },         /* "... quit to Main Menu?" */
    { 0x80000589u, 7 },         /* "Skip Any Dialogue" */
    { 0x80000598u, 8 },         /* "Restore Defaults" */
    { 0x8000059Eu, 20 },        /* the display's settings */
    { 0x800005A7u, 54 },        /* the pad's settings, and the texts below */
    { 0x80000712u, -0x150 },    /* the scenes' titles, now before the credits */
    { 0x80010000u, 0 },
    { 0x8001003Au, 1 },         /* a palette more: the rain and the lightning */
    { 0x80020000u, 0 },
    { 0x80120008u, 1 },         /* a sound more: the scene title's graphics */
    { 0x80130000u, 0 }
};

/* What differs between Enhanced's languages: the credits' length, and
 * where the keywords are: after the talks in English, as on the CD, and
 * right after the credits in German and French (whose packs also keep
 * the English ones, unused). */
static const struct {
    const char *language;
    resource_id keywords;
    int credits;
} s_enhanced_languages[] = {
    { "en", 0x80000EC3u, 433 },
    { "de", 0x80000742u, 356 },
    { "fr", 0x80000731u, 339 }
};

static int enhanced_language(void)
{
    const char *language = release_get()->language;
    int i;

    for (i = 1; i < (int)SAN_ARRAY_SIZE(s_enhanced_languages); i++) {
        if (strcmp(language, s_enhanced_languages[i].language) == 0) {
            return i;
        }
    }
    return 0;
}

resource_id text_own(resource_id id)
{
    int i;

    if (release_get()->kind != RELEASE_ENHANCED) {
        return id;
    }
    for (i = (int)SAN_ARRAY_SIZE(s_enhanced) - 1; i >= 0; i--) {
        if (id >= s_enhanced[i].first) {
            return id + (resource_id)s_enhanced[i].moved;
        }
    }
    return id;
}

resource_id text_keyword(int number)
{
    return (release_get()->kind == RELEASE_ENHANCED ? s_enhanced_languages[enhanced_language()].keywords
                                                    : TEXT_KEYWORDS)
           + (resource_id)number;
}

resource_id text_credits(int *count)
{
    *count = release_get()->kind == RELEASE_ENHANCED ? s_enhanced_languages[enhanced_language()].credits
                                                     : CREDITS_LINES;
    return text_own(TEXT_CREDITS);
}

const char *text_get(resource_id id)
{
    /* resource_get ends every entry with a 0 byte. */
    return (const char *)resource_get(id, NULL);
}

/* sntrm.exe 0x4359E0 Text_drawEx.
 *
 * A line is cut before the word that would pass `width`. A run of spaces
 * after a cut is skipped. Bytes 1 and 2 end a line; byte 2 is measured as
 * a character first, as in the original. */
int text_draw_wrapped(int first, int count, enum text_align align, int x, int y,
                      int spacing, int width, const char *s)
{
    const char *text = s;   /* start of the line being measured */
    const char *line;       /* start of the line to draw */
    const char *end;        /* end of the line to draw */
    int printed = 0, index = 0, drawing = 0;
    int char_w, space_w = 0;

    if (s == NULL || *s == '\0') {
        return 0;
    }
    line = s;
    end = s;
    for (;;) {
        const char *word, *word_start;
        int w;

        char_w = 0;
        if (drawing) {
            char cur = *end;

            if (index >= first && index <= first + count) {
                if (align == TEXT_ALIGN_CENTER) {
                    text_draw_centered_n(x, y, width, (int)(end - line), line);
                } else if (align == TEXT_ALIGN_LEFT) {
                    text_set_position(x, y);
                    text_draw_n(text, (int)(end - text));
                }
                y += spacing;
                printed++;
            }
            index++;
            if (cur == '\0') {
                break;
            }
            text = end + 1;
            space_w = 0;
            if (cur == ' ' && *text == ' ') {
                do {
                    text++;
                } while (*text == ' ');
            }
        }
        word = text;
        w = 0;
        for (;;) {
            u8 c = (u8)*word;

            w += char_w;
            char_w = space_w;
            word_start = word;
            if (c != ' ') {
                do {
                    if (c == 0 || c == 1) {
                        break;
                    }
                    char_w += text_char_width(c);
                    c = (u8)*++word;
                } while (c != ' ');
            }
            if (w + char_w > width) {
                break;
            }
            c = (u8)*word;
            if (c == 0 || c == 1 || c == 2) {
                word_start = NULL;
                break;
            }
            word++;
            space_w = text_char_width(' ');
        }
        line = text;
        if (word_start == NULL) {
            end = word;
        } else if (word_start == text) {
            /* Original bug: a first word wider than the line gives a line
             * of length -1, which draws the rest of the text, and then the
             * same line again forever. Fixed: the word gets a line of its
             * own. */
            end = word;
        } else {
            end = word_start - 1;
        }
        drawing = 1;
    }
    return printed;
}

/* sntrm.exe 0x414690 Text_drawSubtitles */
void text_draw_subtitles(const char *s, resource_id font, int y)
{
    if (s == NULL) {
        return;
    }
    text_load_font(font);
    text_draw_wrapped(0, 99, TEXT_ALIGN_CENTER, g_screen.origin_x + 20, y, 16, 600, s);
}
