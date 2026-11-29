#include "ink_epd.h"

#include <string.h>

const ink_epd_panel ink_epd_panels[] = {
    /* name            controller        w    h   dpi  partial */
    { "ssd1681-1in54", INK_EPD_SSD168X, 200, 200, 184, true },  /* 1.54" 200x200 (GDEY0154D67 class) */
    { "ssd1680-2in13", INK_EPD_SSD168X, 122, 250, 130, true },  /* 2.13" 122x250 */
    { "ssd1680-2in9",  INK_EPD_SSD168X, 128, 296, 112, true },  /* 2.9" 128x296 */
    { "ssd1683-4in2",  INK_EPD_SSD168X, 400, 300, 120, true },  /* 4.2" 400x300 */
    { "ssd1677-3in97", INK_EPD_SSD1677, 800, 480, 235, true },  /* 3.97" 800x480 */
    { "ssd1677-7in5",  INK_EPD_SSD1677, 880, 528, 138, true },  /* 7.5" HD 880x528 */
    { "uc8179-7in5",   INK_EPD_UC8179,  800, 480, 124, true },  /* 7.5" 800x480 */
};
const int ink_epd_panel_count = (int)(sizeof ink_epd_panels / sizeof *ink_epd_panels);

const ink_epd_panel *ink_epd_find(const char *name) {
    for (int i = 0; i < ink_epd_panel_count; i++)
        if (!strcmp(ink_epd_panels[i].name, name)) return &ink_epd_panels[i];
    return NULL;
}

#define BUSY_TIMEOUT_MS 20000

static void cmd(ink_epd *e, uint8_t c) { e->bus->command(e->bus, c); }
static void dat(ink_epd *e, const uint8_t *d, size_t n) { e->bus->data(e->bus, d, n); }
static void cmd1(ink_epd *e, uint8_t c, uint8_t a) { cmd(e, c); dat(e, &a, 1); }

/* SSD16xx hold BUSY high while working; UC8179 holds it low. */
static void wait_idle(ink_epd *e) {
    bool busy_level = e->panel->controller != INK_EPD_UC8179;
    for (int waited = 0; waited < BUSY_TIMEOUT_MS && e->bus->busy(e->bus) == busy_level; waited += 5)
        e->bus->delay_ms(e->bus, 5);
}

static void hard_reset(ink_epd *e) {
    if (e->bus->power) e->bus->power(e->bus, true);
    e->bus->reset(e->bus, false);
    e->bus->delay_ms(e->bus, 20);
    e->bus->reset(e->bus, true);
    e->bus->delay_ms(e->bus, 4);
    e->bus->reset(e->bus, false);
    e->bus->delay_ms(e->bus, 20);
}

/* Sends rows [y, y + h) of native columns [x, x + w) (x and w multiples of 8). */
static void send_rows(ink_epd *e, const ink_canvas *c, ink_rect n, bool invert) {
    uint8_t row[256];
    for (int y = n.y; y < n.y + n.h; y++) {
        ink_native_row_mono(c, e->rot, e->panel->w, e->panel->h, n.x, y, n.w, row);
        if (invert) for (int i = 0; i < n.w / 8; i++) row[i] = (uint8_t)~row[i];
        dat(e, row, (size_t)n.w / 8);
    }
}

/* ---- SSD168x / SSD1677 ---- */

static void ssd_window(ink_epd *e, ink_rect n) {
    int x1 = n.x + n.w - 1, y1 = n.y + n.h - 1;
    if (e->panel->controller == INK_EPD_SSD1677) {
        uint8_t xr[4] = { (uint8_t)n.x, (uint8_t)(n.x >> 8), (uint8_t)x1, (uint8_t)(x1 >> 8) };
        uint8_t xc[2] = { (uint8_t)n.x, (uint8_t)(n.x >> 8) };
        cmd(e, 0x44); dat(e, xr, 4);
        cmd(e, 0x4E); dat(e, xc, 2);
    } else {
        uint8_t xr[2] = { (uint8_t)(n.x >> 3), (uint8_t)(x1 >> 3) };
        cmd(e, 0x44); dat(e, xr, 2);
        cmd1(e, 0x4E, (uint8_t)(n.x >> 3));
    }
    uint8_t yr[4] = { (uint8_t)n.y, (uint8_t)(n.y >> 8), (uint8_t)y1, (uint8_t)(y1 >> 8) };
    uint8_t yc[2] = { (uint8_t)n.y, (uint8_t)(n.y >> 8) };
    cmd(e, 0x45); dat(e, yr, 4);
    cmd(e, 0x4F); dat(e, yc, 2);
}

static void ssd_wake(ink_epd *e) {
    hard_reset(e);
    wait_idle(e);
    cmd(e, 0x12); /* software reset */
    e->bus->delay_ms(e->bus, 10);
    wait_idle(e);
    int gates = e->panel->h - 1;
    uint8_t out[3] = { (uint8_t)gates, (uint8_t)(gates >> 8), 0x00 };
    cmd(e, 0x01); dat(e, out, 3);     /* driver output control */
    cmd1(e, 0x11, 0x03);              /* data entry: X then Y, both increasing */
    cmd1(e, 0x3C, e->panel->controller == INK_EPD_SSD1677 ? 0x01 : 0x05); /* border waveform */
    cmd1(e, 0x18, 0x80);              /* internal temperature sensor */
    e->awake = true;
}

static void ssd_flush(ink_epd *e, const ink_canvas *c, ink_rect n, bool full) {
    if (!e->awake) ssd_wake(e);
    ssd_window(e, n);
    cmd(e, 0x24);
    send_rows(e, c, n, false);
    if (full) {
        /* Load temperature and the full waveform, drive, power down. */
        cmd1(e, 0x22, 0xF7);
    } else {
        /* Display mode 2: update against the previous frame without a flash. */
        cmd1(e, 0x22, e->panel->controller == INK_EPD_SSD1677 ? 0xFC : 0xFF);
    }
    cmd(e, 0x20);
    wait_idle(e);
    /* The frame just shown becomes the "previous" one for the next update. */
    ssd_window(e, n);
    cmd(e, 0x26);
    send_rows(e, c, n, false);
}

static void ssd_sleep(ink_epd *e) {
    if (!e->awake) return;
    cmd1(e, 0x10, 0x01); /* deep sleep, RAM retained */
    e->awake = false;
}

/* ---- UC8179 ---- */

static void uc_wake(ink_epd *e, bool part) {
    hard_reset(e);
    static const uint8_t power[4] = { 0x07, 0x07, 0x3F, 0x3F }, boost[4] = { 0x17, 0x17, 0x28, 0x17 };
    uint8_t res[4] = { (uint8_t)(e->panel->w >> 8), (uint8_t)e->panel->w, (uint8_t)(e->panel->h >> 8), (uint8_t)e->panel->h };
    cmd(e, 0x01); dat(e, power, 4);
    cmd(e, 0x06); dat(e, boost, 4);
    cmd(e, 0x04); /* power on */
    e->bus->delay_ms(e->bus, 100);
    wait_idle(e);
    cmd1(e, 0x00, 0x1F); /* black/white, waveforms from OTP */
    cmd(e, 0x61); dat(e, res, 4);
    cmd1(e, 0x15, 0x00);
    static const uint8_t vcom[2] = { 0x10, 0x07 };
    cmd(e, 0x50); dat(e, vcom, 2);
    cmd1(e, 0x60, 0x22);
    if (part) {
        cmd1(e, 0xE0, 0x02); /* cascade setting: take the temperature from 0xE5 */
        cmd1(e, 0xE5, 0x6E); /* which selects the fast, non-flashing waveform */
    }
    e->awake = true;
}

static void uc_flush(ink_epd *e, const ink_canvas *c, ink_rect n, bool full) {
    /* The full and fast waveforms are selected at initialisation. */
    static bool part_mode;
    if (!e->awake || part_mode == full) { uc_wake(e, !full); part_mode = !full; }
    if (full) {
        cmd(e, 0x10); /* old data: paper */
        uint8_t white[100];
        memset(white, 0xFF, sizeof white);
        for (int y = 0; y < e->panel->h; y++) dat(e, white, (size_t)e->panel->w / 8);
        cmd(e, 0x13); /* new data, 1 = ink */
        send_rows(e, c, n, true);
    } else {
        int x1 = n.x + n.w - 1, y1 = n.y + n.h - 1;
        uint8_t win[9] = { (uint8_t)(n.x >> 8), (uint8_t)n.x, (uint8_t)(x1 >> 8), (uint8_t)x1,
                           (uint8_t)(n.y >> 8), (uint8_t)n.y, (uint8_t)(y1 >> 8), (uint8_t)y1, 0x01 };
        static const uint8_t vcom[2] = { 0xA9, 0x07 };
        cmd(e, 0x50); dat(e, vcom, 2);
        cmd(e, 0x91); /* partial in */
        cmd(e, 0x90); dat(e, win, 9);
        cmd(e, 0x13);
        send_rows(e, c, n, true);
    }
    cmd(e, 0x12); /* refresh */
    e->bus->delay_ms(e->bus, 100);
    wait_idle(e);
    if (!full) cmd(e, 0x92); /* partial out */
}

static void uc_sleep(ink_epd *e) {
    if (!e->awake) return;
    cmd(e, 0x02); /* power off */
    wait_idle(e);
    cmd1(e, 0x07, 0xA5);
    e->awake = false;
}

/* ---- ink_display ---- */

static void flush(ink_display *d, const ink_canvas *c, ink_rect area, ink_wave wave) {
    ink_epd *e = d->impl;
    const ink_epd_panel *p = e->panel;
    bool full = wave == INK_WAVE_FULL || !e->based || !p->partial;
    ink_rect n = ink_r(0, 0, p->w, p->h);
    if (!full) {
        n = ink_rect_intersect(ink_rot_rect(area, e->rot, p->w, p->h), n);
        if (ink_rect_empty(n)) return;
        /* Controllers address X in whole bytes. */
        int x0 = n.x & ~7, x1 = (n.x + n.w + 7) & ~7;
        if (x1 > ((p->w + 7) & ~7)) x1 = (p->w + 7) & ~7;
        n.x = (int16_t)x0;
        n.w = (int16_t)(x1 - x0);
    } else {
        n.w = (int16_t)((p->w + 7) & ~7);
    }
    if (p->controller == INK_EPD_UC8179) uc_flush(e, c, n, full);
    else ssd_flush(e, c, n, full);
    e->based = true;
}

static void sleep_panel(ink_display *d) {
    ink_epd *e = d->impl;
    if (e->panel->controller == INK_EPD_UC8179) uc_sleep(e);
    else ssd_sleep(e);
    if (e->bus->power) e->bus->power(e->bus, false);
    /* A panel that loses power also loses the frame it would update against. */
    if (e->bus->power) e->based = false;
}

void ink_epd_init(ink_epd *e, const ink_epd_panel *panel, ink_epd_bus *bus, ink_rot rot) {
    memset(e, 0, sizeof *e);
    e->panel = panel;
    e->bus = bus;
    e->rot = rot;
    bool turned = rot == INK_ROT_90 || rot == INK_ROT_270;
    e->display.w = turned ? panel->h : panel->w;
    e->display.h = turned ? panel->w : panel->h;
    e->display.dpi = panel->dpi;
    e->display.fmt = INK_FMT_MONO1;
    e->display.caps = panel->partial ? INK_CAP_PARTIAL : 0;
    e->display.flush = flush;
    e->display.sleep = sleep_panel;
    e->display.impl = e;
}
