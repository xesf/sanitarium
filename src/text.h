/*
 * text.h - bitmap fonts.
 *
 * A font is a D3GR graphic with one frame per byte value (256 frames).
 * Each character is drawn at the pen position, and the pen moves on by
 * frame width + frame x - spacing, where spacing is bits 4..7 of the
 * graphic's flags (Text_getFontFlags, sntrm.exe 0x435620).
 *
 * Strings are 8 bit, NUL terminated, as stored in the resources. In
 * wrapped text, byte 1 and byte 2 end a line.
 */

#ifndef SAN_TEXT_H
#define SAN_TEXT_H

#include "resource.h"

/* sntrm.exe 0x435640 Text_loadFont. Returns the previous font. */
resource_id text_load_font(resource_id font);

/* sntrm.exe 0x435670 Text_setPosition */
void text_set_position(int x, int y);

/* sntrm.exe 0x435690 Text_setFontTransTableNum: 0 for opaque text, or a
 * translucency table number. */
void text_set_trans_table(int table);

/* Not in the original: text in the colours that the font has under
 * `palette` (the resource of the screen it was made for), whatever
 * palette is shown, by the nearest colours there; 0 for the font's own
 * indices, as in the original. For our panels over a scene. */
void text_set_own_colours(resource_id palette);

/* sntrm.exe 0x4356A0 Text_drawChar */
void text_draw_char(u8 c);

/* sntrm.exe 0x435730 Text_draw */
void text_draw(const char *s);

/* sntrm.exe 0x435780 Text_drawString: at most `length` bytes. */
void text_draw_n(const char *s, int length);

/* sntrm.exe 0x435760 Text_drawResource: the string resource `id`. */
void text_draw_resource(resource_id id);

/* Not in the original: the release's own id of a text that the engine
 * names itself (`id` as in the CD and GOG packs): the menu, the scene
 * titles, the credits, ...; also for the few graphics that moved. The
 * Enhanced release's packs hold more entries and number them anew. Ids read from the game's files are already the
 * release's own, and must not come here. */
resource_id text_own(resource_id id);

/* Encounter keyword `number`'s text. */
resource_id text_keyword(int number);

/* The first of the credits' lines, and how many there are. */
resource_id text_credits(int *count);

/* sntrm.exe 0x4357C0 Text_getWidth, 0x435830 Text_getWidthString and
 * 0x435890 Text_getWidthChar */
int text_width(const char *s);
int text_width_n(const char *s, int length);
int text_char_width(u8 c);

/* sntrm.exe 0x4358D0 Text_drawCentered: centred in [x, x + width). */
void text_draw_centered(int x, int y, int width, const char *s);

/* sntrm.exe 0x435980 Text_drawPosition: right aligned to x. */
void text_draw_right(int x, int y, const char *s);

enum text_align {
    TEXT_ALIGN_LEFT = 0,
    TEXT_ALIGN_CENTER = 1,
    TEXT_ALIGN_NONE = 2     /* lay out only, draw nothing */
};

/* sntrm.exe 0x4359E0 Text_drawEx: wraps `s` at spaces to `width` pixels,
 * and draws lines first .. first + count, `spacing` pixels apart from y.
 * Returns the number of lines drawn. */
int text_draw_wrapped(int first, int count, enum text_align align, int x, int y,
                      int spacing, int width, const char *s);

/* sntrm.exe 0x414690 Text_drawSubtitles: 600 wide at x 20 of the 640 x
 * 480 view (g_screen.origin_x). */
void text_draw_subtitles(const char *s, resource_id font, int y);

/* The string resource `id`, from the text pack. */
const char *text_get(resource_id id);

#endif /* SAN_TEXT_H */
