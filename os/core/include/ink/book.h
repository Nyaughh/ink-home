/* Books: EPUB conversion and paginated text layout.
 *
 * The reader only ever lays out one format, "reading text": UTF-8 with one
 * paragraph per line. A line starting with \f is a chapter heading that begins
 * a new page (an empty one is just a page break); a line starting with \x1f is
 * a heading within the flow. EPUBs are converted to this once, on first open,
 * and cached in the data directory, so page turns never touch zip or XML. */
#ifndef INK_BOOK_H
#define INK_BOOK_H

#include <stdio.h>

#include "ink/font.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- inflate (RFC 1951), streaming ---- */
typedef int (*ink_read_fn)(void *ctx, uint8_t *buf, int n);        /* bytes read, 0 at end */
typedef bool (*ink_write_fn)(void *ctx, const uint8_t *buf, int n);
/* Needs about 35 KB of heap for the duration of the call. */
bool ink_inflate(ink_read_fn read, void *rctx, ink_write_fn write, void *wctx);

/* ---- EPUB ---- */
typedef struct {
    char title[96];
    char author[64];
} ink_book_meta;

/* Writes reading text to `txt` and a table of contents ("offset\ttitle" lines)
 * to `toc`. Returns false if the file is not a readable, DRM-free EPUB. */
bool ink_epub_convert(const char *epub, const char *txt, const char *toc, ink_book_meta *meta);

/* ---- paginated text ---- */
typedef struct {
    FILE *f;
    long size;
    bool hardwrap; /* newlines inside paragraphs, blank lines between (plain .txt) */
    long buf_off;
    int buf_len;
    uint8_t buf[1024];
} ink_text;

bool ink_text_open(ink_text *t, const char *path);
void ink_text_close(ink_text *t);

typedef struct {
    const ink_pack *pack;
    ink_face face, heading;
    int16_t w, h;     /* text block */
    int16_t para_gap; /* extra pixels between paragraphs */
    bool justify;
} ink_page_style;

/* Lays out one page starting at `offset` and returns the offset of the next
 * page (== size at the end of the book). Draws when c is not NULL, with the
 * block's top left at (x, y). Page starts always fall on a word boundary. */
long ink_page_draw(ink_text *t, long offset, const ink_page_style *s, ink_canvas *c, int x, int y);
/* The start of the page that ends at (or just covers) `offset`. */
long ink_page_before(ink_text *t, long offset, const ink_page_style *s);

#ifdef __cplusplus
}
#endif
#endif
