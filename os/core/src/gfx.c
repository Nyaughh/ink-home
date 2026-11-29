#include "ink/gfx.h"

#include <string.h>

static const uint8_t bayer4[4][4] = {
    { 8, 136, 40, 168 }, { 200, 72, 232, 104 }, { 56, 184, 24, 152 }, { 248, 120, 216, 88 }
};

ink_rect ink_rect_intersect(ink_rect a, ink_rect b) {
    int x0 = a.x > b.x ? a.x : b.x, y0 = a.y > b.y ? a.y : b.y;
    int x1 = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
    int y1 = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
    if (x1 <= x0 || y1 <= y0) return ink_r(0, 0, 0, 0);
    return ink_r(x0, y0, x1 - x0, y1 - y0);
}

ink_rect ink_rect_union(ink_rect a, ink_rect b) {
    if (ink_rect_empty(a)) return b;
    if (ink_rect_empty(b)) return a;
    int x0 = a.x < b.x ? a.x : b.x, y0 = a.y < b.y ? a.y : b.y;
    int x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
    int y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
    return ink_r(x0, y0, x1 - x0, y1 - y0);
}

ink_rect ink_rect_inset(ink_rect r, int dx, int dy) {
    return ink_r(r.x + dx, r.y + dy, r.w - 2 * dx, r.h - 2 * dy);
}

size_t ink_canvas_bytes(int w, int h, ink_fmt fmt) {
    return (size_t)(fmt == INK_FMT_MONO1 ? (w + 7) / 8 : w) * (size_t)h;
}

void ink_canvas_init(ink_canvas *c, uint8_t *px, int w, int h, ink_fmt fmt) {
    c->px = px;
    c->w = (int16_t)w;
    c->h = (int16_t)h;
    c->fmt = fmt;
    c->stride = fmt == INK_FMT_MONO1 ? (w + 7) / 8 : w;
    c->clip = ink_r(0, 0, w, h);
}

void ink_canvas_clip(ink_canvas *c, ink_rect r) {
    c->clip = ink_rect_intersect(r, ink_r(0, 0, c->w, c->h));
}

void ink_canvas_unclip(ink_canvas *c) { c->clip = ink_r(0, 0, c->w, c->h); }

void ink_clear(ink_canvas *c, uint8_t gray) {
    memset(c->px, c->fmt == INK_FMT_MONO1 ? (gray >= 128 ? 0xFF : 0x00) : gray,
           (size_t)c->stride * (size_t)c->h);
}

/* Set or clear bits [x0, x1) of a one-bit row. */
static void mono_span(uint8_t *row, int x0, int x1, bool paper) {
    int b0 = x0 >> 3, b1 = (x1 - 1) >> 3;
    uint8_t m0 = (uint8_t)(0xFF >> (x0 & 7)), m1 = (uint8_t)(0xFF << (7 - ((x1 - 1) & 7)));
    if (b0 == b1) {
        m0 &= m1;
        if (paper) row[b0] |= m0; else row[b0] &= (uint8_t)~m0;
        return;
    }
    if (paper) { row[b0] |= m0; row[b1] |= m1; } else { row[b0] &= (uint8_t)~m0; row[b1] &= (uint8_t)~m1; }
    if (b1 > b0 + 1) memset(row + b0 + 1, paper ? 0xFF : 0x00, (size_t)(b1 - b0 - 1));
}

void ink_fill(ink_canvas *c, ink_rect r, uint8_t gray) {
    r = ink_rect_intersect(r, c->clip);
    if (ink_rect_empty(r)) return;
    for (int y = r.y; y < r.y + r.h; y++) {
        uint8_t *row = c->px + (size_t)y * (size_t)c->stride;
        if (c->fmt == INK_FMT_GRAY8) {
            memset(row + r.x, gray, (size_t)r.w);
        } else if (gray == INK_BLACK || gray == INK_WHITE) {
            mono_span(row, r.x, r.x + r.w, gray == INK_WHITE);
        } else {
            for (int x = r.x; x < r.x + r.w; x++) {
                uint8_t bit = (uint8_t)(0x80 >> (x & 7));
                if (gray > bayer4[y & 3][x & 3]) row[x >> 3] |= bit; else row[x >> 3] &= (uint8_t)~bit;
            }
        }
    }
}

void ink_frame(ink_canvas *c, ink_rect r, int t, uint8_t gray) {
    if (r.w <= 2 * t || r.h <= 2 * t) { ink_fill(c, r, gray); return; }
    ink_fill(c, ink_r(r.x, r.y, r.w, t), gray);
    ink_fill(c, ink_r(r.x, r.y + r.h - t, r.w, t), gray);
    ink_fill(c, ink_r(r.x, r.y + t, t, r.h - 2 * t), gray);
    ink_fill(c, ink_r(r.x + r.w - t, r.y + t, t, r.h - 2 * t), gray);
}

void ink_invert(ink_canvas *c, ink_rect r) {
    r = ink_rect_intersect(r, c->clip);
    for (int y = r.y; y < r.y + r.h; y++) {
        uint8_t *row = c->px + (size_t)y * (size_t)c->stride;
        if (c->fmt == INK_FMT_GRAY8) {
            for (int x = r.x; x < r.x + r.w; x++) row[x] = (uint8_t)~row[x];
        } else {
            for (int x = r.x; x < r.x + r.w; x++) row[x >> 3] ^= (uint8_t)(0x80 >> (x & 7));
        }
    }
}

uint8_t ink_get(const ink_canvas *c, int x, int y) {
    if (x < 0 || y < 0 || x >= c->w || y >= c->h) return INK_WHITE;
    const uint8_t *row = c->px + (size_t)y * (size_t)c->stride;
    if (c->fmt == INK_FMT_GRAY8) return row[x];
    return (row[x >> 3] & (0x80 >> (x & 7))) ? INK_WHITE : INK_BLACK;
}

void ink_put(ink_canvas *c, int x, int y, uint8_t gray) {
    if (!ink_rect_has(c->clip, x, y)) return;
    uint8_t *row = c->px + (size_t)y * (size_t)c->stride;
    if (c->fmt == INK_FMT_GRAY8) { row[x] = gray; return; }
    uint8_t bit = (uint8_t)(0x80 >> (x & 7));
    if (gray >= 128) row[x >> 3] |= bit; else row[x >> 3] &= (uint8_t)~bit;
}

void ink_line(ink_canvas *c, int x0, int y0, int x1, int y1, int t, uint8_t gray) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx - dy;
    int o = t / 2;
    for (;;) {
        ink_fill(c, ink_r(x0 - o, y0 - o, t, t), gray);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}

void ink_hdash(ink_canvas *c, int x, int y, int w, int t, int dash, uint8_t gray) {
    if (dash < 1) dash = 1;
    for (int i = 0; i < w; i += 2 * dash)
        ink_fill(c, ink_r(x + i, y, i + dash > w ? w - i : dash, t), gray);
}

static int isqrt(int v) {
    int r = 0;
    while ((r + 1) * (r + 1) <= v) r++;
    return r;
}

void ink_disc(ink_canvas *c, int cx, int cy, int radius, uint8_t gray) {
    for (int dy = -radius; dy <= radius; dy++) {
        int half = isqrt(radius * radius - dy * dy);
        ink_fill(c, ink_r(cx - half, cy + dy, 2 * half + 1, 1), gray);
    }
}

void ink_ring(ink_canvas *c, int cx, int cy, int radius, int t, uint8_t gray) {
    int inner = radius - t;
    for (int dy = -radius; dy <= radius; dy++) {
        int half = isqrt(radius * radius - dy * dy);
        int ady = dy < 0 ? -dy : dy;
        if (inner <= 0 || ady > inner) {
            ink_fill(c, ink_r(cx - half, cy + dy, 2 * half + 1, 1), gray);
        } else {
            int in = isqrt(inner * inner - dy * dy);
            ink_fill(c, ink_r(cx - half, cy + dy, half - in, 1), gray);
            ink_fill(c, ink_r(cx + in + 1, cy + dy, half - in, 1), gray);
        }
    }
}

ink_rect ink_diff(const ink_canvas *a, const ink_canvas *b) {
    int top = -1, bottom = -1, left = a->w, right = -1;
    size_t stride = (size_t)a->stride;
    for (int y = 0; y < a->h; y++) {
        const uint8_t *ra = a->px + (size_t)y * stride, *rb = b->px + (size_t)y * stride;
        if (!memcmp(ra, rb, stride)) continue;
        if (top < 0) top = y;
        bottom = y;
        int first = 0, last = (int)stride - 1;
        while (ra[first] == rb[first]) first++;
        while (ra[last] == rb[last]) last--;
        if (a->fmt == INK_FMT_MONO1) { first *= 8; last = last * 8 + 7; }
        if (first < left) left = first;
        if (last > right) right = last;
    }
    if (top < 0) return ink_r(0, 0, 0, 0);
    if (right >= a->w) right = a->w - 1;
    return ink_r(left, top, right - left + 1, bottom - top + 1);
}

ink_rect ink_rot_rect(ink_rect r, ink_rot rot, int nw, int nh) {
    switch (rot) {
    case INK_ROT_90:  return ink_r(nw - r.y - r.h, r.x, r.h, r.w);
    case INK_ROT_180: return ink_r(nw - r.x - r.w, nh - r.y - r.h, r.w, r.h);
    case INK_ROT_270: return ink_r(r.y, nh - r.x - r.w, r.h, r.w);
    default:          return r;
    }
}

/* Native (nx, ny) -> interface (x, y). The inverse of ink_rot_rect's mapping. */
static inline void to_ui(int nx, int ny, ink_rot rot, int nw, int nh, int *x, int *y) {
    switch (rot) {
    case INK_ROT_90:  *x = ny; *y = nw - 1 - nx; break;
    case INK_ROT_180: *x = nw - 1 - nx; *y = nh - 1 - ny; break;
    case INK_ROT_270: *x = nh - 1 - ny; *y = nx; break;
    default:          *x = nx; *y = ny; break;
    }
}

void ink_rot_point_inv(int *x, int *y, ink_rot rot, int nw, int nh) {
    int ux, uy;
    to_ui(*x, *y, rot, nw, nh, &ux, &uy);
    *x = ux;
    *y = uy;
}

void ink_native_row_mono(const ink_canvas *c, ink_rot rot, int nw, int nh,
                         int nx, int ny, int w, uint8_t *out) {
    if (rot == INK_ROT_0 && c->fmt == INK_FMT_MONO1 && !(nx & 7)) {
        memcpy(out, c->px + (size_t)ny * (size_t)c->stride + (nx >> 3), (size_t)(w + 7) / 8);
        return;
    }
    memset(out, 0xFF, (size_t)(w + 7) / 8);
    for (int i = 0; i < w; i++) {
        int x, y;
        to_ui(nx + i, ny, rot, nw, nh, &x, &y);
        if (ink_get(c, x, y) < 128) out[i >> 3] &= (uint8_t)~(0x80 >> (i & 7));
    }
}

void ink_native_row_gray(const ink_canvas *c, ink_rot rot, int nw, int nh,
                         int nx, int ny, int w, uint8_t *out) {
    if (rot == INK_ROT_0 && c->fmt == INK_FMT_GRAY8) {
        memcpy(out, c->px + (size_t)ny * (size_t)c->stride + nx, (size_t)w);
        return;
    }
    for (int i = 0; i < w; i++) {
        int x, y;
        to_ui(nx + i, ny, rot, nw, nh, &x, &y);
        out[i] = ink_get(c, x, y);
    }
}
