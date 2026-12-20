/*
 * frank-mac — keyboard and mouse.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

void input_init(void);
void input_poll(void);       /* USB / PS/2, from the main loop on core 0 */
void input_service(void);    /* the console's typed keys, spaced out */
void input_hid_key(uint8_t hid, bool down);
void input_mouse(int dx, int dy, uint8_t buttons);

/* F11 or F12 pressed since the last call (their HID codes), else -1 */
int input_hotkey(void);
/* menus: keys go to input_menu_key() in place of the Mac */
void input_menu_mode(bool on);
int input_menu_key(void);    /* HID code, -1 when none */
/* the menus' mouse since the last call: its move (or, returning true, where
 * the console put it), the wheel, the button's presses and releases, and
 * whether it is down now */
bool input_menu_mouse(int *dx, int *dy, int *wheel, int *presses, int *releases, bool *down);
