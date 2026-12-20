/*
 * frank-mac — drawing the menus as the Mac draws (see macgfx.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include "macgfx.h"

#include <math.h>
#include <string.h>

static mac_canvas_t *cv;
static int clip_x0, clip_y0, clip_x1, clip_y1;

static const uint8_t patterns[][8] = {
    [MG_WHITE] = {0, 0, 0, 0, 0, 0, 0, 0},
    [MG_BLACK] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF},
    [MG_GREY] = {0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55},
    [MG_LIGHT] = {0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x88, 0x22},
    [MG_DARK] = {0x77, 0xDD, 0x77, 0xDD, 0x77, 0xDD, 0x77, 0xDD},
    [MG_DESK] = {0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55},
};

void mg_target(mac_canvas_t *c) {
    cv = c;
    mg_noclip();
}
mac_canvas_t *mg_canvas(void) { return cv; }

void mg_clip(int x, int y, int w, int h) {
    clip_x0 = x < 0 ? 0 : x;
    clip_y0 = y < 0 ? 0 : y;
    clip_x1 = x + w > cv->w ? cv->w : x + w;
    clip_y1 = y + h > cv->h ? cv->h : y + h;
}
void mg_noclip(void) { mg_clip(0, 0, cv->w, cv->h); }

static inline void px(int x, int y, bool black) {
    if (x < clip_x0 || x >= clip_x1 || y < clip_y0 || y >= clip_y1) return;
    uint8_t *b = cv->bits + y * cv->stride + (x >> 3), m = (uint8_t)(0x80 >> (x & 7));
    if (black) *b |= m;
    else *b &= (uint8_t)~m;
}

/* a row's span [x0, x1) in a pattern, a byte at a time where it can */
static void span(int x0, int x1, int y, int pat) {
    if (y < clip_y0 || y >= clip_y1) return;
    if (x0 < clip_x0) x0 = clip_x0;
    if (x1 > clip_x1) x1 = clip_x1;
    if (x0 >= x1) return;
    uint8_t p = patterns[pat][y & 7];
    uint8_t *row = cv->bits + y * cv->stride;
    int x = x0;
    for (; x < x1 && (x & 7); x++) px(x, y, p & (0x80 >> (x & 7)));
    for (; x + 8 <= x1; x += 8) row[x >> 3] = p;
    for (; x < x1; x++) px(x, y, p & (0x80 >> (x & 7)));
}

void mg_fill(int x, int y, int w, int h, int pat) {
    for (int j = 0; j < h; j++) span(x, x + w, y + j, pat);
}

void mg_invert(int x, int y, int w, int h) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) {
            if (i < clip_x0 || i >= clip_x1 || j < clip_y0 || j >= clip_y1) continue;
            cv->bits[j * cv->stride + (i >> 3)] ^= (uint8_t)(0x80 >> (i & 7));
        }
}

void mg_hline(int x, int y, int w, bool black) { span(x, x + w, y, black ? MG_BLACK : MG_WHITE); }
void mg_vline(int x, int y, int h, bool black) {
    for (int j = 0; j < h; j++) px(x, y + j, black);
}

void mg_frame(int x, int y, int w, int h, int t) {
    mg_fill(x, y, w, t, MG_BLACK);
    mg_fill(x, y + h - t, w, t, MG_BLACK);
    mg_fill(x, y + t, t, h - 2 * t, MG_BLACK);
    mg_fill(x + w - t, y + t, t, h - 2 * t, MG_BLACK);
}

/* how far a rounded corner's row dy (0 the top) starts in */
static int inset(int r, int dy) {
    if (r <= 0 || dy >= r) return 0;
    float yy = (float)r - (float)dy - 0.5f;
    float xx = sqrtf((float)(r * r) - yy * yy);
    return (int)((float)r - xx + 0.5f);
}

static int row_inset(int r, int h, int j) {
    int dy = j < h - 1 - j ? j : h - 1 - j;
    if (r > h / 2) r = h / 2;
    return inset(r, dy);
}

void mg_round_rect(int x, int y, int w, int h, int r, int pat, int t) {
    for (int j = 0; j < h; j++) {
        int in = row_inset(r, h, j);
        int ox0 = x + in, ox1 = x + w - in;
        if (t <= 0) {
            if (pat >= 0) span(ox0, ox1, y + j, pat);
            continue;
        }
        int jj = j - t, ih = h - 2 * t;
        if (jj < 0 || jj >= ih) {
            span(ox0, ox1, y + j, MG_BLACK);
            continue;
        }
        int ri = r - t > 0 ? r - t : 0;
        int iin = row_inset(ri, ih, jj);
        int ix0 = x + t + iin, ix1 = x + w - t - iin;
        /* the ring: also where the outer corner's row is longer than the inner's */
        span(ox0, ix0 > ox0 + t ? ix0 : ox0 + t, y + j, MG_BLACK);
        span(ix1 < ox1 - t ? ix1 : ox1 - t, ox1, y + j, MG_BLACK);
        if (pat >= 0) span(ix0 > ox0 + t ? ix0 : ox0 + t, ix1 < ox1 - t ? ix1 : ox1 - t, y + j, pat);
    }
}

void mg_bitmap(int x, int y, const mac_bitmap_t *b, bool opaque) {
    for (int j = 0; j < b->h; j++)
        for (int i = 0; i < b->w; i++) {
            bool on = b->bits[j * b->stride + (i >> 3)] & (0x80 >> (i & 7));
            if (on || opaque) px(x + i, y + j, on);
        }
}

void mg_bitmap_scaled(int x, int y, const mac_bitmap_t *b, int n) {
    for (int j = 0; j < b->h; j++)
        for (int i = 0; i < b->w; i++)
            if (b->bits[j * b->stride + (i >> 3)] & (0x80 >> (i & 7))) mg_fill(x + i * n, y + j * n, n, n, MG_BLACK);
}

/* ---- text ---- */

static int glyph(unsigned c) {
    if (c >= 128 || !mac_font.widths[c]) c = '?';
    return (int)c;
}

static int advance(unsigned c, int style) { return mac_font.widths[glyph(c)] + 1 + ((style & MG_TEXT_BOLD) ? 1 : 0); }

int mg_text_width(const char *s) {
    int w = 0;
    for (; *s; s++) w += advance((uint8_t)*s, 0);
    return w ? w - 1 : 0;   /* no gap after the last */
}

static int text_width_style(const char *s, int n, int style) {
    int w = 0;
    for (int i = 0; i < n && s[i]; i++) w += advance((uint8_t)s[i], style);
    return w ? w - 1 : 0;
}

int mg_text(int x, int y, const char *s, int style) {
    bool ink = !(style & MG_TEXT_WHITE);
    for (; *s; s++) {
        int c = glyph((uint8_t)*s), w = mac_font.widths[c];
        const uint16_t *rows = mac_font.rows[c];
        for (int gy = 0; gy < 16; gy++) {
            uint16_t r = rows[gy];
            if (!r) continue;
            if (style & MG_TEXT_BOLD) r |= r >> 1;
            for (int gx = 0; gx < w + 1; gx++)
                if (r & (0x8000 >> gx)) {
                    int X = x + gx, Y = y + gy;
                    if ((style & MG_TEXT_DIM) && ((X + Y) & 1)) continue;
                    px(X, Y, ink);
                }
        }
        x += advance((uint8_t)*s, style);
    }
    return x;
}

int mg_text_fit(int x, int y, int max_w, const char *s, int style) {
    int n = (int)strlen(s);
    if (text_width_style(s, n, style) <= max_w) return mg_text(x, y, s, style);
    int dots = text_width_style("...", 3, style) + 1;
    while (n > 0 && text_width_style(s, n, style) + dots > max_w) n--;
    char buf[160];
    if (n > (int)sizeof buf - 4) n = (int)sizeof buf - 4;
    memcpy(buf, s, (size_t)n);
    memcpy(buf + n, "...", 4);
    return mg_text(x, y, buf, style);
}

void mg_text_center(int cx, int y, const char *s, int style) {
    mg_text(cx - text_width_style(s, (int)strlen(s), style) / 2, y, s, style);
}

void mg_text_right(int x_right, int y, const char *s, int style) {
    mg_text(x_right - text_width_style(s, (int)strlen(s), style), y, s, style);
}

int mg_text_wrap(int x, int y, int max_w, int lh, int max_lines, const char *s, int style, bool draw) {
    int lines = 0;
    while (*s && lines < max_lines) {
        /* the longest run of whole words that fits */
        int n = 0, fit = 0;
        for (;;) {
            while (s[n] && s[n] != ' ' && s[n] != '\n') n++;
            if (text_width_style(s, n, style) > max_w && fit) break;
            fit = n;
            if (!s[n] || s[n] == '\n') break;
            n++;
        }
        if (!fit) fit = n;   /* one word longer than the line */
        if (draw) {
            char buf[160];
            int k = fit < (int)sizeof buf - 4 ? fit : (int)sizeof buf - 4;   /* (room for "...") */
            memcpy(buf, s, (size_t)k);
            buf[k] = 0;
            const char *rest = s + fit;
            while (*rest == ' ' || *rest == '\n') rest++;
            if (lines == max_lines - 1 && *rest) {   /* more than fits: the last line ends in "..." */
                int dots = text_width_style("...", 3, style) + 1;
                while (k > 0 && text_width_style(buf, k, style) + dots > max_w) k--;
                memcpy(buf + k, "...", 4);
            }
            mg_text(x, y, buf, style);
        }
        s += fit;
        if (*s == '\n') s++;
        while (*s == ' ') s++;
        y += lh;
        lines++;
    }
    return lines;
}

/* ---- the controls ---- */

void mg_window(const char *title) {
    int w = cv->w, h = cv->h;
    mg_fill(0, 0, w, h, MG_WHITE);
    mg_frame(0, 0, w, h, 1);
    mg_hline(0, MG_TITLE_H - 1, w, true);
    for (int y = 4; y <= 14; y += 2) mg_hline(2, y, w - 4, true);
    /* the close box, a pixel of white round it */
    mg_fill(7, 3, 13, 13, MG_WHITE);
    mg_frame(8, 4, 11, 11, 1);
    if (title && *title) {
        int tw = mg_text_width(title);
        int x = (w - tw) / 2;
        mg_fill(x - 7, 2, tw + 14, 16, MG_WHITE);
        mg_text(x, 2, title, 0);
    }
}

void mg_dialog(void) {
    int w = cv->w, h = cv->h;
    mg_fill(0, 0, w, h, MG_WHITE);
    mg_frame(0, 0, w, h, 1);
    mg_frame(3, 3, w - 6, h - 6, 2);
}

void mg_button(int x, int y, int w, int h, const char *label, bool def, bool pressed, bool dim) {
    int r = h / 2 - 2 < 4 ? 4 : h / 2 - 2;
    if (def) mg_round_rect(x - 4, y - 4, w + 8, h + 8, r + 4, -1, 3);
    mg_round_rect(x, y, w, h, r, pressed ? MG_BLACK : MG_WHITE, 1);
    int ty = y + (h - 9) / 2 - 2;   /* the capitals in the middle */
    int style = (pressed ? MG_TEXT_WHITE : 0) | (dim ? MG_TEXT_DIM : 0);
    mg_text_center(x + w / 2, ty, label, style);
}

#define POPUP_H 19

void mg_popup(int x, int y, int w, const char *value, bool focus) {
    mg_fill(x, y, w, POPUP_H, MG_WHITE);
    mg_frame(x, y, w, POPUP_H, 1);
    mg_hline(x + 2, y + POPUP_H, w - 1, true);   /* its shadow */
    mg_vline(x + w, y + 2, POPUP_H - 1, true);
    mg_text_fit(x + 9, y + 1, w - 34, value, 0);
    mg_text(x + w - 21, y + 1, MG_CH_DOWN, 0);
    if (focus) mg_focus(x, y, w + 1, POPUP_H + 1);
}

void mg_slider(int x, int y, int w, int n, int v, bool focus) {
    const int tw = 9;   /* the thumb */
    mg_round_rect(x, y + 6, w, 6, 3, MG_GREY, 1);
    if (n < 1) n = 1;
    for (int i = 0; i <= n; i++) {
        int tx = x + tw / 2 + (w - tw) * i / n;
        mg_vline(tx, y + 15, i == 0 || i == n ? 4 : 2, true);
    }
    int px0 = x + (w - tw) * v / n;
    mg_round_rect(px0, y + 1, tw, 16, 2, MG_WHITE, 1);
    mg_hline(px0 + 2, y + 7, tw - 4, true);
    mg_hline(px0 + 2, y + 9, tw - 4, true);
    mg_hline(px0 + 2, y + 11, tw - 4, true);
    if (focus) mg_focus(x - 2, y - 1, w + 4, 22);
}

void mg_checkbox(int x, int y, bool on) {
    mg_fill(x, y, 12, 12, MG_WHITE);
    mg_frame(x, y, 12, 12, 1);
    if (on)
        for (int i = 1; i < 11; i++) {
            px(x + i, y + i, true);
            px(x + 11 - i, y + i, true);
        }
}

int mg_scroll_thumb(int y, int h, int first, int shown, int total) {
    const int sb = 16;
    int range = total - shown;
    if (range <= 0) return y + sb;
    return y + sb + (h - 3 * sb) * (first > range ? range : first) / range;
}

int mg_list_frame(int x, int y, int w, int h, int first, int shown, int total) {
    mg_fill(x, y, w, h, MG_WHITE);
    mg_frame(x, y, w, h, 1);
    if (total <= shown) return w - 2;
    const int sb = 16, sx = x + w - sb;
    mg_vline(sx, y, h, true);
    /* the arrows' boxes and the grey track between them */
    mg_hline(sx, y + sb - 1, sb, true);
    mg_hline(sx, y + h - sb, sb, true);
    mg_text(sx + 4, y - 2, MG_CH_UP, 0);
    mg_text(sx + 4, y + h - sb - 3, MG_CH_DOWN, 0);
    int ty = y + sb, th = h - 2 * sb;
    mg_fill(sx + 1, ty, sb - 2, th, MG_GREY);
    int pos = mg_scroll_thumb(y, h, first, shown, total);
    mg_fill(sx + 1, pos, sb - 2, sb, MG_WHITE);
    mg_hline(sx, pos, sb, true);
    mg_hline(sx, pos + sb - 1, sb, true);
    return w - sb - 1;
}

void mg_group(int x, int y, int w, int h, const char *title) {
    mg_frame(x, y, w, h, 1);
    if (title && *title) {
        int tw = mg_text_width(title);
        mg_fill(x + 8, y, tw + 6, 1, MG_WHITE);
        mg_text(x + 11, y - 6, title, 0);
    }
}

void mg_focus(int x, int y, int w, int h) { mg_frame(x - 3, y - 3, w + 6, h + 6, 2); }
