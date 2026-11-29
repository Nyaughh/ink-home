#include "ink/ui.h"

#include <stdio.h>
#include <string.h>

#define U(n) ink_u(ui, n)

void ink_ui_begin(ink_ui *ui, ink_canvas *c, const ink_pack *pack) {
    ui->c = c;
    ui->pack = pack;
    ui->w = c->w;
    ui->h = c->h;
    ui->scale = (int16_t)pack->scale_pct;
    ui->target_count = 0;
    ink_canvas_unclip(c);
    ink_clear(c, INK_WHITE);
}

int ink_ui_gutter(const ink_ui *ui) {
    int units = ui->w * 100 / ui->scale;
    return ink_u(ui, units >= INK_WINDOW_MEDIUM_MIN ? INK_WINDOW_MEDIUM_GUTTER
                     : units < 360 ? 12 : INK_WINDOW_COMPACT_GUTTER);
}

void ink_ui_target(ink_ui *ui, ink_rect r, uint16_t id) {
    if (ui->target_count == INK_UI_TARGETS || !id) return;
    ui->targets[ui->target_count].r = r;
    ui->targets[ui->target_count].id = id;
    ui->target_count++;
}

static int focus_index(const ink_ui *ui) {
    for (int i = 0; i < ui->target_count; i++)
        if (ui->targets[i].id == ui->focus) return i;
    return -1;
}

void ink_ui_end(ink_ui *ui) {
    ink_canvas_unclip(ui->c);
    int i = focus_index(ui);
    if (i < 0) {
        /* The focused thing went away (page change); fall to the first target. */
        ui->focus = ui->target_count ? ui->targets[0].id : 0;
        i = ui->target_count ? 0 : -1;
    }
    if (!ui->show_focus || i < 0) return;
    /* An inverted frame reads on paper and on inverse fills alike. */
    ink_rect r = ink_rect_inset(ui->targets[i].r, U(1), U(1));
    int t = U(3) < 2 ? 2 : U(3);
    ink_invert(ui->c, ink_r(r.x, r.y, r.w, t));
    ink_invert(ui->c, ink_r(r.x, r.y + r.h - t, r.w, t));
    ink_invert(ui->c, ink_r(r.x, r.y + t, t, r.h - 2 * t));
    ink_invert(ui->c, ink_r(r.x + r.w - t, r.y + t, t, r.h - 2 * t));
}

uint16_t ink_ui_hit(const ink_ui *ui, int x, int y) {
    /* Later targets sit on top. */
    for (int i = ui->target_count - 1; i >= 0; i--)
        if (ink_rect_has(ui->targets[i].r, x, y)) return ui->targets[i].id;
    return 0;
}

bool ink_ui_move(ink_ui *ui, ink_key key) {
    if (!ui->target_count) return false;
    int cur = focus_index(ui);
    if (cur < 0 || !ui->show_focus) {
        ui->show_focus = true;
        if (cur < 0) ui->focus = ui->targets[0].id;
        return true;
    }
    ink_rect a = ui->targets[cur].r;
    int ax = a.x + a.w / 2, ay = a.y + a.h / 2, best = -1;
    long best_score = 0;
    for (int i = 0; i < ui->target_count; i++) {
        if (i == cur) continue;
        ink_rect b = ui->targets[i].r;
        int dx = b.x + b.w / 2 - ax, dy = b.y + b.h / 2 - ay;
        long along, across;
        switch (key) {
        case INK_KEY_UP:    along = -dy; across = dx; break;
        case INK_KEY_DOWN:  along = dy;  across = dx; break;
        case INK_KEY_LEFT:  along = -dx; across = dy; break;
        default:            along = dx;  across = dy; break;
        }
        if (across < 0) across = -across;
        if (along <= 0 || across > 2 * along + (key == INK_KEY_UP || key == INK_KEY_DOWN ? a.w : a.h) / 2) continue;
        long score = along + 3 * across;
        if (best < 0 || score < best_score) { best = i; best_score = score; }
    }
    if (best < 0) {
        /* Nothing that way: step through in drawing order so every target
         * stays reachable with two keys. */
        bool back = key == INK_KEY_UP || key == INK_KEY_LEFT;
        best = (cur + (back ? ui->target_count - 1 : 1)) % ui->target_count;
    }
    ui->focus = ui->targets[best].id;
    return true;
}

int ink_ui_text(ink_ui *ui, ink_face f, int x, int y, int max_w, const char *s) {
    ink_text_fit(ui->c, ui->pack, f, x, y, max_w, s, INK_BLACK);
    return y + ink_face_line(ui->pack, f);
}

void ink_ui_text_right(ink_ui *ui, ink_face f, int right, int y, const char *s) {
    ink_draw_text(ui->c, ui->pack, f, right - ink_text_width(ui->pack, f, s, -1), y, s, -1, INK_BLACK);
}

void ink_ui_text_center(ink_ui *ui, ink_face f, ink_rect r, const char *s, uint8_t gray) {
    int w = ink_text_width(ui->pack, f, s, -1);
    ink_draw_text(ui->c, ui->pack, f, r.x + (r.w - w) / 2, r.y + (r.h - ink_face_line(ui->pack, f)) / 2, s, -1, gray);
}

int ink_ui_text_wrap(ink_ui *ui, ink_face f, int x, int y, int max_w, int max_lines, const char *s) {
    int n = (int)strlen(s), line_h = ink_face_line(ui->pack, f);
    for (int i = 0; i < max_lines && n > 0; i++) {
        if (i == max_lines - 1) {
            ink_text_fit(ui->c, ui->pack, f, x, y, max_w, s, INK_BLACK);
            return y + line_h;
        }
        int take = ink_text_break(ui->pack, f, s, n, max_w);
        ink_draw_text(ui->c, ui->pack, f, x, y, s, take, INK_BLACK);
        s += take;
        n -= take;
        while (n > 0 && *s == ' ') { s++; n--; }
        y += line_h;
    }
    return y;
}

void ink_ui_hairline(ink_ui *ui, int x, int y, int w) {
    ink_fill(ui->c, ink_r(x, y, w, ink_hair(ui)), INK_BLACK);
}

void ink_ui_rule(ink_ui *ui, int x, int y, int w) {
    ink_fill(ui->c, ink_r(x, y, w, 2 * ink_hair(ui)), INK_BLACK);
}

int ink_ui_status(ink_ui *ui, const char *clock, int battery_pct, bool charging) {
    int g = ink_ui_gutter(ui), h = U(INK_BAR_STATUS);
    int ty = (h - ink_face_line(ui->pack, INK_FACE_LABEL)) / 2;
    ink_draw_text(ui->c, ui->pack, INK_FACE_LABEL, g, ty, clock, -1, INK_BLACK);
    if (battery_pct >= 0) {
        int bw = U(22), bh = U(11), bx = ui->w - g - bw - U(2), by = (h - bh) / 2, t = ink_hair(ui);
        ink_frame(ui->c, ink_r(bx, by, bw, bh), t, INK_BLACK);
        ink_fill(ui->c, ink_r(bx + bw, by + bh / 4, U(2), bh - 2 * (bh / 4)), INK_BLACK);
        int inner = bw - 4 * t, level = inner * (battery_pct > 100 ? 100 : battery_pct) / 100;
        ink_fill(ui->c, ink_r(bx + 2 * t, by + 2 * t, level, bh - 4 * t), INK_BLACK);
        char text[20];
        snprintf(text, sizeof text, "%s%d%%", charging ? "+" : "", battery_pct);
        ink_ui_text_right(ui, INK_FACE_LABEL, bx - U(6), ty, text);
    }
    ink_ui_hairline(ui, 0, h - ink_hair(ui), ui->w);
    return h;
}

int ink_ui_appbar(ink_ui *ui, const char *title, const char *note, uint16_t back_id) {
    int g = ink_ui_gutter(ui), h = U(INK_BAR_APP), x = g;
    if (back_id) {
        int side = U(INK_SHAPE_MIN_TOUCH) < h ? U(INK_SHAPE_MIN_TOUCH) : h;
        ink_rect r = ink_r(0, (h - side) / 2, g + U(30), side);
        ink_ui_text_center(ui, INK_FACE_TITLE_MD, ink_r(g - U(2), 0, U(24), h), "\xE2\x86\x90", INK_BLACK);
        ink_ui_target(ui, r, back_id);
        x = g + U(38);
    }
    int note_w = note ? ink_text_width(ui->pack, INK_FACE_META, note, -1) + U(12) : 0;
    ink_face f = back_id ? INK_FACE_TITLE_MD : INK_FACE_TITLE_LG;
    ink_text_fit(ui->c, ui->pack, f, x, (h - ink_face_line(ui->pack, f)) / 2, ui->w - g - x - note_w, title, INK_BLACK);
    if (note) ink_ui_text_right(ui, INK_FACE_META, ui->w - g, (h - ink_face_line(ui->pack, INK_FACE_META)) / 2, note);
    ink_ui_rule(ui, 0, h - 2 * ink_hair(ui), ui->w);
    return h;
}

int ink_ui_section(ink_ui *ui, int x, int y, int w, const char *label, const char *note) {
    int h = U(INK_BAR_SECTION);
    ink_ui_rule(ui, x, y, w);
    int ty = y + (h - ink_face_line(ui->pack, INK_FACE_LABEL)) / 2 + ink_hair(ui);
    ink_draw_text(ui->c, ui->pack, INK_FACE_LABEL, x, ty, label, -1, INK_BLACK);
    if (note) ink_ui_text_right(ui, INK_FACE_META, x + w, ty, note);
    return y + h;
}

void ink_ui_row(ink_ui *ui, ink_rect r, const char *title, const char *meta, const char *value,
                uint16_t id, bool divider) {
    int value_w = value ? ink_text_width(ui->pack, INK_FACE_BODY, value, -1) + U(12) : 0;
    int text_w = r.w - value_w;
    int title_h = ink_face_line(ui->pack, INK_FACE_BODY_LG), meta_h = meta ? ink_face_line(ui->pack, INK_FACE_META) : 0;
    int y = r.y + (r.h - title_h - meta_h) / 2;
    ink_text_fit(ui->c, ui->pack, INK_FACE_BODY_LG, r.x, y, text_w, title, INK_BLACK);
    if (meta) ink_text_fit(ui->c, ui->pack, INK_FACE_META, r.x, y + title_h, text_w, meta, INK_BLACK);
    if (value) ink_ui_text_right(ui, INK_FACE_BODY, r.x + r.w, r.y + (r.h - ink_face_line(ui->pack, INK_FACE_BODY)) / 2, value);
    if (divider) ink_ui_hairline(ui, r.x, r.y + r.h - ink_hair(ui), r.w);
    /* The target reaches into the gutter so the focus frame clears the text. */
    if (id) ink_ui_target(ui, ink_rect_inset(r, -U(8), 0), id);
}

void ink_ui_progress(ink_ui *ui, int x, int y, int w, int thickness, int percent) {
    int hair = ink_hair(ui);
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    ink_fill(ui->c, ink_r(x, y + (thickness - hair) / 2, w, hair), INK_BLACK);
    int fill = w * percent / 100;
    if (percent > 0 && fill < thickness) fill = thickness;
    ink_fill(ui->c, ink_r(x, y, fill, thickness), INK_BLACK);
}

void ink_ui_button(ink_ui *ui, ink_rect r, const char *label, bool primary, uint16_t id) {
    if (primary) ink_fill(ui->c, r, INK_BLACK);
    else ink_frame(ui->c, r, 2 * ink_hair(ui), INK_BLACK);
    ink_ui_text_center(ui, INK_FACE_LABEL, r, label, primary ? INK_WHITE : INK_BLACK);
    ink_ui_target(ui, r, id);
}

void ink_ui_switch(ink_ui *ui, int right, int cy, bool on) {
    int w = U(44), h = U(24), pad = U(4), knob = h - 2 * pad;
    ink_rect r = ink_r(right - w, cy - h / 2, w, h);
    if (on) {
        ink_fill(ui->c, r, INK_BLACK);
        ink_fill(ui->c, ink_r(r.x + w - pad - knob, r.y + pad, knob, knob), INK_WHITE);
    } else {
        ink_frame(ui->c, r, 2 * ink_hair(ui), INK_BLACK);
        ink_fill(ui->c, ink_r(r.x + pad, r.y + pad, knob, knob), INK_BLACK);
    }
}

void ink_ui_stepper(ink_ui *ui, int right, int cy, const char *value, uint16_t minus_id, uint16_t plus_id) {
    int bw = U(38), bh = U(34), vw = U(64), hair = ink_hair(ui);
    ink_rect plus = ink_r(right - bw, cy - bh / 2, bw, bh);
    ink_rect minus = ink_r(right - 2 * bw - vw, cy - bh / 2, bw, bh);
    ink_frame(ui->c, plus, hair, INK_BLACK);
    ink_frame(ui->c, minus, hair, INK_BLACK);
    ink_ui_text_center(ui, INK_FACE_TITLE_SM, plus, "+", INK_BLACK);
    ink_ui_text_center(ui, INK_FACE_TITLE_SM, minus, "\xE2\x88\x92", INK_BLACK);
    ink_ui_text_center(ui, INK_FACE_LABEL, ink_r(minus.x + bw, minus.y, vw, bh), value, INK_BLACK);
    /* Touch targets reach the full row height around the drawn buttons. */
    int grow = (U(INK_SHAPE_MIN_TOUCH) - bh) / 2;
    ink_ui_target(ui, ink_rect_inset(minus, 0, -grow), minus_id);
    ink_ui_target(ui, ink_rect_inset(plus, 0, -grow), plus_id);
}

void ink_ui_pager(ink_ui *ui, int y, int page, int pages, uint16_t prev_id, uint16_t next_id) {
    if (pages <= 1) return;
    int g = ink_ui_gutter(ui), h = U(INK_BAR_PAGER), side = U(INK_SHAPE_MIN_TOUCH);
    char text[32];
    snprintf(text, sizeof text, "%d / %d", page + 1, pages);
    ink_ui_hairline(ui, g, y, ui->w - 2 * g);
    ink_ui_text_center(ui, INK_FACE_META, ink_r(0, y, ui->w, h), text, INK_BLACK);
    ink_rect prev = ink_r(g, y, side * 2, h), next = ink_r(ui->w - g - side * 2, y, side * 2, h);
    if (page > 0) {
        ink_draw_text(ui->c, ui->pack, INK_FACE_TITLE_SM, g, y + (h - ink_face_line(ui->pack, INK_FACE_TITLE_SM)) / 2, "\xE2\x86\x90", -1, INK_BLACK);
        ink_ui_target(ui, prev, prev_id);
    }
    if (page + 1 < pages) {
        ink_ui_text_right(ui, INK_FACE_TITLE_SM, ui->w - g, y + (h - ink_face_line(ui->pack, INK_FACE_TITLE_SM)) / 2, "\xE2\x86\x92");
        ink_ui_target(ui, next, next_id);
    }
}

void ink_ui_cover(ink_ui *ui, ink_rect r, const char *title) {
    int hair = ink_hair(ui), pad = U(6);
    ink_fill(ui->c, r, INK_WHITE);
    ink_frame(ui->c, r, 2 * hair, INK_BLACK);
    ink_fill(ui->c, ink_r(r.x + pad, r.y + pad, U(INK_SHAPE_ACCENT_MIN_THICKNESS) * 4, U(INK_SHAPE_ACCENT_MIN_THICKNESS)), INK_BLACK);
    ink_rect clip = ui->c->clip;
    ink_canvas_clip(ui->c, ink_rect_inset(r, pad, pad));
    ink_face f = r.w >= U(120) ? INK_FACE_TITLE_SM : INK_FACE_META;
    int lines = (r.h - 3 * pad - U(4)) / ink_face_line(ui->pack, f);
    if (lines > 0) ink_ui_text_wrap(ui, f, r.x + pad, r.y + pad + U(8), r.w - 2 * pad, lines > 5 ? 5 : lines, title);
    ui->c->clip = clip;
}
