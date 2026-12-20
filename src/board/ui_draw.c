/*
 * frank-mac — the menus' screens (see ui_draw.h), as the Mac's own windows:
 * a striped title bar, list boxes, pop-up menus, the default button's ring.
 *
 *   settings  480x316  the categories (10..129), their items in a group box
 *                      (140..469), the chosen item's help and the keys under
 *   lists     480x316  the list (12..341), the buttons at the right
 *   alert     360x..   the caution icon, the text, OK
 *   welcome   512x342  the Mac's grey desk, a window: the happy Mac,
 *                      FRANK Mac, "Starting up...", the progress bar, the
 *                      version, the copyright and the source's address
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include "ui_draw.h"

#include <string.h>

#define LH 16   /* a line of text */

/* ---- what the pointer is on: each screen's controls as it draws them ---- */

#define MAX_HITS 48
typedef struct {
    int16_t x, y, w, h;
    int id;
} hit_t;
static hit_t hits[MAX_HITS];
static int n_hits;

static void hit_reset(void) { n_hits = 0; }
static void hit_add(int x, int y, int w, int h, int id) {
    if (n_hits < MAX_HITS) hits[n_hits++] = (hit_t){(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, id};
}

int uid_hit(int x, int y) {
    for (int i = n_hits - 1; i >= 0; i--)   /* the last drawn is on top */
        if (x >= hits[i].x && x < hits[i].x + hits[i].w && y >= hits[i].y && y < hits[i].y + hits[i].h)
            return hits[i].id;
    return UID_HIT_NONE;
}

#define CLOSE_HIT 5, 2, 17, 17   /* the close box, a little more */

/* ---- the settings ---- */

#define CAT_X 10
#define CAT_Y 30
#define CAT_W 120
#define CAT_ROW 22
#define GRP_X 142
#define GRP_Y 34
#define GRP_W (UID_WIN_W - GRP_X - 10)
#define GRP_H 218
#define LABEL_R (GRP_X + 112)   /* the labels end here */
#define CTRL_X (LABEL_R + 10)
#define CTRL_W (GRP_X + GRP_W - 14 - CTRL_X)
#define ITEM_Y (GRP_Y + 16)
#define ITEM_ROW 27
#define HELP_Y 258

int uid_slider_value(int x, int n) {
    const int tw = 9;   /* mg_slider's thumb */
    int v = ((x - CTRL_X - tw / 2) * n + (CTRL_W - tw) / 2) / (CTRL_W - tw);
    return v < 0 ? 0 : v > n ? n : v;
}

void uid_settings(const uid_settings_t *v) {
    mac_canvas_t *c = mg_canvas();
    mg_window(v->title);
    hit_reset();
    hit_add(CLOSE_HIT, UID_HIT_CLOSE);

    /* the categories: a list box; the one chosen inverted while the keys
     * move there, outlined while they move among its items */
    mg_list_frame(CAT_X, CAT_Y, CAT_W, GRP_H + GRP_Y - CAT_Y, 0, v->n_cats, v->n_cats);
    for (int i = 0; i < v->n_cats; i++) {
        int y = CAT_Y + 2 + i * CAT_ROW;
        bool sel = i == v->cat;
        if (sel && !v->in_items) mg_fill(CAT_X + 2, y, CAT_W - 4, CAT_ROW, MG_BLACK);
        mg_text(CAT_X + 10, y + 3, v->cats[i], sel && !v->in_items ? MG_TEXT_WHITE : 0);
        if (sel && v->in_items) mg_frame(CAT_X + 2, y, CAT_W - 4, CAT_ROW, 1);
        hit_add(CAT_X + 2, y, CAT_W - 4, CAT_ROW, UID_HIT_CAT(i));
    }

    mg_group(GRP_X, GRP_Y, GRP_W, GRP_H, v->cats[v->cat]);
    for (int i = 0; i < v->n_items; i++) {
        const uid_item_t *it = &v->items[i];
        int y = ITEM_Y + i * ITEM_ROW;
        bool focus = v->in_items && i == v->item;
        int ls = it->dim ? MG_TEXT_DIM : 0;
        if (it->label && *it->label) mg_text_right(LABEL_R, y + 1, it->label, ls);
        if (it->kind != UID_INFO) hit_add(CTRL_X - 2, y - 2, CTRL_W + 4, 24, UID_HIT_ITEM(i));
        switch (it->kind) {
        case UID_CHOICE:
            mg_popup(CTRL_X, y, CTRL_W, it->value, focus);
            break;
        case UID_RANGE:
            mg_slider(CTRL_X, y, CTRL_W, it->n, it->v, focus);
            break;
        case UID_ACTION:
            mg_button(CTRL_X, y, CTRL_W, 20, it->value, false, it->pressed, it->dim);
            if (focus) mg_focus(CTRL_X, y, CTRL_W, 20);
            break;
        default:
            if (it->wide) mg_text_center(GRP_X + GRP_W / 2, y + 1, it->value ? it->value : "", ls);
            else mg_text_fit(CTRL_X, y + 1, CTRL_W, it->value ? it->value : "", ls);
            break;
        }
    }

    /* the chosen item's help, the keys and Done */
    mg_hline(10, HELP_Y, UID_WIN_W - 20, true);
    if (v->help) mg_text_wrap(14, HELP_Y + 3, UID_WIN_W - 28 - 84, 15, 2, v->help, 0, true);   /* clear of Done */
    int by = c->h - 28;
    mg_button(c->w - 86, by, 70, 20, "Done", true, false, false);
    hit_add(c->w - 90, by - 4, 78, 28, UID_HIT_DONE);
    if (v->keys) mg_text_fit(14, by + 2, c->w - 120, v->keys, 0);
}

/* ---- a list with buttons ---- */

#define LIST_X 12
#define LIST_Y 52
#define LIST_W 330
#define LIST_ROW 16
#define BTN_X (LIST_X + LIST_W + 18)
#define BTN_W (UID_WIN_W - BTN_X - 16)

static void small_icon(int x, int y, int icon) {
    if (icon == UID_ICON_FOLDER) mg_bitmap(x, y, &mac_icon_folder, false);
    else if (icon == UID_ICON_DISK) mg_bitmap(x, y, &mac_icon_disk, false);
}

void uid_list(const uid_list_t *v) {
    mac_canvas_t *c = mg_canvas();
    mg_window(v->title);
    hit_reset();
    hit_add(CLOSE_HIT, UID_HIT_CLOSE);

    /* the folder as the Mac's file dialog shows it: a pop-up with its icon */
    if (v->place) {
        mg_popup(LIST_X, 27, 220, "", false);
        mg_bitmap(LIST_X + 6, 30, &mac_icon_folder, false);
        mg_text_fit(LIST_X + 26, 28, 220 - 52, v->place, 0);
        if (v->note) mg_text_right(LIST_X + LIST_W, 28, v->note, 0);
    } else if (v->note) {
        mg_text_fit(LIST_X, 28, UID_WIN_W - 2 * LIST_X, v->note, 0);
    }

    int lh = UID_LIST_ROWS * LIST_ROW + 4;
    int rw = mg_list_frame(LIST_X, LIST_Y, LIST_W, lh, v->top, UID_LIST_ROWS, v->n_rows);
    if (v->n_rows > UID_LIST_ROWS) {   /* the scroll bar's parts */
        int sx = LIST_X + LIST_W - 16, thumb = mg_scroll_thumb(LIST_Y, lh, v->top, UID_LIST_ROWS, v->n_rows);
        hit_add(sx, LIST_Y, 16, 16, UID_HIT_SCROLL_UP);
        hit_add(sx, LIST_Y + lh - 16, 16, 16, UID_HIT_SCROLL_DOWN);
        hit_add(sx, LIST_Y + 16, 16, thumb - LIST_Y - 16, UID_HIT_PAGE_UP);
        hit_add(sx, thumb + 16, 16, LIST_Y + lh - 16 - thumb - 16, UID_HIT_PAGE_DOWN);
    }
    mg_clip(LIST_X + 1, LIST_Y + 1, rw, lh - 2);
    for (int i = 0; i < UID_LIST_ROWS && v->top + i < v->n_rows; i++) {
        const uid_row_t *r = &v->rows[i];
        int y = LIST_Y + 2 + i * LIST_ROW, x = LIST_X + 4;
        int st = r->dim ? MG_TEXT_DIM : 0;
        if (r->check) mg_text(x, y, MG_CH_CHECK, 0);
        if (r->bullet) mg_text(x + 10, y, MG_CH_DIAMOND, 0);
        x += 20;
        if (r->icon) {
            small_icon(x, y + 2, r->icon);
            x += 22;
        }
        int right_w = r->right && *r->right ? mg_text_width(r->right) + 12 : 0;
        mg_text_fit(x, y, LIST_X + rw - 6 - right_w - x, r->text, st);
        if (right_w) mg_text_right(LIST_X + rw - 6, y, r->right, st);
        if (v->top + i == v->sel) mg_invert(LIST_X + 1, y - 1, rw, LIST_ROW);
        hit_add(LIST_X + 1, y - 1, rw, LIST_ROW, UID_HIT_ROW(v->top + i));
    }
    if (!v->n_rows && v->empty) mg_text_center(LIST_X + rw / 2, LIST_Y + lh / 2 - 8, v->empty, MG_TEXT_DIM);
    mg_noclip();

    /* the buttons, each with its key under it */
    int y = LIST_Y + 6;
    for (int i = 0; i < v->n_buttons; i++) {
        const uid_button_t *b = &v->buttons[i];
        mg_button(BTN_X, y, BTN_W, 20, b->label, b->def, false, b->dim);
        if (!b->dim) hit_add(BTN_X - 4, y - 4, BTN_W + 8, 28, UID_HIT_BUTTON(i));
        if (b->key) mg_text_center(BTN_X + BTN_W / 2, y + 23, b->key, 0);
        y += 48;
    }

    if (v->status) mg_text_fit(LIST_X, LIST_Y + lh + 6, c->w - 2 * LIST_X, v->status, 0);
}

/* ---- an alert ---- */

#define ALERT_W 360
#define ALERT_TX 66

void uid_alert_size(const char *text, int *w, int *h) {
    int lines = mg_text_wrap(0, 0, ALERT_W - ALERT_TX - 20, LH, 8, text, 0, false);
    int th = 38 + lines * LH;
    *w = ALERT_W;
    *h = (th < 60 ? 60 : th) + 50;
}

void uid_alert(const char *title, const char *text, const char *button) {
    mac_canvas_t *c = mg_canvas();
    mg_dialog();
    mg_bitmap(20, 18, &mac_icon_caution, false);
    mg_text(ALERT_TX, 16, title, MG_TEXT_BOLD);
    mg_text_wrap(ALERT_TX, 38, c->w - ALERT_TX - 20, LH, 8, text, 0, true);
    mg_button(c->w - 96, c->h - 38, 72, 20, button, true, false, false);
    hit_reset();
    hit_add(c->w - 100, c->h - 42, 80, 28, UID_HIT_OK);
}

/* ---- a pop-up menu ---- */

#define MENU_ROW 16

void uid_popup_menu(int item, const char *const *opts, int n, int cur, int sel) {
    mac_canvas_t *c = mg_canvas();
    int w = CTRL_W;
    for (int i = 0; i < n; i++) {
        int tw = mg_text_width(opts[i]) + 34;
        if (tw > w) w = tw;
    }
    int h = n * MENU_ROW + 2;
    /* the current option over the box, as the Mac opens them; inside the window */
    int x = CTRL_X, y = ITEM_Y + item * ITEM_ROW + 1 - cur * MENU_ROW - 1;
    if (x + w + 1 > c->w - 2) x = c->w - 3 - w;
    if (y + h + 1 > c->h - 2) y = c->h - 3 - h;
    if (y < 2) y = 2;
    mg_fill(x + 1, y + 1, w + 1, h + 1, MG_BLACK);   /* its shadow */
    mg_fill(x, y, w, h, MG_WHITE);
    mg_frame(x, y, w, h, 1);
    for (int i = 0; i < n; i++) {
        int ry = y + 1 + i * MENU_ROW;
        if (i == cur) mg_text(x + 6, ry, MG_CH_CHECK, 0);
        mg_text(x + 20, ry, opts[i], 0);
        if (i == sel) mg_invert(x + 1, ry, w - 2, MENU_ROW);
        hit_add(x + 1, ry, w - 2, MENU_ROW, UID_HIT_MENU(i));
    }
}

/* ---- the welcome screen ---- */

#define WIN_W 368
#define FOOT_LH 15

static int bar_y;   /* the progress bar's top */

void uid_welcome(int progress, const char *status, const char *const *foot, int n_foot) {
    mac_canvas_t *c = mg_canvas();
    const mac_bitmap_t *hm = &mac_happy_mac, *wm = &mac_wordmark;
    int cx = c->w / 2;
    /* the heights first: the window is as tall as what it holds, in the middle */
    int sq = hm->h * 2 + 16;               /* the happy Mac's square */
    int box_h = 12 + sq + 12 + wm->h + 14;  /* the picture's box */
    int win_h = 16 + box_h + 12 + 16 + 8 + 11 + 14 + (n_foot ? 8 + n_foot * FOOT_LH : 0) + 10;
    int wx = cx - WIN_W / 2, wy = (c->h - win_h) / 2;

    mg_fill(0, 0, c->w, c->h, MG_DESK);
    mg_fill(wx + 2, wy + 2, WIN_W, win_h, MG_BLACK);   /* its shadow */
    mg_fill(wx, wy, WIN_W, win_h, MG_WHITE);
    mg_frame(wx, wy, WIN_W, win_h, 1);

    int by = wy + 16;
    mg_frame(wx + 24, by, WIN_W - 48, box_h, 1);
    int sy = by + 12;
    mg_frame(cx - sq / 2, sy, sq, sq, 1);
    mg_bitmap_scaled(cx - hm->w, sy + 8, hm, 2);
    mg_bitmap(cx - wm->w / 2, sy + sq + 12, wm, false);

    int ty = by + box_h + 12;
    mg_text_center(cx, ty, status ? status : "Starting up...", MG_TEXT_BOLD);
    bar_y = ty + 16 + 8;
    uid_welcome_progress(progress);

    /* the version, the board, the author and where the source is */
    int fy = bar_y + 11 + 14;
    if (n_foot) {
        mg_hline(wx + 24, fy, WIN_W - 48, true);
        fy += 6;
        for (int i = 0; i < n_foot; i++, fy += FOOT_LH) mg_text_center(cx, fy, foot[i], 0);
    }
}

void uid_welcome_progress(int progress) {
    int pw = 200, px0 = mg_canvas()->w / 2 - pw / 2;
    if (progress < 0) progress = 0;
    if (progress > 256) progress = 256;
    int fill = (pw - 2) * progress / 256;
    mg_frame(px0, bar_y, pw, 11, 1);
    mg_fill(px0 + 1, bar_y + 1, fill, 9, MG_BLACK);
    mg_fill(px0 + 1 + fill, bar_y + 1, pw - 2 - fill, 9, MG_WHITE);
}
