/* The contract between the Ink shell and a board. A port fills in one
 * ink_platform and calls ink_shell_run(). Files use stdio and dirent, which
 * Linux and ESP-IDF's VFS both provide. */
#ifndef INK_HAL_H
#define INK_HAL_H

#include "ink/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    INK_WAVE_FULL,    /* flashing clean of the whole panel (GC) */
    INK_WAVE_PARTIAL, /* non-flashing update of a region */
    INK_WAVE_FAST     /* quickest two-tone update the panel has (DU/A2); may equal PARTIAL */
} ink_wave;

enum {
    INK_CAP_PARTIAL = 1 << 0, /* region updates without a flash */
    INK_CAP_GRAY    = 1 << 1  /* more than two tones */
};

typedef struct ink_display {
    int16_t w, h;   /* in interface orientation */
    int16_t dpi;
    ink_fmt fmt;    /* format the shell should render in */
    uint32_t caps;
    /* Show `area` of the canvas. Blocks until the panel has accepted it. */
    void (*flush)(struct ink_display *d, const ink_canvas *c, ink_rect area, ink_wave wave);
    /* Put the panel in its lowest power state; the image stays. Optional. */
    void (*sleep)(struct ink_display *d);
    void *impl;
} ink_display;

typedef enum {
    INK_KEY_NONE, INK_KEY_UP, INK_KEY_DOWN, INK_KEY_LEFT, INK_KEY_RIGHT,
    INK_KEY_SELECT, INK_KEY_BACK, INK_KEY_HOME, INK_KEY_PAGE_PREV, INK_KEY_PAGE_NEXT,
    INK_KEY_POWER
} ink_key;

typedef enum { INK_EV_NONE, INK_EV_KEY, INK_EV_TAP, INK_EV_HOLD, INK_EV_SWIPE, INK_EV_QUIT } ink_ev_type;
typedef enum { INK_DIR_LEFT, INK_DIR_RIGHT, INK_DIR_UP, INK_DIR_DOWN } ink_dir;

typedef struct {
    uint8_t type; /* ink_ev_type */
    uint8_t key;  /* ink_key for INK_EV_KEY */
    uint8_t held; /* key: long press */
    uint8_t dir;  /* ink_dir for INK_EV_SWIPE */
    int16_t x, y; /* interface coordinates for TAP, HOLD and the start of a SWIPE */
} ink_event;

typedef struct ink_platform {
    const char *board;     /* shown in Settings > About */
    const char *books_dir; /* where the user's books live */
    const char *data_dir;  /* writable state: settings, positions, converted books */
    ink_display *display;
    /* Block for at most timeout_ms (negative: forever). Returns true with an event.
     * A port should idle the CPU as deeply as it can while waiting. */
    bool (*wait_event)(struct ink_platform *p, ink_event *ev, int timeout_ms);
    int64_t (*now_ms)(struct ink_platform *p);   /* monotonic */
    int64_t (*wall_s)(struct ink_platform *p);   /* local time, seconds since 1970; 0 if unknown */
    bool (*set_wall_s)(struct ink_platform *p, int64_t local_s); /* NULL when the system owns the clock */
    /* Returns false when there is no battery. */
    bool (*battery)(struct ink_platform *p, int *percent, bool *charging);
    /* Sleep until a key or touch. The sleep screen is already on the panel.
     * May not return (deep sleep and reboot); the shell has saved its state. */
    void (*suspend)(struct ink_platform *p);
    void *impl;
} ink_platform;

/* Turns raw touch contact into TAP, HOLD and SWIPE events so every port
 * recognises gestures the same way. Coordinates are interface pixels. */
typedef struct {
    int16_t x0, y0, x, y;
    int64_t t0;
    bool down, hold_sent;
    int16_t slop; /* movement below this is still a tap; set from the dpi */
} ink_touch;

void ink_touch_init(ink_touch *t, int dpi);
/* Feed a contact sample. Returns true when `out` holds a gesture. Call with
 * down = true and unchanged coordinates periodically so HOLD can fire. */
bool ink_touch_feed(ink_touch *t, bool down, int x, int y, int64_t now_ms, ink_event *out);

/* Runs the shell until an INK_EV_QUIT. */
void ink_shell_run(ink_platform *p);

#ifdef __cplusplus
}
#endif
#endif
