/* Paginated layout of reading text. A page is laid out straight from the file
 * through a 1 KB window: greedy line breaking on spaces, headings in the
 * heading face, optional justification. Nothing about the book is held in
 * memory, so a page turn costs the same on any length of book. */
#include <string.h>

#include "ink/book.h"

#define LINE_BYTES 400
#define LINE_WORDS 80

bool ink_text_open(ink_text *t, const char *path) {
    memset(t, 0, sizeof *t);
    t->f = fopen(path, "rb");
    if (!t->f) return false;
    fseek(t->f, 0, SEEK_END);
    t->size = ftell(t->f);
    t->buf_off = -1;
    /* Plain text files are usually wrapped at a fixed column. Call a file
     * hard-wrapped when most of its early line ends are followed by text. */
    int joined = 0, ends = 0, run = 0;
    long limit = t->size < 8192 ? t->size : 8192;
    for (long i = 0; i < limit; i++) {
        fseek(t->f, i, SEEK_SET);
        uint8_t chunk[512];
        int n = (int)fread(chunk, 1, sizeof chunk, t->f);
        if (n <= 0) break;
        for (int k = 0; k < n; k++) {
            if (chunk[k] == '\f' || chunk[k] == 0x1f) { joined = -100000; }
            if (chunk[k] == '\n') {
                if (run > 0) { ends++; if (run > 40 && run < 100) joined++; }
                run = 0;
            } else if (chunk[k] != '\r') {
                run++;
            }
        }
        i += n - 1;
    }
    t->hardwrap = ends >= 8 && joined * 10 >= ends * 6;
    return true;
}

void ink_text_close(ink_text *t) {
    if (t->f) fclose(t->f);
    t->f = NULL;
}

static int at(ink_text *t, long off) {
    if (off < 0 || off >= t->size) return -1;
    if (t->buf_off < 0 || off < t->buf_off || off >= t->buf_off + t->buf_len) {
        /* Centre backwards reads so stepping back does not refill per byte. */
        long start = off >= t->buf_off ? off : off - (long)sizeof t->buf + 64;
        if (start < 0) start = 0;
        if (fseek(t->f, start, SEEK_SET) != 0) return -1;
        t->buf_len = (int)fread(t->buf, 1, sizeof t->buf, t->f);
        t->buf_off = start;
        if (off >= start + t->buf_len) return -1;
    }
    return t->buf[off - t->buf_off];
}

static bool is_space(int c) { return c == ' ' || c == '\t' || c == '\r'; }

/* If a paragraph ends at `off` (which holds '\n'), returns the offset after
 * the break; otherwise -1 (a soft line end inside a hard-wrapped paragraph). */
static long para_end(ink_text *t, long off) {
    if (!t->hardwrap) return off + 1;
    long p = off + 1;
    int c;
    while (is_space(c = at(t, p))) p++;
    if (c == '\n' || c == -1) return p;
    /* An indented line starts a new paragraph too. */
    return p > off + 1 ? off + 1 : -1;
}

/* Skips whitespace and paragraph breaks; stops at text, a heading mark or the end. */
static long skip_blank(ink_text *t, long off) {
    int c;
    while ((c = at(t, off)) != -1 && (is_space(c) || c == '\n')) off++;
    return off;
}

typedef struct {
    char bytes[LINE_BYTES];
    uint16_t start[LINE_WORDS], len[LINE_WORDS];
    int16_t width[LINE_WORDS];
    int words, used, text_w;
    bool para_end; /* the line closes its paragraph */
} line;

/* Fills one line starting at off. Returns the offset where the next begins. */
static long fill_line(ink_text *t, long off, const ink_pack *pack, ink_face face, int max_w, line *ln) {
    int space_w = ink_glyph_advance(pack, face, ' ');
    ln->words = ln->used = ln->text_w = 0;
    ln->para_end = false;
    for (;;) {
        int c;
        /* Between words. */
        for (;;) {
            c = at(t, off);
            if (is_space(c)) { off++; continue; }
            if (c == '\n') {
                long next = para_end(t, off);
                if (next < 0) { off++; continue; }
                if (!ln->words) { off = next; continue; } /* blank line before any text */
                ln->para_end = true;
                return next;
            }
            break;
        }
        if (c == -1) { ln->para_end = true; return off; }
        if ((c == '\f' || c == 0x1f) && ln->words) { ln->para_end = true; return off; }
        /* Measure the word. */
        long word_off = off;
        int w = 0, bytes = 0;
        char *dst = ln->bytes + ln->used;
        int room = LINE_BYTES - ln->used;
        int avail = max_w - ln->text_w - (ln->words ? space_w : 0);
        bool overflow = false;
        while ((c = at(t, off)) != -1 && !is_space(c) && c != '\n') {
            /* Gather one code point. */
            int n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
            if (bytes + n > room) { overflow = true; break; }
            for (int k = 0; k < n; k++) {
                int b = at(t, off + k);
                dst[bytes + k] = (char)(b < 0 ? '?' : b);
            }
            const char *q = dst + bytes;
            int a = ink_glyph_advance(pack, face, ink_utf8_next(&q, dst + bytes + n));
            if (w + a > avail && (ln->words || bytes)) {
                if (ln->words) { overflow = true; break; }
                /* A word wider than the line: split it here. */
                overflow = true;
                break;
            }
            w += a;
            bytes += n;
            off += n;
        }
        if (overflow && ln->words) return word_off; /* wrap before this word */
        if (ln->words == LINE_WORDS) return word_off;
        ln->start[ln->words] = (uint16_t)ln->used;
        ln->len[ln->words] = (uint16_t)bytes;
        ln->width[ln->words] = (int16_t)w;
        ln->text_w += w + (ln->words ? space_w : 0);
        ln->used += bytes;
        ln->words++;
        if (overflow) return off; /* split long word */
    }
}

static void draw_line(const line *ln, const ink_page_style *s, ink_face face, ink_canvas *c, int x, int y) {
    if (!c) return;
    int space_w = ink_glyph_advance(s->pack, face, ' ');
    int gaps = ln->words - 1, extra = 0, rem = 0;
    if (s->justify && !ln->para_end && gaps > 0 && face == s->face) {
        int slack = s->w - ln->text_w;
        /* Leave very loose lines ragged rather than open rivers in them. */
        if (slack > 0 && slack <= gaps * space_w * 2) { extra = slack / gaps; rem = slack % gaps; }
    }
    for (int i = 0; i < ln->words; i++) {
        ink_draw_text(c, s->pack, face, x, y, ln->bytes + ln->start[i], ln->len[i], INK_BLACK);
        x += ln->width[i] + space_w + extra + (i < rem ? 1 : 0);
    }
}

long ink_page_draw(ink_text *t, long offset, const ink_page_style *s, ink_canvas *c, int x, int y) {
    static line ln; /* too big for a microcontroller task stack; the shell is single-threaded */
    int line_h = ink_face_line(s->pack, s->face);
    int head_h = ink_face_line(s->pack, s->heading);
    int used = 0;
    long off = skip_blank(t, offset);
    while (off < t->size) {
        int ch = at(t, off);
        if (ch == '\f' || ch == 0x1f) {
            if (ch == '\f' && used > 0) break; /* a chapter starts the next page */
            long p = off + 1;
            if (at(t, p) == '\n' || at(t, p) == -1) { off = skip_blank(t, p); continue; }
            if (used + head_h > s->h) break;
            long before = off;
            int top = used;
            if (used > 0) used += line_h / 2;
            /* A heading stays with at least two lines of what follows. */
            bool fits = true;
            long q = p;
            int need = used;
            for (;;) {
                q = fill_line(t, q, s->pack, s->heading, s->w, &ln);
                need += head_h;
                if (ln.para_end) break;
            }
            if (need + line_h / 2 + 2 * line_h > s->h && top > 0) fits = false;
            if (!fits) { off = before; break; }
            for (;;) {
                p = fill_line(t, p, s->pack, s->heading, s->w, &ln);
                if (used + head_h > s->h) break;
                draw_line(&ln, s, s->heading, c, x, y + used);
                used += head_h;
                if (ln.para_end) break;
            }
            used += line_h / 2;
            off = skip_blank(t, p);
            continue;
        }
        if (used + line_h > s->h) break;
        long next = fill_line(t, off, s->pack, s->face, s->w, &ln);
        if (!ln.words) { off = next; break; }
        draw_line(&ln, s, s->face, c, x, y + used);
        used += line_h;
        if (ln.para_end) {
            used += s->para_gap;
            next = skip_blank(t, next);
        }
        off = next;
    }
    if (off <= offset && offset < t->size) off = t->size; /* never stall */
    return off > t->size ? t->size : off;
}

long ink_page_before(ink_text *t, long offset, const ink_page_style *s) {
    if (offset <= 0) return 0;
    if (offset > t->size) offset = t->size;
    int line_h = ink_face_line(s->pack, s->face);
    int em = ink_glyph_advance(s->pack, s->face, 'n');
    /* Lay out forward from an anchor before the page. A chapter start gives
     * exactly the pages forward reading produced; without one nearby, start at
     * a line boundary about two pages back. */
    long per_page = (long)(s->w / (em ? em : 1) + 1) * (s->h / (line_h ? line_h : 1) + 1);
    long anchor = -1, floor_off = offset > 65536 ? offset - 65536 : 0;
    for (long p = offset - 1; p >= floor_off; p--)
        if (at(t, p) == '\f') { anchor = p; break; }
    if (anchor < 0 && floor_off == 0) anchor = 0;
    if (anchor < 0) {
        anchor = offset - 2 * per_page - 256;
        if (anchor < 0) anchor = 0;
        while (anchor > 0 && anchor < offset && at(t, anchor - 1) != '\n') anchor++;
        if (anchor >= offset) anchor = 0;
    }
    long page = anchor;
    for (;;) {
        long next = ink_page_draw(t, page, s, NULL, 0, 0);
        if (next >= offset || next <= page) return page;
        page = next;
    }
}
