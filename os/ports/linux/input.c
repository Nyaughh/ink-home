/* Keys and touch from every /dev/input/event* device. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "port.h"

#define MAX_DEVICES 8
#define HOLD_MS 600

volatile int ink_quit;

static struct {
    struct pollfd fds[MAX_DEVICES];
    int count;
    /* touch */
    ink_touch gesture;
    int touch_fd;
    int min_x, max_x, min_y, max_y;
    int raw_x, raw_y;
    bool contact, touch_dirty;
    int native_w, native_h;
    ink_rot rot;
    /* keys */
    int key_code;
    int64_t key_down_ms;
} in = { .touch_fd = -1 };

static int64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static bool has_bit(const unsigned long *bits, int bit) {
    return bits[bit / (8 * (int)sizeof(long))] >> (bit % (8 * (int)sizeof(long))) & 1;
}

void ink_input_open(int native_w, int native_h, ink_rot rot, int dpi) {
    in.native_w = native_w;
    in.native_h = native_h;
    in.rot = rot;
    ink_touch_init(&in.gesture, dpi);
    DIR *d = opendir("/dev/input");
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && in.count < MAX_DEVICES) {
        if (strncmp(e->d_name, "event", 5)) continue;
        char path[300];
        snprintf(path, sizeof path, "/dev/input/%s", e->d_name);
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        unsigned long abs_bits[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = { 0 };
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs_bits), abs_bits);
        bool mt = has_bit(abs_bits, ABS_MT_POSITION_X);
        if (in.touch_fd < 0 && (mt || has_bit(abs_bits, ABS_X))) {
            struct input_absinfo ax, ay;
            if (ioctl(fd, EVIOCGABS(mt ? ABS_MT_POSITION_X : ABS_X), &ax) == 0 &&
                ioctl(fd, EVIOCGABS(mt ? ABS_MT_POSITION_Y : ABS_Y), &ay) == 0 && ax.maximum > ax.minimum) {
                in.touch_fd = fd;
                in.min_x = ax.minimum; in.max_x = ax.maximum;
                in.min_y = ay.minimum; in.max_y = ay.maximum;
            }
        }
        in.fds[in.count].fd = fd;
        in.fds[in.count].events = POLLIN;
        in.count++;
    }
    closedir(d);
}

static ink_key map_key(int code) {
    switch (code) {
    case KEY_UP: return INK_KEY_UP;
    case KEY_DOWN: return INK_KEY_DOWN;
    case KEY_LEFT: return INK_KEY_LEFT;
    case KEY_RIGHT: return INK_KEY_RIGHT;
    case KEY_ENTER: case KEY_KPENTER: case KEY_SPACE: case KEY_SELECT: case KEY_OK: return INK_KEY_SELECT;
    case KEY_ESC: case KEY_BACKSPACE: case KEY_BACK: return INK_KEY_BACK;
    case KEY_HOME: case KEY_HOMEPAGE: case KEY_MENU: return INK_KEY_HOME;
    case KEY_PAGEUP: case KEY_PREVIOUS: case KEY_F23: case KEY_VOLUMEUP: return INK_KEY_PAGE_PREV;
    case KEY_PAGEDOWN: case KEY_NEXT: case KEY_F24: case KEY_VOLUMEDOWN: return INK_KEY_PAGE_NEXT;
    case KEY_POWER: case KEY_SLEEP: return INK_KEY_POWER;
    default: return INK_KEY_NONE;
    }
}

static bool touch_sample(ink_event *out) {
    if (in.max_x <= in.min_x || in.max_y <= in.min_y) return false;
    int x = (int)((int64_t)(in.raw_x - in.min_x) * (in.native_w - 1) / (in.max_x - in.min_x));
    int y = (int)((int64_t)(in.raw_y - in.min_y) * (in.native_h - 1) / (in.max_y - in.min_y));
    ink_rot_point_inv(&x, &y, in.rot, in.native_w, in.native_h);
    return ink_touch_feed(&in.gesture, in.contact, x, y, now_ms(), out);
}

static bool handle(int fd, const struct input_event *e, ink_event *out) {
    if (e->type == EV_KEY && e->code == BTN_TOUCH && fd == in.touch_fd) {
        in.contact = e->value != 0;
        in.touch_dirty = true;
    } else if (e->type == EV_KEY) {
        ink_key k = map_key(e->code);
        if (!k) return false;
        if (e->value == 1) {
            in.key_code = e->code;
            in.key_down_ms = now_ms();
        } else if (e->value == 0 && in.key_code == e->code) {
            /* Report on release so a hold is known from a press. */
            *out = (ink_event){ .type = INK_EV_KEY, .key = (uint8_t)k, .held = now_ms() - in.key_down_ms >= HOLD_MS };
            in.key_code = 0;
            return true;
        }
    } else if (e->type == EV_ABS && fd == in.touch_fd) {
        if (e->code == ABS_MT_POSITION_X || e->code == ABS_X) in.raw_x = e->value;
        else if (e->code == ABS_MT_POSITION_Y || e->code == ABS_Y) in.raw_y = e->value;
        else if (e->code == ABS_MT_TRACKING_ID) in.contact = e->value >= 0;
        else return false;
        in.touch_dirty = true;
    } else if (e->type == EV_SYN && e->code == SYN_REPORT && fd == in.touch_fd && in.touch_dirty) {
        in.touch_dirty = false;
        return touch_sample(out);
    }
    return false;
}

bool ink_input_wait(ink_event *ev, int timeout_ms) {
    int64_t deadline = timeout_ms < 0 ? -1 : now_ms() + timeout_ms;
    for (;;) {
        if (ink_quit) { *ev = (ink_event){ .type = INK_EV_QUIT }; return true; }
        int wait = deadline < 0 ? -1 : (int)(deadline - now_ms());
        if (deadline >= 0 && wait < 0) wait = 0;
        /* While a finger is down, wake often enough to notice a hold. */
        if (in.gesture.down && (wait < 0 || wait > 50)) wait = 50;
        int n = poll(in.fds, (nfds_t)in.count, wait);
        if (n < 0 && errno != EINTR) return false;
        for (int i = 0; n > 0 && i < in.count; i++) {
            if (!(in.fds[i].revents & POLLIN)) continue;
            struct input_event e;
            while (read(in.fds[i].fd, &e, sizeof e) == (ssize_t)sizeof e)
                if (handle(in.fds[i].fd, &e, ev)) return true;
        }
        if (in.gesture.down && touch_sample(ev)) return true;
        if (deadline >= 0 && now_ms() >= deadline) return false;
        if (!in.count && deadline < 0) { /* nothing to wait on */
            struct timespec t = { 1, 0 };
            nanosleep(&t, NULL);
        }
    }
}

void ink_input_drain(void) {
    struct input_event e;
    for (int i = 0; i < in.count; i++)
        while (read(in.fds[i].fd, &e, sizeof e) > 0) {}
    in.key_code = 0;
    in.contact = false;
    in.gesture.down = false;
}
