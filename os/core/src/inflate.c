/* A small streaming inflate. Canonical Huffman decoding one bit at a time,
 * after Mark Adler's puff: slow next to zlib, but a few hundred bytes of state
 * and fast enough to convert a novel in seconds on a microcontroller. */
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

#include "ink/book.h"

#define WINDOW 32768
#define MAXBITS 15
#define MAXLCODES 286
#define MAXDCODES 30
#define FIXLCODES 288

typedef struct {
    ink_read_fn read;
    void *rctx;
    ink_write_fn write;
    void *wctx;
    uint8_t in[512];
    int in_pos, in_len;
    uint32_t bitbuf;
    int bitcnt;
    uint8_t *win;
    uint32_t out; /* total bytes produced */
    jmp_buf fail;
} state;

typedef struct { uint16_t *count, *symbol; } huffman;

static int byte(state *s) {
    if (s->in_pos == s->in_len) {
        s->in_len = s->read(s->rctx, s->in, sizeof s->in);
        s->in_pos = 0;
        if (s->in_len <= 0) longjmp(s->fail, 1);
    }
    return s->in[s->in_pos++];
}

static int bits(state *s, int need) {
    uint32_t v = s->bitbuf;
    while (s->bitcnt < need) {
        v |= (uint32_t)byte(s) << s->bitcnt;
        s->bitcnt += 8;
    }
    s->bitbuf = v >> need;
    s->bitcnt -= need;
    return (int)(v & ((1u << need) - 1));
}

static void emit(state *s, int c) {
    s->win[s->out++ & (WINDOW - 1)] = (uint8_t)c;
    if (!(s->out & (WINDOW - 1)) && !s->write(s->wctx, s->win, WINDOW)) longjmp(s->fail, 1);
}

static int decode(state *s, const huffman *h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= MAXBITS; len++) {
        code |= bits(s, 1);
        int count = h->count[len];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    longjmp(s->fail, 1);
}

static int construct(huffman *h, const uint16_t *length, int n) {
    uint16_t offs[MAXBITS + 1];
    memset(h->count, 0, sizeof(uint16_t) * (MAXBITS + 1));
    for (int i = 0; i < n; i++) h->count[length[i]]++;
    if (h->count[0] == n) return 0;
    int left = 1;
    for (int len = 1; len <= MAXBITS; len++) {
        left = (left << 1) - h->count[len];
        if (left < 0) return left;
    }
    offs[1] = 0;
    for (int len = 1; len < MAXBITS; len++) offs[len + 1] = (uint16_t)(offs[len] + h->count[len]);
    for (int i = 0; i < n; i++)
        if (length[i]) h->symbol[offs[length[i]]++] = (uint16_t)i;
    return left;
}

static void codes(state *s, const huffman *lencode, const huffman *distcode) {
    static const uint16_t lens[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                       35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
    static const uint8_t lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                      3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
    static const uint16_t dists[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                                        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                                        8193, 12289, 16385, 24577 };
    static const uint8_t dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                                      7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
    for (;;) {
        int sym = decode(s, lencode);
        if (sym < 256) { emit(s, sym); continue; }
        if (sym == 256) return;
        sym -= 257;
        if (sym >= 29) longjmp(s->fail, 1);
        int len = lens[sym] + bits(s, lext[sym]);
        sym = decode(s, distcode);
        if (sym >= 30) longjmp(s->fail, 1);
        uint32_t dist = (uint32_t)dists[sym] + (uint32_t)bits(s, dext[sym]);
        if (dist > s->out) longjmp(s->fail, 1);
        while (len--) emit(s, s->win[(s->out - dist) & (WINDOW - 1)]);
    }
}

static void stored(state *s) {
    s->bitbuf = 0;
    s->bitcnt = 0;
    int len = byte(s);
    len |= byte(s) << 8;
    int nlen = byte(s);
    nlen |= byte(s) << 8;
    if ((len ^ 0xFFFF) != nlen) longjmp(s->fail, 1);
    while (len--) emit(s, byte(s));
}

static void fixed(state *s, uint16_t *work) {
    uint16_t lcount[MAXBITS + 1], dcount[MAXBITS + 1], dsym[MAXDCODES];
    uint16_t *lengths = work, *lsym = work + FIXLCODES;
    huffman l = { lcount, lsym }, d = { dcount, dsym };
    int i = 0;
    for (; i < 144; i++) lengths[i] = 8;
    for (; i < 256; i++) lengths[i] = 9;
    for (; i < 280; i++) lengths[i] = 7;
    for (; i < FIXLCODES; i++) lengths[i] = 8;
    construct(&l, lengths, FIXLCODES);
    for (i = 0; i < MAXDCODES; i++) lengths[i] = 5;
    construct(&d, lengths, MAXDCODES);
    codes(s, &l, &d);
}

static void dynamic(state *s, uint16_t *work) {
    static const uint8_t order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    uint16_t lcount[MAXBITS + 1], dcount[MAXBITS + 1], dsym[MAXDCODES];
    uint16_t *lengths = work, *lsym = work + MAXLCODES + MAXDCODES;
    huffman l = { lcount, lsym }, d = { dcount, dsym };
    int nlen = bits(s, 5) + 257, ndist = bits(s, 5) + 1, ncode = bits(s, 4) + 4;
    if (nlen > MAXLCODES || ndist > MAXDCODES) longjmp(s->fail, 1);
    int i;
    for (i = 0; i < ncode; i++) lengths[order[i]] = (uint16_t)bits(s, 3);
    for (; i < 19; i++) lengths[order[i]] = 0;
    if (construct(&l, lengths, 19) != 0) longjmp(s->fail, 1);
    for (i = 0; i < nlen + ndist;) {
        int sym = decode(s, &l);
        if (sym < 16) { lengths[i++] = (uint16_t)sym; continue; }
        int len = 0, rep;
        if (sym == 16) {
            if (i == 0) longjmp(s->fail, 1);
            len = lengths[i - 1];
            rep = 3 + bits(s, 2);
        } else if (sym == 17) {
            rep = 3 + bits(s, 3);
        } else {
            rep = 11 + bits(s, 7);
        }
        if (i + rep > nlen + ndist) longjmp(s->fail, 1);
        while (rep--) lengths[i++] = (uint16_t)len;
    }
    if (lengths[256] == 0) longjmp(s->fail, 1);
    /* The code-length code's symbols lived in lsym; rebuild both real codes. */
    uint16_t dlengths[MAXDCODES];
    memcpy(dlengths, lengths + nlen, sizeof(uint16_t) * (size_t)ndist);
    int err = construct(&l, lengths, nlen);
    if (err < 0 || (err > 0 && nlen - l.count[0] != 1)) longjmp(s->fail, 1);
    err = construct(&d, dlengths, ndist);
    if (err < 0 || (err > 0 && ndist - d.count[0] != 1)) longjmp(s->fail, 1);
    codes(s, &l, &d);
}

bool ink_inflate(ink_read_fn read, void *rctx, ink_write_fn write, void *wctx) {
    state *s = calloc(1, sizeof *s);
    uint8_t *win = malloc(WINDOW);
    /* Code lengths, then the literal/length symbol table. */
    uint16_t *work = malloc(sizeof(uint16_t) * (MAXLCODES + MAXDCODES + FIXLCODES));
    volatile bool ok = false;
    if (s && win && work) {
        s->read = read;
        s->rctx = rctx;
        s->write = write;
        s->wctx = wctx;
        s->win = win;
        if (!setjmp(s->fail)) {
            int last;
            do {
                last = bits(s, 1);
                int type = bits(s, 2);
                if (type == 0) stored(s);
                else if (type == 1) fixed(s, work);
                else if (type == 2) dynamic(s, work);
                else longjmp(s->fail, 1);
            } while (!last);
            uint32_t tail = s->out & (WINDOW - 1);
            ok = !tail || write(wctx, win, (int)tail);
        }
    }
    free(work);
    free(win);
    free(s);
    return ok;
}
