#include "ink/shell.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ink/book.h"
#include "ink/data.h"
#include "ink/ui.h"

#define U(n) ink_u(ui, n)

typedef enum { S_HOME, S_LIBRARY, S_READER, S_READ_MENU, S_CONTENTS, S_STATS, S_SETTINGS, S_CLOCK, S_ABOUT } screen;

enum {
    A_BACK = 1, A_LIBRARY, A_STATS, A_SETTINGS, A_CONTINUE, A_PREV, A_NEXT,
    A_MINUS = 100, /* + row key */
    A_PLUS = 140,
    A_ROW = 180,   /* + row key: switches and links */
    A_ITEM = 300   /* + list index */
};

/* Rows of Settings, the reader's menu and the clock screen. */
typedef enum {
    K_TEXT, K_MARGINS, K_JUSTIFY, K_REFRESH, K_SLEEP, K_GOAL, K_SCALE, K_CLOCK24, K_TIME, K_CLEAN,
    K_ABOUT, K_CONTENTS, K_HOME, K_HOUR, K_MINUTE, K_DAY, K_MONTH, K_YEAR
} row_key;
typedef enum { R_STEPPER, R_SWITCH, R_LINK } row_kind;

typedef struct { long off; char title[60]; } toc_entry;

#define HISTORY 32
#define MAX_IDLE_PAGE_S 300

static struct {
    ink_platform *p;
    ink_display *d;
    ink_settings set;
    ink_stats stats;
    ink_library lib;
    ink_canvas cur, prev;
    ink_ui ui;
    const ink_pack *pack;
    screen stack[8];
    int depth;
    int lib_page, toc_page, rows_page;
    bool dirty, full, shown;
    int spent; /* partial updates since the last clean, outside the reader */
    int64_t last_input_ms, shown_minute;
    char notice[96];
    /* reader */
    bool open;
    ink_text text;
    char path[INK_PATH_MAX];
    ink_book_state st;
    long page_off, next_off;
    long history[HISTORY];
    int history_n, turns;
    int64_t last_turn_ms;
    toc_entry *toc;
    int toc_n;
} sh;

static screen top(void) { return sh.stack[sh.depth]; }

/* ---- time ---- */

static int64_t wall(void) { return sh.p->wall_s ? sh.p->wall_s(sh.p) : 0; }
static bool clock_known(void) { return wall() > 86400 * 365; }

static void clock_text(char *out, size_t n) {
    if (!clock_known()) { snprintf(out, n, "--:--"); return; }
    ink_date d = ink_date_from(wall());
    if (sh.set.clock24) snprintf(out, n, "%02d:%02d", d.hour, d.minute);
    else snprintf(out, n, "%d:%02d %s", d.hour % 12 ? d.hour % 12 : 12, d.minute, d.hour < 12 ? "AM" : "PM");
}

/* ---- fonts and scale ---- */

static void pick_pack(void) {
    int want = sh.set.scale_pct ? sh.set.scale_pct : sh.d->dpi * 100 / 160;
    int bpp = sh.d->fmt == INK_FMT_GRAY8 ? 2 : 1;
    int shorter = sh.d->w < sh.d->h ? sh.d->w : sh.d->h;
    const ink_pack *pack = ink_packs_pick(want, bpp);
    /* Folio needs about 300 units across; small panels trade size for room. */
    while (!sh.set.scale_pct && pack && shorter * 100 / pack->scale_pct < 300) {
        const ink_pack *smaller = ink_packs_pick(pack->scale_pct - 1, bpp);
        if (!smaller || smaller->scale_pct >= pack->scale_pct) break;
        pack = smaller;
    }
    sh.pack = pack;
}

/* ---- reader ---- */

static ink_page_style page_style(int *x, int *y) {
    ink_ui *ui = &sh.ui;
    static const uint8_t side[3] = { 14, 24, 40 };
    int units = sh.d->w * 100 / sh.pack->scale_pct;
    int mx = U(units < 360 ? side[sh.set.margins] / 2 + 4 : side[sh.set.margins]);
    int top_pad = U(units < 360 ? 8 : 18), footer = U(26);
    ink_page_style s = { .pack = sh.pack, .face = (ink_face)(INK_FACE_READ_0 + sh.set.text_size),
                         .heading = INK_FACE_TITLE_MD, .w = (int16_t)(sh.d->w - 2 * mx),
                         .h = (int16_t)(sh.d->h - top_pad - footer),
                         .para_gap = (int16_t)(ink_face_line(sh.pack, (ink_face)(INK_FACE_READ_0 + sh.set.text_size)) / 3),
                         .justify = sh.set.justify != 0 };
    if (x) *x = mx;
    if (y) *y = top_pad;
    return s;
}

static void save_position(void) {
    if (!sh.open) return;
    sh.st.offset = sh.page_off;
    sh.st.size = sh.text.size;
    sh.st.last_s = wall();
    ink_book_state_save(sh.path, &sh.st);
}

static void count_reading(void) {
    int64_t now = sh.p->now_ms(sh.p);
    if (sh.last_turn_ms && clock_known()) {
        int64_t s = (now - sh.last_turn_ms) / 1000;
        if (s > MAX_IDLE_PAGE_S) s = MAX_IDLE_PAGE_S;
        if (s > 0) ink_stats_add(&sh.stats, ink_day_number(wall()), (uint32_t)s);
    }
    sh.last_turn_ms = now;
}

static void reader_close(void) {
    if (!sh.open) return;
    count_reading();
    save_position();
    ink_stats_save(&sh.stats);
    ink_text_close(&sh.text);
    free(sh.toc);
    sh.toc = NULL;
    sh.toc_n = 0;
    sh.open = false;
    sh.last_turn_ms = 0;
}

static void load_toc(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return;
    char line[160];
    int cap = 0;
    while (fgets(line, sizeof line, f) && sh.toc_n < 400) {
        char *tab = strchr(line, '\t');
        if (!tab) continue;
        if (sh.toc_n == cap) {
            cap = cap ? cap * 2 : 32;
            toc_entry *grown = realloc(sh.toc, (size_t)cap * sizeof *grown);
            if (!grown) break;
            sh.toc = grown;
        }
        toc_entry *e = &sh.toc[sh.toc_n++];
        e->off = atol(line);
        size_t n = strcspn(tab + 1, "\r\n");
        if (n >= sizeof e->title) {
            n = sizeof e->title - 1;
            while (n && ((unsigned char)tab[1 + n] & 0xC0) == 0x80) n--; /* whole code points */
        }
        memcpy(e->title, tab + 1, n);
        e->title[n] = 0;
    }
    fclose(f);
}

static void flush_now(ink_wave wave);
static void draw(void);

bool ink_shell_open(const char *path) {
    ink_book_kind kind;
    if (!ink_book_kind_of(path, &kind)) return false;
    reader_close();
    char txt[INK_PATH_MAX], toc[INK_PATH_MAX];
    ink_book_state st;
    ink_book_state_load(path, &st);
    if (!st.title[0]) ink_title_from_path(path, st.title, sizeof st.title);
    const char *source = path;
    toc[0] = 0;
    if (kind == INK_BOOK_EPUB) {
        unsigned long h = ink_path_hash(path);
        snprintf(txt, sizeof txt, "%s/b%08lx.txt", ink_data_dir(), h);
        snprintf(toc, sizeof toc, "%s/b%08lx.toc", ink_data_dir(), h);
        source = txt;
        FILE *cached = fopen(txt, "rb");
        if (cached) {
            fclose(cached);
        } else {
            /* Converting takes a moment on a microcontroller; say so first. */
            snprintf(sh.notice, sizeof sh.notice, "Opening %.80s", st.title);
            if (sh.shown) { draw(); flush_now(INK_WAVE_PARTIAL); }
            sh.notice[0] = 0;
            ink_book_meta meta;
            if (!ink_epub_convert(path, txt, toc, &meta)) {
                snprintf(sh.notice, sizeof sh.notice, "This book can't be opened.");
                sh.dirty = true;
                return false;
            }
            if (meta.title[0]) snprintf(st.title, sizeof st.title, "%s", meta.title);
            snprintf(st.author, sizeof st.author, "%s", meta.author);
            st.offset = 0;
        }
    }
    if (!ink_text_open(&sh.text, source)) {
        snprintf(sh.notice, sizeof sh.notice, "This book can't be opened.");
        sh.dirty = true;
        return false;
    }
    sh.open = true;
    sh.st = st;
    snprintf(sh.path, sizeof sh.path, "%s", path);
    sh.page_off = st.offset >= 0 && st.offset < sh.text.size ? st.offset : 0;
    sh.history_n = 0;
    sh.turns = 0;
    sh.last_turn_ms = sh.p->now_ms(sh.p);
    if (toc[0]) load_toc(toc);
    snprintf(sh.set.current, sizeof sh.set.current, "%s", path);
    sh.set.resume = 1;
    ink_settings_save(&sh.set);
    save_position();
    sh.depth = 1;
    sh.stack[0] = S_HOME;
    sh.stack[1] = S_READER;
    sh.dirty = true;
    return true;
}

static void turn(int dir) {
    if (dir > 0) {
        if (sh.next_off >= sh.text.size) return;
        if (sh.history_n == HISTORY) memmove(sh.history, sh.history + 1, sizeof(long) * --sh.history_n);
        sh.history[sh.history_n++] = sh.page_off;
        sh.page_off = sh.next_off;
    } else {
        if (sh.page_off <= 0) return;
        if (sh.history_n) {
            sh.page_off = sh.history[--sh.history_n];
        } else {
            ink_page_style s = page_style(NULL, NULL);
            sh.page_off = ink_page_before(&sh.text, sh.page_off, &s);
        }
    }
    count_reading();
    sh.turns++;
    if (sh.set.refresh_pages && sh.turns % sh.set.refresh_pages == 0) sh.full = true;
    if (sh.turns % 8 == 0) save_position();
    sh.dirty = true;
}

static const char *chapter_title(void) {
    const char *title = sh.st.title;
    for (int i = 0; i < sh.toc_n && sh.toc[i].off <= sh.page_off; i++) title = sh.toc[i].title;
    return title;
}

static void draw_reader(ink_ui *ui) {
    int x, y;
    ink_page_style s = page_style(&x, &y);
    sh.next_off = ink_page_draw(&sh.text, sh.page_off, &s, ui->c, x, y);
    if (sh.next_off >= sh.text.size && !sh.st.finished) sh.st.finished = 1;
    int fy = ui->h - U(24);
    char pct[8];
    snprintf(pct, sizeof pct, "%d%%", sh.text.size ? (int)((int64_t)sh.next_off * 100 / sh.text.size) : 0);
    int pw = ink_text_width(ui->pack, INK_FACE_META, pct, -1);
    ink_text_fit(ui->c, ui->pack, INK_FACE_META, x, fy, ui->w - 2 * x - pw - U(12), chapter_title(), INK_BLACK);
    ink_ui_text_right(ui, INK_FACE_META, ui->w - x, fy, pct);
}

/* ---- rows (settings-style lists) ---- */

static const row_key settings_rows[] = { K_TEXT, K_MARGINS, K_JUSTIFY, K_REFRESH, K_SLEEP, K_GOAL,
                                         K_SCALE, K_CLOCK24, K_TIME, K_CLEAN, K_ABOUT };
static const row_key menu_rows[] = { K_CONTENTS, K_TEXT, K_MARGINS, K_JUSTIFY, K_CLEAN, K_HOME };
static const row_key clock_rows[] = { K_HOUR, K_MINUTE, K_DAY, K_MONTH, K_YEAR };

static bool row_visible(row_key k) {
    if (k == K_TIME) return sh.p->set_wall_s != NULL;
    if (k == K_CONTENTS) return sh.toc_n > 0;
    if (k == K_CLEAN) return (sh.d->caps & INK_CAP_PARTIAL) != 0;
    if (k == K_SLEEP) return true;
    return true;
}

static row_kind row_describe(row_key k, const char **label, char *value, size_t n) {
    static const char *const sizes[] = { "Small", "Medium", "Large", "Largest" };
    static const char *const margins[] = { "Narrow", "Normal", "Wide" };
    ink_date d = ink_date_from(wall());
    value[0] = 0;
    switch (k) {
    case K_TEXT: *label = "Text size"; snprintf(value, n, "%s", sizes[sh.set.text_size]); return R_STEPPER;
    case K_MARGINS: *label = "Margins"; snprintf(value, n, "%s", margins[sh.set.margins]); return R_STEPPER;
    case K_JUSTIFY: *label = "Justify text"; return R_SWITCH;
    case K_REFRESH:
        *label = "Clean screen every";
        if (sh.set.refresh_pages) snprintf(value, n, "%d pages", sh.set.refresh_pages); else snprintf(value, n, "Never");
        return R_STEPPER;
    case K_SLEEP:
        *label = "Sleep after";
        if (sh.set.sleep_min) snprintf(value, n, "%d min", sh.set.sleep_min); else snprintf(value, n, "Never");
        return R_STEPPER;
    case K_GOAL:
        *label = "Daily reading goal";
        if (sh.set.goal_min) snprintf(value, n, "%d min", sh.set.goal_min); else snprintf(value, n, "Off");
        return R_STEPPER;
    case K_SCALE:
        *label = "Interface size";
        if (sh.set.scale_pct) snprintf(value, n, "%d%%", sh.set.scale_pct); else snprintf(value, n, "Auto");
        return R_STEPPER;
    case K_CLOCK24: *label = "24-hour clock"; return R_SWITCH;
    case K_TIME: *label = "Date and time"; clock_text(value, n); return R_LINK;
    case K_CLEAN: *label = "Clean screen now"; return R_LINK;
    case K_ABOUT: *label = "About this device"; return R_LINK;
    case K_CONTENTS: *label = "Contents"; return R_LINK;
    case K_HOME: *label = "Close book"; return R_LINK;
    case K_HOUR: *label = "Hour"; snprintf(value, n, "%02d", d.hour); return R_STEPPER;
    case K_MINUTE: *label = "Minute"; snprintf(value, n, "%02d", d.minute); return R_STEPPER;
    case K_DAY: *label = "Day"; snprintf(value, n, "%d", d.day); return R_STEPPER;
    case K_MONTH: *label = "Month"; snprintf(value, n, "%.3s", ink_month_name(d.month)); return R_STEPPER;
    default: *label = "Year"; snprintf(value, n, "%d", d.year); return R_STEPPER;
    }
}

static bool row_on(row_key k) { return k == K_JUSTIFY ? sh.set.justify : sh.set.clock24; }

static int pages_for(int count, int per) { return count ? (count + per - 1) / per : 1; }

static void draw_rows(ink_ui *ui, int y, const row_key *rows, int count) {
    int g = ink_ui_gutter(ui), row_h = U(INK_ROW_STANDARD), pager_h = U(INK_BAR_PAGER);
    row_key vis[16];
    int n = 0;
    for (int i = 0; i < count; i++)
        if (row_visible(rows[i])) vis[n++] = rows[i];
    int per = (ui->h - y) / row_h;
    if (per < 1) per = 1;
    if (n > per) per = (ui->h - y - pager_h) / row_h;
    if (per < 1) per = 1;
    int pages = pages_for(n, per);
    if (sh.rows_page >= pages) sh.rows_page = pages - 1;
    for (int i = sh.rows_page * per; i < n && i < (sh.rows_page + 1) * per; i++, y += row_h) {
        const char *label;
        char value[24];
        row_key k = vis[i];
        row_kind kind = row_describe(k, &label, value, sizeof value);
        ink_rect r = ink_r(g, y, ui->w - 2 * g, row_h);
        bool last = i + 1 == n || i + 1 == (sh.rows_page + 1) * per;
        if (kind == R_STEPPER) {
            ink_ui_row(ui, r, label, NULL, NULL, 0, !last);
            ink_ui_stepper(ui, ui->w - g, y + row_h / 2, value, (uint16_t)(A_MINUS + k), (uint16_t)(A_PLUS + k));
        } else if (kind == R_SWITCH) {
            ink_ui_row(ui, r, label, NULL, NULL, (uint16_t)(A_ROW + k), !last);
            ink_ui_switch(ui, ui->w - g, y + row_h / 2, row_on(k));
        } else {
            ink_ui_row(ui, r, label, NULL, value[0] ? value : "\xE2\x86\x92", (uint16_t)(A_ROW + k), !last);
        }
    }
    ink_ui_pager(ui, ui->h - pager_h, sh.rows_page, pages, A_PREV, A_NEXT);
}

static int step(int v, int dir, int lo, int hi, int by) {
    v += dir * by;
    return v < lo ? lo : v > hi ? hi : v;
}

static void row_step(row_key k, int dir) {
    ink_date d = ink_date_from(wall());
    switch (k) {
    case K_TEXT: sh.set.text_size = step(sh.set.text_size, dir, 0, 3, 1); sh.history_n = 0; break;
    case K_MARGINS: sh.set.margins = step(sh.set.margins, dir, 0, 2, 1); sh.history_n = 0; break;
    case K_REFRESH: sh.set.refresh_pages = step(sh.set.refresh_pages, dir, 0, 20, 1); break;
    case K_SLEEP: {
        static const int stops[] = { 0, 1, 2, 5, 10, 15, 30, 60 };
        int i = 0;
        while (i < 7 && stops[i] < sh.set.sleep_min) i++;
        sh.set.sleep_min = stops[step(i, dir, 0, 7, 1)];
        break;
    }
    case K_GOAL: sh.set.goal_min = step(sh.set.goal_min, dir, 0, 240, 5); break;
    case K_SCALE: {
        /* Auto, then each scale this build carries a font pack for. */
        const ink_pack *packs;
        int n = ink_packs_builtin(&packs), stops[8] = { 0 }, count = 1, i = 0;
        for (int k2 = 0; k2 < n && count < 8; k2++) {
            bool seen = false;
            for (int j = 1; j < count; j++) seen |= stops[j] == packs[k2].scale_pct;
            if (!seen) stops[count++] = packs[k2].scale_pct;
        }
        while (i < count - 1 && stops[i] != sh.set.scale_pct) i++;
        sh.set.scale_pct = stops[step(i, dir, 0, count - 1, 1)];
        pick_pack();
        sh.history_n = 0;
        sh.full = true;
        break;
    }
    case K_HOUR: d.hour = (d.hour + dir + 24) % 24; break;
    case K_MINUTE: d.minute = (d.minute + dir + 60) % 60; break;
    case K_DAY: d.day = (d.day - 1 + dir + ink_days_in_month(d.year, d.month)) % ink_days_in_month(d.year, d.month) + 1; break;
    case K_MONTH: d.month = (d.month - 1 + dir + 12) % 12 + 1; break;
    case K_YEAR: d.year = step(d.year, dir, 2024, 2099, 1); break;
    default: return;
    }
    if (k >= K_HOUR) {
        int dim = ink_days_in_month(d.year, d.month);
        if (d.day > dim) d.day = dim;
        if (sh.p->set_wall_s) sh.p->set_wall_s(sh.p, ink_date_to(&d));
    } else {
        ink_settings_save(&sh.set);
    }
}

/* ---- screens ---- */

static int status(ink_ui *ui) {
    char clock[16];
    int pct = -1;
    bool charging = false;
    clock_text(clock, sizeof clock);
    if (sh.p->battery && !sh.p->battery(sh.p, &pct, &charging)) pct = -1;
    return ink_ui_status(ui, clock, pct, charging);
}

static const ink_book *current_book(void) {
    for (int i = 0; i < sh.lib.count; i++)
        if (!strcmp(sh.lib.books[i].path, sh.set.current)) return &sh.lib.books[i];
    return NULL;
}

static int draw_continue(ink_ui *ui, int x, int y, int w, int max_h) {
    const ink_book *b = current_book();
    y = ink_ui_section(ui, x, y, w, "Continue reading", NULL);
    if (!b) {
        y = ink_ui_text(ui, INK_FACE_TITLE_SM, x, y + U(8), w, sh.lib.count ? "No book open" : "No books yet");
        y = ink_ui_text_wrap(ui, INK_FACE_BODY, x, y + U(2), w, 3,
                             sh.lib.count ? "Choose one from Library." : "Copy EPUB or TXT files to the books folder.");
        return y + U(12);
    }
    int cover_h = max_h - U(INK_BAR_SECTION) - U(24);
    if (cover_h > U(170)) cover_h = U(170);
    if (cover_h < U(70)) cover_h = U(70);
    int cover_w = cover_h * INK_SHAPE_COVER_WIDTH / INK_SHAPE_COVER_HEIGHT;
    ink_rect card = ink_r(x, y + U(4), w, cover_h + U(16));
    ink_ui_cover(ui, ink_r(x, y + U(12), cover_w, cover_h), b->title);
    int tx = x + cover_w + U(16), tw = w - cover_w - U(16), ty = y + U(12);
    ty = ink_ui_text_wrap(ui, INK_FACE_TITLE_MD, tx, ty, tw, cover_h >= U(120) ? 3 : 1, b->title);
    if (b->author[0]) ty = ink_ui_text(ui, INK_FACE_META, tx, ty + U(2), tw, b->author);
    char pct[24];
    snprintf(pct, sizeof pct, b->finished ? "Finished" : "%d%% read", b->percent);
    int by = y + U(12) + cover_h - ink_face_line(ui->pack, INK_FACE_META) - U(10);
    if (by < ty + U(4)) by = ty + U(4);
    ink_ui_progress(ui, tx, by, tw, U(5), b->percent);
    ink_ui_text(ui, INK_FACE_META, tx, by + U(9), tw, pct);
    ink_ui_target(ui, ink_rect_inset(card, -U(8), 0), A_CONTINUE);
    return card.y + card.h + U(4);
}

static int draw_up_next(ink_ui *ui, int x, int y, int w, int rows) {
    const ink_book *cur = current_book();
    int shown = 0, row_h = U(INK_ROW_TWO_LINE);
    for (int i = 0; i < sh.lib.count && shown < rows; i++) {
        const ink_book *b = &sh.lib.books[i];
        if (b == cur || b->finished) continue;
        if (!shown) y = ink_ui_section(ui, x, y, w, "Up next", NULL);
        char pct[8] = "";
        if (b->started) snprintf(pct, sizeof pct, "%d%%", b->percent);
        ink_ui_row(ui, ink_r(x, y, w, row_h), b->title, b->author[0] ? b->author : (b->kind == INK_BOOK_EPUB ? "EPUB" : "Text"),
                   pct[0] ? pct : NULL, (uint16_t)(A_ITEM + i), true);
        y += row_h;
        shown++;
    }
    return y + (shown ? U(8) : 0);
}

static int draw_today(ink_ui *ui, int x, int y, int w) {
    int32_t today = ink_day_number(wall());
    int minutes = clock_known() ? ink_stats_minutes(&sh.stats, today) : 0;
    int streak = clock_known() ? ink_stats_streak(&sh.stats, today, sh.set.goal_min) : 0;
    char note[32] = "", text[48];
    if (streak > 1) snprintf(note, sizeof note, "%d-day streak", streak);
    y = ink_ui_section(ui, x, y, w, "Today", note[0] ? note : NULL);
    if (sh.set.goal_min) snprintf(text, sizeof text, "%d of %d min", minutes, sh.set.goal_min);
    else snprintf(text, sizeof text, "%d min read", minutes);
    y = ink_ui_text(ui, INK_FACE_TITLE_SM, x, y + U(2), w, text);
    if (sh.set.goal_min) {
        ink_ui_progress(ui, x, y + U(6), w, U(5), minutes * 100 / sh.set.goal_min);
        y += U(16);
    }
    return y + U(8);
}

static void draw_dock(ink_ui *ui) {
    static const char *const labels[] = { "Library", "Reading", "Settings" };
    int h = U(INK_BAR_DOCK), y = ui->h - h, w = ui->w / 3;
    ink_ui_rule(ui, 0, y, ui->w);
    for (int i = 0; i < 3; i++) {
        ink_rect r = ink_r(i * w, y + 2 * ink_hair(ui), i == 2 ? ui->w - 2 * w : w, h - 2 * ink_hair(ui));
        ink_ui_text_center(ui, INK_FACE_LABEL, r, labels[i], INK_BLACK);
        if (i) ink_fill(ui->c, ink_r(r.x, r.y + U(14), ink_hair(ui), r.h - U(28)), INK_BLACK);
        ink_ui_target(ui, r, (uint16_t)(A_LIBRARY + i));
    }
}

static void draw_home(ink_ui *ui) {
    int g = ink_ui_gutter(ui), y = status(ui);
    int bottom = ui->h - U(INK_BAR_DOCK);
    int units_w = ui->w * 100 / ui->scale, units_h = ui->h * 100 / ui->scale;
    bool two = units_w >= 700 && units_w > units_h;
    int col_w = two ? (ui->w - 3 * g) / 2 : ui->w - 2 * g;
    int today_h = U(INK_BAR_SECTION) + U(54), row_h = U(INK_ROW_TWO_LINE);
    /* Date and time lead the page when there is room for them. */
    if (clock_known() && units_h >= 420) {
        char clock[16], date[48];
        ink_date d = ink_date_from(wall());
        clock_text(clock, sizeof clock);
        snprintf(date, sizeof date, "%s, %d %s", ink_weekday_name(d.weekday), d.day, ink_month_name(d.month));
        y = ink_ui_text(ui, INK_FACE_DISPLAY, g, y + U(14), col_w, clock);
        y = ink_ui_text(ui, INK_FACE_BODY, g, y, col_w, date) + U(14);
    } else {
        y += U(10);
    }
    if (two) {
        int ry = U(INK_BAR_STATUS) + U(24), rx = 2 * g + col_w;
        draw_continue(ui, g, y, col_w, bottom - y);
        int rows = (bottom - ry - today_h - U(INK_BAR_SECTION) - U(8)) / row_h;
        ry = draw_up_next(ui, rx, ry, col_w, rows > 4 ? 4 : rows);
        if (bottom - ry >= today_h) draw_today(ui, rx, ry, col_w);
    } else {
        int left = bottom - y;
        bool today = left >= U(150) + today_h;
        int card_max = left - (today ? today_h : 0);
        int rows = (card_max - U(230) - U(INK_BAR_SECTION)) / row_h;
        if (rows > 3) rows = 3;
        if (rows < 0) rows = 0;
        if (rows) card_max -= U(INK_BAR_SECTION) + rows * row_h + U(8);
        y = draw_continue(ui, g, y, col_w, card_max);
        y = draw_up_next(ui, g, y + U(4), col_w, rows);
        if (today && bottom - y >= today_h) draw_today(ui, g, y, col_w);
    }
    draw_dock(ui);
}

static void draw_library(ink_ui *ui) {
    char note[24];
    snprintf(note, sizeof note, sh.lib.count == 1 ? "%d book" : "%d books", sh.lib.count);
    int g = ink_ui_gutter(ui), y = ink_ui_appbar(ui, "Library", sh.lib.count ? note : NULL, A_BACK);
    if (!sh.lib.count) {
        y = ink_ui_text(ui, INK_FACE_TITLE_SM, g, y + U(20), ui->w - 2 * g, "No books yet");
        y = ink_ui_text_wrap(ui, INK_FACE_BODY, g, y + U(4), ui->w - 2 * g, 2, "Copy EPUB or TXT files to this folder:");
        ink_ui_text_wrap(ui, INK_FACE_LABEL, g, y + U(4), ui->w - 2 * g, 2, sh.p->books_dir);
        return;
    }
    int row_h = U(INK_ROW_BOOK), pager_h = U(INK_BAR_PAGER);
    int per = (ui->h - y) / row_h;
    if (sh.lib.count > per) per = (ui->h - y - pager_h) / row_h;
    if (per < 1) per = 1;
    int pages = pages_for(sh.lib.count, per);
    if (sh.lib_page >= pages) sh.lib_page = pages - 1;
    for (int i = sh.lib_page * per; i < sh.lib.count && i < (sh.lib_page + 1) * per; i++, y += row_h) {
        const ink_book *b = &sh.lib.books[i];
        char meta[96], pct[12] = "";
        const char *state = b->finished ? "Finished" : b->started ? "Reading" : (b->kind == INK_BOOK_EPUB ? "EPUB" : "Text");
        if (b->author[0]) snprintf(meta, sizeof meta, "%.64s \xC2\xB7 %s", b->author, state);
        else snprintf(meta, sizeof meta, "%s", state);
        if (b->started && !b->finished) snprintf(pct, sizeof pct, "%d%%", b->percent);
        ink_rect r = ink_r(g, y, ui->w - 2 * g, row_h);
        ink_ui_row(ui, ink_r(r.x, r.y, r.w, r.h - U(6)), b->title, meta, pct[0] ? pct : NULL, 0, false);
        if (b->started) ink_ui_progress(ui, g, y + row_h - U(9), r.w, U(3), b->finished ? 100 : b->percent);
        else ink_ui_hairline(ui, g, y + row_h - ink_hair(ui), r.w);
        ink_ui_target(ui, ink_rect_inset(r, -U(8), 0), (uint16_t)(A_ITEM + i));
    }
    ink_ui_pager(ui, ui->h - pager_h, sh.lib_page, pages, A_PREV, A_NEXT);
}

static void draw_contents(ink_ui *ui) {
    int g = ink_ui_gutter(ui), y = ink_ui_appbar(ui, "Contents", NULL, A_BACK);
    int row_h = U(INK_ROW_COMPACT), pager_h = U(INK_BAR_PAGER);
    int per = (ui->h - y) / row_h;
    if (sh.toc_n > per) per = (ui->h - y - pager_h) / row_h;
    if (per < 1) per = 1;
    int pages = pages_for(sh.toc_n, per);
    if (sh.toc_page >= pages) sh.toc_page = pages - 1;
    int here = -1;
    for (int i = 0; i < sh.toc_n && sh.toc[i].off <= sh.page_off; i++) here = i;
    for (int i = sh.toc_page * per; i < sh.toc_n && i < (sh.toc_page + 1) * per; i++, y += row_h) {
        char pct[8];
        snprintf(pct, sizeof pct, "%d%%", sh.text.size ? (int)((int64_t)sh.toc[i].off * 100 / sh.text.size) : 0);
        ink_rect r = ink_r(g, y, ui->w - 2 * g, row_h);
        if (i == here) ink_fill(ui->c, ink_r(g, y + U(12), U(INK_SHAPE_ACCENT_MIN_THICKNESS), row_h - U(24)), INK_BLACK);
        ink_ui_row(ui, ink_r(r.x + U(12), r.y, r.w - U(12), r.h), sh.toc[i].title, NULL, pct, 0, true);
        ink_ui_target(ui, ink_rect_inset(r, -U(8), 0), (uint16_t)(A_ITEM + i));
    }
    ink_ui_pager(ui, ui->h - pager_h, sh.toc_page, pages, A_PREV, A_NEXT);
}

static void ledger_cell(ink_ui *ui, ink_rect r, const char *label, const char *value) {
    ink_ui_text(ui, INK_FACE_META, r.x, r.y + U(6), r.w - U(8), label);
    ink_ui_text(ui, INK_FACE_TITLE_SM, r.x, r.y + U(6) + ink_face_line(ui->pack, INK_FACE_META), r.w - U(8), value);
}

static void draw_stats(ink_ui *ui) {
    int g = ink_ui_gutter(ui), y = ink_ui_appbar(ui, "Reading", NULL, A_BACK), w = ui->w - 2 * g;
    if (!clock_known()) {
        y = ink_ui_text(ui, INK_FACE_TITLE_SM, g, y + U(20), w, "Set the date and time");
        ink_ui_text_wrap(ui, INK_FACE_BODY, g, y + U(4), w, 3, "Reading time is counted per day. Set the clock in Settings.");
        return;
    }
    int32_t today = ink_day_number(wall());
    char a[24], b[24], c[24];
    int streak = ink_stats_streak(&sh.stats, today, sh.set.goal_min);
    snprintf(a, sizeof a, "%d min", ink_stats_minutes(&sh.stats, today));
    snprintf(b, sizeof b, streak == 1 ? "%d day" : "%d days", streak);
    if (sh.set.goal_min) snprintf(c, sizeof c, "%d min", sh.set.goal_min); else snprintf(c, sizeof c, "Off");
    int cell = w / 3, ledger_h = U(52);
    y += U(8);
    ink_ui_rule(ui, g, y, w);
    ledger_cell(ui, ink_r(g, y, cell, ledger_h), "Today", a);
    ledger_cell(ui, ink_r(g + cell + U(10), y, cell, ledger_h), "Streak", b);
    ledger_cell(ui, ink_r(g + 2 * cell + U(10), y, cell, ledger_h), "Daily goal", c);
    for (int i = 1; i < 3; i++) ink_fill(ui->c, ink_r(g + i * cell, y + U(8), ink_hair(ui), ledger_h - U(12)), INK_BLACK);
    y += ledger_h + U(12);

    y = ink_ui_section(ui, g, y, w, "Last 7 days", NULL);
    int chart_h = U(92), label_h = ink_face_line(ui->pack, INK_FACE_META);
    if (y + chart_h + 2 * label_h + U(8) > ui->h) chart_h = ui->h - y - 2 * label_h - U(8);
    if (chart_h < U(30)) return;
    int minutes[7], peak = sh.set.goal_min > 10 ? sh.set.goal_min : 10, total = 0;
    for (int i = 0; i < 7; i++) {
        minutes[i] = ink_stats_minutes(&sh.stats, today - 6 + i);
        if (minutes[i] > peak) peak = minutes[i];
        total += minutes[i];
    }
    int slot = w / 7, bar_w = slot - U(10), base = y + label_h + chart_h;
    for (int i = 0; i < 7; i++) {
        int x = g + i * slot + (slot - bar_w) / 2, h = minutes[i] * chart_h / peak;
        char text[8];
        if (minutes[i] && h < U(3)) h = U(3);
        ink_rect bar = ink_r(x, base - h, bar_w, h);
        /* Solid when the day met the goal, outlined when it did not. */
        if (sh.set.goal_min && minutes[i] < sh.set.goal_min) ink_frame(ui->c, bar, 2 * ink_hair(ui), INK_BLACK);
        else ink_fill(ui->c, bar, INK_BLACK);
        if (minutes[i]) {
            snprintf(text, sizeof text, "%d", minutes[i]);
            ink_ui_text_center(ui, INK_FACE_META, ink_r(x, base - h - label_h, bar_w, label_h), text, INK_BLACK);
        }
        ink_date d = ink_date_from((int64_t)(today - 6 + i) * 86400);
        snprintf(text, sizeof text, "%.2s", ink_weekday_name(d.weekday));
        ink_ui_text_center(ui, INK_FACE_META, ink_r(x, base + U(4), bar_w, label_h), text, INK_BLACK);
    }
    if (sh.set.goal_min) ink_hdash(ui->c, g, base - sh.set.goal_min * chart_h / peak, w, ink_hair(ui), U(4), INK_BLACK);
    ink_ui_hairline(ui, g, base, w);
    y = base + label_h + U(14);
    if (y + ink_face_line(ui->pack, INK_FACE_BODY) <= ui->h) {
        char text[48];
        snprintf(text, sizeof text, "%d min this week", total);
        ink_ui_text(ui, INK_FACE_BODY, g, y, w, text);
    }
}

static void draw_about(ink_ui *ui) {
    int g = ink_ui_gutter(ui), y = ink_ui_appbar(ui, "About this device", NULL, A_BACK);
    int row_h = U(INK_ROW_COMPACT);
    char panel[48], scale[24], books[24];
    snprintf(panel, sizeof panel, "%d \xC3\x97 %d, %d dpi, %s", sh.d->w, sh.d->h, sh.d->dpi,
             sh.d->fmt == INK_FMT_MONO1 ? "2 tones" : "16 greys");
    snprintf(scale, sizeof scale, "%d%%", sh.pack->scale_pct);
    snprintf(books, sizeof books, "%d", sh.lib.count);
    const char *rows[][2] = { { "System", "Ink OS " INK_OS_VERSION }, { "Board", sh.p->board }, { "Display", panel },
                              { "Interface size", scale }, { "Books", books }, { "Books folder", sh.p->books_dir } };
    for (size_t i = 0; i < sizeof rows / sizeof *rows && y + row_h <= ui->h; i++, y += row_h) {
        /* Long values such as paths get the row to themselves under the label. */
        bool wide = ink_text_width(ui->pack, INK_FACE_BODY, rows[i][1], -1) > (ui->w - 2 * g) * 55 / 100;
        ink_ui_row(ui, ink_r(g, y, ui->w - 2 * g, row_h), rows[i][0], wide ? rows[i][1] : NULL, wide ? NULL : rows[i][1], 0, true);
    }
}

static void draw_sleep(ink_ui *ui) {
    const ink_book *b = current_book();
    int cy = ui->h / 2;
    if (b) {
        int ch = ui->h * 45 / 100, cw = ch * INK_SHAPE_COVER_WIDTH / INK_SHAPE_COVER_HEIGHT;
        if (cw > ui->w * 60 / 100) { cw = ui->w * 60 / 100; ch = cw * INK_SHAPE_COVER_HEIGHT / INK_SHAPE_COVER_WIDTH; }
        ink_rect cover = ink_r((ui->w - cw) / 2, cy - ch / 2 - U(20), cw, ch);
        ink_ui_cover(ui, cover, b->title);
        char pct[24];
        snprintf(pct, sizeof pct, b->finished ? "Finished" : "%d%% read", b->percent);
        ink_ui_progress(ui, cover.x, cover.y + ch + U(14), cw, U(5), b->percent);
        ink_ui_text_center(ui, INK_FACE_META, ink_r(0, cover.y + ch + U(24), ui->w, U(22)), pct, INK_BLACK);
    } else {
        ink_ui_text_center(ui, INK_FACE_DISPLAY, ink_r(0, cy - U(40), ui->w, U(44)), "Ink", INK_BLACK);
    }
    ink_ui_text_center(ui, INK_FACE_META, ink_r(0, ui->h - U(40), ui->w, U(20)), "Sleeping. Press a button to wake.", INK_BLACK);
}

static void draw(void) {
    ink_ui *ui = &sh.ui;
    ink_ui_begin(ui, &sh.cur, sh.pack);
    switch (top()) {
    case S_HOME: draw_home(ui); break;
    case S_LIBRARY: draw_library(ui); break;
    case S_READER: draw_reader(ui); break;
    case S_READ_MENU: draw_rows(ui, ink_ui_appbar(ui, sh.st.title, NULL, A_BACK), menu_rows, 6); break;
    case S_CONTENTS: draw_contents(ui); break;
    case S_STATS: draw_stats(ui); break;
    case S_SETTINGS: draw_rows(ui, ink_ui_appbar(ui, "Settings", NULL, A_BACK), settings_rows, 11); break;
    case S_CLOCK: draw_rows(ui, ink_ui_appbar(ui, "Date and time", NULL, A_BACK), clock_rows, 5); break;
    case S_ABOUT: draw_about(ui); break;
    }
    if (sh.notice[0]) {
        /* Notice: one inverse strip above the dock. */
        int h = U(42), y = ui->h - h - (top() == S_HOME ? U(INK_BAR_DOCK) : 0);
        ink_fill(ui->c, ink_r(0, y, ui->w, h), INK_BLACK);
        ink_text_fit(ui->c, ui->pack, INK_FACE_LABEL, ink_ui_gutter(ui), y + (h - ink_face_line(ui->pack, INK_FACE_LABEL)) / 2,
                     ui->w - 2 * ink_ui_gutter(ui), sh.notice, INK_WHITE);
    }
    if (top() != S_READER) ink_ui_end(ui);
    sh.shown_minute = wall() / 60;
}

/* ---- refresh ---- */

static void flush_now(ink_wave wave) {
    ink_rect all = ink_r(0, 0, sh.cur.w, sh.cur.h);
    size_t bytes = ink_canvas_bytes(sh.cur.w, sh.cur.h, sh.cur.fmt);
    if (!sh.shown || wave == INK_WAVE_FULL || !(sh.d->caps & INK_CAP_PARTIAL)) {
        sh.d->flush(sh.d, &sh.cur, all, INK_WAVE_FULL);
        sh.spent = 0;
    } else {
        ink_rect changed = ink_diff(&sh.prev, &sh.cur);
        if (ink_rect_empty(changed)) return;
        long area = (long)changed.w * changed.h, screen_area = (long)sh.cur.w * sh.cur.h;
        if (top() != S_READER && area * 3 > screen_area && ++sh.spent >= INK_REFRESH_BUDGET) {
            sh.d->flush(sh.d, &sh.cur, all, INK_WAVE_FULL);
            sh.spent = 0;
        } else {
            sh.d->flush(sh.d, &sh.cur, changed, area * 8 < screen_area ? INK_WAVE_FAST : wave);
        }
    }
    memcpy(sh.prev.px, sh.cur.px, bytes);
    sh.shown = true;
}

void ink_shell_render(void) {
    if (!sh.dirty) return;
    draw();
    flush_now(sh.full ? INK_WAVE_FULL : INK_WAVE_PARTIAL);
    sh.dirty = false;
    sh.full = false;
}

const ink_canvas *ink_shell_frame(void) { return &sh.cur; }

/* ---- navigation ---- */

static void push(screen s) {
    if (sh.depth + 1 < (int)(sizeof sh.stack / sizeof *sh.stack)) sh.stack[++sh.depth] = s;
    sh.rows_page = 0;
    sh.ui.focus = 0;
    sh.dirty = true;
}

static void leave_reader(void) {
    reader_close();
    sh.set.resume = 0;
    ink_settings_save(&sh.set);
    ink_library_scan(&sh.lib, sh.p->books_dir);
}

static void pop(void) {
    if (!sh.depth) return;
    if (top() == S_READER) leave_reader();
    sh.depth--;
    sh.rows_page = 0;
    sh.ui.focus = 0;
    sh.dirty = true;
}

static void go_home(void) {
    while (sh.depth) pop();
    sh.dirty = true;
}

static void act(uint16_t id) {
    screen s = top();
    sh.dirty = true;
    if (id == A_BACK) { pop(); return; }
    if (id == A_PREV || id == A_NEXT) {
        int dir = id == A_NEXT ? 1 : -1;
        if (s == S_READER) { turn(dir); return; }
        int *page = s == S_LIBRARY ? &sh.lib_page : s == S_CONTENTS ? &sh.toc_page : &sh.rows_page;
        if (*page + dir >= 0) *page += dir; /* the screen clamps the upper end */
        return;
    }
    if (s == S_HOME) {
        if (id == A_LIBRARY) { ink_library_scan(&sh.lib, sh.p->books_dir); sh.lib_page = 0; push(S_LIBRARY); }
        else if (id == A_STATS) push(S_STATS);
        else if (id == A_SETTINGS) push(S_SETTINGS);
        else if (id == A_CONTINUE) ink_shell_open(sh.set.current);
        else if (id >= A_ITEM && id - A_ITEM < sh.lib.count) ink_shell_open(sh.lib.books[id - A_ITEM].path);
        return;
    }
    if (s == S_LIBRARY && id >= A_ITEM && id - A_ITEM < sh.lib.count) {
        char path[INK_PATH_MAX]; /* opening rescans and reorders the library */
        snprintf(path, sizeof path, "%s", sh.lib.books[id - A_ITEM].path);
        ink_shell_open(path);
        return;
    }
    if (s == S_CONTENTS && id >= A_ITEM && id - A_ITEM < sh.toc_n) {
        sh.page_off = sh.toc[id - A_ITEM].off;
        sh.history_n = 0;
        sh.depth = 1; /* back to the page */
        save_position();
        return;
    }
    if (id >= A_MINUS && id < A_PLUS) { row_step((row_key)(id - A_MINUS), -1); return; }
    if (id >= A_PLUS && id < A_ROW) { row_step((row_key)(id - A_PLUS), 1); return; }
    if (id >= A_ROW && id < A_ITEM) {
        switch ((row_key)(id - A_ROW)) {
        case K_JUSTIFY: sh.set.justify = !sh.set.justify; ink_settings_save(&sh.set); break;
        case K_CLOCK24: sh.set.clock24 = !sh.set.clock24; ink_settings_save(&sh.set); break;
        case K_TIME: push(S_CLOCK); break;
        case K_ABOUT: push(S_ABOUT); break;
        case K_CLEAN: sh.full = true; if (s == S_READ_MENU) pop(); break;
        case K_CONTENTS: {
            int here = 0;
            for (int i = 0; i < sh.toc_n && sh.toc[i].off <= sh.page_off; i++) here = i;
            push(S_CONTENTS);
            sh.toc_page = 0;
            /* Open on the page holding the current chapter. */
            int row_h = ink_u(&sh.ui, INK_ROW_COMPACT), avail = sh.d->h - ink_u(&sh.ui, INK_BAR_APP);
            int per = avail / row_h;
            if (sh.toc_n > per) per = (avail - ink_u(&sh.ui, INK_BAR_PAGER)) / row_h;
            if (per > 0) sh.toc_page = here / per;
            break;
        }
        case K_HOME: go_home(); break;
        default: break;
        }
    }
}

void ink_shell_save(void) {
    if (sh.open) { count_reading(); save_position(); }
    ink_stats_save(&sh.stats);
    ink_settings_save(&sh.set);
}

static void sleep_now(void) {
    ink_shell_save();
    if (sh.open) ink_library_scan(&sh.lib, sh.p->books_dir); /* fresh progress for the sleep screen */
    ink_ui_begin(&sh.ui, &sh.cur, sh.pack);
    draw_sleep(&sh.ui);
    sh.d->flush(sh.d, &sh.cur, ink_r(0, 0, sh.cur.w, sh.cur.h), INK_WAVE_FULL);
    if (sh.d->sleep) sh.d->sleep(sh.d);
    if (sh.p->suspend) {
        sh.p->suspend(sh.p);
    } else {
        ink_event ev;
        while (!sh.p->wait_event(sh.p, &ev, -1)) {}
    }
    /* Awake again (ports that deep-sleep restart instead and resume from settings). */
    sh.last_input_ms = sh.p->now_ms(sh.p);
    sh.last_turn_ms = sh.open ? sh.last_input_ms : 0;
    sh.shown = false;
    sh.dirty = true;
}

bool ink_shell_handle(const ink_event *ev) {
    int64_t now = sh.p->now_ms(sh.p);
    if (ev->type == INK_EV_QUIT) { ink_shell_save(); return false; }
    if (ev->type == INK_EV_NONE) {
        if (sh.set.sleep_min && now - sh.last_input_ms >= (int64_t)sh.set.sleep_min * 60000) sleep_now();
        else if (top() == S_HOME && wall() / 60 != sh.shown_minute) sh.dirty = true;
        else if ((top() == S_SETTINGS || top() == S_CLOCK) && wall() / 60 != sh.shown_minute) sh.dirty = true;
        return true;
    }
    sh.last_input_ms = now;
    if (sh.notice[0]) { sh.notice[0] = 0; sh.dirty = true; }
    ink_ui *ui = &sh.ui;
    bool reading = top() == S_READER;
    if (ev->type == INK_EV_KEY) {
        switch ((ink_key)ev->key) {
        case INK_KEY_POWER: sleep_now(); break;
        case INK_KEY_HOME: if (sh.depth) go_home(); else sh.full = sh.dirty = true; break;
        case INK_KEY_BACK: if (ev->held) go_home(); else act(A_BACK); break;
        case INK_KEY_PAGE_NEXT: act(A_NEXT); break;
        case INK_KEY_PAGE_PREV: act(A_PREV); break;
        case INK_KEY_SELECT:
            if (reading) { push(S_READ_MENU); break; }
            if (ev->held) { act(A_BACK); break; } /* one-button boards: hold to go back */
            if (!ui->show_focus) { ui->show_focus = true; sh.dirty = true; break; }
            if (ui->focus) act(ui->focus);
            break;
        case INK_KEY_UP: case INK_KEY_LEFT:
            if (reading) act(A_PREV); else if (ink_ui_move(ui, (ink_key)ev->key)) sh.dirty = true;
            break;
        case INK_KEY_DOWN: case INK_KEY_RIGHT:
            if (reading) act(A_NEXT); else if (ink_ui_move(ui, (ink_key)ev->key)) sh.dirty = true;
            break;
        default: break;
        }
        return true;
    }
    if (ui->show_focus) { ui->show_focus = false; sh.dirty = true; }
    if (ev->type == INK_EV_SWIPE) {
        if (ev->dir == INK_DIR_LEFT) act(A_NEXT);
        else if (ev->dir == INK_DIR_RIGHT) act(A_PREV);
        else if (reading && ev->dir == INK_DIR_DOWN) push(S_READ_MENU);
        return true;
    }
    if (reading) {
        /* Top strip or a hold opens the menu; the left third goes back. */
        if (ev->type == INK_EV_HOLD || ev->y < sh.d->h * 12 / 100) push(S_READ_MENU);
        else act(ev->x < sh.d->w * 30 / 100 ? A_PREV : A_NEXT);
        return true;
    }
    if (ev->type == INK_EV_TAP) {
        uint16_t id = ink_ui_hit(ui, ev->x, ev->y);
        if (id) { ui->focus = id; act(id); }
    }
    return true;
}

int ink_shell_timeout(void) {
    int64_t wait = -1;
    if (sh.set.sleep_min) {
        wait = sh.last_input_ms + (int64_t)sh.set.sleep_min * 60000 - sh.p->now_ms(sh.p);
        if (wait < 0) wait = 0;
    }
    screen s = top();
    if ((s == S_HOME || s == S_SETTINGS || s == S_CLOCK) && clock_known()) {
        int64_t minute = (60 - wall() % 60) * 1000 + 200;
        if (wait < 0 || minute < wait) wait = minute;
    }
    return wait > 0x3fffffff ? 0x3fffffff : (int)wait;
}

void ink_shell_close(void) {
    if (!sh.p) return;
    ink_shell_save();
    if (sh.open) ink_text_close(&sh.text);
    free(sh.toc);
    ink_library_free(&sh.lib);
    free(sh.cur.px);
    free(sh.prev.px);
    memset(&sh, 0, sizeof sh);
}

bool ink_shell_init(ink_platform *p) {
    ink_shell_close();
    sh.p = p;
    sh.d = p->display;
    ink_data_init(p->data_dir);
    ink_settings_load(&sh.set);
    ink_stats_load(&sh.stats);
    pick_pack();
    if (!sh.pack) { sh.p = NULL; return false; }
    size_t bytes = ink_canvas_bytes(sh.d->w, sh.d->h, sh.d->fmt);
    uint8_t *a = malloc(bytes), *b = malloc(bytes);
    if (!a || !b) { free(a); free(b); sh.p = NULL; return false; }
    ink_canvas_init(&sh.cur, a, sh.d->w, sh.d->h, sh.d->fmt);
    ink_canvas_init(&sh.prev, b, sh.d->w, sh.d->h, sh.d->fmt);
    sh.ui.scale = (int16_t)sh.pack->scale_pct;
    ink_library_scan(&sh.lib, p->books_dir);
    sh.last_input_ms = p->now_ms(p);
    sh.stack[0] = S_HOME;
    sh.dirty = true;
    /* Waking from deep sleep in a book goes straight back to the page. */
    if (sh.set.resume && sh.set.current[0] && !ink_shell_open(sh.set.current)) {
        sh.set.resume = 0;
        sh.notice[0] = 0;
    }
    return true;
}

void ink_shell_run(ink_platform *p) {
    if (!ink_shell_init(p)) return;
    for (;;) {
        ink_shell_render();
        ink_event ev = { 0 };
        if (!p->wait_event(p, &ev, ink_shell_timeout())) ev.type = INK_EV_NONE;
        if (!ink_shell_handle(&ev)) break;
    }
    ink_shell_close();
}
