#include "ink/font.h"

#include <string.h>

typedef struct {
    int16_t ascent, descent, line;
    uint16_t pad;
    uint32_t glyphs_off, bitmap_off;
} face_rec;

typedef struct {
    uint32_t off;
    uint8_t w, h;
    int8_t xoff, yoff; /* yoff is relative to the baseline, negative up */
    uint8_t advance;
    uint8_t pad[3];
} glyph_rec;

static inline const face_rec *face_of(const ink_pack *p, ink_face f) {
    if ((int)f >= p->face_count) f = (ink_face)(p->face_count - 1);
    return (const face_rec *)(const void *)(p->blob + 16) + f;
}

bool ink_pack_open(ink_pack *p, const void *blob, size_t len) {
    const uint8_t *b = blob;
    if (len < 16 || memcmp(b, "INKF", 4) || b[4] != 1 || b[5] != 0) return false;
    p->blob = b;
    p->scale_pct = (uint16_t)(b[6] | b[7] << 8);
    p->bpp = b[8];
    p->face_count = b[9];
    p->glyph_count = (uint16_t)(b[10] | b[11] << 8);
    uint32_t header = (uint32_t)b[12] | (uint32_t)b[13] << 8 | (uint32_t)b[14] << 16 | (uint32_t)b[15] << 24;
    if (header + 2u * p->glyph_count > len || (p->bpp != 1 && p->bpp != 2) || !p->face_count) return false;
    p->codepoints = (const uint16_t *)(const void *)(b + header);
    return true;
}

int ink_face_line(const ink_pack *p, ink_face f) { return face_of(p, f)->line; }
int ink_face_ascent(const ink_pack *p, ink_face f) { return face_of(p, f)->ascent; }
int ink_face_descent(const ink_pack *p, ink_face f) { return face_of(p, f)->descent; }

uint32_t ink_utf8_next(const char **s, const char *end) {
    const uint8_t *p = (const uint8_t *)*s;
    const uint8_t *e = (const uint8_t *)end;
    uint32_t c = *p++;
    int extra = 0;
    if (c < 0x80) { *s = (const char *)p; return c; }
    if ((c & 0xE0) == 0xC0) { c &= 0x1F; extra = 1; }
    else if ((c & 0xF0) == 0xE0) { c &= 0x0F; extra = 2; }
    else if ((c & 0xF8) == 0xF0) { c &= 0x07; extra = 3; }
    else { *s = (const char *)p; return 0xFFFD; }
    while (extra--) {
        if (p >= e || (*p & 0xC0) != 0x80) { *s = (const char *)p; return 0xFFFD; }
        c = c << 6 | (*p++ & 0x3F);
    }
    *s = (const char *)p;
    return c;
}

static const glyph_rec *glyph_of(const ink_pack *p, const face_rec *fr, uint32_t cp) {
    /* Typographic fallbacks for marks the charset leaves out. */
    if (cp == 0x00AD) cp = '-';
    if (cp == 0x2009 || cp == 0x200A || cp == 0x202F || cp == 0x2002 || cp == 0x2003 || cp == '\t') cp = ' ';
    if (cp == 0x2015) cp = 0x2014;
    int lo = 0, hi = p->glyph_count - 1;
    const glyph_rec *glyphs = (const glyph_rec *)(const void *)(p->blob + fr->glyphs_off);
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        uint32_t v = p->codepoints[mid];
        if (v == cp) return glyphs + mid;
        if (v < cp) lo = mid + 1; else hi = mid - 1;
    }
    /* U+FFFD is the last code point of every pack. */
    return glyphs + p->glyph_count - 1;
}

int ink_glyph_advance(const ink_pack *p, ink_face f, uint32_t cp) {
    return glyph_of(p, face_of(p, f), cp)->advance;
}

int ink_text_width(const ink_pack *p, ink_face f, const char *s, int n) {
    const face_rec *fr = face_of(p, f);
    const char *end = s + (n < 0 ? (int)strlen(s) : n);
    int w = 0;
    while (s < end) w += glyph_of(p, fr, ink_utf8_next(&s, end))->advance;
    return w;
}

static void blit(ink_canvas *c, const ink_pack *p, const face_rec *fr, const glyph_rec *g,
                 int x, int baseline, uint8_t gray) {
    const uint8_t *bits = p->blob + fr->bitmap_off + g->off;
    int bpp = p->bpp, row_bytes = (g->w * bpp + 7) / 8;
    int gx = x + g->xoff, gy = baseline + g->yoff;
    int y0 = gy < c->clip.y ? c->clip.y - gy : 0;
    int y1 = gy + g->h > c->clip.y + c->clip.h ? c->clip.y + c->clip.h - gy : g->h;
    int x0 = gx < c->clip.x ? c->clip.x - gx : 0;
    int x1 = gx + g->w > c->clip.x + c->clip.w ? c->clip.x + c->clip.w - gx : g->w;
    for (int yy = y0; yy < y1; yy++) {
        const uint8_t *src = bits + yy * row_bytes;
        uint8_t *row = c->px + (size_t)(gy + yy) * (size_t)c->stride;
        for (int xx = x0; xx < x1; xx++) {
            int a;
            if (bpp == 1) a = (src[xx >> 3] >> (7 - (xx & 7))) & 1 ? 3 : 0;
            else a = (src[xx >> 2] >> (6 - 2 * (xx & 3))) & 3;
            if (!a) continue;
            int px = gx + xx;
            if (c->fmt == INK_FMT_GRAY8) {
                row[px] = a == 3 ? gray : (uint8_t)((row[px] * (3 - a) + gray * a) / 3);
            } else if (a >= 2) {
                uint8_t bit = (uint8_t)(0x80 >> (px & 7));
                if (gray >= 128) row[px >> 3] |= bit; else row[px >> 3] &= (uint8_t)~bit;
            }
        }
    }
}

int ink_draw_text(ink_canvas *c, const ink_pack *p, ink_face f, int x, int y,
             const char *s, int n, uint8_t gray) {
    const face_rec *fr = face_of(p, f);
    const char *end = s + (n < 0 ? (int)strlen(s) : n);
    int baseline = y + (fr->line - fr->ascent - fr->descent) / 2 + fr->ascent;
    while (s < end) {
        const glyph_rec *g = glyph_of(p, fr, ink_utf8_next(&s, end));
        if (g->w && x + g->advance + g->w > c->clip.x && x + g->xoff < c->clip.x + c->clip.w)
            blit(c, p, fr, g, x, baseline, gray);
        x += g->advance;
    }
    return x;
}

int ink_text_fit(ink_canvas *c, const ink_pack *p, ink_face f, int x, int y, int max_w,
                 const char *s, uint8_t gray) {
    int n = (int)strlen(s);
    if (ink_text_width(p, f, s, n) <= max_w) return ink_draw_text(c, p, f, x, y, s, n, gray);
    static const char dots[] = "\xE2\x80\xA6";
    int budget = max_w - ink_text_width(p, f, dots, 3), w = 0;
    const char *q = s, *end = s + n, *cut = s;
    while (q < end) {
        const char *next = q;
        int a = ink_glyph_advance(p, f, ink_utf8_next(&next, end));
        if (w + a > budget) break;
        w += a;
        q = next;
        cut = q;
    }
    while (cut > s && cut[-1] == ' ') cut--;
    x = ink_draw_text(c, p, f, x, y, s, (int)(cut - s), gray);
    return ink_draw_text(c, p, f, x, y, dots, 3, gray);
}

int ink_text_break(const ink_pack *p, ink_face f, const char *s, int n, int max_w) {
    const char *q = s, *end = s + n, *space = NULL;
    int w = 0;
    while (q < end) {
        const char *next = q;
        uint32_t cp = ink_utf8_next(&next, end);
        w += ink_glyph_advance(p, f, cp);
        if (w > max_w) {
            if (space) return (int)(space - s);
            return q > s ? (int)(q - s) : (int)(next - s);
        }
        if (cp == ' ') space = q;
        q = next;
    }
    return n;
}
