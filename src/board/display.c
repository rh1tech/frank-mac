/*
 * frank-mac — the Mac's screen on HDMI.
 *
 * HSTX (the default): frank-sdk's psx_video sends lines of BGR555 pixels by
 * DMA; its line callback (an interrupt on core 1) asks for each line just
 * ahead of the beam. Here that callback expands one row of the Mac's frame
 * buffer (1, 2, 4 or 8 bits a pixel, in SRAM) through a lookup table into
 * one of two line buffers, and draws the menus' picture on it.
 *
 *   512x342 (the compact Macs)  1024x768, each pixel 2x2 (the HSTX doubles
 *                               it across), or 1:1 on 640x480
 *   640x480                     640x480 @ 60
 *   800x600                     800x600 @ 72
 *   1024x768                    1024x768 @ 48.9 (frank-sdk PSXV_MAX_W=1024)
 *
 * PIO (MAC_VIDEO_PIO, ./build.sh M2 -pio): frank-sdk's hdmi_pio in its
 * 640x480 mode, rows of 640 palette numbers (all 256 colours, each channel
 * at the nearest DC-balanced level). Its row callback (the DMA's interrupt
 * on core 1) makes each row the same way, of numbers: the Mac's own colour
 * numbers, its palette the output's. Every screen 1:1 on 640x480; a bigger
 * one shows its top left (the machine list keeps those back: display_fits).
 *
 * The menus' picture is 1 bit a pixel (macgfx): drawn by core 0 on a canvas
 * in PSRAM, copied whole into SRAM at a vertical blank, expanded here a
 * nibble at a time.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include "display.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "frank/platform.h"
#include "frank/video.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "machost.h"
#include "pico/stdlib.h"
#if MAC_VIDEO_PIO
#include "hdmi_pio.h"
typedef uint8_t px_t;   /* a palette number */
#else
#include "psx_video.h"
typedef uint16_t px_t;  /* BGR555 */
#endif

/* ---- what is shown: written by core 0, taken by the IRQ at vsync ---- */

typedef struct {
    const uint8_t *fb;
    int w, h, depth, stride;
    int scale;          /* 1, or 2: each pixel 2x2 */
    int out_w, out_h;   /* the HDMI mode */
    int x0, y0;         /* the picture's top left in output pixels */
} geom_t;

static geom_t cur, next;
static volatile bool next_pending;
static int compact_mode = DISPLAY_COMPACT_LARGE;

/* BGR555 colours of the indices, and the expansion table: a source byte to
 * its 8 (1 bpp), 4 (2 bpp) or 2 (4 bpp) pixels (PIO: their numbers) */
static uint16_t pal16[256];
static px_t lut[256 * 8] __attribute__((aligned(4)));
static volatile bool lut_dirty;

/* two line buffers: the IRQ fills one while the other is sent */
#if MAC_VIDEO_PIO
#define LINE_MAX FRANK_VIDEO_HIRES_W
#else
#define LINE_MAX 1024
#endif
static px_t linebuf[2][LINE_MAX] __attribute__((aligned(4)));

/* ---- the menus' picture ---- */

#define OVL_BPR (OVL_MAX_W / 8)
#define OVL_SHADOW 2
static uint8_t *ovl_bits;          /* SRAM: what the IRQ shows */
static uint8_t *ovl_back;          /* PSRAM: what core 0 draws */
static mac_canvas_t ovl_canvas;
static volatile int ovl_w, ovl_h;  /* the picture shown */
static volatile bool ovl_on;
/* a nibble's 4 pixels: white or black (HSTX two BGR555 pairs, PIO four numbers) */
#define NIB_WORDS (sizeof(px_t))
static uint32_t ovl_nib[16][NIB_WORDS];
static px_t c_white, c_black;     /* the menus' white and black */

static volatile uint32_t frames;
static int ptr_x = -1, ptr_y;   /* the menus' pointer where it is drawn (its top left), -1: not */

#if MAC_VIDEO_PIO
static uint8_t pal_rgb[256][3];
static volatile bool pal_unsent;
#endif

static void __not_in_flash_func(build_lut)(int depth) {
#if MAC_VIDEO_PIO
#define LUT_PX(i) ((px_t)(i))
#else
#define LUT_PX(i) pal16[(i)]
#endif
    if (depth == 0) {
        for (int b = 0; b < 256; b++)
            for (int i = 0; i < 8; i++) lut[b * 8 + i] = LUT_PX((b >> (7 - i)) & 1);
    } else if (depth == 1) {
        for (int b = 0; b < 256; b++)
            for (int i = 0; i < 4; i++) lut[b * 4 + i] = LUT_PX((b >> (6 - 2 * i)) & 3);
    } else if (depth == 2) {
        for (int b = 0; b < 256; b++)
            for (int i = 0; i < 2; i++) lut[b * 2 + i] = LUT_PX((b >> (4 - 4 * i)) & 15);
    }
#undef LUT_PX
}

/* the source row into dst (as many pixels as the row has) */
static void __not_in_flash_func(expand_row)(px_t *dst, const uint8_t *src, int w, int depth) {
    uint32_t *d = (uint32_t *)dst;
    const uint32_t *l = (const uint32_t *)lut;
    /* the words a source byte makes */
    const int k = (int)(sizeof(px_t) * (8u >> depth) / 4u);
    if (depth == 0) {
        for (int i = 0; i < w / 8; i++) {
            const uint32_t *p = l + src[i] * k;
            for (int j = 0; j < k; j++) d[j] = p[j];
            d += k;
        }
    } else if (depth == 1) {
        for (int i = 0; i < w / 4; i++) {
            const uint32_t *p = l + src[i] * k;
            for (int j = 0; j < k; j++) d[j] = p[j];
            d += k;
        }
    } else if (depth == 2) {
#if MAC_VIDEO_PIO
        uint16_t *d16 = (uint16_t *)dst;
        const uint16_t *l16 = (const uint16_t *)lut;
        for (int i = 0; i < w / 2; i++) d16[i] = l16[src[i]];
#else
        for (int i = 0; i < w / 2; i++) d[i] = l[src[i]];
#endif
    } else {
#if MAC_VIDEO_PIO
        if (!((uintptr_t)src & 3)) {
            const uint32_t *s = (const uint32_t *)src;
            for (int i = 0; i < w / 4; i++) d[i] = s[i];
        } else {
            for (int i = 0; i < w; i++) dst[i] = src[i];
        }
#else
        for (int i = 0; i < w; i++) dst[i] = pal16[src[i]];
#endif
    }
}

/* where the menus' picture is on a w x h screen (its left on a source byte at every depth) */
static inline int ovl_x(int w, int ow) {
    int ox = (w - ow - OVL_SHADOW) / 2;
    return ox < 0 ? 0 : ox & ~7;
}
static inline int ovl_y(int h, int oh) {
    int oy = (h - oh - OVL_SHADOW) / 2;
    return oy < 0 ? 0 : oy;
}

/* the picture's pixels of screen row y on dst (the row's first pixel) */
static void __not_in_flash_func(draw_overlay)(px_t *dst, int y, int w, int h) {
    const uint8_t *bits = ovl_bits;
    int ow = ovl_w, oh = ovl_h;
    if (!bits || !ow) return;
    int ox = ovl_x(w, ow), oy = ovl_y(h, oh);
    int ry = y - oy;
    if (ry < 0 || ry >= oh + OVL_SHADOW) return;
    px_t *d = dst + ox;
    if (ry >= oh) {   /* the shadow under it */
        int b = ox + ow + OVL_SHADOW <= w ? ow + OVL_SHADOW : w - ox;
        for (int x = OVL_SHADOW; x < b; x++) d[x] = c_black;
        return;
    }
    if (ry >= OVL_SHADOW)   /* the shadow at its right */
        for (int x = ow; x < ow + OVL_SHADOW && ox + x < w; x++) d[x] = c_black;
    const uint8_t *src = bits + ry * OVL_BPR;
    uint32_t *d32 = (uint32_t *)d;
    for (int i = 0; i < ow / 8; i++) {
        uint8_t b = src[i];
        const uint32_t *hi = ovl_nib[b >> 4], *lo = ovl_nib[b & 15];
        for (unsigned j = 0; j < NIB_WORDS; j++) d32[j] = hi[j];
        for (unsigned j = 0; j < NIB_WORDS; j++) d32[NIB_WORDS + j] = lo[j];
        d32 += 2 * NIB_WORDS;
    }
}

volatile uint32_t display_line_max_cyc;   /* the longest line made, CPU cycles (stat) */

/* source row y of g into buf (the output line's start), the menus over it */
static void __not_in_flash_func(make_row)(const geom_t *g, px_t *buf, int y) {
    int x0 = g->x0 / g->scale;
    const uint8_t *row = g->fb + y * g->stride;
    int ow = ovl_w, oh = ovl_h;
    int oy = ovl_y(g->h, oh), ox = ovl_x(g->w, ow);
    if (ovl_on && ovl_bits && ow && y >= oy && y < oy + oh && ox + ow <= g->w) {
        /* under the menus' picture only the strips either side of it */
        expand_row(buf + x0, row, ox, g->depth);
        int r = ox + ow;
        expand_row(buf + x0 + r, row + ((r << g->depth) >> 3), g->w - r, g->depth);
    } else {
        expand_row(buf + x0, row, g->w, g->depth);
    }
    if (ovl_on) draw_overlay(buf + x0, y, g->w, g->h);
}

#if MAC_VIDEO_PIO

/* in the DMA's IRQ: output row 0..479 */
static const uint8_t *__not_in_flash_func(on_row)(uint32_t out_row) {
    uint32_t t0 = frank_cyccnt();
    const geom_t *g = &cur;
    if (!g->fb) return NULL;   /* black */
    int y = (int)out_row - g->y0;
    if (y < 0 || y >= g->h) return NULL;
    px_t *buf = linebuf[out_row & 1];
    /* the margins: the palette's black */
    for (int x = 0; x < g->x0; x++) buf[x] = c_black;
    for (int x = g->x0 + g->w; x < FRANK_VIDEO_HIRES_W; x++) buf[x] = c_black;
    make_row(g, buf, y);
    uint32_t dt = frank_cyccnt() - t0;
    if (dt > display_line_max_cyc) display_line_max_cyc = dt;
    return buf;
}

#else

static void __not_in_flash_func(on_line)(uint32_t out_line, psxv_line_t *line) {
    uint32_t t0 = frank_cyccnt();
    const geom_t *g = &cur;
    if (!g->fb) return;   /* black */
    int y = ((int)out_line - g->y0);
    if (y < 0) return;
    y /= g->scale;
    if (y >= g->h) return;
    uint16_t *buf = linebuf[out_line & 1];
    /* scale 2: the line holds the source pixels, the DMA sends each twice */
    make_row(g, buf, y);
    line->pixels = buf;
    line->mode = g->scale == 2 ? PSXV_LINE_DOUBLE : PSXV_LINE_NATIVE;
    uint32_t dt = frank_cyccnt() - t0;
    if (dt > display_line_max_cyc) display_line_max_cyc = dt;
}

#endif

static void __not_in_flash_func(on_vsync)(void) {
    frames++;
    if (next_pending) {
        cur = next;
        next_pending = false;
        /* the margins of both line buffers black for the new geometry */
        for (int i = 0; i < 2; i++)
            for (int x = 0; x < LINE_MAX; x++) linebuf[i][x] = c_black;
        lut_dirty = true;
    }
    if (lut_dirty) {
        lut_dirty = false;
        build_lut(cur.depth);
    }
}

#if !MAC_VIDEO_PIO
/* 800x600 at this clock (at 378 MHz the HSTX has none: 1024x768 then) */
static bool mode_800_ok(void) {
    frank_timing_t t;
    return frank_video_timing(FRANK_MODE_800x600_72, FRANK_VB_HSTX, (clock_get_hz(clk_sys) + 500000u) / 1000000u, &t);
}
#endif

static void choose(geom_t *g) {
    int w = g->w, h = g->h;
    g->scale = 1;
#if MAC_VIDEO_PIO
    /* one mode: a bigger screen shows its top left */
    if (g->w > FRANK_VIDEO_HIRES_W) g->w = FRANK_VIDEO_HIRES_W;
    if (g->h > FRANK_VIDEO_HIRES_H) g->h = FRANK_VIDEO_HIRES_H;
    w = g->w, h = g->h;
    g->out_w = FRANK_VIDEO_HIRES_W, g->out_h = FRANK_VIDEO_HIRES_H;
#else
    if (w <= 512 && h <= 384 && compact_mode == DISPLAY_COMPACT_LARGE) {
        g->scale = 2;
        g->out_w = 1024, g->out_h = 768;
    } else if (w <= 640 && h <= 480) {
        g->out_w = 640, g->out_h = 480;
    } else if (w <= 800 && h <= 600 && mode_800_ok()) {
        g->out_w = 800, g->out_h = 600;
    } else {
        g->out_w = 1024, g->out_h = 768;
    }
#endif
    g->x0 = (g->out_w - w * g->scale) / 2;
    g->y0 = (g->out_h - h * g->scale) / 2;
}

static void apply(geom_t g) {
    choose(&g);
#if !MAC_VIDEO_PIO
    bool mode_change = g.out_w != cur.out_w || g.out_h != cur.out_h;
    if (mode_change) {
        /* the IRQ stops the output, the mode changes, it starts again */
        cur.fb = NULL;
        psxv_set_mode(g.out_w, g.out_h);
        memset(linebuf, 0, sizeof linebuf);
        build_lut(g.depth);
        cur = g;
        return;
    }
#endif
    next = g;
    next_pending = true;
}

/* the menus' white and black of the palette now */
static void menu_colours(void) {
#if MAC_VIDEO_PIO
    int wi = 0, bi = 0, wl = -1, bl = 1 << 30;
    for (int i = 0; i < 256; i++) {
        int l = pal_rgb[i][0] + pal_rgb[i][1] + pal_rgb[i][2];
        if (l > wl) wl = l, wi = i;
        if (l < bl) bl = l, bi = i;
    }
    c_white = (px_t)wi, c_black = (px_t)bi;
#else
    c_white = 0x7FFF, c_black = 0x0000;
#endif
    for (int n = 0; n < 16; n++) {
        px_t p[4];
        for (int i = 0; i < 4; i++) p[i] = (n & (8 >> i)) ? c_black : c_white;
        memcpy(ovl_nib[n], p, sizeof p);
    }
}

#if MAC_VIDEO_PIO
/* the palette to the output (it takes it at a vertical blank) */
static void send_palette(void) {
    for (int i = 0; i < 256; i++) {
        uint16_t c = pal16[i];
        pal_rgb[i][0] = (uint8_t)((c & 31) << 3 | (c & 31) >> 2);
        pal_rgb[i][1] = (uint8_t)((c >> 5 & 31) << 3 | (c >> 5 & 31) >> 2);
        pal_rgb[i][2] = (uint8_t)((c >> 10 & 31) << 3 | (c >> 10 & 31) >> 2);
    }
    menu_colours();
    /* one not yet taken: a frame at most, unless the output has not started */
    absolute_time_t until = make_timeout_time_ms(100);
    while (hdmi_pio_palette_pending() && !time_reached(until)) tight_loop_contents();
    if (hdmi_pio_palette_pending()) {
        pal_unsent = true;
        return;
    }
    pal_unsent = false;
    frank_video_set_palette(&pal_rgb[0][0], 3);
}
#endif

void mh_display_set(const uint8_t *fb, int w, int h, int depth, int stride) {
    if (depth == 0) {
        pal16[0] = 0x7FFF;   /* the Mac's 0 is white */
        pal16[1] = 0x0000;
#if MAC_VIDEO_PIO
        send_palette();
#endif
    }
    apply((geom_t){fb, w, h, depth, stride, 1, 0, 0, 0, 0});
}

void mh_display_palette(int n, const uint16_t *r, const uint16_t *g, const uint16_t *b) {
    if (n > 256) n = 256;
    for (int i = 0; i < n; i++)
        pal16[i] = (uint16_t)((r[i] >> 11) | (g[i] >> 11) << 5 | (b[i] >> 11) << 10);
#if MAC_VIDEO_PIO
    send_palette();
#else
    lut_dirty = true;
#endif
}

void display_set_compact_mode(int mode) {
    compact_mode = mode;
    if (cur.fb) apply((geom_t){cur.fb, cur.w, cur.h, cur.depth, cur.stride, 1, 0, 0, 0, 0});
}

bool display_fits(int w, int h) {
#if MAC_VIDEO_PIO
    return w <= FRANK_VIDEO_HIRES_W && h <= FRANK_VIDEO_HIRES_H;
#else
    return w <= LINE_MAX && h <= 768;
#endif
}

const char *display_backend(void) { return MAC_VIDEO_PIO ? "PIO" : "HSTX"; }

void display_mode(int *w, int *h) {
    *w = cur.out_w ? cur.out_w : next.out_w;
    *h = cur.out_h ? cur.out_h : next.out_h;
}

void display_init(void) {
    frank_video_init();   /* its HDMI sound ring, DVI until the sound asks for HDMI */
    menu_colours();
#if MAC_VIDEO_PIO
    if (!frank_video_set_mode(FRANK_VIDEO_HIRES_W, FRANK_VIDEO_HIRES_H)) mh_log("display: no 640x480 (SRAM)");
    cur.out_w = FRANK_VIDEO_HIRES_W, cur.out_h = FRANK_VIDEO_HIRES_H;
    frank_video_set_row_callback(on_row);
    frank_video_set_vsync_callback(on_vsync);
#else
    psxv_set_mode(1024, 768);
    cur.out_w = 1024, cur.out_h = 768;
    psxv_set_line_callback(on_line);
    psxv_set_vsync_callback(on_vsync);
#endif
}

void display_start_core1(void) {
    frank_cyccnt_enable();   /* on core 1: the lines' timing */
    frank_video_start();
}

/* ---- the menus' picture ---- */

bool display_overlay(bool on) {
    if (on && !ovl_bits) {
        if (!ovl_back) ovl_back = frank_psram_malloc(OVL_BPR * OVL_MAX_H);
        uint8_t *b = frank_sram_malloc(OVL_BPR * OVL_MAX_H);
#if MAC_VIDEO_PIO
        /* (beside a 640x480 screen in colours no SRAM is left for it: a row of it from the PSRAM is 5 us of a line's 31) */
        if (!b) b = frank_psram_malloc(OVL_BPR * OVL_MAX_H);
#endif
        if (!b || !ovl_back) {
            free(b);
            return false;   /* no memory: no menus' picture (the menu still works) */
        }
        memset(b, 0, OVL_BPR * OVL_MAX_H);
        ovl_w = ovl_h = 0;   /* nothing until the first flush */
#if MAC_VIDEO_PIO
        if (pal_unsent) send_palette();
#endif
        ovl_bits = b;
        ovl_on = true;
    } else if (!on && ovl_bits) {
        ovl_on = false;
        ptr_x = -1;
        uint8_t *b = ovl_bits;
        ovl_bits = NULL;
        /* the IRQ may be drawing a line from it: a frame's time first */
        uint32_t f = frames;
        absolute_time_t until = make_timeout_time_ms(50);
        while (frames == f && !time_reached(until)) tight_loop_contents();
        free(b);
    }
    return ovl_bits != NULL;
}
bool display_overlay_on(void) { return ovl_on; }

mac_canvas_t *display_overlay_canvas(int w, int h) {
    if (!ovl_back) ovl_back = frank_psram_malloc(OVL_BPR * OVL_MAX_H);
    if (w > OVL_MAX_W) w = OVL_MAX_W;
    if (h > OVL_MAX_H) h = OVL_MAX_H;
    ovl_canvas = (mac_canvas_t){ovl_back, w & ~7, h, OVL_BPR};
    return &ovl_canvas;
}

/* ---- the pointer: the Mac's arrow (its point at 1,1), on what is shown ---- */

static const uint16_t arrow[16] = {0x0000, 0x4000, 0x6000, 0x7000, 0x7800, 0x7C00, 0x7E00, 0x7F00,
                                   0x7F80, 0x7C00, 0x6C00, 0x4600, 0x0600, 0x0300, 0x0300, 0x0000};
static const uint16_t arrow_mask[16] = {0xC000, 0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00, 0xFF00, 0xFF80,
                                        0xFFC0, 0xFFE0, 0xFE00, 0xEF00, 0xCF00, 0x8780, 0x0780, 0x0380};

/* the picture under the pointer's square back from the canvas */
static void ptr_erase(void) {
    if (ptr_x < 0 || !ovl_bits) return;
    int b0 = ptr_x >> 3, b1 = (ptr_x + 16) >> 3;
    if (b1 >= ovl_canvas.w / 8) b1 = ovl_canvas.w / 8 - 1;
    for (int j = ptr_y < 0 ? -ptr_y : 0; j < 16 && ptr_y + j < ovl_canvas.h; j++)
        for (int b = b0; b <= b1; b++) ovl_bits[(ptr_y + j) * OVL_BPR + b] = ovl_back[(ptr_y + j) * OVL_BPR + b];
    ptr_x = -1;
}

static void ptr_draw(int x, int y) {
    if (!ovl_bits) return;
    x -= 1, y -= 1;   /* its point */
    if (x < 0) x = 0;
    for (int j = 0; j < 16; j++) {
        int Y = y + j;
        if (Y < 0 || Y >= ovl_canvas.h) continue;
        for (int i = 0; i < 16; i++) {
            int X = x + i;
            if (X >= ovl_canvas.w || !(arrow_mask[j] & (0x8000 >> i))) continue;
            uint8_t *p = &ovl_bits[Y * OVL_BPR + (X >> 3)], m = (uint8_t)(0x80 >> (X & 7));
            if (arrow[j] & (0x8000 >> i)) *p |= m;
            else *p &= (uint8_t)~m;
        }
    }
    ptr_x = x, ptr_y = y;
}

static int ptr_want_x = -1, ptr_want_y;

void display_overlay_pointer(int x, int y) {
    ptr_want_x = x, ptr_want_y = y;
    if (!ovl_bits || !ovl_w) return;
    ptr_erase();
    if (x >= 0) ptr_draw(x, y);
}

/* the canvas on screen: right after a vertical blank, so no frame shows it
 * half copied; the pointer over it */
void display_overlay_flush(void) {
    if (!ovl_bits || !ovl_back) return;
    uint32_t f = frames;
    absolute_time_t until = make_timeout_time_ms(50);
    while (frames == f && !time_reached(until)) tight_loop_contents();
    memcpy(ovl_bits, ovl_back, (size_t)(OVL_BPR * ovl_canvas.h));
    ptr_x = -1;
    if (ptr_want_x >= 0) ptr_draw(ptr_want_x, ptr_want_y);
    ovl_h = ovl_canvas.h;
    ovl_w = ovl_canvas.w;
}

void display_info(const uint8_t **fb, int *w, int *h, int *depth, int *stride) {
    *fb = cur.fb, *w = cur.w, *h = cur.h, *depth = cur.depth, *stride = cur.stride;
}

const uint16_t *display_palette(void) { return pal16; }
uint32_t display_frames(void) { return frames; }

/* ---- the console's "shot": the frame as it is shown, the menus on it ---- */

/* "SHOT w h", "PAL " and 256 RRGGBB, then a line of hex colour numbers a
 * row (tools/shot.py makes a PNG of it) */
void display_shot(void) {
    const geom_t g = cur;
    if (!g.fb) {
        printf("ERR shot: nothing shown\n");
        return;
    }
    static const char hex[] = "0123456789abcdef";
    /* the menus' white and black: the palette's lightest and darkest */
    int wi = 0, bi = 0, wl = -1, bl = 1 << 30;
    printf("SHOT %d %d\nPAL ", g.w, g.h);
    for (int i = 0; i < 256; i++) {
        uint16_t c = pal16[i];
        int r = (c & 31) << 3, gg = (c >> 5 & 31) << 3, b = (c >> 10 & 31) << 3;
        printf("%02x%02x%02x", r, gg, b);
        if (r + gg + b > wl) wl = r + gg + b, wi = i;
        if (r + gg + b < bl) bl = r + gg + b, bi = i;
    }
    printf("\n");
    int ow = ovl_on ? ovl_w : 0, oh = ovl_h;
    int ox = ovl_x(g.w, ow), oy = ovl_y(g.h, oh);
    static char line[2 * 1024 + 2];
    for (int y = 0; y < g.h; y++) {
        const uint8_t *row = g.fb + y * g.stride;
        for (int x = 0; x < g.w; x++) {
            int bits = 1 << g.depth, per = 8 / bits;
            int v = (row[x / per] >> (8 - bits - (x % per) * bits)) & ((1 << bits) - 1);
            int ry = y - oy, rx = x - ox;
            if (ow && ovl_bits && ry >= 0 && rx >= 0) {
                if (ry < oh && rx < ow) v = (ovl_bits[ry * OVL_BPR + rx / 8] & (0x80 >> (rx & 7))) ? bi : wi;
                else if ((ry < oh + OVL_SHADOW && rx < ow + OVL_SHADOW) &&
                         ((ry >= oh && rx >= OVL_SHADOW) || (rx >= ow && ry >= OVL_SHADOW)))
                    v = bi;   /* its shadow */
            }
            line[2 * x] = hex[v >> 4], line[2 * x + 1] = hex[v & 15];
        }
        line[2 * g.w] = 0;
        printf("%s\n", line);
        frank_watchdog_feed();
    }
    printf("OK shot\n");
}
