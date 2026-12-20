/*
 * frank-mac — the settings file: "key=value" lines.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "display.h"
#include "frank/storage.h"
#include "machost.h"
#include "sound.h"
#include "speed.h"
#include "frank/video.h"

settings_t settings;

void settings_defaults(void) {
    memset(&settings, 0, sizeof settings);
    snprintf(settings.machine, sizeof settings.machine, "plus4m");
    settings.speed = 3;   /* 8x, as Mini vMac: the clock and sound keep real time */
    settings.sound = SOUND_AUTO;
    settings.volume = 0;
    settings.pc_keyboard = true;
    settings.compact_screen = DISPLAY_COMPACT_LARGE;
    settings.mouse = 1;
    settings.mouse_invert = 1;
    settings_default_clocks();
}

void settings_default_clocks(void) {
    settings.cpu = CPU_DEFAULT;
    settings.psram = PSRAM_DEFAULT;
    settings.flash = FLASH_DEFAULT;
}

bool settings_dvi_check(void) {
    static bool done;
    if (done || !frank_video_dvi_forced()) return false;
    done = true;
    char machine[sizeof settings.machine], disks[SETTINGS_DISKS][DISK_PATH_MAX];
    memcpy(machine, settings.machine, sizeof machine);
    memcpy(disks, settings.disks, sizeof disks);
    settings_defaults();
    memcpy(settings.machine, machine, sizeof machine);
    memcpy(settings.disks, disks, sizeof disks);
    settings_save();
    mh_log("Del at power-on: DVI, every setting to its default (the clocks from the next start): saved");
    return true;
}

static void set(const char *k, const char *v) {
    if (!strcmp(k, "machine")) snprintf(settings.machine, sizeof settings.machine, "%s", v);
    else if (!strcmp(k, "speed")) settings.speed = atoi(v);
    else if (!strcmp(k, "sound")) settings.sound = atoi(v);
    else if (!strcmp(k, "volume")) settings.volume = atoi(v);
    else if (!strcmp(k, "pc_keyboard")) settings.pc_keyboard = atoi(v) != 0;
    else if (!strcmp(k, "compact_screen")) settings.compact_screen = atoi(v);
    else if (!strcmp(k, "mouse")) settings.mouse = atoi(v);
    else if (!strcmp(k, "mouse_invert")) settings.mouse_invert = atoi(v);
    else if (!strcmp(k, "cpu_mhz") || !strcmp(k, "psram_mhz") || !strcmp(k, "flash_mhz")) {
        /* MHz in the file: the step that is it */
        const uint16_t *mhz = k[0] == 'c' ? speed_cpu_mhz : k[0] == 'p' ? speed_psram_mhz : speed_flash_mhz;
        int n = k[0] == 'c' ? CPU_STEPS : k[0] == 'p' ? PSRAM_STEPS : FLASH_STEPS;
        int *dst = k[0] == 'c' ? &settings.cpu : k[0] == 'p' ? &settings.psram : &settings.flash;
        for (int i = 0; i < n; i++)
            if (mhz[i] == atoi(v)) *dst = i;
    }
    else if (!strncmp(k, "disk", 4) && k[4] >= '0' && k[4] < '0' + SETTINGS_DISKS && !k[5])
        snprintf(settings.disks[k[4] - '0'], DISK_PATH_MAX, "%s", v);
}

bool settings_load(void) {
    settings_defaults();
    FIL f;
    if (f_open(&f, MAC_CFG, FA_READ) != FR_OK) return false;
    char line[DISK_PATH_MAX + 16];
    while (f_gets(line, sizeof line, &f)) {
        char *nl = strpbrk(line, "\r\n");
        if (nl) *nl = 0;
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = 0;
        set(line, eq + 1);
    }
    f_close(&f);
    if (settings.sound < 0 || settings.sound >= SOUND_KINDS) settings.sound = SOUND_AUTO;
    if (settings.volume < 0 || settings.volume > 8) settings.volume = 0;
    if (settings.speed < -1 || settings.speed > 5) settings.speed = 0;
    if (settings.mouse < 0 || settings.mouse > 2) settings.mouse = 1;
    if (settings.mouse_invert < 0 || settings.mouse_invert > 3) settings.mouse_invert = 1;
    return true;
}

bool settings_save(void) {
    FIL f;
    f_mkdir(MAC_DIR);
    if (f_open(&f, MAC_CFG, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
        mh_log("settings: cannot write %s", MAC_CFG);
        return false;
    }
    f_printf(&f, "# frank-mac settings\n");
    f_printf(&f, "machine=%s\nspeed=%d\nsound=%d\nvolume=%d\npc_keyboard=%d\ncompact_screen=%d\nmouse=%d\nmouse_invert=%d\n",
             settings.machine, settings.speed, settings.sound, settings.volume, settings.pc_keyboard ? 1 : 0,
             settings.compact_screen, settings.mouse, settings.mouse_invert);
    f_printf(&f, "cpu_mhz=%d\npsram_mhz=%d\nflash_mhz=%d\n", speed_cpu_mhz[settings.cpu],
             speed_psram_mhz[settings.psram], speed_flash_mhz[settings.flash]);
    for (int i = 0; i < SETTINGS_DISKS; i++)
        if (settings.disks[i][0]) f_printf(&f, "disk%d=%s\n", i, settings.disks[i]);
    f_close(&f);
    return true;
}
