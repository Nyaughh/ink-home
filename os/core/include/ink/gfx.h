/* Ink OS drawing surface: a one-bit or eight-bit grey canvas and the few
 * primitives Folio needs. No allocation, no floating point. */
#ifndef INK_GFX_H
#define INK_GFX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { int16_t x, y, w, h; } ink_rect;

typedef enum {
    INK_FMT_MONO1, /* 1 bit per pixel, MSB first, 1 = paper. Matches SPI panel RAM. */
    INK_FMT_GRAY8  /* 8 bits per pixel, 255 = paper. */
} ink_fmt;

enum { INK_BLACK = 0, INK_WHITE = 255 };

typedef struct {
    uint8_t *px;
    int16_t w, h;
    int32_t stride; /* bytes per row */
    ink_fmt fmt;
    ink_rect clip;
} ink_canvas;

static inline ink_rect ink_r(int x, int y, int w, int h) {
    ink_rect r = { (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h };
    return r;
}
static inline bool ink_rect_empty(ink_rect r) { return r.w <= 0 || r.h <= 0; }
static inline bool ink_rect_has(ink_rect r, int x, int y) {
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}
ink_rect ink_rect_intersect(ink_rect a, ink_rect b);
ink_rect ink_rect_union(ink_rect a, ink_rect b);
ink_rect ink_rect_inset(ink_rect r, int dx, int dy);

size_t ink_canvas_bytes(int w, int h, ink_fmt fmt);
void ink_canvas_init(ink_canvas *c, uint8_t *px, int w, int h, ink_fmt fmt);
void ink_canvas_clip(ink_canvas *c, ink_rect r); /* intersects with the surface */
void ink_canvas_unclip(ink_canvas *c);

void ink_clear(ink_canvas *c, uint8_t gray);
/* Greys between black and white are ordered-dithered on a one-bit canvas. */
void ink_fill(ink_canvas *c, ink_rect r, uint8_t gray);
void ink_frame(ink_canvas *c, ink_rect r, int thickness, uint8_t gray);
void ink_invert(ink_canvas *c, ink_rect r);
void ink_line(ink_canvas *c, int x0, int y0, int x1, int y1, int thickness, uint8_t gray);
void ink_hdash(ink_canvas *c, int x, int y, int w, int thickness, int dash, uint8_t gray);
void ink_ring(ink_canvas *c, int cx, int cy, int radius, int thickness, uint8_t gray);
void ink_disc(ink_canvas *c, int cx, int cy, int radius, uint8_t gray);

uint8_t ink_get(const ink_canvas *c, int x, int y); /* 0..255 */
void ink_put(ink_canvas *c, int x, int y, uint8_t gray);

/* Smallest rectangle containing every pixel that differs. Both canvases must
 * share geometry. Returns an empty rectangle when they are identical. */
ink_rect ink_diff(const ink_canvas *a, const ink_canvas *b);

/* Rotation between the interface and the panel's native scan order. */
typedef enum { INK_ROT_0, INK_ROT_90, INK_ROT_180, INK_ROT_270 } ink_rot;
/* Map an interface rectangle to native coordinates. native_w/h are the panel's. */
ink_rect ink_rot_rect(ink_rect r, ink_rot rot, int native_w, int native_h);
/* Map a native point (touch) to interface coordinates. */
void ink_rot_point_inv(int *x, int *y, ink_rot rot, int native_w, int native_h);
/* Copy one native row segment out of an interface canvas as packed one-bit
 * (1 = paper) data. `out` receives ceil(w / 8) bytes. */
void ink_native_row_mono(const ink_canvas *c, ink_rot rot, int native_w, int native_h,
                         int nx, int ny, int w, uint8_t *out);
/* The same as eight-bit grey. */
void ink_native_row_gray(const ink_canvas *c, ink_rot rot, int native_w, int native_h,
                         int nx, int ny, int w, uint8_t *out);

#ifdef __cplusplus
}
#endif
#endif
