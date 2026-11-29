/* SPI e-paper panels. A driver talks to the controller through an ink_epd_bus
 * that the port implements (ESP-IDF SPI master, Linux spidev), so the same
 * panel code runs on a microcontroller and on a Linux board.
 *
 * The command sequences follow the controller datasheets and the panel
 * vendors' reference code. tests/ checks the RAM windows, rotation and bit
 * polarity against an emulated controller; waveform behaviour (update control
 * bytes, timing) can only be confirmed on a real panel. */
#ifndef INK_EPD_H
#define INK_EPD_H

#include "ink/hal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ink_epd_bus {
    void (*command)(struct ink_epd_bus *b, uint8_t c);               /* DC low */
    void (*data)(struct ink_epd_bus *b, const uint8_t *d, size_t n); /* DC high */
    void (*reset)(struct ink_epd_bus *b, bool asserted);             /* asserted = RST pin low */
    bool (*busy)(struct ink_epd_bus *b);                             /* raw level of the BUSY pin */
    void (*delay_ms)(struct ink_epd_bus *b, int ms);
    void (*power)(struct ink_epd_bus *b, bool on);                   /* panel supply switch; may be NULL */
    void *impl;
} ink_epd_bus;

typedef enum {
    INK_EPD_SSD168X, /* SSD1680/1681/1683 and compatibles: byte-addressed X */
    INK_EPD_SSD1677, /* pixel-addressed X, up to 960 x 680 */
    INK_EPD_UC8179   /* 800 x 480 class (also sold as GD7965) */
} ink_epd_controller;

typedef struct {
    const char *name;
    ink_epd_controller controller;
    int16_t w, h; /* native: w runs along the controller's source lines */
    int16_t dpi;
    bool partial; /* the panel's built-in waveforms include a non-flashing update */
} ink_epd_panel;

/* Known panels. Look one up by name or describe your own. */
extern const ink_epd_panel ink_epd_panels[];
extern const int ink_epd_panel_count;
const ink_epd_panel *ink_epd_find(const char *name);

typedef struct {
    ink_display display;
    const ink_epd_panel *panel;
    ink_epd_bus *bus;
    ink_rot rot;
    bool awake, based; /* based: the controller holds a full frame to update against */
} ink_epd;

/* Fills in e->display. The panel is powered and initialised on first flush. */
void ink_epd_init(ink_epd *e, const ink_epd_panel *panel, ink_epd_bus *bus, ink_rot rot);

#ifdef __cplusplus
}
#endif
#endif
