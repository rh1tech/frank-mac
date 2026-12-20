/*
 * frank-mac — keyboard and mouse: USB (or PS/2) through frank_input, and
 * the console's "key", "type", "mouse" commands (the bench drives the Mac
 * with them). The keys are HID usage codes until the Mac's key codes
 * (keymap.c); F11 and F12 open the menus and never reach the Mac.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include "input.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "frank/input.h"
#include "frank/platform.h"
#include "keymap.h"
#include "machost.h"
#include "pico/stdlib.h"
#include "settings.h"

#define EVQ 128
static mh_event_t evq[EVQ];
static volatile unsigned evq_in, evq_out;

/* keys for the menus (HID codes), taken in place of the Mac's */
#define KQ 32
static uint8_t menu_keys[KQ];
static volatile unsigned kq_in, kq_out;
static volatile bool menu_mode;
static volatile int hotkey = -1;

static uint8_t held[32];   /* HID keys down, as the Mac was told */

static void push(mh_event_t e) {
    if (evq_in - evq_out < EVQ) {
        evq[evq_in % EVQ] = e;
        evq_in++;
    }
}

bool mh_event(mh_event_t *e) {
    if (evq_in == evq_out) return false;
    *e = evq[evq_out % EVQ];
    evq_out++;
    return true;
}

void input_hid_key(uint8_t hid, bool down) {
    if (hid == 0x44 || hid == 0x45) {   /* F11, F12 */
        if (down) hotkey = hid;
        return;
    }
    if (menu_mode) {
        if (down && kq_in - kq_out < KQ) {
            menu_keys[kq_in % KQ] = hid;
            kq_in++;
        }
        return;
    }
    bool was = held[hid >> 3] & (1u << (hid & 7));
    if (was == down) return;
    if (down) held[hid >> 3] |= (uint8_t)(1u << (hid & 7));
    else held[hid >> 3] &= (uint8_t)~(1u << (hid & 7));
    uint8_t k = mh_key_to_mac(hid, settings.pc_keyboard);
    if (k != MH_KEY_NONE) push((mh_event_t){MH_EV_KEY, k, down, 0, 0});
}

/* every key the Mac holds released (going into a menu) */
static void release_all(void) {
    for (int h = 0; h < 256; h++)
        if (held[h >> 3] & (1u << (h & 7))) input_hid_key((uint8_t)h, false);
}

static uint8_t buttons_down;
static bool swallow_release;   /* a button held out of a menu: its release is not the Mac's */

/* the menus' pointer: moves, presses and releases since they were read */
static volatile int menu_dx, menu_dy, menu_wheel;
static volatile bool menu_abs;   /* the console put it at menu_dx, menu_dy */
static volatile uint8_t menu_presses, menu_releases;

void input_mouse(int dx, int dy, uint8_t buttons) {
    bool b = buttons != 0, was = buttons_down != 0;
    if (menu_mode) {
        if (menu_abs) menu_abs = false, menu_dx = menu_dy = 0;
        menu_dx += dx, menu_dy += dy;
        if (b && !was) menu_presses++;
        if (!b && was) menu_releases++;
        buttons_down = buttons;
        return;
    }
    if (dx || dy) push((mh_event_t){MH_EV_DELTA, 0, false, (int16_t)dx, (int16_t)dy});
    if (swallow_release) {
        if (!b) swallow_release = false;
        buttons_down = buttons;
        return;
    }
    if (b != was) push((mh_event_t){MH_EV_BUTTON, 0, b, 0, 0});
    buttons_down = buttons;
}

/* (all of it on core 0: the USB poll, the console and the menus) */
bool input_menu_mouse(int *dx, int *dy, int *wheel, int *presses, int *releases, bool *down) {
    bool abs = menu_abs;
    *dx = menu_dx, *dy = menu_dy, *wheel = menu_wheel;
    *presses = menu_presses, *releases = menu_releases;
    menu_dx = menu_dy = menu_wheel = 0;
    menu_presses = menu_releases = 0;
    menu_abs = false;
    *down = buttons_down != 0;
    return abs;
}

void input_poll(void) {
    frank_input_poll();
    frank_key_t k;
    while (frank_input_key(&k)) input_hid_key(k.key, k.down);
    int dx, dy, wheel;
    uint8_t b;
    if (frank_input_mouse(&dx, &dy, &wheel, &b)) {
        /* the mouse's speed (F12): half, as it is, double; what half drops is
         * carried, so slow moves are not lost */
        static int rx, ry;
        if (settings.mouse == 0) {
            rx += dx, ry += dy;
            dx = rx / 2, dy = ry / 2;
            rx -= dx * 2, ry -= dy * 2;
        } else if (settings.mouse == 2) {
            dx *= 2, dy *= 2;
        }
        if (settings.mouse_invert & 1) dy = -dy;
        if (settings.mouse_invert & 2) dx = -dx;
        if (menu_mode) menu_wheel += wheel;
        input_mouse(dx, dy, b);
    }
}

int input_hotkey(void) {
    int h = hotkey;
    hotkey = -1;
    return h;
}

void input_menu_mode(bool on) {
    if (on) release_all();
    if (on && buttons_down && !swallow_release) push((mh_event_t){MH_EV_BUTTON, 0, false, 0, 0});
    /* a button still held when a menu closes: its release stays out of the Mac */
    if (!on && buttons_down) swallow_release = true;
    menu_mode = on;
    kq_out = kq_in;
    menu_dx = menu_dy = menu_wheel = 0;
    menu_presses = menu_releases = 0;
    menu_abs = false;
}

int input_menu_key(void) {
    if (kq_in == kq_out) return -1;
    int k = menu_keys[kq_out % KQ];
    kq_out++;
    return k;
}

/* ---- the console: the bench's keyboard and mouse ---- */

/* ASCII to a HID usage and shift */
static uint8_t ascii_hid(char c, bool *shift) {
    static const char *lc = "abcdefghijklmnopqrstuvwxyz";
    static const char *digits = "1234567890";
    static const char *sym = "-=[]\\;'`,./";
    static const uint8_t sym_hid[] = {0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38};
    static const char *ssym = "_+{}|:\"~<>?";
    static const char *sdig = "!@#$%^&*()";
    const char *p;
    *shift = false;
    if (c >= 'A' && c <= 'Z') {
        *shift = true;
        c = (char)(c + 32);
    }
    if (c && (p = strchr(lc, c))) return (uint8_t)(0x04 + (p - lc));
    if (c && (p = strchr(digits, c))) return (uint8_t)(0x1E + (p - digits));
    if (c && (p = strchr(sym, c))) return sym_hid[p - sym];
    if (c && (p = strchr(ssym, c))) {
        *shift = true;
        return sym_hid[p - ssym];
    }
    if (c && (p = strchr(sdig, c))) {
        *shift = true;
        return (uint8_t)(0x1E + (p - sdig));
    }
    if (c == ' ') return 0x2C;
    if (c == '\n' || c == '\r') return 0x28;
    if (c == '\t') return 0x2B;
    return 0;
}

/* typed keys are spaced out: the Mac reads its keyboard 60 times a second */
#define TYPEQ 256
static uint16_t typeq[TYPEQ];   /* hid | down << 8 */
static unsigned tq_in, tq_out;
static uint32_t tq_next_ms;

static void tq_push(uint8_t hid, bool down) {
    if (tq_in - tq_out < TYPEQ) typeq[tq_in++ % TYPEQ] = (uint16_t)(hid | (down ? 0x100 : 0));
}

void input_service(void) {
    uint32_t ms = to_ms_since_boot(get_absolute_time());
    if (tq_out != tq_in && (int32_t)(ms - tq_next_ms) >= 0) {
        uint16_t e = typeq[tq_out++ % TYPEQ];
        input_hid_key((uint8_t)e, (e & 0x100) != 0);
        tq_next_ms = ms + 40;
    }
}

static void tap(uint8_t hid, bool shift) {
    if (shift) tq_push(0xE1, true);
    tq_push(hid, true);
    tq_push(hid, false);
    if (shift) tq_push(0xE1, false);
}

/* "key HID [down|up]": a HID usage (hex or decimal), tapped unless down/up;
 * "key cmd+q": a combination (cmd, opt, ctrl, shift + a letter or a name) */
static void cmd_key(const char *args) {
    while (*args == ' ') args++;
    uint8_t mods[4];
    int nm = 0;
    char word[16];
    int n = 0;
    const char *p = args;
    for (;;) {
        n = 0;
        while (*p && *p != '+' && *p != ' ' && n < 15) word[n++] = *p++;
        word[n] = 0;
        if (*p == '+') {
            p++;
            uint8_t m = !strcmp(word, "cmd") ? (settings.pc_keyboard ? 0xE2 : 0xE3)
                       : !strcmp(word, "opt") ? (settings.pc_keyboard ? 0xE3 : 0xE2)
                       : !strcmp(word, "ctrl") ? 0xE0
                       : !strcmp(word, "shift") ? 0xE1 : 0;
            if (m && nm < 4) mods[nm++] = m;
            continue;
        }
        break;
    }
    while (*p == ' ') p++;
    static const struct { const char *name; uint8_t hid; } names[] = {
        {"return", 0x28}, {"enter", 0x58}, {"esc", 0x29}, {"bs", 0x2A}, {"tab", 0x2B}, {"space", 0x2C},
        {"left", 0x50}, {"right", 0x4F}, {"up", 0x52}, {"down", 0x51}, {"f11", 0x44}, {"f12", 0x45},
        {"del", 0x4C}, {"home", 0x4A}, {"end", 0x4D},
    };
    uint8_t hid = 0;
    bool shift = false;
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++)
        if (!strcmp(word, names[i].name)) hid = names[i].hid;
    if (!hid && n == 1) hid = ascii_hid(word[0], &shift);
    if (!hid) hid = (uint8_t)strtol(word, NULL, 0);
    if (!hid) {
        mh_log("key: what is \"%s\"?", word);
        return;
    }
    if (!strncmp(p, "down", 4)) tq_push(hid, true);
    else if (!strncmp(p, "up", 2)) tq_push(hid, false);
    else {
        for (int i = 0; i < nm; i++) tq_push(mods[i], true);
        tap(hid, shift);
        for (int i = nm - 1; i >= 0; i--) tq_push(mods[i], false);
    }
    printf("OK key\n");
}

/* "type TEXT": typed as keys ("\n" is Return) */
static void cmd_type(const char *args) {
    if (*args == ' ') args++;
    for (const char *p = args; *p; p++) {
        char c = *p;
        if (c == '\\' && p[1] == 'n') {
            c = '\n';
            p++;
        }
        bool shift;
        uint8_t hid = ascii_hid(c, &shift);
        if (hid) tap(hid, shift);
    }
    printf("OK type\n");
}

/* "mouse DX DY [BUTTONS]": moves (in steps the Mac takes), "mouse at X Y"
 * (the Mac's screen coordinates; in a menu its window's), "mouse click", "mouse dclick",
 * "mouse down", "mouse up" */
static void cmd_mouse(const char *args) {
    while (*args == ' ') args++;
    if (!strncmp(args, "at ", 3)) {
        /* the pointer put where it is asked (the Mac's own coordinates) */
        char *e;
        int x = (int)strtol(args + 3, &e, 10);
        int y = (int)strtol(e, &e, 10);
        if (menu_mode) {   /* a menu's pointer: its window's coordinates */
            menu_dx = x, menu_dy = y;
            menu_abs = true;
        } else {
            push((mh_event_t){MH_EV_POS, 0, false, (int16_t)x, (int16_t)y});
        }
    } else if (!strncmp(args, "dclick", 6)) {
        input_mouse(0, 0, 1);
        input_mouse(0, 0, 0);
        input_mouse(0, 0, 1);
        input_mouse(0, 0, 0);
    } else if (!strncmp(args, "click", 5)) {
        input_mouse(0, 0, 1);
        busy_wait_ms(120);
        input_mouse(0, 0, 0);
    } else if (!strncmp(args, "down", 4)) {
        input_mouse(0, 0, 1);
    } else if (!strncmp(args, "up", 2)) {
        input_mouse(0, 0, 0);
    } else {
        char *e;
        int dx = (int)strtol(args, &e, 10);
        int dy = (int)strtol(e, &e, 10);
        int b = (int)strtol(e, &e, 10);
        /* big moves in steps: the Mac's acceleration takes small ones */
        while (dx || dy) {
            int sx = dx > 8 ? 8 : dx < -8 ? -8 : dx;
            int sy = dy > 8 ? 8 : dy < -8 ? -8 : dy;
            input_mouse(sx, sy, (uint8_t)b);
            dx -= sx, dy -= sy;
        }
        input_mouse(0, 0, (uint8_t)b);
    }
    printf("OK mouse\n");
}

void input_init(void) {
    frank_input_init();
    frank_console_add("key", cmd_key, "key HID|NAME|cmd+X [down|up]: a key to the Mac");
    frank_console_add("type", cmd_type, "type TEXT: typed on the Mac's keyboard (\\n Return)");
    frank_console_add("mouse", cmd_mouse, "mouse DX DY [B] | at X Y | click | dclick | down | up");
}
