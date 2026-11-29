#include "png.h"

#include <stdio.h>
#include <stdlib.h>

static uint32_t crc_table[256];

static uint32_t crc(uint32_t c, const uint8_t *p, size_t n) {
    if (!crc_table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            crc_table[i] = v;
        }
    while (n--) c = crc_table[(c ^ *p++) & 0xFF] ^ (c >> 8);
    return c;
}

static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

static bool chunk(FILE *f, const char *type, const uint8_t *data, size_t n) {
    uint8_t head[8], tail[4];
    be32(head, (uint32_t)n);
    for (int i = 0; i < 4; i++) head[4 + i] = (uint8_t)type[i];
    uint32_t c = crc(0xFFFFFFFFu, head + 4, 4);
    if (n) c = crc(c, data, n);
    c ^= 0xFFFFFFFFu;
    be32(tail, c);
    return fwrite(head, 1, 8, f) == 8 && (!n || fwrite(data, 1, n, f) == n) && fwrite(tail, 1, 4, f) == 4;
}

bool ink_png_write(const char *path, const ink_canvas *c) {
    size_t row = (size_t)c->w + 1, raw = row * (size_t)c->h;
    size_t blocks = (raw + 65534) / 65535, zlen = 2 + raw + 5 * blocks + 4;
    uint8_t *z = malloc(zlen), *p = z;
    if (!z) return false;
    *p++ = 0x78;
    *p++ = 0x01;
    uint32_t a = 1, b = 0;
    size_t done = 0, in_block = 0;
    for (int y = 0; y < c->h; y++) {
        for (size_t x = 0; x < row; x++, done++) {
            if (!in_block) {
                size_t len = raw - done > 65535 ? 65535 : raw - done;
                *p++ = raw - done <= 65535;
                *p++ = (uint8_t)len; *p++ = (uint8_t)(len >> 8);
                *p++ = (uint8_t)~len; *p++ = (uint8_t)(~len >> 8);
                in_block = len;
            }
            uint8_t v = x ? ink_get(c, (int)x - 1, y) : 0;
            *p++ = v;
            in_block--;
            a = (a + v) % 65521;
            b = (b + a) % 65521;
        }
    }
    be32(p, b << 16 | a);
    uint8_t ihdr[13] = { 0 };
    be32(ihdr, (uint32_t)c->w);
    be32(ihdr + 4, (uint32_t)c->h);
    ihdr[8] = 8; /* depth; colour type 0 = grey */
    FILE *f = fopen(path, "wb");
    bool ok = f && fwrite("\x89PNG\r\n\x1a\n", 1, 8, f) == 8 && chunk(f, "IHDR", ihdr, 13) &&
              chunk(f, "IDAT", z, zlen) && chunk(f, "IEND", NULL, 0);
    if (f) ok = fclose(f) == 0 && ok;
    free(z);
    return ok;
}
