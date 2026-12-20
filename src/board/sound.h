/*
 * frank-mac — the Mac's sound to frank_audio.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { SOUND_AUTO = 0, SOUND_I2S, SOUND_HDMI, SOUND_PWM, SOUND_OFF, SOUND_KINDS };

void sound_init(int kind);           /* and to switch at run time */
void sound_set_volume(int shift);    /* 0 full .. 16 silent */
const char *sound_output_name(void);
extern volatile uint32_t sound_dropped;
