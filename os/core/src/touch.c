#include "ink/hal.h"
#include "ink/tokens.h"

void ink_touch_init(ink_touch *t, int dpi) {
    *t = (ink_touch){ 0 };
    t->slop = (int16_t)(dpi * 12 / 160);
    if (t->slop < 6) t->slop = 6;
}

bool ink_touch_feed(ink_touch *t, bool down, int x, int y, int64_t now, ink_event *out) {
    if (down && !t->down) {
        t->down = true;
        t->hold_sent = false;
        t->x0 = t->x = (int16_t)x;
        t->y0 = t->y = (int16_t)y;
        t->t0 = now;
        return false;
    }
    if (!t->down) return false;
    if (down) { t->x = (int16_t)x; t->y = (int16_t)y; }
    int dx = t->x - t->x0, dy = t->y - t->y0;
    int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    bool moved = ax > t->slop || ay > t->slop;
    *out = (ink_event){ .x = t->x0, .y = t->y0 };
    if (down) {
        if (!moved && !t->hold_sent && now - t->t0 >= INK_MOTION_LONG_PRESS_MS) {
            t->hold_sent = true;
            out->type = INK_EV_HOLD;
            return true;
        }
        return false;
    }
    t->down = false;
    if (t->hold_sent) return false;
    if (!moved) { out->type = INK_EV_TAP; return true; }
    if (ax < 3 * t->slop && ay < 3 * t->slop) return false; /* too short to mean anything */
    out->type = INK_EV_SWIPE;
    out->dir = (uint8_t)(ax >= ay ? (dx < 0 ? INK_DIR_LEFT : INK_DIR_RIGHT)
                                  : (dy < 0 ? INK_DIR_UP : INK_DIR_DOWN));
    return true;
}
