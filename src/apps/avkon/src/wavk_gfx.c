/*
 * wavk_gfx.c — WebbAvkon graphics foundation layer
 *
 * Implements: framebuffer, BitGDI primitives, TrueType font rendering,
 * Symbian MBM bitmap loader, Linux touch/key input, CONE control tree,
 * and utility functions.
 *
 * Ported from Symbian SCDV/BitGDI/FBS/WServ sources (EPL).
 * Target: Nokia N8 RM-596 — 360x640 nHD AMOLED, capacitive touch.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <math.h>
#include <dirent.h>
#include <time.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>
#include <linux/input.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include "webb_avkon.h"

/* ======================================================================
 * UTILITY FUNCTIONS
 * ====================================================================== */

uint32_t wavk_tick_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

WavkColor wavk_color_lerp(WavkColor a, WavkColor b, float t)
{
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    WavkColor c;
    c.r = (uint8_t)(a.r + (b.r - a.r) * t);
    c.g = (uint8_t)(a.g + (b.g - a.g) * t);
    c.b = (uint8_t)(a.b + (b.b - a.b) * t);
    c.a = (uint8_t)(a.a + (b.a - a.a) * t);
    return c;
}

WavkColor wavk_color_alpha(WavkColor c, uint8_t a)
{
    c.a = a;
    return c;
}

bool wavk_rect_contains(WavkRect r, int x, int y)
{
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

WavkRect wavk_rect_intersect(WavkRect a, WavkRect b)
{
    int x0 = a.x > b.x ? a.x : b.x;
    int y0 = a.y > b.y ? a.y : b.y;
    int x1 = (a.x + a.w) < (b.x + b.w) ? (a.x + a.w) : (b.x + b.w);
    int y1 = (a.y + a.h) < (b.y + b.h) ? (a.y + a.h) : (b.y + b.h);
    WavkRect r;
    r.x = x0;
    r.y = y0;
    r.w = x1 > x0 ? x1 - x0 : 0;
    r.h = y1 > y0 ? y1 - y0 : 0;
    return r;
}

WavkRect wavk_rect_inset(WavkRect r, int dx, int dy)
{
    r.x += dx;
    r.y += dy;
    r.w -= 2 * dx;
    r.h -= 2 * dy;
    if (r.w < 0) r.w = 0;
    if (r.h < 0) r.h = 0;
    return r;
}

/* ======================================================================
 * FRAMEBUFFER (ported from Symbian SCDV/screendriver)
 * ====================================================================== */

WavkFB *wavk_fb_open(const char *dev)
{
    if (!dev) dev = "/dev/fb0";

    int fd = open(dev, O_RDWR);
    if (fd < 0) {
        fprintf(stderr, "[wavk] fb open(%s): %s\n", dev, strerror(errno));
        return NULL;
    }

    struct fb_var_screeninfo vinfo;
    struct fb_fix_screeninfo finfo;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) < 0 ||
        ioctl(fd, FBIOGET_FSCREENINFO, &finfo) < 0) {
        fprintf(stderr, "[wavk] fb ioctl: %s\n", strerror(errno));
        close(fd);
        return NULL;
    }

    int bpp = vinfo.bits_per_pixel;
    if (bpp != 16 && bpp != 32) {
        fprintf(stderr, "[wavk] unsupported bpp %d (need 16 or 32)\n", bpp);
        close(fd);
        return NULL;
    }

    size_t fb_size = finfo.smem_len;
    void *mmap_ptr = mmap(NULL, fb_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mmap_ptr == MAP_FAILED) {
        fprintf(stderr, "[wavk] fb mmap: %s\n", strerror(errno));
        close(fd);
        return NULL;
    }

    WavkFB *fb = calloc(1, sizeof(WavkFB));
    fb->fd = fd;
    fb->pixels = (uint32_t *)mmap_ptr;
    fb->width = (int)vinfo.xres;
    fb->height = (int)vinfo.yres;
    fb->stride = (int)finfo.line_length;
    fb->bpp = bpp;
    fb->backbuf = calloc((size_t)fb->width * fb->height, sizeof(uint32_t));
    fb->dirty = false;

    fprintf(stderr, "[wavk] fb: %dx%d %dbpp stride=%d\n",
            fb->width, fb->height, fb->bpp, fb->stride);
    return fb;
}

void wavk_fb_close(WavkFB *fb)
{
    if (!fb) return;
    if (fb->pixels && fb->pixels != MAP_FAILED) {
        size_t sz = (size_t)fb->stride * fb->height;
        munmap(fb->pixels, sz);
    }
    if (fb->fd >= 0) close(fb->fd);
    free(fb->backbuf);
    free(fb);
}

static inline uint16_t rgba_to_rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

void wavk_fb_flip(WavkFB *fb)
{
    if (!fb || !fb->dirty) return;

    if (fb->bpp == 32) {
        /* Direct copy: backbuf (ARGB32) → framebuffer (ARGB32) */
        for (int y = 0; y < fb->height; y++) {
            uint32_t *dst = (uint32_t *)((uint8_t *)fb->pixels + y * fb->stride);
            uint32_t *src = fb->backbuf + y * fb->width;
            memcpy(dst, src, (size_t)fb->width * 4);
        }
    } else {
        /* Convert ARGB32 → RGB565 */
        for (int y = 0; y < fb->height; y++) {
            uint16_t *dst = (uint16_t *)((uint8_t *)fb->pixels + y * fb->stride);
            uint32_t *src = fb->backbuf + y * fb->width;
            for (int x = 0; x < fb->width; x++) {
                uint32_t px = src[x];
                dst[x] = rgba_to_rgb565(
                    (px >> 16) & 0xFF,
                    (px >> 8) & 0xFF,
                    px & 0xFF);
            }
        }
    }
    fb->dirty = false;
}

void wavk_fb_clear(WavkFB *fb, WavkColor c)
{
    if (!fb) return;
    uint32_t px = ((uint32_t)c.a << 24) | ((uint32_t)c.r << 16) |
                  ((uint32_t)c.g << 8) | c.b;
    int n = fb->width * fb->height;
    uint32_t *buf = fb->backbuf;
    for (int i = 0; i < n; i++)
        buf[i] = px;
    fb->dirty = true;
}

/* ======================================================================
 * BitGDI PRIMITIVES (ported from Symbian CFbsBitGc)
 * ====================================================================== */

/* Alpha-blend src over dst (Porter-Duff OVER) */
static inline uint32_t blend_over(uint32_t dst, uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa)
{
    if (sa == 255) return ((uint32_t)255 << 24) | ((uint32_t)sr << 16) | ((uint32_t)sg << 8) | sb;
    if (sa == 0)   return dst;

    uint32_t da = (dst >> 24) & 0xFF;
    uint32_t dr = (dst >> 16) & 0xFF;
    uint32_t dg = (dst >> 8) & 0xFF;
    uint32_t db = dst & 0xFF;

    /* out_a = sa + da*(1-sa/255) */
    uint32_t inv_sa = 255 - sa;
    uint32_t oa = sa + ((da * inv_sa + 127) / 255);
    if (oa == 0) return 0;

    /* out_c = (sc*sa + dc*da*(1-sa/255)) / oa */
    uint32_t or_ = ((uint32_t)sr * sa + dr * da * inv_sa / 255 + oa / 2) / oa;
    uint32_t og  = ((uint32_t)sg * sa + dg * da * inv_sa / 255 + oa / 2) / oa;
    uint32_t ob  = ((uint32_t)sb * sa + db * da * inv_sa / 255 + oa / 2) / oa;

    if (or_ > 255) or_ = 255;
    if (og > 255)  og = 255;
    if (ob > 255)  ob = 255;
    if (oa > 255)  oa = 255;

    return (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

void wavk_draw_pixel(WavkFB *fb, int x, int y, WavkColor c)
{
    if (!fb || x < 0 || y < 0 || x >= fb->width || y >= fb->height) return;
    fb->backbuf[y * fb->width + x] = blend_over(
        fb->backbuf[y * fb->width + x], c.r, c.g, c.b, c.a);
    fb->dirty = true;
}

void wavk_draw_hline(WavkFB *fb, int x, int y, int w, WavkColor c)
{
    if (!fb || y < 0 || y >= fb->height) return;
    int x0 = x < 0 ? 0 : x;
    int x1 = (x + w) > fb->width ? fb->width : (x + w);
    if (x0 >= x1) return;

    uint32_t *row = fb->backbuf + y * fb->width;
    if (c.a == 255) {
        uint32_t px = (255u << 24) | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
        for (int i = x0; i < x1; i++)
            row[i] = px;
    } else {
        for (int i = x0; i < x1; i++)
            row[i] = blend_over(row[i], c.r, c.g, c.b, c.a);
    }
    fb->dirty = true;
}

void wavk_draw_vline(WavkFB *fb, int x, int y, int h, WavkColor c)
{
    if (!fb || x < 0 || x >= fb->width) return;
    int y0 = y < 0 ? 0 : y;
    int y1 = (y + h) > fb->height ? fb->height : (y + h);

    if (c.a == 255) {
        uint32_t px = (255u << 24) | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
        for (int j = y0; j < y1; j++)
            fb->backbuf[j * fb->width + x] = px;
    } else {
        for (int j = y0; j < y1; j++)
            fb->backbuf[j * fb->width + x] = blend_over(
                fb->backbuf[j * fb->width + x], c.r, c.g, c.b, c.a);
    }
    fb->dirty = true;
}

void wavk_draw_rect(WavkFB *fb, WavkRect r, WavkColor c)
{
    if (!fb || r.w <= 0 || r.h <= 0) return;
    for (int y = r.y; y < r.y + r.h; y++)
        wavk_draw_hline(fb, r.x, y, r.w, c);
}

void wavk_draw_rect_outline(WavkFB *fb, WavkRect r, WavkColor c, int thick)
{
    if (!fb || r.w <= 0 || r.h <= 0 || thick <= 0) return;
    for (int t = 0; t < thick; t++) {
        wavk_draw_hline(fb, r.x, r.y + t, r.w, c);             /* top */
        wavk_draw_hline(fb, r.x, r.y + r.h - 1 - t, r.w, c);  /* bottom */
        wavk_draw_vline(fb, r.x + t, r.y, r.h, c);             /* left */
        wavk_draw_vline(fb, r.x + r.w - 1 - t, r.y, r.h, c);  /* right */
    }
}

/* Bresenham-ported quarter-circle fill for rounded rects */
static void draw_rounded_fill_scanlines(WavkFB *fb, WavkRect r, int rad, WavkColor c)
{
    if (rad <= 0) {
        wavk_draw_rect(fb, r, c);
        return;
    }
    int max_rad = (r.w < r.h ? r.w : r.h) / 2;
    if (rad > max_rad) rad = max_rad;

    /* Fill: top rounded section, middle rectangle, bottom rounded section */
    int cx_l = r.x + rad;
    int cx_r = r.x + r.w - 1 - rad;
    int cy_t = r.y + rad;
    int cy_b = r.y + r.h - 1 - rad;

    /* Midpoint circle for the rounded corners */
    int px = 0, py = rad;
    int d = 1 - rad;

    while (px <= py) {
        /* Top band: scanlines at cy_t - py + px offset */
        int top_y = cy_t - py;
        int bot_y = cy_b + py;
        wavk_draw_hline(fb, cx_l - px, top_y, (cx_r - cx_l) + 2 * px + 1, c);
        wavk_draw_hline(fb, cx_l - px, bot_y, (cx_r - cx_l) + 2 * px + 1, c);

        if (px != py) {
            top_y = cy_t - px;
            bot_y = cy_b + px;
            wavk_draw_hline(fb, cx_l - py, top_y, (cx_r - cx_l) + 2 * py + 1, c);
            wavk_draw_hline(fb, cx_l - py, bot_y, (cx_r - cx_l) + 2 * py + 1, c);
        }

        px++;
        if (d < 0) {
            d += 2 * px + 1;
        } else {
            py--;
            d += 2 * (px - py) + 1;
        }
    }

    /* Middle rectangle (between the two rounded bands) */
    if (cy_t < cy_b) {
        WavkRect mid = {r.x, cy_t + 1, r.w, cy_b - cy_t - 1};
        wavk_draw_rect(fb, mid, c);
    }
}

void wavk_draw_rect_round(WavkFB *fb, WavkRect r, int radius, WavkColor c)
{
    draw_rounded_fill_scanlines(fb, r, radius, c);
}

/* Rounded rect outline: draw 4 arcs + 4 straight edges */
void wavk_draw_rect_round_outline(WavkFB *fb, WavkRect r, int radius, WavkColor c, int thick)
{
    if (!fb || r.w <= 0 || r.h <= 0) return;

    /* Approximate: draw filled outer rounded rect, then clear inner */
    /* For single-pixel thick, use proper outline */
    if (thick <= 0) thick = 1;

    for (int t = 0; t < thick; t++) {
        WavkRect outer = {r.x + t, r.y + t, r.w - 2 * t, r.h - 2 * t};
        int rad = radius - t;
        if (rad < 0) rad = 0;
        if (outer.w <= 0 || outer.h <= 0) break;

        int max_rad = (outer.w < outer.h ? outer.w : outer.h) / 2;
        if (rad > max_rad) rad = max_rad;

        /* Top/bottom horizontal edges */
        wavk_draw_hline(fb, outer.x + rad, outer.y, outer.w - 2 * rad, c);
        wavk_draw_hline(fb, outer.x + rad, outer.y + outer.h - 1, outer.w - 2 * rad, c);

        /* Left/right vertical edges */
        wavk_draw_vline(fb, outer.x, outer.y + rad, outer.h - 2 * rad, c);
        wavk_draw_vline(fb, outer.x + outer.w - 1, outer.y + rad, outer.h - 2 * rad, c);

        /* Corner arcs (midpoint circle, 4 quadrants) */
        if (rad > 0) {
            int cx_tl_x = outer.x + rad, cx_tl_y = outer.y + rad;
            int cx_tr_x = outer.x + outer.w - 1 - rad, cx_tr_y = outer.y + rad;
            int cx_bl_x = outer.x + rad, cx_bl_y = outer.y + outer.h - 1 - rad;
            int cx_br_x = outer.x + outer.w - 1 - rad, cx_br_y = outer.y + outer.h - 1 - rad;

            int px = 0, py = rad, d = 1 - rad;
            while (px <= py) {
                /* TL quadrant */
                wavk_draw_pixel(fb, cx_tl_x - py, cx_tl_y - px, c);
                wavk_draw_pixel(fb, cx_tl_x - px, cx_tl_y - py, c);
                /* TR quadrant */
                wavk_draw_pixel(fb, cx_tr_x + py, cx_tr_y - px, c);
                wavk_draw_pixel(fb, cx_tr_x + px, cx_tr_y - py, c);
                /* BL quadrant */
                wavk_draw_pixel(fb, cx_bl_x - py, cx_bl_y + px, c);
                wavk_draw_pixel(fb, cx_bl_x - px, cx_bl_y + py, c);
                /* BR quadrant */
                wavk_draw_pixel(fb, cx_br_x + py, cx_br_y + px, c);
                wavk_draw_pixel(fb, cx_br_x + px, cx_br_y + py, c);

                px++;
                if (d < 0) {
                    d += 2 * px + 1;
                } else {
                    py--;
                    d += 2 * (px - py) + 1;
                }
            }
        }
    }
}

/* Bresenham line */
void wavk_draw_line(WavkFB *fb, int x0, int y0, int x1, int y1, WavkColor c)
{
    if (!fb) return;

    int dx = abs(x1 - x0);
    int dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        wavk_draw_pixel(fb, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Midpoint circle — outline */
void wavk_draw_circle(WavkFB *fb, int cx, int cy, int r, WavkColor c)
{
    if (!fb || r <= 0) return;
    int x = 0, y = r, d = 1 - r;
    while (x <= y) {
        wavk_draw_pixel(fb, cx + x, cy + y, c);
        wavk_draw_pixel(fb, cx - x, cy + y, c);
        wavk_draw_pixel(fb, cx + x, cy - y, c);
        wavk_draw_pixel(fb, cx - x, cy - y, c);
        wavk_draw_pixel(fb, cx + y, cy + x, c);
        wavk_draw_pixel(fb, cx - y, cy + x, c);
        wavk_draw_pixel(fb, cx + y, cy - x, c);
        wavk_draw_pixel(fb, cx - y, cy - x, c);
        x++;
        if (d < 0) {
            d += 2 * x + 1;
        } else {
            y--;
            d += 2 * (x - y) + 1;
        }
    }
}

/* Midpoint circle — filled (scanline) */
void wavk_draw_circle_fill(WavkFB *fb, int cx, int cy, int r, WavkColor c)
{
    if (!fb || r <= 0) return;
    int x = 0, y = r, d = 1 - r;
    while (x <= y) {
        wavk_draw_hline(fb, cx - x, cy + y, 2 * x + 1, c);
        wavk_draw_hline(fb, cx - x, cy - y, 2 * x + 1, c);
        wavk_draw_hline(fb, cx - y, cy + x, 2 * y + 1, c);
        wavk_draw_hline(fb, cx - y, cy - x, 2 * y + 1, c);
        x++;
        if (d < 0) {
            d += 2 * x + 1;
        } else {
            y--;
            d += 2 * (x - y) + 1;
        }
    }
}

void wavk_draw_gradient_v(WavkFB *fb, WavkRect r, WavkColor top, WavkColor bottom)
{
    if (!fb || r.h <= 0 || r.w <= 0) return;
    for (int y = 0; y < r.h; y++) {
        float t = (float)y / (float)(r.h - 1 > 0 ? r.h - 1 : 1);
        WavkColor c = wavk_color_lerp(top, bottom, t);
        wavk_draw_hline(fb, r.x, r.y + y, r.w, c);
    }
}

void wavk_draw_gradient_h(WavkFB *fb, WavkRect r, WavkColor left, WavkColor right)
{
    if (!fb || r.h <= 0 || r.w <= 0) return;
    for (int x = 0; x < r.w; x++) {
        float t = (float)x / (float)(r.w - 1 > 0 ? r.w - 1 : 1);
        WavkColor c = wavk_color_lerp(left, right, t);
        wavk_draw_vline(fb, r.x + x, r.y, r.h, c);
    }
}

void wavk_blit_alpha(WavkFB *fb, int dx, int dy, const uint32_t *src, int sw, int sh, int spitch)
{
    if (!fb || !src) return;
    for (int y = 0; y < sh; y++) {
        int fy = dy + y;
        if (fy < 0 || fy >= fb->height) continue;
        for (int x = 0; x < sw; x++) {
            int fx = dx + x;
            if (fx < 0 || fx >= fb->width) continue;
            uint32_t sp = src[y * spitch + x];
            uint8_t sa = (sp >> 24) & 0xFF;
            if (sa == 0) continue;
            uint8_t sr = (sp >> 16) & 0xFF;
            uint8_t sg = (sp >> 8) & 0xFF;
            uint8_t sb = sp & 0xFF;
            fb->backbuf[fy * fb->width + fx] = blend_over(
                fb->backbuf[fy * fb->width + fx], sr, sg, sb, sa);
        }
    }
    fb->dirty = true;
}

/* ======================================================================
 * FBS — FONT RENDERING (TrueType via stb_truetype)
 * ====================================================================== */

#define WAVK_FONT_ATLAS_W 512
#define WAVK_FONT_ATLAS_H 512
#define WAVK_GLYPH_FIRST  32
#define WAVK_GLYPH_LAST   126
#define WAVK_GLYPH_COUNT  (WAVK_GLYPH_LAST - WAVK_GLYPH_FIRST + 1)

typedef struct {
    int x0, y0, x1, y1;    /* atlas coords */
    int xoff, yoff;         /* drawing offset */
    int advance;            /* horizontal advance in px */
} WavkGlyphInfo;

struct WavkFont {
    stbtt_fontinfo info;
    unsigned char *ttf_data;
    float scale;
    int ascent, descent, line_gap;
    int height;             /* ascent - descent scaled */
    WavkGlyphInfo glyphs[WAVK_GLYPH_COUNT];
    unsigned char *atlas;   /* 8-bit alpha atlas */
    int atlas_w, atlas_h;
};

WavkFont *wavk_font_load(const char *ttf_path, float size_px)
{
    if (!ttf_path || size_px <= 0) return NULL;

    FILE *fp = fopen(ttf_path, "rb");
    if (!fp) {
        fprintf(stderr, "[wavk] font open(%s): %s\n", ttf_path, strerror(errno));
        return NULL;
    }
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz <= 0 || sz > 16 * 1024 * 1024) {
        fclose(fp);
        return NULL;
    }

    unsigned char *data = malloc((size_t)sz);
    if (fread(data, 1, (size_t)sz, fp) != (size_t)sz) {
        fclose(fp);
        free(data);
        return NULL;
    }
    fclose(fp);

    WavkFont *f = calloc(1, sizeof(WavkFont));
    f->ttf_data = data;

    if (!stbtt_InitFont(&f->info, data, stbtt_GetFontOffsetForIndex(data, 0))) {
        fprintf(stderr, "[wavk] stbtt_InitFont failed for %s\n", ttf_path);
        free(data);
        free(f);
        return NULL;
    }

    f->scale = stbtt_ScaleForPixelHeight(&f->info, size_px);

    int asc, desc, lgap;
    stbtt_GetFontVMetrics(&f->info, &asc, &desc, &lgap);
    f->ascent = (int)(asc * f->scale + 0.5f);
    f->descent = (int)(desc * f->scale - 0.5f);
    f->line_gap = (int)(lgap * f->scale + 0.5f);
    f->height = f->ascent - f->descent;

    /* Rasterize glyph atlas */
    f->atlas_w = WAVK_FONT_ATLAS_W;
    f->atlas_h = WAVK_FONT_ATLAS_H;
    f->atlas = calloc((size_t)f->atlas_w * f->atlas_h, 1);

    int pen_x = 1, pen_y = 1;
    int row_h = 0;

    for (int i = 0; i < WAVK_GLYPH_COUNT; i++) {
        int ch = WAVK_GLYPH_FIRST + i;
        int glyph_idx = stbtt_FindGlyphIndex(&f->info, ch);

        int x0, y0, x1, y1;
        stbtt_GetGlyphBitmapBox(&f->info, glyph_idx, f->scale, f->scale,
                                &x0, &y0, &x1, &y1);
        int gw = x1 - x0;
        int gh = y1 - y0;

        if (pen_x + gw + 1 >= f->atlas_w) {
            pen_x = 1;
            pen_y += row_h + 1;
            row_h = 0;
        }
        if (pen_y + gh + 1 >= f->atlas_h) {
            fprintf(stderr, "[wavk] font atlas overflow at char %d\n", ch);
            break;
        }

        stbtt_MakeGlyphBitmap(&f->info,
                               f->atlas + pen_y * f->atlas_w + pen_x,
                               gw, gh, f->atlas_w,
                               f->scale, f->scale, glyph_idx);

        f->glyphs[i].x0 = pen_x;
        f->glyphs[i].y0 = pen_y;
        f->glyphs[i].x1 = pen_x + gw;
        f->glyphs[i].y1 = pen_y + gh;
        f->glyphs[i].xoff = x0;
        f->glyphs[i].yoff = y0;

        int advance_w, lsb;
        stbtt_GetGlyphHMetrics(&f->info, glyph_idx, &advance_w, &lsb);
        f->glyphs[i].advance = (int)(advance_w * f->scale + 0.5f);

        if (gh > row_h) row_h = gh;
        pen_x += gw + 1;
    }

    return f;
}

void wavk_font_free(WavkFont *f)
{
    if (!f) return;
    free(f->atlas);
    free(f->ttf_data);
    free(f);
}

void wavk_font_draw(WavkFB *fb, WavkFont *f, int x, int y, const char *text, WavkColor c)
{
    if (!fb || !f || !text) return;

    int pen_x = x;
    int baseline_y = y + f->ascent;

    while (*text) {
        unsigned char ch = (unsigned char)*text;
        if (ch >= WAVK_GLYPH_FIRST && ch <= WAVK_GLYPH_LAST) {
            int idx = ch - WAVK_GLYPH_FIRST;
            WavkGlyphInfo *g = &f->glyphs[idx];
            int gw = g->x1 - g->x0;
            int gh = g->y1 - g->y0;

            for (int gy = 0; gy < gh; gy++) {
                int fy = baseline_y + g->yoff + gy;
                if (fy < 0 || fy >= fb->height) continue;
                for (int gx = 0; gx < gw; gx++) {
                    int fx = pen_x + g->xoff + gx;
                    if (fx < 0 || fx >= fb->width) continue;
                    uint8_t alpha = f->atlas[(g->y0 + gy) * f->atlas_w + g->x0 + gx];
                    if (alpha == 0) continue;
                    /* Modulate font alpha with color alpha */
                    uint8_t final_a = (uint8_t)(((uint32_t)alpha * c.a + 127) / 255);
                    fb->backbuf[fy * fb->width + fx] = blend_over(
                        fb->backbuf[fy * fb->width + fx], c.r, c.g, c.b, final_a);
                }
            }
            pen_x += g->advance;

            /* Kerning */
            unsigned char next = (unsigned char)text[1];
            if (next >= WAVK_GLYPH_FIRST && next <= WAVK_GLYPH_LAST) {
                int kern = stbtt_GetCodepointKernAdvance(&f->info, ch, next);
                pen_x += (int)(kern * f->scale);
            }
        } else if (ch == '\t') {
            int tab_w = f->glyphs[' ' - WAVK_GLYPH_FIRST].advance * 4;
            pen_x += tab_w;
        } else {
            /* Unknown char: skip with space-width advance */
            pen_x += f->glyphs[' ' - WAVK_GLYPH_FIRST].advance;
        }
        text++;
    }
    fb->dirty = true;
}

int wavk_font_text_width(WavkFont *f, const char *text)
{
    if (!f || !text) return 0;
    int w = 0;
    while (*text) {
        unsigned char ch = (unsigned char)*text;
        if (ch >= WAVK_GLYPH_FIRST && ch <= WAVK_GLYPH_LAST) {
            w += f->glyphs[ch - WAVK_GLYPH_FIRST].advance;
            unsigned char next = (unsigned char)text[1];
            if (next >= WAVK_GLYPH_FIRST && next <= WAVK_GLYPH_LAST) {
                int kern = stbtt_GetCodepointKernAdvance(&f->info, ch, next);
                w += (int)(kern * f->scale);
            }
        } else if (ch == '\t') {
            w += f->glyphs[' ' - WAVK_GLYPH_FIRST].advance * 4;
        } else {
            w += f->glyphs[' ' - WAVK_GLYPH_FIRST].advance;
        }
        text++;
    }
    return w;
}

int wavk_font_height(WavkFont *f)
{
    return f ? f->height : 0;
}

void wavk_font_draw_centered(WavkFB *fb, WavkFont *f, WavkRect r, const char *text, WavkColor c)
{
    if (!fb || !f || !text) return;
    int tw = wavk_font_text_width(f, text);
    int x = r.x + (r.w - tw) / 2;
    int y = r.y + (r.h - f->height) / 2;
    wavk_font_draw(fb, f, x, y, text, c);
}

void wavk_font_draw_right(WavkFB *fb, WavkFont *f, WavkRect r, const char *text, WavkColor c)
{
    if (!fb || !f || !text) return;
    int tw = wavk_font_text_width(f, text);
    int x = r.x + r.w - tw;
    int y = r.y + (r.h - f->height) / 2;
    wavk_font_draw(fb, f, x, y, text, c);
}

/* ======================================================================
 * MBM/MIF ASSET LOADER (Symbian Multi-Bitmap Format)
 * ====================================================================== */

/*
 * MBM file format:
 *   offset 0:  uint32 uid1 = 0x10000041 (KDirectFileStoreLayoutUid)
 *   offset 4:  uint32 uid2 = 0x10000042 (KMultiBitmapFileImageUid)
 *   offset 8:  uint32 uid3 (checksum)
 *   offset 12: uint32 trailer_offset  → points to trailer section
 *
 *   Trailer (at trailer_offset):
 *     uint32 count           — number of bitmaps
 *     uint32 offsets[count]  — offset to each bitmap header
 *
 *   Bitmap header (at each offset):
 *     uint32 header_size (typically 40)
 *     int32  width
 *     int32  height
 *     int32  stride          — bytes per scanline in the stored data
 *     int32  bpp_flag        — encodes color depth
 *     int32  color_mode      — EColor256, EColor64K, EColor16MU, EColor16MA etc.
 *     uint32 compression     — 0=none, 1=RLE8, 2=RLE12, 3=RLE16, 4=RLE24
 *     uint32 data_size       — compressed data size
 *     ... then pixel data follows after the header
 *
 *   Color modes (from Symbian TDisplayMode):
 *     1  = EGray2
 *     2  = EGray4
 *     3  = EGray16
 *     4  = EGray256
 *     5  = EColor16
 *     6  = EColor256    (8bpp palette)
 *     7  = EColor64K    (16bpp RGB565)
 *     8  = EColor16M    (24bpp BGR)
 *     9  = ERgb         (unused)
 *     10 = EColor4K     (12bpp)
 *     11 = EColor16MU   (32bpp xBGR, alpha unused)
 *     12 = EColor16MA   (32bpp ABGR, alpha used)
 *     13 = EColor16MAP  (32bpp ABGR premultiplied)
 */

#define MBM_UID1_DIRECT 0x10000037u
#define MBM_UID1_PERM   0x10000041u
#define MBM_UID2        0x10000042u

/* RLE decompression for 8-bit */
static void mbm_decompress_rle8(const uint8_t *src, uint32_t src_len,
                                 uint8_t *dst, uint32_t dst_len)
{
    uint32_t si = 0, di = 0;
    while (si < src_len && di < dst_len) {
        int8_t count = (int8_t)src[si++];
        if (count >= 0) {
            /* Literal run: count+1 bytes */
            int n = count + 1;
            for (int i = 0; i < n && si < src_len && di < dst_len; i++)
                dst[di++] = src[si++];
        } else {
            /* Repeat run: -count+1 copies of next byte */
            int n = -count + 1;
            if (si >= src_len) break;
            uint8_t val = src[si++];
            for (int i = 0; i < n && di < dst_len; i++)
                dst[di++] = val;
        }
    }
}

/* RLE decompression for 16-bit */
static void mbm_decompress_rle16(const uint8_t *src, uint32_t src_len,
                                  uint8_t *dst, uint32_t dst_len)
{
    uint32_t si = 0, di = 0;
    while (si < src_len && di + 1 < dst_len) {
        int8_t count = (int8_t)src[si++];
        if (count >= 0) {
            int n = count + 1;
            for (int i = 0; i < n && si + 1 < src_len && di + 1 < dst_len; i++) {
                dst[di++] = src[si++];
                dst[di++] = src[si++];
            }
        } else {
            int n = -count + 1;
            if (si + 1 >= src_len) break;
            uint8_t lo = src[si++], hi = src[si++];
            for (int i = 0; i < n && di + 1 < dst_len; i++) {
                dst[di++] = lo;
                dst[di++] = hi;
            }
        }
    }
}

/* RLE decompression for 24-bit */
static void mbm_decompress_rle24(const uint8_t *src, uint32_t src_len,
                                  uint8_t *dst, uint32_t dst_len)
{
    uint32_t si = 0, di = 0;
    while (si < src_len && di + 2 < dst_len) {
        int8_t count = (int8_t)src[si++];
        if (count >= 0) {
            int n = count + 1;
            for (int i = 0; i < n && si + 2 < src_len && di + 2 < dst_len; i++) {
                dst[di++] = src[si++];
                dst[di++] = src[si++];
                dst[di++] = src[si++];
            }
        } else {
            int n = -count + 1;
            if (si + 2 >= src_len) break;
            uint8_t b0 = src[si++], b1 = src[si++], b2 = src[si++];
            for (int i = 0; i < n && di + 2 < dst_len; i++) {
                dst[di++] = b0;
                dst[di++] = b1;
                dst[di++] = b2;
            }
        }
    }
}

static uint32_t read_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t read_i32_le(const uint8_t *p)
{
    return (int32_t)read_u32_le(p);
}

WavkBitmap *wavk_mbm_load(const char *path, int index)
{
    if (!path || index < 0) return NULL;

    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;

    fseek(fp, 0, SEEK_END);
    long file_sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (file_sz < 20 || file_sz > 64 * 1024 * 1024) {
        fclose(fp);
        return NULL;
    }

    uint8_t *data = malloc((size_t)file_sz);
    if (fread(data, 1, (size_t)file_sz, fp) != (size_t)file_sz) {
        fclose(fp);
        free(data);
        return NULL;
    }
    fclose(fp);

    /* TCheckedUid: uid1(4) + uid2(4) + uid3(4) + checksum(4) = 16 bytes */
    uint32_t uid1 = read_u32_le(data);
    uint32_t uid2 = read_u32_le(data + 4);
    if ((uid1 != MBM_UID1_DIRECT && uid1 != MBM_UID1_PERM) || uid2 != MBM_UID2) {
        fprintf(stderr, "[wavk] mbm: bad UIDs %08x %08x in %s\n", uid1, uid2, path);
        free(data);
        return NULL;
    }

    /* Trailer offset is at byte 16 (after TCheckedUid) */
    uint32_t trailer_off = read_u32_le(data + 16);
    if (trailer_off + 4 > (uint32_t)file_sz) {
        free(data);
        return NULL;
    }

    uint32_t count = read_u32_le(data + trailer_off);
    if (index >= (int)count) {
        free(data);
        return NULL;
    }

    uint32_t bmp_offset_pos = trailer_off + 4 + (uint32_t)index * 4;
    if (bmp_offset_pos + 4 > (uint32_t)file_sz) {
        free(data);
        return NULL;
    }
    uint32_t bmp_off = read_u32_le(data + bmp_offset_pos);
    if (bmp_off + 40 > (uint32_t)file_sz) {
        free(data);
        return NULL;
    }

    /*
     * Symbian MBM bitmap entry layout:
     *  [0]  total_size     — total bytes (header + pixel data)
     *  [4]  header_size    — always 40
     *  [8]  width_px       — pixel width
     *  [12] height_px      — pixel height
     *  [16] width_twips    — width in twips (ignored)
     *  [20] height_twips   — height in twips (ignored)
     *  [24] bits_per_pixel — 1, 2, 4, 8, 16, 24, 32
     *  [28] is_color       — 0=gray, 1=color
     *  [32] palette_entries
     *  [36] compression    — 0=None, 1=RLE8, 2=RLE12, 3=RLE16, 4=RLE24
     * Pixel data follows at bmp_off + header_size.
     */
    const uint8_t *hdr = data + bmp_off;
    uint32_t total_size  = read_u32_le(hdr + 0);
    uint32_t hdr_size    = read_u32_le(hdr + 4);
    int32_t  width       = read_i32_le(hdr + 8);
    int32_t  height      = read_i32_le(hdr + 12);
    int32_t  bpp         = read_i32_le(hdr + 24);
    int32_t  is_color    = read_i32_le(hdr + 28);
    uint32_t compression = read_u32_le(hdr + 36);
    uint32_t pixel_data_size = total_size > hdr_size ? total_size - hdr_size : 0;

    if (width <= 0 || height <= 0 || width > 4096 || height > 4096) {
        free(data);
        return NULL;
    }

    /* Calculate stride: each scanline is padded to 4-byte boundary */
    int32_t stride = ((width * bpp + 31) / 32) * 4;

    const uint8_t *pixel_data = hdr + hdr_size;
    uint32_t pixel_data_avail = (uint32_t)file_sz - (uint32_t)(pixel_data - data);
    if (pixel_data_size > pixel_data_avail) pixel_data_size = pixel_data_avail;

    /* Decompress */
    uint32_t raw_size = (uint32_t)(stride * height);
    uint8_t *raw = NULL;
    bool raw_allocd = false;

    if (compression == 0) {
        raw = (uint8_t *)pixel_data;
    } else {
        raw = calloc(1, raw_size);
        raw_allocd = true;
        switch (compression) {
            case 1: mbm_decompress_rle8(pixel_data, pixel_data_size, raw, raw_size); break;
            case 3: mbm_decompress_rle16(pixel_data, pixel_data_size, raw, raw_size); break;
            case 4: mbm_decompress_rle24(pixel_data, pixel_data_size, raw, raw_size); break;
            default:
                fprintf(stderr, "[wavk] mbm: unsupported compression %u\n", compression);
                free(raw);
                free(data);
                return NULL;
        }
    }

    /* Convert to RGBA32 */
    WavkBitmap *bmp = calloc(1, sizeof(WavkBitmap));
    bmp->w = width;
    bmp->h = height;
    bmp->pixels = malloc((size_t)width * height * 4);

    for (int y = 0; y < height; y++) {
        const uint8_t *row = raw + y * stride;
        uint32_t *out = bmp->pixels + y * width;

        for (int x = 0; x < width; x++) {
            uint8_t r = 0, g = 0, b = 0, a = 255;

            if (bpp == 1) {
                /* 1bpp: monochrome mask */
                int byte_idx = x / 8;
                int bit_idx = x % 8;
                uint8_t val = (row[byte_idx] >> bit_idx) & 1;
                r = g = b = val ? 255 : 0;
            } else if (bpp == 2) {
                /* 2bpp: 4 gray levels */
                int byte_idx = x / 4;
                int bit_idx = (x % 4) * 2;
                uint8_t val = (row[byte_idx] >> bit_idx) & 3;
                r = g = b = (uint8_t)(val * 85);
            } else if (bpp == 4) {
                /* 4bpp: 16 gray levels or EColor16 */
                int byte_idx = x / 2;
                int bit_idx = (x % 2) * 4;
                uint8_t val = (row[byte_idx] >> bit_idx) & 0xF;
                r = g = b = (uint8_t)(val * 17);
            } else if (bpp == 8) {
                if (is_color) {
                    /* EColor256: Symbian default palette (approximate as direct) */
                    r = g = b = row[x];
                } else {
                    /* EGray256 */
                    r = g = b = row[x];
                }
            } else if (bpp == 16) {
                /* EColor64K (RGB565) */
                uint16_t px = (uint16_t)row[x * 2] | ((uint16_t)row[x * 2 + 1] << 8);
                r = (uint8_t)(((px >> 11) & 0x1F) * 255 / 31);
                g = (uint8_t)(((px >> 5) & 0x3F) * 255 / 63);
                b = (uint8_t)((px & 0x1F) * 255 / 31);
            } else if (bpp == 24) {
                /* EColor16M (BGR) */
                b = row[x * 3 + 0];
                g = row[x * 3 + 1];
                r = row[x * 3 + 2];
            } else if (bpp == 32) {
                /* EColor16MU/16MA/16MAP (xBGR or ABGR) */
                b = row[x * 4 + 0];
                g = row[x * 4 + 1];
                r = row[x * 4 + 2];
                a = row[x * 4 + 3];
                if (a == 0 && !is_color) a = 255;
            }

            out[x] = ((uint32_t)a << 24) | ((uint32_t)r << 16) |
                     ((uint32_t)g << 8) | b;
        }
    }

    if (raw_allocd) free(raw);
    free(data);
    return bmp;
}

int wavk_mbm_count(const char *path)
{
    if (!path) return 0;
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;

    uint8_t hdr[24];
    if (fread(hdr, 1, 20, fp) != 20) { fclose(fp); return 0; }
    fclose(fp);

    uint32_t uid1 = read_u32_le(hdr);
    uint32_t uid2 = read_u32_le(hdr + 4);
    if ((uid1 != MBM_UID1_DIRECT && uid1 != MBM_UID1_PERM) || uid2 != MBM_UID2) return 0;

    uint32_t trailer_off = read_u32_le(hdr + 16);

    fp = fopen(path, "rb");
    if (!fp) return 0;
    fseek(fp, (long)trailer_off, SEEK_SET);
    uint8_t cnt_buf[4];
    if (fread(cnt_buf, 1, 4, fp) != 4) { fclose(fp); return 0; }
    fclose(fp);
    return (int)read_u32_le(cnt_buf);
}

WavkBitmap *wavk_mif_load(const char *path, int index)
{
    /* MIF = compiled SVG (Nokia NVG), vector rasterizer not implemented */
    (void)path;
    (void)index;
    return NULL;
}

/* ======================================================================
 * S60 SKIN THEME LOADER
 *
 * series60skin.mbm layout (12 bitmaps, pairs of image+mask):
 *   [0]  main bg         143x111 16bpp RLE16
 *   [1]  main bg mask    143x111 8bpp  gray
 *   [2]  idle bg         143x111 16bpp RLE16
 *   [3]  idle bg mask    143x111 8bpp  gray
 *   [4]  status bar      24x226  16bpp RLE16
 *   [5]  status bar mask 24x226  8bpp  gray
 *   [6]  alt bg          143x111 16bpp RLE16
 *   [7]  alt bg mask     143x111 8bpp  gray
 *   [8]  panel top       166x101 16bpp RLE16
 *   [9]  panel top mask  166x101 1bpp  gray
 *   [10] panel bottom    166x101 16bpp RLE16
 *   [11] panel bottom mask 166x101 1bpp gray
 * ====================================================================== */

WavkSkin *wavk_skin_load(const char *skin_dir)
{
    if (!skin_dir) return NULL;

    char path[512];
    snprintf(path, sizeof(path), "%s/series60skin.mbm", skin_dir);

    int count = wavk_mbm_count(path);
    if (count < 2) {
        /* Try haze.mbm as fallback */
        snprintf(path, sizeof(path), "%s/haze.mbm", skin_dir);
        count = wavk_mbm_count(path);
        if (count < 2) {
            fprintf(stderr, "[wavk] skin: no skin MBM found in %s\n", skin_dir);
            return NULL;
        }
    }

    WavkSkin *skin = calloc(1, sizeof(WavkSkin));
    snprintf(skin->skin_dir, sizeof(skin->skin_dir), "%s", skin_dir);

    skin->bg_main       = wavk_mbm_load(path, 0);
    skin->bg_main_mask  = count > 1  ? wavk_mbm_load(path, 1)  : NULL;
    skin->bg_idle       = count > 2  ? wavk_mbm_load(path, 2)  : NULL;
    skin->bg_idle_mask  = count > 3  ? wavk_mbm_load(path, 3)  : NULL;
    skin->status_bar    = count > 4  ? wavk_mbm_load(path, 4)  : NULL;
    skin->status_mask   = count > 5  ? wavk_mbm_load(path, 5)  : NULL;
    skin->panel_top     = count > 8  ? wavk_mbm_load(path, 8)  : NULL;
    skin->panel_top_mask= count > 9  ? wavk_mbm_load(path, 9)  : NULL;
    skin->panel_bottom  = count > 10 ? wavk_mbm_load(path, 10) : NULL;
    skin->panel_btm_mask= count > 11 ? wavk_mbm_load(path, 11) : NULL;

    int loaded = 0;
    if (skin->bg_main) loaded++;
    if (skin->bg_idle) loaded++;
    if (skin->status_bar) loaded++;
    if (skin->panel_top) loaded++;
    if (skin->panel_bottom) loaded++;
    fprintf(stderr, "[wavk] skin: loaded %d textures from %s\n", loaded, path);

    return skin;
}

void wavk_skin_free(WavkSkin *skin)
{
    if (!skin) return;
    wavk_bitmap_free(skin->bg_main);
    wavk_bitmap_free(skin->bg_main_mask);
    wavk_bitmap_free(skin->bg_idle);
    wavk_bitmap_free(skin->bg_idle_mask);
    wavk_bitmap_free(skin->status_bar);
    wavk_bitmap_free(skin->status_mask);
    wavk_bitmap_free(skin->panel_top);
    wavk_bitmap_free(skin->panel_top_mask);
    wavk_bitmap_free(skin->panel_bottom);
    wavk_bitmap_free(skin->panel_btm_mask);
    free(skin);
}

void wavk_skin_draw_bg(WavkFB *fb, WavkSkin *skin, WavkRect area)
{
    if (!fb || !skin) return;

    WavkBitmap *bg = skin->bg_main;
    WavkBitmap *mask = skin->bg_main_mask;

    if (!bg) return;

    /* Apply mask alpha if available */
    if (mask && mask->w == bg->w && mask->h == bg->h) {
        for (int i = 0; i < bg->w * bg->h; i++) {
            uint32_t mp = mask->pixels[i];
            uint8_t ma = (mp >> 16) & 0xFF;  /* Use red channel as alpha */
            uint32_t bp = bg->pixels[i];
            bg->pixels[i] = (bp & 0x00FFFFFF) | ((uint32_t)ma << 24);
        }
    }

    /* Scale skin bg to fill area */
    wavk_bitmap_draw_scaled(fb, area, bg);
}

WavkBitmap *wavk_rgba_load(const char *path, int w, int h)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t sz = (size_t)w * h * 4;
    uint32_t *px = malloc(sz);
    if (!px) { fclose(f); return NULL; }
    if (fread(px, 1, sz, f) != sz) { free(px); fclose(f); return NULL; }
    fclose(f);
    WavkBitmap *bmp = calloc(1, sizeof(WavkBitmap));
    bmp->pixels = px;
    bmp->w = w;
    bmp->h = h;
    return bmp;
}

void wavk_bitmap_free(WavkBitmap *bmp)
{
    if (!bmp) return;
    free(bmp->pixels);
    free(bmp);
}

void wavk_bitmap_draw(WavkFB *fb, int x, int y, WavkBitmap *bmp)
{
    if (!fb || !bmp || !bmp->pixels) return;
    wavk_blit_alpha(fb, x, y, bmp->pixels, bmp->w, bmp->h, bmp->w);
}

void wavk_bitmap_draw_scaled(WavkFB *fb, WavkRect dst, WavkBitmap *bmp)
{
    if (!fb || !bmp || !bmp->pixels || dst.w <= 0 || dst.h <= 0) return;

    /* Nearest-neighbor scaling */
    for (int dy = 0; dy < dst.h; dy++) {
        int fy = dst.y + dy;
        if (fy < 0 || fy >= fb->height) continue;
        int sy = dy * bmp->h / dst.h;
        if (sy >= bmp->h) sy = bmp->h - 1;

        for (int dx = 0; dx < dst.w; dx++) {
            int fx = dst.x + dx;
            if (fx < 0 || fx >= fb->width) continue;
            int sx = dx * bmp->w / dst.w;
            if (sx >= bmp->w) sx = bmp->w - 1;

            uint32_t sp = bmp->pixels[sy * bmp->w + sx];
            uint8_t sa = (sp >> 24) & 0xFF;
            if (sa == 0) continue;
            fb->backbuf[fy * fb->width + fx] = blend_over(
                fb->backbuf[fy * fb->width + fx],
                (sp >> 16) & 0xFF, (sp >> 8) & 0xFF, sp & 0xFF, sa);
        }
    }
    fb->dirty = true;
}

/* ======================================================================
 * TOUCH/KEY INPUT (Linux /dev/input)
 * ====================================================================== */

static int g_input_fds[8];
static int g_input_nfds = 0;
static int g_touch_x = 0, g_touch_y = 0;
static bool g_touch_down = false;
static int g_screen_w = WAVK_SCREEN_W, g_screen_h = WAVK_SCREEN_H;

/* Open all usable input devices (touch, mouse, keyboard) */
int wavk_input_open(void)
{
    char path[64], name[256];
    g_input_nfds = 0;

    for (int i = 0; i < 16 && g_input_nfds < 8; i++) {
        snprintf(path, sizeof(path), "/dev/input/event%d", i);
        int fd = open(path, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;

        name[0] = '\0';
        ioctl(fd, EVIOCGNAME(sizeof(name)), name);

        unsigned long ev_bits[1] = {0};
        ioctl(fd, EVIOCGBIT(0, sizeof(ev_bits)), ev_bits);

        int dominated_by_ev = (ev_bits[0] & ((1UL << EV_ABS) | (1UL << EV_REL) | (1UL << EV_KEY)));
        if (dominated_by_ev) {
            g_input_fds[g_input_nfds++] = fd;
            fprintf(stderr, "[wavk] input[%d]: %s (%s)\n", g_input_nfds - 1, path, name);
        } else {
            close(fd);
        }
    }

    if (g_input_nfds == 0) {
        fprintf(stderr, "[wavk] no input device found\n");
        return -1;
    }
    return 0;
}

void wavk_input_set_fb_size(int w, int h)
{
    g_screen_w = w;
    g_screen_h = h;
    g_touch_x = w / 2;
    g_touch_y = h / 2;
}

void wavk_input_close(void)
{
    for (int i = 0; i < g_input_nfds; i++)
        close(g_input_fds[i]);
    g_input_nfds = 0;
}

static void process_input_event(const struct input_event *ie, WavkEvent *ev, bool *got)
{
    switch (ie->type) {
        case EV_REL:
            *got = true;
            if (ie->code == REL_X) {
                g_touch_x += ie->value;
                if (g_touch_x < 0) g_touch_x = 0;
                if (g_touch_x >= g_screen_w) g_touch_x = g_screen_w - 1;
            } else if (ie->code == REL_Y) {
                g_touch_y += ie->value;
                if (g_touch_y < 0) g_touch_y = 0;
                if (g_touch_y >= g_screen_h) g_touch_y = g_screen_h - 1;
            } else if (ie->code == REL_WHEEL) {
                ev->type = WAVK_KEY_PRESS;
                ev->key = ie->value > 0 ? KEY_UP : KEY_DOWN;
            }
            break;

        case EV_ABS:
            *got = true;
            if (ie->code == ABS_MT_POSITION_X || ie->code == ABS_X)
                g_touch_x = ie->value;
            else if (ie->code == ABS_MT_POSITION_Y || ie->code == ABS_Y)
                g_touch_y = ie->value;
            else if (ie->code == ABS_MT_TRACKING_ID)
                g_touch_down = (ie->value != -1);
            break;

        case EV_KEY:
            *got = true;
            if (ie->code == BTN_TOUCH || ie->code == BTN_LEFT) {
                ev->type = ie->value ? WAVK_TOUCH_DOWN : WAVK_TOUCH_UP;
                g_touch_down = (ie->value != 0);
            } else {
                ev->type = ie->value ? WAVK_KEY_PRESS : WAVK_KEY_RELEASE;
                ev->key = ie->code;
            }
            break;
    }
}

WavkEvent wavk_input_poll(int timeout_ms)
{
    WavkEvent ev = {WAVK_NONE, 0, 0, 0, 0};

    if (g_input_nfds == 0) {
        if (timeout_ms > 0) {
            struct timespec ts = {timeout_ms / 1000, (timeout_ms % 1000) * 1000000L};
            nanosleep(&ts, NULL);
        }
        ev.type = WAVK_TIMER;
        ev.timestamp = wavk_tick_ms();
        return ev;
    }

    struct pollfd pfds[8];
    for (int i = 0; i < g_input_nfds; i++) {
        pfds[i].fd = g_input_fds[i];
        pfds[i].events = POLLIN;
        pfds[i].revents = 0;
    }

    int ret = poll(pfds, (nfds_t)g_input_nfds, timeout_ms);
    if (ret <= 0) {
        ev.type = WAVK_TIMER;
        ev.timestamp = wavk_tick_ms();
        return ev;
    }

    bool got_event = false;
    struct input_event ie;

    for (int i = 0; i < g_input_nfds; i++) {
        if (!(pfds[i].revents & POLLIN)) continue;
        while (read(pfds[i].fd, &ie, sizeof(ie)) == sizeof(ie)) {
            if (ie.type == EV_SYN) continue;
            process_input_event(&ie, &ev, &got_event);
        }
    }

    if (got_event) {
        ev.x = g_touch_x;
        ev.y = g_touch_y;
        ev.timestamp = wavk_tick_ms();
        if (ev.type == WAVK_NONE) {
            ev.type = g_touch_down ? WAVK_TOUCH_MOVE : WAVK_TOUCH_DOWN;
            if (ev.type == WAVK_TOUCH_DOWN) g_touch_down = true;
        }
    } else {
        ev.type = WAVK_TIMER;
        ev.timestamp = wavk_tick_ms();
    }

    return ev;
}

/* ======================================================================
 * CONE — CONTROL ENVIRONMENT (from Symbian CCoeControl)
 * ====================================================================== */

void wavk_ctrl_init(WavkControl *c)
{
    if (!c) return;
    memset(c, 0, sizeof(WavkControl));
    c->visible = true;
}

void wavk_ctrl_add_child(WavkControl *parent, WavkControl *child)
{
    if (!parent || !child || parent->child_count >= WAVK_MAX_CHILDREN) return;
    child->parent = parent;
    parent->children[parent->child_count++] = child;
}

void wavk_ctrl_remove_child(WavkControl *parent, WavkControl *child)
{
    if (!parent || !child) return;
    for (int i = 0; i < parent->child_count; i++) {
        if (parent->children[i] == child) {
            child->parent = NULL;
            parent->child_count--;
            for (int j = i; j < parent->child_count; j++)
                parent->children[j] = parent->children[j + 1];
            parent->children[parent->child_count] = NULL;
            return;
        }
    }
}

void wavk_ctrl_draw_tree(WavkControl *root, WavkFB *fb, WavkRect clip)
{
    if (!root || !root->visible || !fb) return;

    /* Clip to this control's rect */
    WavkRect c = wavk_rect_intersect(clip, root->rect);
    if (c.w <= 0 || c.h <= 0) return;

    /* Draw self */
    if (root->draw)
        root->draw(root, fb, c);

    /* Draw children front-to-back (last child = topmost) */
    for (int i = 0; i < root->child_count; i++)
        wavk_ctrl_draw_tree(root->children[i], fb, c);
}

WavkControl *wavk_ctrl_hit_test(WavkControl *root, int x, int y)
{
    if (!root || !root->visible) return NULL;
    if (!wavk_rect_contains(root->rect, x, y)) return NULL;

    /* Check children in reverse order (topmost first) */
    for (int i = root->child_count - 1; i >= 0; i--) {
        WavkControl *hit = wavk_ctrl_hit_test(root->children[i], x, y);
        if (hit) return hit;
    }
    return root;
}

bool wavk_ctrl_dispatch_touch(WavkControl *root, WavkEvent ev)
{
    if (!root) return false;

    /* Key events go directly to root (no hit-test needed) */
    if (ev.type == WAVK_KEY_PRESS || ev.type == WAVK_KEY_RELEASE) {
        if (root->handle_touch && root->handle_touch(root, ev))
            return true;
        return false;
    }

    WavkControl *target = wavk_ctrl_hit_test(root, ev.x, ev.y);
    if (!target) return false;

    /* Walk up from target to root, first handler that returns true wins */
    WavkControl *c = target;
    while (c) {
        if (c->handle_touch && c->handle_touch(c, ev))
            return true;
        c = c->parent;
    }
    return false;
}
