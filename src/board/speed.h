/*
 * frank-mac — the clocks chosen in the settings (CPU, PSRAM, flash): put to
 * work at the start, with a way back when they do not work (frank-neogeo's
 * and frank-genesis's speed.c).
 *
 * The image starts every board at 504 / 66 / 66 MHz, the safe memory clocks
 * (CMakeLists.txt); the settings' default is 504 / the board's own / 126. speed_apply(),
 * once the settings are read and before the video, the sound and core 1,
 * moves to the chosen clocks and tests the PSRAM. A failed test goes back to
 * the defaults; so does the next start after one that never got to
 * speed_boot_done() because the watchdog restarted it (a hang; a restart
 * asked for does not count). Either
 * way the settings are saved with the defaults. A start that fails at the
 * defaults themselves keeps the safe memory clocks for that boot.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* the steps offered (settings.cpu, .psram, .flash index them) */
#define CPU_STEPS 2     /* 378 504 */
#define PSRAM_STEPS 5   /* 66 84 100 126 168 */
#define FLASH_STEPS 4   /* 66 84 100 126 */
#define CPU_DEFAULT 1   /* 504 MHz */
#define PSRAM_DEFAULT speed_psram_default() /* what the board is tuned for, or 126 MHz */
#define FLASH_DEFAULT 3 /* 126 MHz */
extern const uint16_t speed_cpu_mhz[CPU_STEPS], speed_psram_mhz[PSRAM_STEPS], speed_flash_mhz[FLASH_STEPS];
extern const char *const speed_cpu_names[CPU_STEPS], *const speed_psram_names[PSRAM_STEPS],
    *const speed_flash_names[FLASH_STEPS];

/* the settings are read, the watchdog runs: the chosen clocks */
void speed_apply(void);
/* the start went through with them (the Mac 10 s in) */
void speed_boot_done(void);
/* "504 / 126 / 126 MHz": the clocks now (CPU, PSRAM, flash) */
void speed_text(char *out, size_t n);
/* the memory clock steps the board can take (the settings' choices) */
int speed_psram_steps(void);
int speed_psram_default(void);
int speed_flash_steps(void);
