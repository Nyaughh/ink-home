/* Baked bitmap fonts. A pack (an .inkfont file in os/core/fonts, made by
 * os/tools/bake_fonts.py) holds every Folio type role at one interface scale. */
#ifndef INK_FONT_H
#define INK_FONT_H

#include "ink/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    INK_FACE_DISPLAY, INK_FACE_TITLE_LG, INK_FACE_TITLE_MD, INK_FACE_TITLE_SM,
    INK_FACE_BODY_LG, INK_FACE_BODY, INK_FACE_META, INK_FACE_LABEL,
    INK_FACE_READ_0, INK_FACE_READ_1, INK_FACE_READ_2, INK_FACE_READ_3,
    INK_FACE_COUNT
} ink_face;

typedef struct {
    const uint8_t *blob;
    const uint16_t *codepoints;
    uint16_t glyph_count;
    uint16_t scale_pct;
    uint8_t bpp;
    uint8_t face_count;
} ink_pack;

/* The blob must be 4-byte aligned and outlive the pack. */
bool ink_pack_open(ink_pack *p, const void *blob, size_t len);

/* Packs linked into this build, and the best one for a wanted scale: the
 * largest that does not exceed it, preferring `bpp` when both depths exist. */
int ink_packs_builtin(const ink_pack **out);
const ink_pack *ink_packs_pick(int scale_pct, int bpp);

int ink_face_line(const ink_pack *p, ink_face f);   /* line box height */
int ink_face_ascent(const ink_pack *p, ink_face f);
int ink_face_descent(const ink_pack *p, ink_face f);

/* Decode one code point and advance. Malformed bytes yield U+FFFD. */
uint32_t ink_utf8_next(const char **s, const char *end);
int ink_glyph_advance(const ink_pack *p, ink_face f, uint32_t cp);
/* n < 0 measures to the terminator. */
int ink_text_width(const ink_pack *p, ink_face f, const char *s, int n);
/* Draws with the top of the line box at y. Returns the x after the last glyph. */
int ink_draw_text(ink_canvas *c, const ink_pack *p, ink_face f, int x, int y,
             const char *s, int n, uint8_t gray);
/* As ink_text, but ends with an ellipsis when the text is wider than max_w. */
int ink_text_fit(ink_canvas *c, const ink_pack *p, ink_face f, int x, int y, int max_w,
                 const char *s, uint8_t gray);
/* Bytes of s (at most n) that fit in max_w, breaking only at a space when one
 * fits. Used to wrap short titles; the reader has its own breaker. */
int ink_text_break(const ink_pack *p, ink_face f, const char *s, int n, int max_w);

#ifdef __cplusplus
}
#endif
#endif
