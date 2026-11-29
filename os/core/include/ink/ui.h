/* Folio components, immediate mode. A screen draws itself top to bottom each
 * frame and registers the rectangles that respond to input; the shell diffs
 * the frame against the last one shown and refreshes only what changed. */
#ifndef INK_UI_H
#define INK_UI_H

#include "ink/font.h"
#include "ink/hal.h"
#include "ink/tokens.h"

#ifdef __cplusplus
extern "C" {
#endif

#define INK_UI_TARGETS 40

typedef struct {
    ink_canvas *c;
    const ink_pack *pack;
    int16_t w, h;
    int16_t scale; /* percent: pixels per 100 interface units */
    struct { ink_rect r; uint16_t id; } targets[INK_UI_TARGETS];
    int target_count;
    uint16_t focus;    /* id of the focused target, 0 = none */
    bool show_focus;   /* only after a key press; touch hides it */
} ink_ui;

static inline int ink_u(const ink_ui *ui, int units) { return (units * ui->scale + 50) / 100; }
static inline int ink_hair(const ink_ui *ui) { return ui->scale >= 150 ? ui->scale / 100 : 1; }

void ink_ui_begin(ink_ui *ui, ink_canvas *c, const ink_pack *pack);
/* Draws the focus mark. Call after the screen has drawn. */
void ink_ui_end(ink_ui *ui);
/* Makes r respond to taps and focus. ids are nonzero and unique per frame. */
void ink_ui_target(ink_ui *ui, ink_rect r, uint16_t id);
uint16_t ink_ui_hit(const ink_ui *ui, int x, int y);
/* Moves focus for a direction key. Returns false if there are no targets. */
bool ink_ui_move(ink_ui *ui, ink_key key);

/* ---- components. Each returns the y below itself where that helps. ---- */
int ink_ui_text(ink_ui *ui, ink_face f, int x, int y, int max_w, const char *s);
void ink_ui_text_right(ink_ui *ui, ink_face f, int right, int y, const char *s);
void ink_ui_text_center(ink_ui *ui, ink_face f, ink_rect r, const char *s, uint8_t gray);
/* Wraps to at most max_lines, ellipsising the last. Returns the y below. */
int ink_ui_text_wrap(ink_ui *ui, ink_face f, int x, int y, int max_w, int max_lines, const char *s);
void ink_ui_hairline(ink_ui *ui, int x, int y, int w);
void ink_ui_rule(ink_ui *ui, int x, int y, int w);
/* Status strip: clock left, battery right. */
int ink_ui_status(ink_ui *ui, const char *clock, int battery_pct, bool charging);
/* App bar with a back target and title; optional right-aligned note. */
int ink_ui_appbar(ink_ui *ui, const char *title, const char *note, uint16_t back_id);
int ink_ui_section(ink_ui *ui, int x, int y, int w, const char *label, const char *note);
/* A list row filling r: title, optional meta line, optional trailing value. */
void ink_ui_row(ink_ui *ui, ink_rect r, const char *title, const char *meta, const char *value,
                uint16_t id, bool divider);
void ink_ui_progress(ink_ui *ui, int x, int y, int w, int thickness, int percent);
void ink_ui_button(ink_ui *ui, ink_rect r, const char *label, bool primary, uint16_t id);
void ink_ui_switch(ink_ui *ui, int right, int cy, bool on);
/* "− value +" at the right of a row. */
void ink_ui_stepper(ink_ui *ui, int right, int cy, const char *value, uint16_t minus_id, uint16_t plus_id);
/* Pager row: previous, "3 / 12", next. Drawn only when pages > 1. */
void ink_ui_pager(ink_ui *ui, int y, int page, int pages, uint16_t prev_id, uint16_t next_id);
/* A typographic stand-in for a cover: framed title on paper. */
void ink_ui_cover(ink_ui *ui, ink_rect r, const char *title);
int ink_ui_gutter(const ink_ui *ui);

#ifdef __cplusplus
}
#endif
#endif
