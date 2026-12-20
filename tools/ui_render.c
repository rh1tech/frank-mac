/*
 * frank-mac — the menus' screens on the desktop, as PBM pictures: the same
 * drawing as the board's (src/board/macgfx.c, ui_draw.c), sample contents.
 *
 *   cc -O2 -Isrc/board tools/ui_render.c src/board/macgfx.c src/board/ui_draw.c \
 *      src/board/macart.c -lm -o build-host/ui_render && build-host/ui_render OUTDIR
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui_draw.h"

static uint8_t bits[UID_WELCOME_W / 8 * UID_WELCOME_H];
static mac_canvas_t canvas;

static void begin(int w, int h) {
    canvas = (mac_canvas_t){bits, w, h, (w + 7) / 8};
    memset(bits, 0, sizeof bits);
    mg_target(&canvas);
}

static void save(const char *dir, const char *name) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s.pbm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        exit(1);
    }
    fprintf(f, "P4\n%d %d\n", canvas.w, canvas.h);
    for (int y = 0; y < canvas.h; y++) fwrite(bits + y * canvas.stride, 1, (size_t)canvas.stride, f);
    fclose(f);
    printf("%s\n", path);
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";

    begin(UID_WELCOME_W, UID_WELCOME_H);
    static const char *const foot[] = {
        "v1.00  " MG_CH_DOT "  M2  " MG_CH_DOT "  504 MHz",
        MG_CH_COPYRIGHT " 2026 Mikhail Matveev, https://rh1.tech",
        "https://github.com/rh1tech/frank-mac",
    };
    uid_welcome(150, NULL, foot, 3);
    save(dir, "welcome");

    static const char *const cats[] = {"Machine", "Sound", "Keyboard", "Mouse", "Screen", "Disks", "About"};
    uid_settings_t s = {
        .title = "frank-mac Settings",
        .cats = cats,
        .n_cats = 7,
        .cat = 0,
        .in_items = true,
        .items =
            {
                {"Model:", UID_CHOICE, "Macintosh Plus, 4 MB", 0, 0, false},
                {"Speed:", UID_CHOICE, "8x", 0, 0, false},
                {"", UID_ACTION, "Interrupt", 0, 0, false},
                {"", UID_ACTION, "Reset", 0, 0, false},
                {"", UID_ACTION, "Zap PRAM...", 0, 0, false},
            },
        .n_items = 5,
        .item = 1,
        .help = "Above 1x only the Mac's processor runs faster: its clock and its sound keep real time.",
        .keys = "Arrows: choose, change   Esc: back",
    };
    begin(UID_WIN_W, UID_WIN_H);
    uid_settings(&s);
    save(dir, "settings");

    static const char *const speeds[] = {"1x (real time)", "2x", "4x", "8x", "16x", "32x", "As fast as it goes"};
    uid_popup_menu(1, speeds, 7, 3, 4);
    save(dir, "popup");

    s.cat = 1;
    s.in_items = false;
    s.items[0] = (uid_item_t){"Output:", UID_CHOICE, "Auto (the board's DAC)", 0, 0, false};
    s.items[1] = (uid_item_t){"Volume:", UID_RANGE, NULL, 8, 6, false};
    s.items[2] = (uid_item_t){"Playing on:", UID_INFO, "I2S", 0, 0, false};
    s.n_items = 3;
    s.help = "Where the sound goes. Auto: the board's own DAC; HDMI: in the cable.";
    begin(UID_WIN_W, UID_WIN_H);
    uid_settings(&s);
    save(dir, "settings_sound");

    s.cat = 6;
    s.items[0] = (uid_item_t){"Version:", UID_INFO, "v1.00", 0, 0, false, false, false};
    s.items[1] = (uid_item_t){"Board:", UID_INFO, "M2, 504 MHz", 0, 0, false, false, false};
    s.items[2] = (uid_item_t){"Video:", UID_INFO, "HDMI by HSTX", 0, 0, false, false, false};
    s.items[3] = (uid_item_t){"Memory:", UID_INFO, "181 K SRAM, 2421 K PSRAM free", 0, 0, false, false, false};
    s.items[4] = (uid_item_t){"", UID_INFO, MG_CH_COPYRIGHT " 2026 Mikhail Matveev, https://rh1.tech", 0, 0, false,
                              false, true};
    s.items[5] = (uid_item_t){"", UID_INFO, "https://github.com/rh1tech/frank-mac", 0, 0, false, false, true};
    s.n_items = 6;
    begin(UID_WIN_W, UID_WIN_H);
    uid_settings(&s);
    save(dir, "about");

    static const uid_row_t rows[] = {
        {"..", "", UID_ICON_FOLDER, false, false, false},
        {"System1.1", "", UID_ICON_FOLDER, false, false, false},
        {"Apps", "", UID_ICON_FOLDER, false, false, false},
        {"Dark Castle.dsk", "800K", UID_ICON_DISK, false, false, false},
        {"HyperCard 1.2.5.img", "1440K", UID_ICON_DISK, false, false, false},
        {"System6.0.8.dsk", "1440K", UID_ICON_DISK, true, true, false},
        {"System6.0.8-small.hfv", "20480K", UID_ICON_DISK, false, false, false},
        {"System7.1.1.dsk", "40960K", UID_ICON_DISK, false, false, false},
        {"System7.5.5.dsk", "102400K", UID_ICON_DISK, false, true, false},
        {"Lemmings.dsk", "800K", UID_ICON_DISK, true, false, false},
        {"MacPaint 2.0.dsk", "400K", UID_ICON_DISK, false, false, false},
        {"MacWrite.dsk", "400K", UID_ICON_DISK, false, false, false},
        {"Shufflepuck Cafe.dsk", "800K", UID_ICON_DISK, false, false, false},
        {"Zork I.dsk", "400K", UID_ICON_DISK, false, false, false},
    };
    static const uid_button_t dbtn[] = {
        {"Insert", "Enter", true, false},
        {"At Power-on", "Space", false, false},
        {"Up a Folder", "Backspace", false, false},
        {"Done", "Esc", false, false},
    };
    uid_list_t l = {
        .title = "Disks",
        .place = "disks",
        .note = "In the Mac: 2 of 6",
        .rows = rows,
        .n_rows = 20,
        .top = 0,
        .sel = 5,
        .buttons = dbtn,
        .n_buttons = 4,
        .status = MG_CH_CHECK " in the Mac   " MG_CH_DIAMOND " inserted at power-on",
        .empty = "No disk images here",
    };
    begin(UID_WIN_W, UID_WIN_H);
    uid_list(&l);
    save(dir, "disks");

    static const uid_row_t mrows[] = {
        {"Macintosh 128K", "no ROM", 0, false, false, true},
        {"Macintosh 512K", "no ROM", 0, false, false, true},
        {"Macintosh 512Ke", "System 1.1 - 6.0.8", 0, false, false, false},
        {"Macintosh Plus, 1 MB", "System 1.1 - 7.5.5", 0, false, false, false},
        {"Macintosh Plus, 4 MB", "System 1.1 - 7.5.5", 0, true, false, false},
        {"Macintosh Plus, 640x480", "System 3.0 - 7.5.5", 0, false, false, false},
        {"Macintosh SE, 4 MB", "no ROM", 0, false, false, true},
        {"Macintosh II, 640x480, 256 colours", "System 4.1 - 7.5.5", 0, false, false, false},
    };
    static const uid_button_t mbtn[] = {
        {"Start", "Enter", true, false},
        {"Cancel", "Esc", false, false},
    };
    uid_list_t m = {
        .title = "Choose a Macintosh",
        .note = "The ROMs on the card (/mac/roms) say which can start.",
        .rows = mrows,
        .n_rows = 8,
        .sel = 4,
        .buttons = mbtn,
        .n_buttons = 2,
        .status = "Switching restarts the board.",
    };
    begin(UID_WIN_W, UID_WIN_H);
    uid_list(&m);
    save(dir, "machines");

    const char *msg = "This Macintosh's ROM is not in /mac/roms on the card. Put it there (any file name), or "
                      "choose another Macintosh (F12).";
    int w, h;
    uid_alert_size(msg, &w, &h);
    begin(w, h);
    uid_alert("No ROM", msg, "OK");
    save(dir, "alert");
    return 0;
}
