/* EPUB to reading text. Reads the zip central directory, follows
 * container.xml to the package file, then streams each spine document through
 * inflate and an HTML-to-text filter. Peak heap is the package file plus about
 * 40 KB, independent of the book's length. */
#include <stdlib.h>
#include <string.h>

#include "ink/book.h"

/* ---- zip ---- */

typedef struct {
    FILE *f;
    long cd_off;
    int entries;
} zip;

typedef struct {
    long local_off;
    uint32_t csize, usize;
    int method;
} zip_entry;

static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

static bool zip_open(zip *z, const char *path) {
    z->f = fopen(path, "rb");
    if (!z->f) return false;
    uint8_t tail[1024];
    if (fseek(z->f, 0, SEEK_END) != 0) goto fail;
    long size = ftell(z->f);
    long start = size > (long)sizeof tail ? size - (long)sizeof tail : 0;
    int n = (int)(size - start);
    if (fseek(z->f, start, SEEK_SET) != 0 || fread(tail, 1, (size_t)n, z->f) != (size_t)n) goto fail;
    for (int i = n - 22; i >= 0; i--) {
        if (le32(tail + i) != 0x06054b50) continue;
        z->entries = (int)le16(tail + i + 10);
        z->cd_off = (long)le32(tail + i + 16);
        return true;
    }
fail:
    fclose(z->f);
    z->f = NULL;
    return false;
}

static bool zip_find(zip *z, const char *name, zip_entry *e) {
    size_t want = strlen(name);
    uint8_t h[46];
    char buf[300];
    if (fseek(z->f, z->cd_off, SEEK_SET) != 0) return false;
    for (int i = 0; i < z->entries; i++) {
        if (fread(h, 1, 46, z->f) != 46 || le32(h) != 0x02014b50) return false;
        size_t nlen = le16(h + 28), skip = le16(h + 30) + le16(h + 32);
        bool match = false;
        if (nlen == want && nlen < sizeof buf) {
            if (fread(buf, 1, nlen, z->f) != nlen) return false;
            match = !memcmp(buf, name, nlen);
        } else {
            skip += nlen;
        }
        if (match) {
            e->method = (int)le16(h + 10);
            e->csize = le32(h + 20);
            e->usize = le32(h + 24);
            e->local_off = (long)le32(h + 42);
            return true;
        }
        if (fseek(z->f, (long)skip, SEEK_CUR) != 0) return false;
    }
    return false;
}

typedef struct { FILE *f; uint32_t left; } zip_in;

static int zip_read(void *ctx, uint8_t *buf, int n) {
    zip_in *in = ctx;
    if ((uint32_t)n > in->left) n = (int)in->left;
    if (n <= 0) return 0;
    n = (int)fread(buf, 1, (size_t)n, in->f);
    in->left -= (uint32_t)n;
    return n;
}

static bool zip_stream(zip *z, const zip_entry *e, ink_write_fn write, void *ctx) {
    uint8_t h[30];
    if (fseek(z->f, e->local_off, SEEK_SET) != 0 || fread(h, 1, 30, z->f) != 30 ||
        le32(h) != 0x04034b50 || fseek(z->f, (long)(le16(h + 26) + le16(h + 28)), SEEK_CUR) != 0)
        return false;
    zip_in in = { z->f, e->csize };
    if (e->method == 8) return ink_inflate(zip_read, &in, write, ctx);
    if (e->method != 0) return false;
    uint8_t buf[512];
    int n;
    while ((n = zip_read(&in, buf, sizeof buf)) > 0)
        if (!write(ctx, buf, n)) return false;
    return true;
}

typedef struct { char *data; size_t len, cap; } membuf;

static bool mem_write(void *ctx, const uint8_t *buf, int n) {
    membuf *m = ctx;
    if (m->len + (size_t)n > m->cap) return false;
    memcpy(m->data + m->len, buf, (size_t)n);
    m->len += (size_t)n;
    return true;
}

/* Whole entry in memory, NUL-terminated. Caller frees. */
static char *zip_slurp(zip *z, const char *name, size_t limit) {
    zip_entry e;
    if (!zip_find(z, name, &e) || e.usize > limit) return NULL;
    membuf m = { malloc((size_t)e.usize + 1), 0, e.usize };
    if (!m.data) return NULL;
    if (!zip_stream(z, &e, mem_write, &m)) { free(m.data); return NULL; }
    m.data[m.len] = 0;
    return m.data;
}

/* ---- just enough XML ---- */

/* Finds attribute `name` inside the tag [tag, end). Returns its length. */
static int attr(const char *tag, const char *end, const char *name, const char **value) {
    size_t n = strlen(name);
    for (const char *p = tag; p + n + 2 < end; p++) {
        if ((p[-1] != ' ' && p[-1] != '\t' && p[-1] != '\n' && p[-1] != '\r') || memcmp(p, name, n)) continue;
        const char *q = p + n;
        while (q < end && (*q == ' ' || *q == '\n')) q++;
        if (q >= end || *q != '=') continue;
        q++;
        while (q < end && (*q == ' ' || *q == '\n')) q++;
        if (q >= end || (*q != '"' && *q != '\'')) continue;
        const char *close = memchr(q + 1, *q, (size_t)(end - q - 1));
        if (!close) return -1;
        *value = q + 1;
        return (int)(close - q - 1);
    }
    return -1;
}

/* Does the tag starting at p (just past '<') have this local name? */
static bool tag_is(const char *p, const char *end, const char *name) {
    const char *q = p;
    while (q < end && *q != ' ' && *q != '>' && *q != '/' && *q != '\n' && *q != '\t' && *q != '\r') q++;
    const char *colon = memchr(p, ':', (size_t)(q - p));
    if (colon) p = colon + 1;
    size_t n = strlen(name);
    return (size_t)(q - p) == n && !memcmp(p, name, n);
}

static int hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    c |= 0x20;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/* Copies an XML attribute or text value, decoding &amp; and, for hrefs, %XX. */
static void copy_value(char *out, size_t cap, const char *v, int n, bool url) {
    size_t o = 0;
    for (int i = 0; i < n && o + 1 < cap; i++) {
        if (v[i] == '&') {
            static const struct { const char *name; char c; } ents[] = {
                { "amp;", '&' }, { "lt;", '<' }, { "gt;", '>' }, { "quot;", '"' }, { "apos;", '\'' } };
            bool hit = false;
            for (size_t k = 0; k < sizeof ents / sizeof *ents; k++) {
                size_t len = strlen(ents[k].name);
                if ((size_t)(n - i - 1) >= len && !memcmp(v + i + 1, ents[k].name, len)) {
                    out[o++] = ents[k].c;
                    i += (int)len;
                    hit = true;
                    break;
                }
            }
            if (hit) continue;
        }
        if (url && v[i] == '%' && i + 2 < n && hexval(v[i + 1]) >= 0 && hexval(v[i + 2]) >= 0) {
            out[o++] = (char)(hexval(v[i + 1]) << 4 | hexval(v[i + 2]));
            i += 2;
            continue;
        }
        if (url && v[i] == '#') break; /* fragment */
        out[o++] = v[i] == '\n' || v[i] == '\r' || v[i] == '\t' ? ' ' : v[i];
    }
    while (o && out[o - 1] == ' ') o--;
    out[o] = 0;
}

/* Text content of the first <dc:name> element. */
static void element_text(const char *xml, const char *name, char *out, size_t cap) {
    out[0] = 0;
    for (const char *p = xml; (p = strchr(p, '<')); p++) {
        const char *end = strchr(p, '>');
        if (!end) return;
        if (!tag_is(p + 1, end, name)) continue;
        const char *close = strchr(end, '<');
        if (!close) return;
        const char *v = end + 1;
        while (v < close && (*v == ' ' || *v == '\n' || *v == '\r' || *v == '\t')) v++;
        copy_value(out, cap, v, (int)(close - v), false);
        return;
    }
}

/* Resolves href against the directory of `base` into out, folding "..". */
static void resolve(char *out, size_t cap, const char *base, const char *href) {
    const char *slash = strrchr(base, '/');
    size_t dir = slash ? (size_t)(slash - base) + 1 : 0;
    if (href[0] == '/') { dir = 0; href++; }
    snprintf(out, cap, "%.*s%s", (int)dir, base, href);
    char *p;
    while ((p = strstr(out, "/../"))) {
        char *prev = p;
        while (prev > out && prev[-1] != '/') prev--;
        memmove(prev, p + 4, strlen(p + 4) + 1);
    }
    while (!strncmp(out, "../", 3)) memmove(out, out + 3, strlen(out + 3) + 1);
}

/* ---- HTML to reading text ---- */

enum { H_TEXT, H_TAG, H_TAG_REST, H_ENTITY, H_BANG, H_COMMENT };

typedef struct {
    FILE *out, *toc;
    long written;
    int state, skip;        /* skip > 0 inside head/style/script */
    char name[12];
    int name_len;
    int dashes;
    bool closing, doc_started, line_open, space;
    int heading;            /* 0, or the level of the open h1..h6 */
    bool chapter_heading;
    long heading_off;
    char title[80];
    int title_len;
    bool ok;
} html;

static void put_raw(html *h, const char *s, size_t n) {
    /* No real book holds 64 MB of text; a decompression bomb might. */
    if (h->written > (64L << 20) || fwrite(s, 1, n, h->out) != n) h->ok = false;
    h->written += (long)n;
}

static void end_line(html *h) {
    if (h->line_open) put_raw(h, "\n", 1);
    h->line_open = false;
    h->space = false;
}

static void put_text(html *h, const char *s, size_t n) {
    if (h->skip) return;
    if (!h->line_open) {
        if (h->heading) {
            /* A document that opens on a heading starts a chapter with it. */
            h->chapter_heading = !h->doc_started && h->heading <= 3;
            h->heading_off = h->written;
            put_raw(h, h->chapter_heading ? "\f" : "\x1f", 1);
        } else if (!h->doc_started) {
            put_raw(h, "\f\n", 2);
        }
        h->doc_started = true;
        h->line_open = true;
        h->space = false;
    }
    if (h->space) {
        put_raw(h, " ", 1);
        if (h->heading && h->title_len + 1 < (int)sizeof h->title) h->title[h->title_len++] = ' ';
        h->space = false;
    }
    put_raw(h, s, n);
    if (h->heading && h->title_len + (int)n < (int)sizeof h->title) {
        memcpy(h->title + h->title_len, s, n);
        h->title_len += (int)n;
    }
}

static void put_cp(html *h, uint32_t cp) {
    char u[4];
    size_t n;
    if (cp == 0xA0 || cp == ' ' || cp == '\n' || cp == '\t' || cp == '\r') { if (h->line_open) h->space = true; return; }
    if (cp < 0x20 || cp == 0xAD) return;
    if (cp < 0x80) { u[0] = (char)cp; n = 1; }
    else if (cp < 0x800) { u[0] = (char)(0xC0 | cp >> 6); u[1] = (char)(0x80 | (cp & 0x3F)); n = 2; }
    else if (cp < 0x10000) {
        u[0] = (char)(0xE0 | cp >> 12); u[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); u[2] = (char)(0x80 | (cp & 0x3F)); n = 3;
    } else {
        u[0] = (char)(0xF0 | cp >> 18); u[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        u[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); u[3] = (char)(0x80 | (cp & 0x3F)); n = 4;
    }
    put_text(h, u, n);
}

static void entity(html *h) {
    static const struct { const char *name; uint16_t cp; } ents[] = {
        { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", 0xA0 },
        { "mdash", 0x2014 }, { "ndash", 0x2013 }, { "hellip", 0x2026 }, { "lsquo", 0x2018 },
        { "rsquo", 0x2019 }, { "ldquo", 0x201C }, { "rdquo", 0x201D }, { "copy", 0xA9 },
        { "eacute", 0xE9 }, { "egrave", 0xE8 }, { "agrave", 0xE0 }, { "ccedil", 0xE7 },
        { "uuml", 0xFC }, { "ouml", 0xF6 }, { "auml", 0xE4 }, { "szlig", 0xDF }, { "shy", 0xAD } };
    h->name[h->name_len] = 0;
    if (h->name[0] == '#') {
        bool hex = (h->name[1] | 0x20) == 'x';
        put_cp(h, (uint32_t)strtoul(h->name + (hex ? 2 : 1), NULL, hex ? 16 : 10));
        return;
    }
    for (size_t i = 0; i < sizeof ents / sizeof *ents; i++)
        if (!strcmp(h->name, ents[i].name)) { put_cp(h, ents[i].cp); return; }
}

static void tag(html *h) {
    h->name[h->name_len] = 0;
    char *n = h->name;
    for (char *p = n; *p; p++) *p = (char)(*p | 0x20);
    char *colon = strchr(n, ':');
    if (colon) n = colon + 1;
    if (!strcmp(n, "head") || !strcmp(n, "style") || !strcmp(n, "script")) {
        h->skip += h->closing ? -1 : 1;
        if (h->skip < 0) h->skip = 0;
        return;
    }
    if (h->skip) return;
    if (n[0] == 'h' && n[1] >= '1' && n[1] <= '6' && !n[2]) {
        if (!h->closing) {
            end_line(h);
            h->heading = n[1] - '0';
            h->title_len = 0;
            return;
        }
        if (h->line_open && h->heading && h->toc && (h->chapter_heading || h->heading <= 2)) {
            h->title[h->title_len] = 0;
            if (fprintf(h->toc, "%ld\t%s\n", h->heading_off, h->title) < 0) h->ok = false;
        }
        end_line(h);
        h->heading = 0;
        return;
    }
    static const char *const blocks[] = { "p", "div", "br", "li", "tr", "blockquote", "section", "article",
                                          "hr", "dt", "dd", "pre", "table", "ul", "ol", "body", "title" };
    for (size_t i = 0; i < sizeof blocks / sizeof *blocks; i++)
        if (!strcmp(n, blocks[i])) { end_line(h); return; }
    /* Inline tags separate nothing. */
}

static bool html_feed(void *ctx, const uint8_t *buf, int len) {
    html *h = ctx;
    const char *run = NULL;
    for (int i = 0; i < len; i++) {
        char c = (char)buf[i];
        if (h->state == H_TEXT) {
            bool plain = c != '<' && c != '&' && c != ' ' && c != '\n' && c != '\t' && c != '\r' &&
                         (uint8_t)c >= 0x20 && !h->skip;
            if (plain && (uint8_t)c != 0xC2 && (uint8_t)c != 0xA0) { /* keep U+00A0 for the slow path */
                if (!run) run = (const char *)buf + i;
                continue;
            }
            if (run) { put_text(h, run, (size_t)((const char *)buf + i - run)); run = NULL; }
            if (c == '<') { h->state = H_TAG; h->name_len = 0; h->closing = false; }
            else if (c == '&') { h->state = H_ENTITY; h->name_len = 0; }
            else if ((uint8_t)c == 0xC2) {
                /* U+00A0 is C2 A0; anything else starting C2 is ordinary text. */
                if (i + 1 < len && buf[i + 1] == 0xA0) { i++; if (h->line_open) h->space = true; }
                else put_text(h, &c, 1);
            }
            else if ((uint8_t)c == 0xA0) put_text(h, &c, 1);
            else if (h->line_open) h->space = true;
            continue;
        }
        switch (h->state) {
        case H_TAG:
            if (c == '/' && !h->name_len) { h->closing = true; break; }
            if (c == '!' && !h->name_len) { h->state = H_BANG; h->dashes = 0; break; }
            if (c == '>') { tag(h); h->state = H_TEXT; break; }
            if (c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == '/') { h->state = H_TAG_REST; break; }
            if (h->name_len < (int)sizeof h->name - 1) h->name[h->name_len++] = c;
            break;
        case H_TAG_REST:
            if (c == '>') { tag(h); h->state = H_TEXT; }
            break;
        case H_ENTITY:
            if (c == ';') { entity(h); h->state = H_TEXT; }
            else if (h->name_len < (int)sizeof h->name - 1 && c != ' ' && c != '<') h->name[h->name_len++] = c;
            else { /* a bare ampersand: keep it and what followed */
                h->state = H_TEXT;
                put_text(h, "&", 1);
                if (h->name_len) put_text(h, h->name, (size_t)h->name_len);
                i--;
            }
            break;
        case H_BANG: /* <!DOCTYPE ...> or the start of <!-- */
            if (c == '-' && ++h->dashes == 2) { h->state = H_COMMENT; h->dashes = 0; }
            else if (c == '>') h->state = H_TEXT;
            else if (c != '-') h->dashes = -100;
            break;
        case H_COMMENT:
            if (c == '-') h->dashes++;
            else if (c == '>' && h->dashes >= 2) h->state = H_TEXT;
            else h->dashes = 0;
            break;
        }
    }
    if (run) put_text(h, run, (size_t)((const char *)buf + len - run));
    return h->ok;
}

/* ---- package ---- */

typedef struct { const char *id, *href; int id_len, href_len; } item;

bool ink_epub_convert(const char *epub, const char *txt, const char *toc, ink_book_meta *meta) {
    zip z;
    bool ok = false;
    char *container = NULL, *opf = NULL;
    item *items = NULL;
    html *h = NULL;
    char opf_path[300], path[600], href[300];
    if (meta) *meta = (ink_book_meta){ 0 };
    if (!zip_open(&z, epub)) return false;

    container = zip_slurp(&z, "META-INF/container.xml", 16384);
    if (!container) goto done;
    const char *root = strstr(container, "<rootfile ");
    if (!root) root = strstr(container, ":rootfile ");
    const char *v;
    int n = root ? attr(root, root + strlen(root), "full-path", &v) : -1;
    if (n <= 0) goto done;
    copy_value(opf_path, sizeof opf_path, v, n, true);

    opf = zip_slurp(&z, opf_path, 2u << 20);
    if (!opf) goto done;
    if (meta) {
        element_text(opf, "title", meta->title, sizeof meta->title);
        element_text(opf, "creator", meta->author, sizeof meta->author);
    }

    int count = 0, cap = 0;
    for (const char *p = opf; (p = strchr(p, '<')); p++) {
        const char *end = strchr(p, '>');
        if (!end) break;
        if (!tag_is(p + 1, end, "item")) continue;
        if (count == cap) {
            cap = cap ? cap * 2 : 64;
            item *grown = realloc(items, (size_t)cap * sizeof *items);
            if (!grown) goto done;
            items = grown;
        }
        item *it = &items[count];
        it->id_len = attr(p + 1, end, "id", &it->id);
        it->href_len = attr(p + 1, end, "href", &it->href);
        if (it->id_len > 0 && it->href_len > 0) count++;
    }

    h = calloc(1, sizeof *h);
    if (!h) goto done;
    h->ok = true;
    h->out = fopen(txt, "wb");
    if (!h->out) goto done;
    h->toc = toc ? fopen(toc, "wb") : NULL;

    for (const char *p = opf; (p = strchr(p, '<')); p++) {
        const char *end = strchr(p, '>');
        if (!end) break;
        if (!tag_is(p + 1, end, "itemref")) continue;
        n = attr(p + 1, end, "idref", &v);
        if (n <= 0) continue;
        for (int i = 0; i < count; i++) {
            if (items[i].id_len != n || memcmp(items[i].id, v, (size_t)n)) continue;
            copy_value(href, sizeof href, items[i].href, items[i].href_len, true);
            resolve(path, sizeof path, opf_path, href);
            zip_entry e;
            if (!zip_find(&z, path, &e)) break;
            h->state = H_TEXT;
            h->skip = 0;
            h->heading = 0;
            h->doc_started = false;
            if (!zip_stream(&z, &e, html_feed, h)) h->ok = false;
            end_line(h);
            break;
        }
        if (!h->ok) break;
    }
    ok = h->ok && h->written > 0;

done:
    if (h) {
        if (h->out && fclose(h->out) != 0) ok = false;
        if (h->toc) fclose(h->toc);
        if (!ok && h->out) remove(txt);
    }
    free(h);
    free(items);
    free(opf);
    free(container);
    fclose(z.f);
    return ok;
}
