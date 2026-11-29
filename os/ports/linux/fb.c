/* Linux framebuffer display. Draws into /dev/fbN and, on i.MX EPDC panels
 * (Kobo, reMarkable 1 and relatives), asks the controller to refresh the
 * changed region. On an ordinary framebuffer (LCD, QEMU) the copy is enough. */
#include <fcntl.h>
#include <linux/fb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include "port.h"

/* ---- i.MX EPDC ioctls (from the vendors' linux/mxcfb.h) ---- */
struct mxcfb_rect { uint32_t top, left, width, height; };
struct mxcfb_alt_buffer_data { uint32_t phys_addr, width, height; struct mxcfb_rect alt_update_region; };
struct mxcfb_update_data_v2 { /* reMarkable 1, Kobo Mark 7 and later */
    struct mxcfb_rect update_region;
    uint32_t waveform_mode, update_mode, update_marker;
    int temp;
    unsigned int flags;
    int dither_mode, quant_bit;
    struct mxcfb_alt_buffer_data alt_buffer_data;
};
struct mxcfb_update_data_v1 { /* older Kobo kernels */
    struct mxcfb_rect update_region;
    uint32_t waveform_mode, update_mode, update_marker;
    int temp;
    unsigned int flags;
    struct mxcfb_alt_buffer_data alt_buffer_data;
};
#define MXCFB_SEND_UPDATE_V2 _IOW('F', 0x2E, struct mxcfb_update_data_v2)
#define MXCFB_SEND_UPDATE_V1 _IOW('F', 0x2E, struct mxcfb_update_data_v1)
#define UPDATE_MODE_PARTIAL 0
#define UPDATE_MODE_FULL 1
#define WAVEFORM_MODE_GC16 2
#define WAVEFORM_MODE_AUTO 257
#define TEMP_USE_AMBIENT 0x1000

static struct {
    ink_display display;
    int fd;
    uint8_t *mem;
    size_t mem_len;
    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
    ink_rot rot;
    int epdc; /* 0 unknown, 1 v2, 2 v1, -1 not an EPDC */
    uint32_t marker;
} fb;

static void epdc_update(ink_rect n, ink_wave wave) {
    if (fb.epdc < 0) return;
    struct mxcfb_update_data_v2 v2 = {
        .update_region = { (uint32_t)n.y, (uint32_t)n.x, (uint32_t)n.w, (uint32_t)n.h },
        .waveform_mode = wave == INK_WAVE_FULL ? WAVEFORM_MODE_GC16 : WAVEFORM_MODE_AUTO,
        .update_mode = wave == INK_WAVE_FULL ? UPDATE_MODE_FULL : UPDATE_MODE_PARTIAL,
        .update_marker = ++fb.marker, .temp = TEMP_USE_AMBIENT };
    if (fb.epdc != 2 && ioctl(fb.fd, MXCFB_SEND_UPDATE_V2, &v2) == 0) { fb.epdc = 1; return; }
    if (fb.epdc == 1) return;
    struct mxcfb_update_data_v1 v1 = { .update_region = v2.update_region, .waveform_mode = v2.waveform_mode,
                                       .update_mode = v2.update_mode, .update_marker = v2.update_marker,
                                       .temp = TEMP_USE_AMBIENT };
    fb.epdc = ioctl(fb.fd, MXCFB_SEND_UPDATE_V1, &v1) == 0 ? 2 : -1;
}

static void flush(ink_display *d, const ink_canvas *c, ink_rect area, ink_wave wave) {
    int nw = (int)fb.var.xres, nh = (int)fb.var.yres, bytes = (int)fb.var.bits_per_pixel / 8;
    ink_rect n = ink_rect_intersect(ink_rot_rect(area, fb.rot, nw, nh), ink_r(0, 0, nw, nh));
    if (ink_rect_empty(n)) return;
    uint8_t row[4096];
    for (int y = n.y; y < n.y + n.h; y++) {
        uint8_t *dst = fb.mem + (size_t)(y + (int)fb.var.yoffset) * fb.fix.line_length + (size_t)(n.x + (int)fb.var.xoffset) * (size_t)bytes;
        ink_native_row_gray(c, fb.rot, nw, nh, n.x, y, n.w, row);
        if (bytes == 1) {
            memcpy(dst, row, (size_t)n.w);
        } else if (bytes == 2) {
            uint16_t *p = (uint16_t *)(void *)dst;
            for (int i = 0; i < n.w; i++) p[i] = (uint16_t)((row[i] >> 3) << 11 | (row[i] >> 2) << 5 | row[i] >> 3);
        } else {
            for (int i = 0; i < n.w; i++, dst += bytes) {
                dst[0] = dst[1] = dst[2] = row[i];
                if (bytes == 4) dst[3] = 0xFF;
            }
        }
    }
    epdc_update(n, wave);
}

ink_display *ink_fb_open(const ink_config *c) {
    fb.fd = open(c->fb, O_RDWR | O_CLOEXEC);
    if (fb.fd < 0) { perror(c->fb); return NULL; }
    if (ioctl(fb.fd, FBIOGET_VSCREENINFO, &fb.var) != 0 || ioctl(fb.fd, FBIOGET_FSCREENINFO, &fb.fix) != 0) {
        perror("FBIOGET_SCREENINFO");
        return NULL;
    }
    int bpp = (int)fb.var.bits_per_pixel;
    if ((bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) || fb.var.xres > 4096) {
        fprintf(stderr, "inkos: unsupported framebuffer: %ux%u at %d bpp\n", fb.var.xres, fb.var.yres, bpp);
        return NULL;
    }
    fb.mem_len = fb.fix.smem_len ? fb.fix.smem_len : (size_t)fb.fix.line_length * fb.var.yres_virtual;
    fb.mem = mmap(NULL, fb.mem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb.fd, 0);
    if (fb.mem == MAP_FAILED) { perror("mmap framebuffer"); return NULL; }
    fb.rot = (ink_rot)(c->rotate / 90 & 3);
    bool turned = fb.rot == INK_ROT_90 || fb.rot == INK_ROT_270;
    int dpi = c->dpi;
    if (!dpi && fb.var.width > 0 && fb.var.width < 2000) dpi = (int)(fb.var.xres * 254 / (fb.var.width * 10));
    if (dpi < 50 || dpi > 600) dpi = 160;
    fb.display = (ink_display){ .w = (int16_t)(turned ? fb.var.yres : fb.var.xres),
                                .h = (int16_t)(turned ? fb.var.xres : fb.var.yres),
                                .dpi = (int16_t)dpi, .fmt = INK_FMT_GRAY8,
                                .caps = INK_CAP_PARTIAL | INK_CAP_GRAY, .flush = flush };
    return &fb.display;
}
