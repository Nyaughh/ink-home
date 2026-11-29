/* Desktop simulator. Runs the real shell against a virtual panel so screens
 * can be checked without hardware.
 *
 *   inkos-sim --size 800x480 --dpi 124 --books ./books --data ./state \
 *             --script "key down; key select; shot library.png"
 *
 * Without --script, and when built with SDL2, it opens a window: arrow keys
 * move, Enter selects, Esc goes back, PageUp/PageDown turn pages, H is Home,
 * P is the power key, and the mouse is the touchscreen.
 *
 * Script commands: key <name> [hold] | tap X Y | hold X Y | swipe <dir> |
 * wait <seconds> | shot <file.png> | log. Time is simulated, so scripts are
 * reproducible. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ink/data.h"
#include "ink/shell.h"
#include "png.h"

#ifdef INK_SIM_SDL
#include <SDL.h>
#endif

static struct {
    ink_display display;
    ink_platform platform;
    int64_t now_ms, wall_s;
    int battery;
    bool touch, verbose, no_partial;
    int flushes, fulls;
#ifdef INK_SIM_SDL
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    ink_touch gesture;
#endif
} sim;

static void present(const ink_canvas *c);

static void flush(ink_display *d, const ink_canvas *c, ink_rect area, ink_wave wave) {
    static const char *const names[] = { "full", "partial", "fast" };
    sim.flushes++;
    if (wave == INK_WAVE_FULL) sim.fulls++;
    if (sim.verbose) printf("flush %-7s %4d,%-4d %4dx%-4d\n", names[wave], area.x, area.y, area.w, area.h);
    present(c);
}

static int64_t now_ms(ink_platform *p) { return sim.now_ms; }
static int64_t wall_s(ink_platform *p) { return sim.wall_s + sim.now_ms / 1000; }
static bool set_wall_s(ink_platform *p, int64_t s) { sim.wall_s = s - sim.now_ms / 1000; return true; }
static bool battery(ink_platform *p, int *percent, bool *charging) {
    if (sim.battery < 0) return false;
    *percent = sim.battery;
    *charging = false;
    return true;
}

#ifdef INK_SIM_SDL
static void present(const ink_canvas *c) {
    if (!sim.window) return;
    uint32_t *pixels;
    int pitch;
    if (SDL_LockTexture(sim.texture, NULL, (void **)&pixels, &pitch) != 0) return;
    for (int y = 0; y < c->h; y++)
        for (int x = 0; x < c->w; x++) {
            uint32_t v = ink_get(c, x, y);
            pixels[y * (pitch / 4) + x] = 0xFF000000u | v << 16 | v << 8 | v;
        }
    SDL_UnlockTexture(sim.texture);
    SDL_RenderCopy(sim.renderer, sim.texture, NULL, NULL);
    SDL_RenderPresent(sim.renderer);
}

static bool wait_event(ink_platform *p, ink_event *ev, int timeout_ms) {
    uint32_t start = SDL_GetTicks();
    for (;;) {
        SDL_Event e;
        int left = timeout_ms < 0 ? 50 : timeout_ms - (int)(SDL_GetTicks() - start);
        if (left < 0) left = 0;
        bool got = SDL_WaitEventTimeout(&e, left > 50 ? 50 : left) != 0;
        sim.now_ms = SDL_GetTicks();
        *ev = (ink_event){ 0 };
        if (got && e.type == SDL_QUIT) { ev->type = INK_EV_QUIT; return true; }
        if (got && e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_EXPOSED) present(ink_shell_frame());
        if (got && e.type == SDL_KEYDOWN && !e.key.repeat) {
            ink_key k = INK_KEY_NONE;
            switch (e.key.keysym.sym) {
            case SDLK_UP: k = INK_KEY_UP; break;
            case SDLK_DOWN: k = INK_KEY_DOWN; break;
            case SDLK_LEFT: k = INK_KEY_LEFT; break;
            case SDLK_RIGHT: k = INK_KEY_RIGHT; break;
            case SDLK_RETURN: case SDLK_SPACE: k = INK_KEY_SELECT; break;
            case SDLK_ESCAPE: case SDLK_BACKSPACE: k = INK_KEY_BACK; break;
            case SDLK_PAGEUP: k = INK_KEY_PAGE_PREV; break;
            case SDLK_PAGEDOWN: k = INK_KEY_PAGE_NEXT; break;
            case SDLK_h: k = INK_KEY_HOME; break;
            case SDLK_p: k = INK_KEY_POWER; break;
            case SDLK_q: ev->type = INK_EV_QUIT; return true;
            default: break;
            }
            if (k) { ev->type = INK_EV_KEY; ev->key = (uint8_t)k; return true; }
        }
        if (got && (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP)) {
            if (ink_touch_feed(&sim.gesture, e.type == SDL_MOUSEBUTTONDOWN, e.button.x, e.button.y, sim.now_ms, ev)) return true;
        } else if (got && e.type == SDL_MOUSEMOTION && sim.gesture.down) {
            if (ink_touch_feed(&sim.gesture, true, e.motion.x, e.motion.y, sim.now_ms, ev)) return true;
        } else if (sim.gesture.down) {
            if (ink_touch_feed(&sim.gesture, true, sim.gesture.x, sim.gesture.y, sim.now_ms, ev)) return true;
        }
        if (timeout_ms >= 0 && (int)(SDL_GetTicks() - start) >= timeout_ms) return false;
    }
}
#else
static void present(const ink_canvas *c) { (void)c; }
static bool wait_event(ink_platform *p, ink_event *ev, int timeout_ms) {
    ev->type = INK_EV_QUIT; /* headless builds only run scripts */
    return true;
}
#endif

static ink_key key_named(const char *s) {
    static const char *const names[] = { "", "up", "down", "left", "right", "select", "back", "home", "prev", "next", "power" };
    for (int i = 1; i <= INK_KEY_POWER; i++)
        if (!strcmp(s, names[i])) return (ink_key)i;
    return INK_KEY_NONE;
}

/* The simulated suspend returns at once: the next script command wakes it. */
static void suspend(ink_platform *p) {
    if (sim.verbose) printf("suspend\n");
}

static bool run_script(char *script) {
    for (char *cmd = strtok(script, ";\n"); cmd; cmd = strtok(NULL, ";\n")) {
        char op[16] = "", a[200] = "", b[32] = "";
        if (sscanf(cmd, " %15s %199s %31s", op, a, b) < 1) continue;
        ink_event ev = { 0 };
        if (!strcmp(op, "key")) {
            ev.type = INK_EV_KEY;
            ev.key = (uint8_t)key_named(a);
            ev.held = !strcmp(b, "hold");
            if (!ev.key) { fprintf(stderr, "unknown key: %s\n", a); return false; }
        } else if (!strcmp(op, "tap") || !strcmp(op, "hold")) {
            ev.type = op[0] == 't' ? INK_EV_TAP : INK_EV_HOLD;
            ev.x = (int16_t)atoi(a);
            ev.y = (int16_t)atoi(b);
        } else if (!strcmp(op, "swipe")) {
            ev.type = INK_EV_SWIPE;
            ev.dir = (uint8_t)(!strcmp(a, "left") ? INK_DIR_LEFT : !strcmp(a, "right") ? INK_DIR_RIGHT
                               : !strcmp(a, "up") ? INK_DIR_UP : INK_DIR_DOWN);
            ev.x = (int16_t)(sim.display.w / 2);
            ev.y = (int16_t)(sim.display.h / 2);
        } else if (!strcmp(op, "wait")) {
            sim.now_ms += (int64_t)(atof(a) * 1000);
        } else if (!strcmp(op, "shot")) {
            ink_shell_render();
            if (!ink_png_write(a, ink_shell_frame())) { fprintf(stderr, "cannot write %s\n", a); return false; }
            continue;
        } else if (!strcmp(op, "log")) {
            printf("flushes=%d full=%d\n", sim.flushes, sim.fulls);
            continue;
        } else {
            fprintf(stderr, "unknown command: %s\n", op);
            return false;
        }
        ink_shell_render();
        sim.now_ms += 100;
        if (!ink_shell_handle(&ev)) return true;
        ink_shell_render();
    }
    return true;
}

int main(int argc, char **argv) {
    int w = 800, h = 480, dpi = 124;
    const char *books = "books", *data = "sim-state", *fmt = "mono", *time_arg = "2026-11-29T14:05";
    char *script = NULL;
    sim.battery = 82;
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i], *val = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(arg, "--size")) { sscanf(val, "%dx%d", &w, &h); i++; }
        else if (!strcmp(arg, "--dpi")) { dpi = atoi(val); i++; }
        else if (!strcmp(arg, "--fmt")) { fmt = val; i++; }
        else if (!strcmp(arg, "--books")) { books = val; i++; }
        else if (!strcmp(arg, "--data")) { data = val; i++; }
        else if (!strcmp(arg, "--script")) { script = argv[++i]; }
        else if (!strcmp(arg, "--time")) { time_arg = val; i++; }
        else if (!strcmp(arg, "--battery")) { sim.battery = atoi(val); i++; }
        else if (!strcmp(arg, "--no-partial")) sim.no_partial = true;
        else if (!strcmp(arg, "--verbose")) sim.verbose = true;
        else {
            fprintf(stderr, "usage: %s [--size WxH] [--dpi N] [--fmt mono|gray] [--books DIR] [--data DIR]\n"
                            "          [--time YYYY-MM-DDTHH:MM|none] [--battery PCT|-1] [--no-partial]\n"
                            "          [--verbose] [--script \"cmd; cmd\"]\n", argv[0]);
            return 2;
        }
    }
    ink_date d = { 0 };
    if (sscanf(time_arg, "%d-%d-%dT%d:%d", &d.year, &d.month, &d.day, &d.hour, &d.minute) == 5) sim.wall_s = ink_date_to(&d);

    sim.display = (ink_display){ .w = (int16_t)w, .h = (int16_t)h, .dpi = (int16_t)dpi,
                                 .fmt = !strcmp(fmt, "gray") ? INK_FMT_GRAY8 : INK_FMT_MONO1,
                                 .caps = (sim.no_partial ? 0 : INK_CAP_PARTIAL) | (!strcmp(fmt, "gray") ? INK_CAP_GRAY : 0),
                                 .flush = flush };
    sim.platform = (ink_platform){ .board = "Simulator", .books_dir = books, .data_dir = data, .display = &sim.display,
                                   .wait_event = wait_event, .now_ms = now_ms, .wall_s = wall_s, .set_wall_s = set_wall_s,
                                   .battery = battery, .suspend = suspend };
    if (script) {
        if (!ink_shell_init(&sim.platform)) { fprintf(stderr, "shell failed to start\n"); return 1; }
        bool ok = run_script(script);
        ink_shell_close();
        return ok ? 0 : 1;
    }
#ifdef INK_SIM_SDL
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    sim.window = SDL_CreateWindow("Ink OS", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, 0);
    sim.renderer = SDL_CreateRenderer(sim.window, -1, 0);
    sim.texture = SDL_CreateTexture(sim.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    ink_touch_init(&sim.gesture, dpi);
    sim.platform.suspend = NULL; /* wait for a key on the sleep screen */
    ink_shell_run(&sim.platform);
    SDL_Quit();
    return 0;
#else
    fprintf(stderr, "Built without SDL2: pass --script. See the comment at the top of ports/sim/sim.c.\n");
    return 2;
#endif
}
