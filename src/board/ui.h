/*
 * frank-mac — the menus and the welcome screen.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#pragma once
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>

#include "machost.h"

extern const mh_machine_t *ui_machine;

void ui_hotkey(int hid);                         /* F11 or F12 */
const mh_machine_t *ui_pick_machine(const char *why);
void ui_message(const char *title, const char *text);
/* its ROM on the card, and its screen one the output shows whole */
bool ui_rom_available(const mh_machine_t *m);

/* The welcome screen while the board starts the Mac: shown at the first
 * call, its bar moved on to progress (0..256) at the next ones; done: the
 * bar to its end, then next_fb (a 1-bit w x h screen) in its place and its
 * memory freed */
void ui_welcome(int progress);
void ui_welcome_done(const uint8_t *next_fb, int w, int h);

/* main.c: one pass of what goes on while the Mac waits (console, USB,
 * watchdog, the card's writes) */
void main_poll(void);
void main_zap_pram(void);   /* the machine's saved parameter RAM deleted */
