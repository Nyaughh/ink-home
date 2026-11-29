/* SPI e-paper on a Linux board (Raspberry Pi with a panel HAT and the like):
 * spidev for data, the GPIO character device for DC, RST and BUSY. */
#include <fcntl.h>
#include <linux/gpio.h>
#include <linux/spi/spidev.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "ink_epd.h"
#include "port.h"

static struct {
    ink_epd epd;
    ink_epd_bus bus;
    int spi, dc, rst, busy, power;
} s = { .spi = -1, .dc = -1, .rst = -1, .busy = -1, .power = -1 };

/* The first version of the GPIO character device interface: it is in every
 * kernel since 4.8, including the old vendor kernels e-readers ship. */
static int line_request(int chip, int offset, bool output, const char *name) {
    struct gpiohandle_request req;
    memset(&req, 0, sizeof req);
    req.lineoffsets[0] = (uint32_t)offset;
    req.lines = 1;
    req.flags = output ? GPIOHANDLE_REQUEST_OUTPUT : GPIOHANDLE_REQUEST_INPUT;
    snprintf(req.consumer_label, sizeof req.consumer_label, "inkos-%s", name);
    if (ioctl(chip, GPIO_GET_LINEHANDLE_IOCTL, &req) != 0) { perror(name); return -1; }
    return req.fd;
}

static void line_set(int fd, bool high) {
    struct gpiohandle_data v = { .values = { high } };
    if (fd >= 0) ioctl(fd, GPIOHANDLE_SET_LINE_VALUES_IOCTL, &v);
}

static void spi_write(const uint8_t *d, size_t n) {
    while (n) {
        size_t chunk = n > 4096 ? 4096 : n; /* spidev's default bufsiz */
        if (write(s.spi, d, chunk) != (ssize_t)chunk) { perror("spi write"); return; }
        d += chunk;
        n -= chunk;
    }
}

static void bus_command(ink_epd_bus *b, uint8_t c) { line_set(s.dc, false); spi_write(&c, 1); }
static void bus_data(ink_epd_bus *b, const uint8_t *d, size_t n) { line_set(s.dc, true); spi_write(d, n); }
static void bus_reset(ink_epd_bus *b, bool asserted) { line_set(s.rst, !asserted); }
static bool bus_busy(ink_epd_bus *b) {
    struct gpiohandle_data v = { .values = { 0 } };
    return ioctl(s.busy, GPIOHANDLE_GET_LINE_VALUES_IOCTL, &v) == 0 && v.values[0];
}
static void bus_delay(ink_epd_bus *b, int ms) {
    struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&t, NULL);
}
static void bus_power(ink_epd_bus *b, bool on) { line_set(s.power, on); }

ink_display *ink_spi_epd_open(const ink_config *c) {
    const ink_epd_panel *panel = ink_epd_find(c->epd_panel);
    if (!panel) {
        fprintf(stderr, "inkos: unknown epd_panel '%s'. Known panels:\n", c->epd_panel);
        for (int i = 0; i < ink_epd_panel_count; i++) fprintf(stderr, "  %s\n", ink_epd_panels[i].name);
        return NULL;
    }
    s.spi = open(c->spi, O_RDWR | O_CLOEXEC);
    if (s.spi < 0) { perror(c->spi); return NULL; }
    uint8_t mode = SPI_MODE_0, bits = 8;
    uint32_t hz = (uint32_t)c->spi_hz;
    if (ioctl(s.spi, SPI_IOC_WR_MODE, &mode) != 0 || ioctl(s.spi, SPI_IOC_WR_BITS_PER_WORD, &bits) != 0 ||
        ioctl(s.spi, SPI_IOC_WR_MAX_SPEED_HZ, &hz) != 0) {
        perror("spi setup");
        return NULL;
    }
    int chip = open(c->gpiochip, O_RDWR | O_CLOEXEC);
    if (chip < 0) { perror(c->gpiochip); return NULL; }
    s.dc = line_request(chip, c->pin_dc, true, "dc");
    s.rst = line_request(chip, c->pin_rst, true, "rst");
    s.busy = line_request(chip, c->pin_busy, false, "busy");
    if (c->pin_power >= 0) s.power = line_request(chip, c->pin_power, true, "power");
    close(chip);
    if (s.dc < 0 || s.rst < 0 || s.busy < 0) return NULL;
    s.bus = (ink_epd_bus){ .command = bus_command, .data = bus_data, .reset = bus_reset, .busy = bus_busy,
                           .delay_ms = bus_delay, .power = c->pin_power >= 0 ? bus_power : NULL };
    ink_epd_init(&s.epd, panel, &s.bus, (ink_rot)(c->rotate / 90 & 3));
    return &s.epd.display;
}
