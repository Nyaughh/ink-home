/* Ink OS tests. Plain C, no framework: each CHECK prints on failure and the
 * process exits nonzero if any failed.
 *
 *   inkos-tests <path to os/tests>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ink/book.h"
#include "ink/data.h"
#include "ink/shell.h"
#include "ink/ui.h"
#include "ink_epd.h"

static int failures, checks;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_INT(a, b) do { long va_ = (long)(a), vb_ = (long)(b); checks++; \
    if (va_ != vb_) { failures++; printf("FAIL %s:%d: %s = %ld, expected %ld\n", __FILE__, __LINE__, #a, va_, vb_); } } while (0)

static char fixtures[300], tmp[300];

static char *slurp(const char *path, long *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *len = ftell(f);
    rewind(f);
    char *data = malloc((size_t)*len + 1);
    if (fread(data, 1, (size_t)*len, f) != (size_t)*len) { free(data); fclose(f); return NULL; }
    data[*len] = 0;
    fclose(f);
    return data;
}

/* ---- gfx ---- */

static void test_gfx(void) {
    uint8_t a[13 * 20], b[13 * 20];
    ink_canvas ca, cb;
    ink_canvas_init(&ca, a, 100, 20, INK_FMT_MONO1);
    ink_canvas_init(&cb, b, 100, 20, INK_FMT_MONO1);
    ink_clear(&ca, INK_WHITE);
    ink_clear(&cb, INK_WHITE);
    CHECK(ink_rect_empty(ink_diff(&ca, &cb)));
    ink_fill(&ca, ink_r(7, 3, 20, 5), INK_BLACK);
    CHECK_INT(ink_get(&ca, 6, 3), INK_WHITE);
    CHECK_INT(ink_get(&ca, 7, 3), INK_BLACK);
    CHECK_INT(ink_get(&ca, 26, 7), INK_BLACK);
    CHECK_INT(ink_get(&ca, 27, 7), INK_WHITE);
    CHECK_INT(ink_get(&ca, 7, 8), INK_WHITE);
    ink_rect d = ink_diff(&ca, &cb);
    /* Columns are found to the byte on one-bit canvases. */
    CHECK(d.x <= 7 && d.x + d.w >= 27 && d.y == 3 && d.h == 5);
    ink_fill(&ca, ink_r(-5, -5, 300, 300), INK_WHITE); /* clipped, not a crash */
    CHECK(ink_rect_empty(ink_diff(&ca, &cb)));
    ink_invert(&ca, ink_r(98, 18, 10, 10));
    CHECK_INT(ink_get(&ca, 99, 19), INK_BLACK);
    CHECK_INT(ink_get(&ca, 97, 19), INK_WHITE);

    /* Rotation: a rectangle drawn on the interface lands where ink_rot_rect says. */
    for (int rot = 0; rot < 4; rot++) {
        int nw = rot & 1 ? 20 : 100, nh = rot & 1 ? 100 : 20;
        ink_clear(&ca, INK_WHITE);
        ink_rect r = ink_r(10, 4, 30, 6);
        ink_fill(&ca, r, INK_BLACK);
        ink_rect n = ink_rot_rect(r, (ink_rot)rot, nw, nh);
        int inside = 0, total = 0;
        uint8_t row[16];
        for (int y = 0; y < nh; y++) {
            ink_native_row_mono(&ca, (ink_rot)rot, nw, nh, 0, y, nw, row);
            for (int x = 0; x < nw; x++) {
                bool black = !(row[x >> 3] & (0x80 >> (x & 7)));
                total += black;
                inside += black && ink_rect_has(n, x, y);
            }
        }
        CHECK_INT(total, 180);
        CHECK_INT(inside, 180);
        int px = n.x, py = n.y; /* a native corner maps back inside the rectangle */
        ink_rot_point_inv(&px, &py, (ink_rot)rot, nw, nh);
        CHECK(ink_rect_has(r, px, py));
    }
}

/* ---- fonts ---- */

static void test_fonts(void) {
    const ink_pack *packs;
    int n = ink_packs_builtin(&packs);
    CHECK_INT(n, 5);
    for (int i = 0; i < n; i++) {
        CHECK_INT(packs[i].face_count, INK_FACE_COUNT);
        CHECK(ink_text_width(&packs[i], INK_FACE_BODY, "Library", -1) > 20 * packs[i].scale_pct / 100);
        CHECK(ink_face_line(&packs[i], INK_FACE_DISPLAY) > ink_face_line(&packs[i], INK_FACE_META));
        /* Unknown code points fall back to the replacement glyph, not nothing. */
        CHECK(ink_text_width(&packs[i], INK_FACE_BODY, "\xE4\xB8\xAD", -1) > 0);
    }
    CHECK_INT(ink_packs_pick(124 * 100 / 160, 1)->scale_pct, 75);
    CHECK_INT(ink_packs_pick(100, 1)->scale_pct, 100);
    CHECK_INT(ink_packs_pick(190, 2)->scale_pct, 150);
    CHECK_INT(ink_packs_pick(190, 2)->bpp, 2);
    CHECK_INT(ink_packs_pick(190, 1)->bpp, 1);
    CHECK_INT(ink_packs_pick(300, 2)->scale_pct, 200);
    CHECK_INT(ink_packs_pick(40, 1)->scale_pct, 75);
    const char *s = "a\xC3\xA9\xE2\x80\x94\xFFz", *end = s + strlen(s);
    CHECK_INT(ink_utf8_next(&s, end), 'a');
    CHECK_INT(ink_utf8_next(&s, end), 0xE9);
    CHECK_INT(ink_utf8_next(&s, end), 0x2014);
    CHECK_INT(ink_utf8_next(&s, end), 0xFFFD);
    CHECK_INT(ink_utf8_next(&s, end), 'z');
    const ink_pack *p = ink_packs_pick(100, 1);
    const char *text = "one two three four";
    int cut = ink_text_break(p, INK_FACE_BODY, text, (int)strlen(text), ink_text_width(p, INK_FACE_BODY, "one two th", -1));
    CHECK_INT(cut, 7); /* breaks at the space before "three" */
}

/* ---- dates ---- */

static void test_dates(void) {
    ink_date d = { .year = 2026, .month = 11, .day = 29, .hour = 14, .minute = 5 };
    int64_t s = ink_date_to(&d);
    CHECK_INT(s, 1795961100);
    ink_date r = ink_date_from(s);
    CHECK(r.year == 2026 && r.month == 11 && r.day == 29 && r.hour == 14 && r.minute == 5);
    CHECK_INT(r.weekday, 6); /* a Sunday */
    r = ink_date_from(0);
    CHECK(r.year == 1970 && r.month == 1 && r.day == 1 && r.weekday == 3);
    d = (ink_date){ .year = 2024, .month = 2, .day = 29 };
    r = ink_date_from(ink_date_to(&d) + 86400);
    CHECK(r.month == 3 && r.day == 1);
    CHECK_INT(ink_days_in_month(2024, 2), 29);
    CHECK_INT(ink_days_in_month(2100, 2), 28);
}

/* ---- data ---- */

static void test_data(void) {
    char dir[320];
    snprintf(dir, sizeof dir, "%s/data", tmp);
    ink_data_init(dir);
    ink_settings s;
    ink_settings_load(&s);
    CHECK_INT(s.text_size, 1);
    s.text_size = 3;
    s.goal_min = 45;
    snprintf(s.current, sizeof s.current, "/books/A book = with equals.epub");
    CHECK(ink_settings_save(&s));
    ink_settings again;
    ink_settings_load(&again);
    CHECK_INT(again.text_size, 3);
    CHECK_INT(again.goal_min, 45);
    CHECK(!strcmp(again.current, s.current));

    ink_stats st;
    ink_stats_load(&st);
    for (int day = 100; day < 100 + INK_STATS_DAYS + 5; day++) ink_stats_add(&st, day, 1500);
    ink_stats_add(&st, 100 + INK_STATS_DAYS + 4, 300);
    CHECK_INT(ink_stats_minutes(&st, 100 + INK_STATS_DAYS + 4), 30);
    CHECK_INT(ink_stats_minutes(&st, 100), 0); /* aged out */
    CHECK_INT(ink_stats_streak(&st, 100 + INK_STATS_DAYS + 4, 20), INK_STATS_DAYS);
    CHECK_INT(ink_stats_streak(&st, 100 + INK_STATS_DAYS + 5, 20), INK_STATS_DAYS); /* today not read yet */
    CHECK_INT(ink_stats_streak(&st, 100 + INK_STATS_DAYS + 6, 20), 0);
    CHECK(ink_stats_save(&st));
    ink_stats loaded;
    ink_stats_load(&loaded);
    CHECK_INT(ink_stats_minutes(&loaded, 120), 25);

    ink_book_state bs = { .title = "T", .author = "A", .offset = 1234, .size = 5000, .last_s = 99 }, got;
    CHECK(ink_book_state_save("/books/x.epub", &bs));
    CHECK(ink_book_state_load("/books/x.epub", &got));
    CHECK(got.offset == 1234 && got.size == 5000 && !strcmp(got.title, "T"));
    CHECK(!ink_book_state_load("/books/y.epub", &got));

    ink_library lib = { 0 };
    ink_library_scan(&lib, fixtures);
    CHECK_INT(lib.count, 2);
    if (lib.count == 2) {
        CHECK(!strcmp(lib.books[0].title, "moby-dick"));
        CHECK(!strcmp(lib.books[1].title, "Pride and Prejudice"));
        CHECK_INT(lib.books[0].kind, INK_BOOK_EPUB);
    }
    ink_library_free(&lib);
}

/* ---- EPUB and pagination ---- */

static void test_books(void) {
    char epub[400], txt[400], toc[400];
    snprintf(epub, sizeof epub, "%s/moby-dick.epub", fixtures);
    snprintf(txt, sizeof txt, "%s/moby.txt", tmp);
    snprintf(toc, sizeof toc, "%s/moby.toc", tmp);
    ink_book_meta meta;
    CHECK(ink_epub_convert(epub, txt, toc, &meta));
    CHECK(!strcmp(meta.title, "Moby-Dick; or, The Whale"));
    CHECK(!strcmp(meta.author, "Herman Melville"));
    long len = 0, toc_len = 0;
    char *text = slurp(txt, &len), *contents = slurp(toc, &toc_len);
    CHECK(text && contents);
    if (!text || !contents) return;
    CHECK(!strncmp(text, "\fLoomings\nCall me Ishmael. Some years ago\xE2\x80\x94never", 45));
    CHECK(strstr(text, "Caf\xC3\xA9 & cr\xC3\xA8me \xE2\x80\x94 entities and\nbreaks.\n\fThe Carpet-Bag\n") != NULL);
    CHECK(!strstr(text, "margin")); /* style sheets are not text */
    CHECK(!strstr(text, "chapter 1")); /* nor comments */
    CHECK(!strstr(text, "  "));
    int entries = 0;
    for (char *line = contents; *line; line = strchr(line, '\n') + 1) {
        long off = atol(line);
        CHECK(off < len && text[off] == '\f');
        entries++;
    }
    CHECK_INT(entries, 6);
    CHECK(!ink_epub_convert(txt, toc, NULL, NULL)); /* not a zip */

    ink_text t;
    CHECK(ink_text_open(&t, txt));
    CHECK(!t.hardwrap);
    const ink_pack *pack = ink_packs_pick(100, 1);
    for (int size = 0; size < 4; size += 3) {
        ink_page_style st = { .pack = pack, .face = (ink_face)(INK_FACE_READ_0 + size), .heading = INK_FACE_TITLE_MD,
                              .w = 300, .h = 400, .para_gap = 6, .justify = size != 0 };
        long starts[400], off = 0;
        int pages = 0;
        while (off < t.size && pages < 400) {
            starts[pages++] = off;
            long next = ink_page_draw(&t, off, &st, NULL, 0, 0);
            CHECK(next > off);
            if (next <= off) break;
            off = next;
        }
        CHECK_INT(off, t.size);
        CHECK(pages > 20 && pages < 400);
        int chapter_pages = 0;
        for (int i = 1; i < pages; i++) {
            /* Pages begin on a word, never inside one. */
            char before = text[starts[i] - 1];
            CHECK(before == ' ' || before == '\n');
            chapter_pages += text[starts[i]] == '\f';
            /* Going back from any page returns the page before it. */
            CHECK_INT(ink_page_before(&t, starts[i], &st), starts[i - 1]);
        }
        CHECK_INT(chapter_pages, 5); /* every later chapter opens a page */
        CHECK_INT(ink_page_before(&t, 0, &st), 0);
    }
    /* Drawing puts ink on the canvas and stays inside the block. */
    uint8_t *px = malloc(ink_canvas_bytes(320, 420, INK_FMT_GRAY8));
    ink_canvas c;
    ink_canvas_init(&c, px, 320, 420, INK_FMT_GRAY8);
    ink_clear(&c, INK_WHITE);
    ink_page_style st = { .pack = ink_packs_pick(150, 2), .face = INK_FACE_READ_1, .heading = INK_FACE_TITLE_MD,
                          .w = 300, .h = 400, .para_gap = 6, .justify = true };
    ink_page_draw(&t, 0, &st, &c, 10, 10);
    long dark = 0, outside = 0;
    for (int y = 0; y < 420; y++)
        for (int x = 0; x < 320; x++) {
            bool ink = ink_get(&c, x, y) < 128;
            dark += ink;
            outside += ink && !ink_rect_has(ink_r(8, 10, 304, 400), x, y);
        }
    CHECK(dark > 2000);
    CHECK_INT(outside, 0);
    free(px);
    ink_text_close(&t);
    free(text);
    free(contents);

    /* A hard-wrapped .txt reads as paragraphs. */
    snprintf(txt, sizeof txt, "%s/Pride_and_Prejudice.txt", fixtures);
    CHECK(ink_text_open(&t, txt));
    CHECK(t.hardwrap);
    ink_page_style narrow = { .pack = pack, .face = INK_FACE_READ_1, .heading = INK_FACE_TITLE_MD, .w = 600, .h = 300, .para_gap = 6 };
    long off = 0;
    int pages = 0;
    while (off < t.size && pages < 200) { off = ink_page_draw(&t, off, &narrow, NULL, 0, 0); pages++; }
    CHECK_INT(off, t.size);
    CHECK(pages > 3 && pages < 200);
    ink_text_close(&t);
}

/* Damaged and hostile archives must fail cleanly, never crash or hang. */
static void test_damaged_epub(void) {
    char epub[400], bad[400], txt[400], toc[400];
    snprintf(epub, sizeof epub, "%s/moby-dick.epub", fixtures);
    snprintf(bad, sizeof bad, "%s/bad.epub", tmp);
    snprintf(txt, sizeof txt, "%s/bad.txt", tmp);
    snprintf(toc, sizeof toc, "%s/bad.toc", tmp);
    long len = 0;
    char *good = slurp(epub, &len);
    CHECK(good != NULL);
    if (!good) return;
    uint32_t seed = 12345;
    int converted = 0;
    for (int round = 0; round < 400; round++) {
        char *copy = malloc((size_t)len);
        memcpy(copy, good, (size_t)len);
        long keep = len;
        if (round % 4 == 0) {
            seed = seed * 1664525u + 1013904223u;
            keep = (long)(seed % (uint32_t)len); /* truncated */
        }
        for (int k = 0; k < 1 + round % 5; k++) {
            seed = seed * 1664525u + 1013904223u;
            long at = (long)(seed % (uint32_t)len);
            seed = seed * 1664525u + 1013904223u;
            copy[at] = (char)(seed >> 24);
        }
        FILE *f = fopen(bad, "wb");
        fwrite(copy, 1, (size_t)keep, f);
        fclose(f);
        free(copy);
        ink_book_meta meta;
        converted += ink_epub_convert(bad, txt, toc, &meta);
    }
    CHECK(converted < 400); /* and whatever converted did so without a fault */
    free(good);
}

/* ---- touch ---- */

static void test_touch(void) {
    ink_touch t;
    ink_event ev;
    ink_touch_init(&t, 160);
    CHECK(!ink_touch_feed(&t, true, 100, 100, 0, &ev));
    CHECK(ink_touch_feed(&t, false, 100, 100, 80, &ev));
    CHECK(ev.type == INK_EV_TAP && ev.x == 100 && ev.y == 100);
    CHECK(!ink_touch_feed(&t, true, 300, 100, 1000, &ev));
    CHECK(!ink_touch_feed(&t, true, 200, 104, 1050, &ev));
    CHECK(ink_touch_feed(&t, false, 200, 104, 1100, &ev));
    CHECK(ev.type == INK_EV_SWIPE && ev.dir == INK_DIR_LEFT);
    CHECK(!ink_touch_feed(&t, true, 50, 50, 2000, &ev));
    CHECK(!ink_touch_feed(&t, true, 51, 50, 2200, &ev));
    CHECK(ink_touch_feed(&t, true, 51, 50, 2000 + INK_MOTION_LONG_PRESS_MS, &ev));
    CHECK_INT(ev.type, INK_EV_HOLD);
    CHECK(!ink_touch_feed(&t, false, 51, 50, 2600, &ev)); /* a hold is not also a tap */
}

/* ---- panel drivers against an emulated controller ---- */

static struct {
    ink_epd_controller kind;
    int w, h;                 /* native */
    uint8_t ram[2][1024 * 64]; /* [0] new (0x24 / 0x13), [1] old (0x26 / 0x10); 1 = paper as sent */
    int cmd, arg;
    int x0, x1, y0, y1, x, y; /* window and counter, pixels */
    int refreshes, sleeps;
    bool partial;
    uint8_t last_update;
} emu;

static void emu_command(ink_epd_bus *b, uint8_t c) {
    emu.cmd = c;
    emu.arg = 0;
    if (c == 0x20 || (emu.kind == INK_EPD_UC8179 && c == 0x12)) emu.refreshes++;
    if (emu.kind == INK_EPD_UC8179) {
        if (c == 0x91) emu.partial = true;
        if (c == 0x92) emu.partial = false;
        if (c == 0x10 || c == 0x13) {
            if (!emu.partial) { emu.x0 = 0; emu.x1 = emu.w - 1; emu.y0 = 0; emu.y1 = emu.h - 1; }
            emu.x = emu.x0;
            emu.y = emu.y0;
        }
    }
}

static void emu_data(ink_epd_bus *b, const uint8_t *d, size_t n) {
    for (size_t i = 0; i < n; i++, emu.arg++) {
        uint8_t v = d[i];
        int a = emu.arg;
        bool ram_write = emu.kind == INK_EPD_UC8179 ? (emu.cmd == 0x10 || emu.cmd == 0x13) : (emu.cmd == 0x24 || emu.cmd == 0x26);
        if (ram_write) {
            int plane = emu.cmd == 0x26 || emu.cmd == 0x10;
            if (emu.y <= emu.y1 && emu.y < emu.h) memcpy(&emu.ram[plane][emu.y * 128 + emu.x / 8], &v, 1);
            emu.x += 8;
            if (emu.x > emu.x1) { emu.x = emu.x0; emu.y++; }
        } else if (emu.kind == INK_EPD_UC8179) {
            if (emu.cmd == 0x90) {
                if (a == 0) emu.x0 = v << 8; else if (a == 1) emu.x0 |= v;
                else if (a == 2) emu.x1 = v << 8; else if (a == 3) emu.x1 |= v;
                else if (a == 4) emu.y0 = v << 8; else if (a == 5) emu.y0 |= v;
                else if (a == 6) emu.y1 = v << 8; else if (a == 7) emu.y1 |= v;
            } else if (emu.cmd == 0x07) emu.sleeps++;
        } else {
            bool wide = emu.kind == INK_EPD_SSD1677;
            if (emu.cmd == 0x44) {
                if (wide) { if (a == 0) emu.x0 = v; else if (a == 1) emu.x0 |= v << 8; else if (a == 2) emu.x1 = v; else emu.x1 |= v << 8; }
                else if (a == 0) emu.x0 = v * 8; else emu.x1 = v * 8 + 7;
            } else if (emu.cmd == 0x45) {
                if (a == 0) emu.y0 = v; else if (a == 1) emu.y0 |= v << 8; else if (a == 2) emu.y1 = v; else emu.y1 |= v << 8;
            } else if (emu.cmd == 0x4E) {
                if (wide) { if (a == 0) emu.x = v; else emu.x |= v << 8; } else emu.x = v * 8;
            } else if (emu.cmd == 0x4F) {
                if (a == 0) emu.y = v; else emu.y |= v << 8;
            } else if (emu.cmd == 0x22) emu.last_update = v;
            else if (emu.cmd == 0x10) emu.sleeps++;
        }
    }
}

static void emu_reset(ink_epd_bus *b, bool asserted) {}
static bool emu_busy(ink_epd_bus *b) { return emu.kind == INK_EPD_UC8179; } /* never busy */
static void emu_delay(ink_epd_bus *b, int ms) {}

/* Does the controller's "new" RAM show exactly the canvas? */
static long emu_mismatch(const ink_canvas *c, ink_rot rot) {
    long bad = 0;
    for (int y = 0; y < emu.h; y++)
        for (int x = 0; x < emu.w; x++) {
            int ux = x, uy = y;
            ink_rot_point_inv(&ux, &uy, rot, emu.w, emu.h);
            bool paper = emu.ram[0][y * 128 + x / 8] & (0x80 >> (x & 7));
            if (emu.kind == INK_EPD_UC8179) paper = !paper; /* 0x13 takes 1 = ink */
            bad += paper != (ink_get(c, ux, uy) >= 128);
        }
    return bad;
}

static void test_epd(void) {
    static const char *const names[] = { "ssd1683-4in2", "ssd1681-1in54", "ssd1680-2in13", "ssd1677-3in97", "uc8179-7in5" };
    ink_epd_bus bus = { .command = emu_command, .data = emu_data, .reset = emu_reset, .busy = emu_busy, .delay_ms = emu_delay };
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        const ink_epd_panel *panel = ink_epd_find(names[i]);
        CHECK(panel != NULL);
        if (!panel) continue;
        for (int rot = 0; rot < 4; rot++) {
            memset(&emu, 0, sizeof emu);
            emu.kind = panel->controller;
            emu.w = panel->w;
            emu.h = panel->h;
            ink_epd epd;
            ink_epd_init(&epd, panel, &bus, (ink_rot)rot);
            ink_display *d = &epd.display;
            CHECK_INT(d->w, rot & 1 ? panel->h : panel->w);
            uint8_t *px = malloc(ink_canvas_bytes(d->w, d->h, INK_FMT_MONO1));
            ink_canvas c;
            ink_canvas_init(&c, px, d->w, d->h, INK_FMT_MONO1);
            ink_clear(&c, INK_WHITE);
            ink_fill(&c, ink_r(3, 5, d->w / 2, 9), INK_BLACK);
            ink_fill(&c, ink_r(d->w - 11, d->h - 7, 11, 7), INK_BLACK);
            /* The first flush is a full one whatever was asked. */
            d->flush(d, &c, ink_r(0, 0, 10, 10), INK_WAVE_PARTIAL);
            CHECK_INT(emu_mismatch(&c, (ink_rot)rot), 0);
            CHECK_INT(emu.refreshes, 1);
            if (panel->controller != INK_EPD_UC8179) {
                CHECK_INT(emu.last_update, 0xF7);
                CHECK(!memcmp(emu.ram[0], emu.ram[1], sizeof emu.ram[0])); /* base image in both planes */
            }
            /* A partial update of an odd-sized region changes just that region. */
            ink_rect r = ink_r(d->w / 3 + 1, d->h / 3 + 2, 37, 23);
            ink_fill(&c, r, INK_BLACK);
            ink_fill(&c, ink_r(0, 0, 2, 2), INK_BLACK); /* outside the flushed area */
            d->flush(d, &c, r, INK_WAVE_PARTIAL);
            CHECK_INT(emu.refreshes, 2);
            CHECK_INT(emu_mismatch(&c, (ink_rot)rot), 4); /* only the 2x2 not yet sent */
            if (panel->controller != INK_EPD_UC8179) CHECK(emu.last_update != 0xF7);
            d->flush(d, &c, ink_r(0, 0, d->w, d->h), INK_WAVE_FULL);
            CHECK_INT(emu_mismatch(&c, (ink_rot)rot), 0);
            d->sleep(d);
            CHECK_INT(emu.sleeps, 1);
            ink_fill(&c, ink_r(20, 20, 8, 8), INK_BLACK);
            d->flush(d, &c, ink_r(20, 20, 8, 8), INK_WAVE_FAST); /* wakes the panel */
            CHECK_INT(emu_mismatch(&c, (ink_rot)rot), 0);
            free(px);
        }
    }
    CHECK(ink_epd_find("no-such-panel") == NULL);
}

/* ---- the shell, end to end on a virtual board ---- */

static struct {
    ink_display display;
    ink_platform platform;
    int64_t now_ms, wall_s;
    int flushes, fulls, suspends, panel_sleeps;
    ink_rect last;
} board;

static void board_flush(ink_display *d, const ink_canvas *c, ink_rect area, ink_wave wave) {
    board.flushes++;
    board.fulls += wave == INK_WAVE_FULL;
    board.last = area;
}
static void board_sleep(ink_display *d) { board.panel_sleeps++; }
static int64_t board_now(ink_platform *p) { return board.now_ms; }
static int64_t board_wall(ink_platform *p) { return board.wall_s + board.now_ms / 1000; }
static bool board_set_wall(ink_platform *p, int64_t s) { board.wall_s = s - board.now_ms / 1000; return true; }
static bool board_wait(ink_platform *p, ink_event *ev, int timeout) { return false; }
static void board_suspend(ink_platform *p) { board.suspends++; }

static void key(ink_key k) {
    ink_event ev = { .type = INK_EV_KEY, .key = (uint8_t)k };
    board.now_ms += 200;
    ink_shell_handle(&ev);
    ink_shell_render();
}

static void tap(int x, int y) {
    ink_event ev = { .type = INK_EV_TAP, .x = (int16_t)x, .y = (int16_t)y };
    board.now_ms += 200;
    ink_shell_handle(&ev);
    ink_shell_render();
}

static void idle(int seconds) {
    ink_event ev = { .type = INK_EV_NONE };
    board.now_ms += (int64_t)seconds * 1000;
    ink_shell_handle(&ev);
    ink_shell_render();
}

static long dark_pixels(void) {
    const ink_canvas *c = ink_shell_frame();
    long n = 0;
    for (int y = 0; y < c->h; y++)
        for (int x = 0; x < c->w; x++) n += ink_get(c, x, y) < 128;
    return n;
}

static void shell_start(int w, int h, int dpi, ink_fmt fmt, const char *data_name) {
    static char books[320], data[320];
    snprintf(books, sizeof books, "%s", fixtures);
    snprintf(data, sizeof data, "%s/%s", tmp, data_name);
    ink_date d = { .year = 2026, .month = 11, .day = 29, .hour = 14, .minute = 5 };
    memset(&board, 0, sizeof board);
    board.wall_s = ink_date_to(&d);
    board.display = (ink_display){ .w = (int16_t)w, .h = (int16_t)h, .dpi = (int16_t)dpi, .fmt = fmt,
                                   .caps = INK_CAP_PARTIAL, .flush = board_flush, .sleep = board_sleep };
    board.platform = (ink_platform){ .board = "Test board", .books_dir = books, .data_dir = data, .display = &board.display,
                                     .wait_event = board_wait, .now_ms = board_now, .wall_s = board_wall,
                                     .set_wall_s = board_set_wall, .suspend = board_suspend };
    CHECK(ink_shell_init(&board.platform));
    ink_shell_render();
}

static void test_shell(void) {
    char path[400];
    shell_start(480, 800, 160, INK_FMT_MONO1, "shell");
    CHECK_INT(board.flushes, 1);
    CHECK_INT(board.fulls, 1); /* the first frame is a clean */
    long home = dark_pixels();
    CHECK(home > 3000);

    /* A minute passing redraws only the clock. */
    idle(60);
    CHECK_INT(board.flushes, 2);
    CHECK(board.last.h < 200 && board.fulls == 1);
    /* Nothing changing means nothing flushed. */
    idle(1);
    CHECK_INT(board.flushes, 2);

    /* Keys: focus appears, moves, and opens Library from the dock. */
    key(INK_KEY_DOWN);
    CHECK(dark_pixels() != home);
    snprintf(path, sizeof path, "%s/moby-dick.epub", fixtures);
    CHECK(ink_shell_open(path));
    ink_shell_render();
    int before = board.flushes;
    long page1 = dark_pixels();
    key(INK_KEY_PAGE_NEXT);
    CHECK_INT(board.flushes, before + 1);
    CHECK(dark_pixels() != page1);
    key(INK_KEY_PAGE_PREV);
    CHECK_INT(dark_pixels(), page1); /* back to the same page */
    key(INK_KEY_PAGE_PREV);          /* nothing before the first page */
    CHECK_INT(dark_pixels(), page1);

    /* A full clean every six page turns by default. */
    int fulls = board.fulls;
    for (int i = 0; i < 12; i++) { board.now_ms += 30000; tap(400, 400); }
    CHECK_INT(board.fulls, fulls + 2);

    /* Reading time is counted; idle gaps are capped. */
    board.now_ms += 3600 * 1000;
    tap(400, 400);
    key(INK_KEY_BACK); /* close the book */
    ink_stats st;
    ink_stats_load(&st);
    int minutes = ink_stats_minutes(&st, ink_day_number(board_wall(NULL)));
    CHECK(minutes >= 11 && minutes <= 12); /* 12 x 30 s + one capped 5 min + change */

    ink_book_state bs;
    CHECK(ink_book_state_load(path, &bs));
    CHECK(bs.offset > 0 && bs.size > bs.offset);
    CHECK(!strcmp(bs.title, "Moby-Dick; or, The Whale"));

    /* Idle long enough and the device sleeps: sleep screen, panel off, suspend. */
    int fl = board.fulls;
    idle(5 * 60 + 1);
    CHECK_INT(board.suspends, 1);
    CHECK_INT(board.panel_sleeps, 1);
    CHECK(board.fulls >= fl + 2); /* sleep screen, then Home again on wake */

    /* Settings by touch: the first stepper's plus raises the text size. */
    ink_settings s;
    tap(400, 780); /* dock: Settings */
    tap(460, 56 + 26);
    ink_settings_load(&s);
    CHECK_INT(s.text_size, 2);
    key(INK_KEY_HOME);
    ink_shell_save();

    /* A fresh start with the reader open resumes on the page. */
    CHECK(ink_shell_open(path));
    tap(400, 400);
    ink_shell_save();
    long reading = dark_pixels();
    shell_start(480, 800, 160, INK_FMT_MONO1, "shell");
    CHECK_INT(dark_pixels(), reading);

    /* Every supported shape draws something sensible, grey or two-tone. */
    static const int shapes[][3] = { { 200, 200, 184 }, { 400, 300, 120 }, { 800, 480, 124 }, { 480, 800, 235 },
                                     { 758, 1024, 212 }, { 1072, 1448, 300 }, { 1404, 1872, 226 } };
    for (size_t i = 0; i < sizeof shapes / sizeof *shapes; i++) {
        char name[32];
        snprintf(name, sizeof name, "shape%d", (int)i);
        shell_start(shapes[i][0], shapes[i][1], shapes[i][2], i >= 4 ? INK_FMT_GRAY8 : INK_FMT_MONO1, name);
        long total = (long)shapes[i][0] * shapes[i][1], dark = dark_pixels();
        CHECK(dark > total / 200 && dark < total / 4);
        key(INK_KEY_DOWN); key(INK_KEY_DOWN); key(INK_KEY_SELECT); key(INK_KEY_BACK);
        CHECK(ink_shell_open(path));
        ink_shell_render();
        dark = dark_pixels();
        CHECK(dark > total / 100 && dark < total / 3);
        for (int k = 0; k < 3; k++) key(INK_KEY_PAGE_NEXT);
        key(INK_KEY_SELECT); /* reader menu */
        key(INK_KEY_HOME);
    }
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <path to os/tests>\n", argv[0]); return 2; }
    snprintf(fixtures, sizeof fixtures, "%s/fixtures", argv[1]);
    snprintf(tmp, sizeof tmp, "/tmp/inkos-tests-XXXXXX");
    if (!mkdtemp(tmp)) { perror("mkdtemp"); return 2; }
    test_gfx();
    test_fonts();
    test_dates();
    test_data();
    test_books();
    test_damaged_epub();
    test_touch();
    test_epd();
    test_shell();
    ink_shell_close();
    printf("%d checks, %d failed\n", checks, failures);
    char cmd[400];
    snprintf(cmd, sizeof cmd, "rm -rf '%s'", tmp);
    if (system(cmd) != 0) { /* leave it */ }
    return failures ? 1 : 0;
}
