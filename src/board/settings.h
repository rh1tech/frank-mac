/*
 * frank-mac — the settings, kept on the card in /mac/frank-mac.cfg.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "disk.h"

#define MAC_DIR "/mac"
#define MAC_ROM_DIR "/mac/roms"
#define MAC_DISK_DIR "/mac/disks"
#define MAC_CFG "/mac/frank-mac.cfg"
#define SETTINGS_DISKS 6

typedef struct {
    char machine[24];       /* mh_machine_t id */
    int speed;              /* 0 1x, 1 2x, 2 4x, 3 8x, 4 16x, 5 32x, -1 all out */
    int sound;              /* SOUND_* */
    int volume;             /* 0 (full) .. 8 */
    bool pc_keyboard;       /* Alt = Command, Win = Option */
    int compact_screen;     /* DISPLAY_COMPACT_* */
    int mouse;              /* the USB mouse's speed: 0 half, 1 as it is, 2 double */
    int mouse_invert;       /* 0 none, 1 vertical (the default), 2 horizontal, 3 both */
    int cpu, psram, flash;  /* the clocks: steps of speed.h, from the next start */
    char disks[SETTINGS_DISKS][DISK_PATH_MAX];   /* mounted at power-on */
} settings_t;

extern settings_t settings;

void settings_defaults(void);
void settings_default_clocks(void);
/* Del held at power-on (frank-sdk then forces DVI): every setting but the
 * machine and its disks back to its default, saved; true the once it did */
bool settings_dvi_check(void);
bool settings_load(void);
bool settings_save(void);
