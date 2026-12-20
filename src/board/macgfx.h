/*
 * frank-mac — drawing the menus as the Mac draws: one bit a pixel (1 black,
 * the leftmost pixel the byte's top bit, as the Mac's own screen), 8x8
 * patterns, the system font, windows, buttons and lists.
 *
 * Pure C: the board's menus (ui.c) and the desktop's previews
 * (tools/ui_render.c) draw with it alike.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t *bits;
    int w, h, stride;
} mac_canvas_t;

typedef struct {
    const uint16_t (*rows)[16];   /* 16 rows a glyph, bit 15 the leftmost pixel */
    const uint8_t *widths;        /* 0: no glyph */
    int height;                   /* a line: 16 */
    int baseline;                 /* rows above the baseline */
} mac_font_t;

typedef struct {
    const uint8_t *bits;
    int w, h, stride;
} mac_bitmap_t;

/* macart.c (tools/gen_macart.py) */
extern const mac_font_t mac_font;
extern const mac_bitmap_t mac_happy_mac, mac_icon_folder, mac_icon_disk, mac_icon_caution, mac_wordmark;

/* the font's own characters */
#define MG_CH_RIGHT "\x10"   /* a right-pointing triangle */
#define MG_CH_CMD "\x11"     /* the Command key */
#define MG_CH_CHECK "\x12"   /* a check mark */
#define MG_CH_DIAMOND "\x13"
#define MG_CH_APPLE "\x14"
#define MG_CH_COPYRIGHT "\x15"
#define MG_CH_DOT "\x16"   /* a middle dot */
#define MG_CH_UP "\x1e"
#define MG_CH_DOWN "\x1f"    /* a pop-up menu's arrow */

/* the patterns, fixed to the canvas (as the Mac's are to the screen) */
enum { MG_WHITE, MG_BLACK, MG_GREY, MG_LIGHT, MG_DARK, MG_DESK };

void mg_target(mac_canvas_t *c);   /* clipped to all of it */
mac_canvas_t *mg_canvas(void);
/* what is drawn after this stays inside the rectangle */
void mg_clip(int x, int y, int w, int h);
void mg_noclip(void);

void mg_fill(int x, int y, int w, int h, int pat);
void mg_invert(int x, int y, int w, int h);
void mg_hline(int x, int y, int w, bool black);
void mg_vline(int x, int y, int h, bool black);
/* a rectangle's outline, `t` pixels thick */
void mg_frame(int x, int y, int w, int h, int t);
/* a rounded rectangle: filled with pat (-1: left as it is), outlined `t`
 * pixels thick (0: none); corner radius r */
void mg_round_rect(int x, int y, int w, int h, int r, int pat, int t);
/* black where the bitmap is (and white where it is not, with opaque) */
void mg_bitmap(int x, int y, const mac_bitmap_t *b, bool opaque);
/* the bitmap n times as big */
void mg_bitmap_scaled(int x, int y, const mac_bitmap_t *b, int n);

/* ---- text: y is the line's top (a line is mac_font.height rows) ---- */
enum {
    MG_TEXT_WHITE = 1,   /* white ink (on black) */
    MG_TEXT_DIM = 2,     /* every other pixel: what cannot be chosen */
    MG_TEXT_BOLD = 4,    /* each stroke a pixel wider */
};
int mg_text_width(const char *s);
/* returns the x after it */
int mg_text(int x, int y, const char *s, int style);
/* cut with "..." to fit max_w */
int mg_text_fit(int x, int y, int max_w, const char *s, int style);
void mg_text_center(int cx, int y, const char *s, int style);
void mg_text_right(int x_right, int y, const char *s, int style);
/* word-wrapped into max_w, lines lh apart, at most max_lines; returns the
 * lines it took (draw false: only counts them) */
int mg_text_wrap(int x, int y, int max_w, int lh, int max_lines, const char *s, int style, bool draw);

/* ---- the Mac's controls ---- */

/* A document window filling the canvas: its frame, a title bar with stripes,
 * a close box and the title; the content starts at MG_TITLE_H */
#define MG_TITLE_H 20
void mg_window(const char *title);
/* A modal dialog's frame (the double border of the Mac's alerts) */
void mg_dialog(void);
/* A push button with its label centred; def: the default one (its thick
 * rounded ring); pressed: drawn inverted; dim: cannot be chosen */
void mg_button(int x, int y, int w, int h, const char *label, bool def, bool pressed, bool dim);
/* A pop-up menu's box showing value, its arrow at the right */
void mg_popup(int x, int y, int w, const char *value, bool focus);
/* A slider: n steps, at v */
void mg_slider(int x, int y, int w, int n, int v, bool focus);
/* A check box */
void mg_checkbox(int x, int y, bool on);
/* A list box's frame, a scroll bar at its right when the rows run over
 * (first..first+shown of total); returns the width left for the rows */
int mg_list_frame(int x, int y, int w, int h, int first, int shown, int total);
/* the scroll bar's thumb's top in a list box at y, h tall */
int mg_scroll_thumb(int y, int h, int first, int shown, int total);
/* A group's frame with its title in a gap of the top line */
void mg_group(int x, int y, int w, int h, const char *title);
/* A focus ring: two pixels round the rectangle, a pixel apart */
void mg_focus(int x, int y, int w, int h);
