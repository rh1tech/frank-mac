/*
 * frank-mac — the Mac's sound (8-bit unsigned mono, 22254.5 Hz: 370
 * samples a 60.15 Hz tick, the Plus's sound buffer and the II's ASC alike)
 * to frank_audio at 44.1 kHz stereo: HDMI, the board's I2S DAC or PWM.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include "sound.h"

#include "frank/audio.h"
#include "machost.h"

#define OUT_RATE 44100
/* source samples per output frame, 16.16: 22254.545 / 44100 */
#define STEP ((uint32_t)(22254.545 * 65536.0 / OUT_RATE))

static bool on;
static int out = -1;
static uint32_t phase;     /* 16.16 position between prev and cur */
static int prev = 0, curv = 0;
static int volume_shift;
volatile uint32_t sound_dropped;

static inline int16_t s16(uint8_t v) { return (int16_t)(((int)v - 128) << 8); }

void sound_init(int kind) {
    frank_audio_out_t want = FRANK_AUDIO_AUTO;
    if (kind == SOUND_I2S) want = FRANK_AUDIO_I2S;
    else if (kind == SOUND_HDMI) want = FRANK_AUDIO_HDMI;
    else if (kind == SOUND_PWM) want = FRANK_AUDIO_PWM;
    if (kind == SOUND_OFF) {
        on = false;
        return;
    }
    out = out < 0 ? frank_audio_init(want, OUT_RATE) : frank_audio_switch(want, OUT_RATE);
    on = out >= 0;
    mh_log("sound: %s", on ? frank_audio_name() : "none");
}

void sound_set_volume(int shift) {
    volume_shift = shift;
    frank_audio_set_volume((unsigned)shift);
}

const char *sound_output_name(void) { return on ? frank_audio_name() : "off"; }

void mh_sound_write(const uint8_t *s, int n) {
    if (!on) return;
    uint32_t frames[512];
    int k = 0;
    for (int i = 0; i < n; i++) {
        prev = curv;
        curv = s16(s[i]);
        /* every output frame between this source sample and the next */
        while (phase < 65536) {
            int v = prev + (int)(((int64_t)(curv - prev) * (int32_t)phase) >> 16);
            uint32_t f = (uint16_t)(int16_t)v;
            frames[k++] = f | f << 16;
            phase += STEP;
            if (k == 512) {
                unsigned w = frank_audio_write(frames, (unsigned)k);
                sound_dropped += (unsigned)k - w;
                k = 0;
            }
        }
        phase -= 65536;
    }
    if (k) {
        unsigned w = frank_audio_write(frames, (unsigned)k);
        sound_dropped += (unsigned)k - w;
    }
}
