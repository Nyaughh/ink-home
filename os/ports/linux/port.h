/* Ink OS on Linux: shared declarations for the device port. */
#ifndef INK_LINUX_PORT_H
#define INK_LINUX_PORT_H

#include "ink/hal.h"

typedef struct {
    char display[16];   /* "fbdev" or "epd" */
    char fb[64];
    int rotate;         /* 0, 90, 180, 270 */
    int dpi;            /* 0 = ask the driver, else assume 160 */
    char epd_panel[32]; /* name from drivers/epd */
    char spi[64];
    int spi_hz;
    char gpiochip[64];
    int pin_dc, pin_rst, pin_busy, pin_power; /* line offsets; pin_power < 0 = none */
    int touch_rotate;   /* -1 = same as the display */
    char books[128], data[128];
    char board[64];
    char suspend[8];    /* "mem", "freeze" or "none" */
} ink_config;

void ink_config_load(ink_config *c, const char *path);

ink_display *ink_fb_open(const ink_config *c);
ink_display *ink_spi_epd_open(const ink_config *c);

/* evdev keys and touch. native_w/h and rot describe the panel so touch
 * coordinates can be turned into interface coordinates. */
void ink_input_open(int native_w, int native_h, ink_rot rot, int dpi);
bool ink_input_wait(ink_event *ev, int timeout_ms);
void ink_input_drain(void);
extern volatile int ink_quit;

#endif
