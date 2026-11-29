/* Ink OS on Linux. On an Ink OS image this is the system's whole interface,
 * started by init on the console; it also runs on any Linux with a
 * framebuffer for development.
 *
 *   inkos [-c /etc/inkos.conf] [key=value ...]
 *
 * Configuration keys are listed in ink_config_load below and documented in
 * os/docs/porting.md. */
#include <fcntl.h>
#include <linux/kd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "ink/shell.h"
#include "port.h"

static ink_config config;

static void set_key(ink_config *c, const char *k, const char *v) {
#define STR(name) if (!strcmp(k, #name)) { snprintf(c->name, sizeof c->name, "%s", v); return; }
#define INT(name) if (!strcmp(k, #name)) { c->name = atoi(v); return; }
    STR(display) STR(fb) INT(rotate) INT(dpi) STR(epd_panel) STR(spi) INT(spi_hz) STR(gpiochip)
    INT(pin_dc) INT(pin_rst) INT(pin_busy) INT(pin_power) INT(touch_rotate) STR(books) STR(data)
    STR(board) STR(suspend)
#undef STR
#undef INT
    fprintf(stderr, "inkos: unknown setting '%s'\n", k);
}

static void set_pair(ink_config *c, char *pair) {
    char *eq = strchr(pair, '=');
    if (!eq) return;
    *eq = 0;
    char *k = pair, *v = eq + 1;
    while (*k == ' ' || *k == '\t') k++;
    for (char *e = eq; e > k && (e[-1] == ' ' || e[-1] == '\t');) *--e = 0;
    while (*v == ' ' || *v == '\t') v++;
    for (size_t n = strlen(v); n && (v[n - 1] == '\n' || v[n - 1] == '\r' || v[n - 1] == ' ');) v[--n] = 0;
    set_key(c, k, v);
}

void ink_config_load(ink_config *c, const char *path) {
    *c = (ink_config){ .display = "fbdev", .fb = "/dev/fb0", .spi = "/dev/spidev0.0", .spi_hz = 4000000,
                       .gpiochip = "/dev/gpiochip0", .pin_dc = 25, .pin_rst = 17, .pin_busy = 24, .pin_power = -1,
                       .touch_rotate = -1, .books = "/books", .data = "/var/lib/inkos", .board = "Linux device",
                       .suspend = "mem" };
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f))
        if (line[0] != '#') set_pair(c, line);
    fclose(f);
}

static bool wait_event(ink_platform *p, ink_event *ev, int timeout_ms) { return ink_input_wait(ev, timeout_ms); }

static int64_t now_ms(ink_platform *p) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int64_t wall_s(ink_platform *p) {
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    return (int64_t)t + tm.tm_gmtoff;
}

static bool set_wall_s(ink_platform *p, int64_t local_s) {
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    struct timespec ts = { (time_t)(local_s - tm.tm_gmtoff), 0 };
    if (clock_settime(CLOCK_REALTIME, &ts) != 0) return false;
    /* Keep it across power cycles where there is a hardware clock. */
    if (system("hwclock -w -u 2>/dev/null") != 0) { /* no RTC: nothing to do */ }
    return true;
}

static bool battery(ink_platform *p, int *percent, bool *charging) {
    static char found[160]; /* remembered power supply directory; "-" = none */
    static const char *const names[] = { "battery", "BAT0", "BAT1", "mc13892_bat", "bd71827_bat", "max170xx_battery",
                                         "rn5t618-battery", "axp20x-battery", "cw2015-battery" };
    char path[200], text[32];
    if (!found[0]) {
        snprintf(found, sizeof found, "-");
        for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
            snprintf(path, sizeof path, "/sys/class/power_supply/%s/capacity", names[i]);
            if (access(path, R_OK) == 0) { snprintf(found, sizeof found, "/sys/class/power_supply/%s", names[i]); break; }
        }
    }
    if (found[0] == '-') return false;
    snprintf(path, sizeof path, "%s/capacity", found);
    FILE *f = fopen(path, "r");
    if (!f) return false;
    bool ok = fscanf(f, "%d", percent) == 1;
    fclose(f);
    *charging = false;
    snprintf(path, sizeof path, "%s/status", found);
    if ((f = fopen(path, "r"))) {
        if (fgets(text, sizeof text, f)) *charging = !strncmp(text, "Charging", 8);
        fclose(f);
    }
    return ok;
}

static void suspend(ink_platform *p) {
    bool slept = false;
    if (strcmp(config.suspend, "none")) {
        sync();
        FILE *f = fopen("/sys/power/state", "w");
        if (f) {
            slept = fputs(config.suspend, f) >= 0;
            slept = fclose(f) == 0 && slept; /* the write returns after resume */
        }
    }
    if (slept) {
        ink_input_drain(); /* the key that woke us is not a command */
    } else {
        ink_event ev;
        while (!ink_input_wait(&ev, -1)) {}
        if (ev.type == INK_EV_QUIT) ink_quit = 1;
    }
}

static void on_signal(int sig) { ink_quit = 1; }

/* Stop the kernel console drawing over the panel. */
static void take_console(bool take) {
    int tty = open("/dev/tty0", O_RDWR | O_CLOEXEC);
    if (tty < 0) return;
    ioctl(tty, KDSETMODE, take ? KD_GRAPHICS : KD_TEXT);
    close(tty);
}

int main(int argc, char **argv) {
    const char *path = "/etc/inkos.conf";
    int first = 1;
    if (argc >= 3 && !strcmp(argv[1], "-c")) { path = argv[2]; first = 3; }
    ink_config_load(&config, path);
    for (int i = first; i < argc; i++) set_pair(&config, argv[i]);
    if (config.rotate % 90) { fprintf(stderr, "inkos: rotate must be 0, 90, 180 or 270\n"); return 2; }

    struct sigaction sa = { .sa_handler = on_signal };
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    bool fbdev = !strcmp(config.display, "fbdev");
    ink_display *display = fbdev ? ink_fb_open(&config) : ink_spi_epd_open(&config);
    if (!display) return 1;
    if (fbdev) take_console(true);

    ink_rot rot = (ink_rot)(config.rotate / 90 & 3);
    bool turned = rot == INK_ROT_90 || rot == INK_ROT_270;
    ink_rot touch_rot = config.touch_rotate < 0 ? rot : (ink_rot)(config.touch_rotate / 90 & 3);
    ink_input_open(turned ? display->h : display->w, turned ? display->w : display->h, touch_rot, display->dpi);

    ink_platform platform = { .board = config.board, .books_dir = config.books, .data_dir = config.data,
                              .display = display, .wait_event = wait_event, .now_ms = now_ms, .wall_s = wall_s,
                              .set_wall_s = geteuid() == 0 ? set_wall_s : NULL, .battery = battery,
                              .suspend = suspend };
    ink_shell_run(&platform);
    if (fbdev) take_console(false);
    return 0;
}
