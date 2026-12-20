/*
 * frank-mac — the menus' screens, drawn from what they show (macgfx): the
 * board's menus (ui.c) fill these in, the desktop's previews
 * (tools/ui_render.c) too.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#pragma once
#include <stdbool.h>

#include "macgfx.h"

/* the canvases: the menus' windows and the welcome screen (a Mac's screen) */
#define UID_WIN_W 480
#define UID_WIN_H 316
#define UID_WELCOME_W 512
#define UID_WELCOME_H 342

/* ---- the settings: categories at the left, their items at the right ---- */

enum { UID_CHOICE, UID_RANGE, UID_ACTION, UID_INFO };

typedef struct {
    const char *label;   /* at the left of the control ("" none) */
    int kind;            /* UID_* */
    const char *value;   /* CHOICE, INFO: shown; ACTION: the button's label */
    int n, v;            /* RANGE: n steps, at v */
    bool dim;            /* cannot be chosen */
    bool pressed;        /* ACTION: drawn pressed */
    bool wide;           /* INFO without a label: centred across the whole group */
} uid_item_t;

#define UID_MAX_ITEMS 8

typedef struct {
    const char *title;
    const char *const *cats;
    int n_cats, cat;
    bool in_items;       /* the keys move among the items (else the categories) */
    uid_item_t items[UID_MAX_ITEMS];
    int n_items, item;
    const char *help;
    const char *keys;    /* the keys' legend */
} uid_settings_t;

void uid_settings(const uid_settings_t *v);

/* ---- a list with buttons: the disks, the machines ---- */

enum { UID_ICON_NONE, UID_ICON_FOLDER, UID_ICON_DISK };

typedef struct {
    const char *text;
    const char *right;   /* at the right ("" none) */
    int icon;
    bool check;          /* a check mark before it */
    bool bullet;         /* a diamond after the check's place */
    bool dim;
} uid_row_t;

typedef struct {
    const char *label;
    const char *key;     /* under it */
    bool def, dim;
} uid_button_t;

#define UID_LIST_ROWS 14   /* rows shown */

typedef struct {
    const char *title;
    const char *place;   /* the folder (a pop-up with its icon), or NULL */
    const char *note;    /* at the top right, or the top line when place is NULL */
    const uid_row_t *rows;   /* the rows shown: rows[0] is row top of n_rows */
    int n_rows, top, sel;
    const uid_button_t *buttons;
    int n_buttons;
    const char *status;  /* the line under the list */
    const char *empty;   /* shown when there are no rows */
} uid_list_t;

void uid_list(const uid_list_t *v);

/* ---- a pop-up menu, opened from the pop-up box of settings item `item`:
 * its options, the current one checked and over the box, sel highlighted;
 * over what the screen has drawn ---- */

void uid_popup_menu(int item, const char *const *opts, int n, int cur, int sel);

/* ---- what the pointer is on: the last screen's controls ---- */

enum {
    UID_HIT_NONE = -1,
    UID_HIT_CLOSE = 1,      /* the window's close box */
    UID_HIT_DONE,           /* the settings' Done */
    UID_HIT_OK,             /* an alert's OK */
    UID_HIT_SCROLL_UP,      /* a list's scroll bar: its arrows */
    UID_HIT_SCROLL_DOWN,
    UID_HIT_PAGE_UP,        /* its track above and below the thumb */
    UID_HIT_PAGE_DOWN,
};
#define UID_HIT_CAT(i) (0x100 + (i))
#define UID_HIT_ITEM(i) (0x200 + (i))
#define UID_HIT_BUTTON(i) (0x300 + (i))
#define UID_HIT_MENU(i) (0x400 + (i))   /* a pop-up menu's option */
#define UID_HIT_ROW(i) (0x1000 + (i))   /* a list's row (of all of them) */
int uid_hit(int x, int y);
/* a settings slider's value for a click at x: 0..n */
int uid_slider_value(int x, int n);

/* ---- an alert: its size from the text (uid_alert_size first) ---- */

void uid_alert_size(const char *text, int *w, int *h);
void uid_alert(const char *title, const char *text, const char *button);

/* ---- the welcome screen: progress 0..256, n_foot lines at its foot ---- */

void uid_welcome(int progress, const char *status, const char *const *foot, int n_foot);
void uid_welcome_progress(int progress);   /* only the bar */
