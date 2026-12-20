/*
 * frank-mac — USB HID usage codes to Mac key codes.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MH_KEY_NONE 0xFF

/* The Mac key code of a HID usage, MH_KEY_NONE for none. alt_is_command:
 * Alt is Command and Win is Option (a PC keyboard's layout); else as an
 * Apple keyboard (Alt/Option, Win/Command). */
uint8_t mh_key_to_mac(uint8_t hid, bool alt_is_command);
