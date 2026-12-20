/*
 * frank-mac — what a machine (one Mini vMac variant, compiled on its own)
 * asks of the firmware around it.
 *
 * Every variant is Mini vMac built for one model, RAM size and screen, with
 * its symbols made local after the link (CMakeLists.txt): only its entry,
 * mac_run_<variant>(), is seen from outside. The variant's glue
 * (src/glue/osglu_frank.c) calls the mh_* functions below, which the
 * firmware implements once (src/host_rp2350.c on the board, src/host_sdl.c
 * on the desktop).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- the machines ---- */

typedef struct {
    const char *id;          /* "plus4m": the settings file's name for it */
    const char *name;        /* "Macintosh Plus, 4 MB" */
    int (*run)(void);        /* runs until the machine is switched off (0) */
    uint32_t rom_sums[3];    /* ROM checksums it takes (0: none) */
    uint32_t rom_size;       /* bytes read from the ROM file */
    uint16_t width, height;  /* the screen */
    uint8_t depth;           /* log2 bits per pixel of its colour mode */
    uint8_t ram_mb;          /* for the menu: RAM in MB (0: under 1 MB) */
    uint16_t ram_kb;         /* RAM in KB */
    const char *systems;     /* "System 1.1 - 7.5.5": for the menu */
    const char *load_start, *load_stop;   /* its overlay in flash (the board) */
} mh_machine_t;

extern const mh_machine_t mh_machines[];
extern const int mh_machine_count;

/* ---- memory ---- */

/* Big, slow memory (PSRAM on the board), zeroed, never freed (the machine
 * runs until a reboot). NULL when there is not enough. */
void *mh_alloc_big(size_t n);
/* Fast memory (SRAM) for what the picture is shown from and for the ROM:
 * NULL when it does not fit, keeping `reserve` bytes free for the rest. */
void *mh_alloc_fast(size_t n, size_t reserve);

/* ---- ROM ---- */

/* Finds a ROM on the card whose first long (its checksum) is one of sums[],
 * reads size bytes into dst. False: none (the reason is on the screen). */
bool mh_load_rom(uint8_t *dst, uint32_t size, const uint32_t sums[3]);

/* ---- disks: open images, by handle (0..MH_DISKS-1) ---- */

#define MH_DISKS 6
bool mh_disk_rw(int h, bool write, uint32_t offset, uint32_t n, uint8_t *buf);
uint32_t mh_disk_size(int h);
void mh_disk_close(int h);
/* A disk the user mounted (or one of those mounted at power-on) that the
 * machine has not taken yet: its handle, write-protected or not. */
bool mh_disk_take_insert(int *h, bool *locked);
/* The machine ejected a disk (the user dragged it to the trash). */
void mh_disk_ejected(int h);

/* ---- the parameter RAM, kept on the card for each machine ---- */

/* Fills p with the saved parameter RAM (and moves the Mac's clock on to the
 * time it was saved at); false: none saved (the defaults stay). */
bool mh_pram_load(uint8_t *p, int n);
void mh_pram_save(const uint8_t *p, int n, uint32_t mac_seconds);

/* ---- the screen ---- */

/* The picture to show: fb in fast memory, w x h pixels of 1 << depth bits,
 * stride bytes a row (big-endian bit order, as the Mac keeps it). */
void mh_display_set(const uint8_t *fb, int w, int h, int depth, int stride);
/* Colours for depth 1..3: n entries of 16-bit components (the Mac's). */
void mh_display_palette(int n, const uint16_t *r, const uint16_t *g, const uint16_t *b);

/* ---- sound: 8-bit unsigned mono, 22254.5 Hz (370 samples a tick) ---- */

void mh_sound_write(const uint8_t *s, int n);

/* ---- input ---- */

enum { MH_EV_KEY, MH_EV_BUTTON, MH_EV_DELTA, MH_EV_POS };
typedef struct {
    uint8_t kind;
    uint8_t key;     /* MH_EV_KEY: the Mac key code (Mini vMac's MKC_*) */
    bool down;       /* KEY, BUTTON */
    int16_t dx, dy;  /* DELTA; POS: where on the screen */
} mh_event_t;
bool mh_event(mh_event_t *e);

/* ---- time and control ---- */

uint64_t mh_time_us(void);
/* Seconds since 1904-01-01, local time (the Mac's clock). */
uint32_t mh_mac_seconds(void);

/* Everything else the firmware does between the machine's ticks: USB,
 * console, watchdog, menus. Called once a tick; while a menu is open it
 * keeps the machine waiting (returns when it is closed). */
void mh_service(void);

/* What the user asked for, read and cleared by the machine each tick. */
typedef struct {
    volatile bool reset;       /* the reset switch */
    volatile bool interrupt;   /* the programmer's interrupt switch */
    volatile bool power_off;   /* leave mac_run_*: another machine, a reboot */
    volatile int8_t speed;     /* 0: 1x, 1: 2x, 2: 4x, 3: 8x, ... -1: all out */
} mh_control_t;
extern mh_control_t mh_ctl;

/* A message for the user (a ROM missing, a disk that would not open). */
void mh_message(const char *title, const char *text);
void mh_log(const char *fmt, ...);

/* Statistics for the console: ticks emulated, extra sub-ticks. */
extern volatile uint32_t mh_stat_ticks, mh_stat_subticks;

#ifdef __cplusplus
}
#endif
