/*
 * frank-mac — classic Macintosh emulator for RP2350 boards.
 *
 * Mini vMac (Paul C. Pratt and contributors) runs the Mac on core 0; core 1
 * sends the picture (display.c). The machine is picked in the settings
 * (F12) and runs until the board restarts: switching machines restarts it.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "disk.h"
#include "display.h"
#include "frank/platform.h"
#include "frank/storage.h"
#include "input.h"
#include "machost.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "settings.h"
#include "sound.h"
#include "speed.h"
#include "ui.h"

mh_control_t mh_ctl;
volatile uint32_t mh_stat_ticks, mh_stat_subticks;

enum { CRUMB_BOOT = 1, CRUMB_SD, CRUMB_ROM, CRUMB_RUN, CRUMB_MENU };

/* ---- memory ---- */

void *mh_alloc_big(size_t n) {
    void *p = frank_psram_malloc(n);
    if (p) memset(p, 0, n);
    mh_log("big: %u bytes at %p", (unsigned)n, p);
    return p;
}

void *mh_alloc_fast(size_t n, size_t reserve) {
    /* what must be there (the screen: no reserve asked for) leaves 3 KB, for the card's file names: the 640x480 colour
     * screen is 300 KB of the 322 to 327 that the PIO HDMI boards have */
    if (frank_sram_free() < n + (reserve ? reserve + 16 * 1024 : 3 * 1024)) return NULL;
    void *p = frank_sram_malloc(n);
    if (p) memset(p, 0, n);
    mh_log("fast: %u bytes at %p (%u left)", (unsigned)n, p, (unsigned)frank_sram_free());
    return p;
}

/* ---- ROM ---- */

bool mh_load_rom(uint8_t *dst, uint32_t size, const uint32_t sums[3]) {
    frank_crumb(CRUMB_ROM, size);
    FFDIR d;
    FILINFO fi;
    if (f_opendir(&d, MAC_ROM_DIR) == FR_OK) {
        while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
            if (fi.fattrib & AM_DIR) continue;
            char path[300];
            snprintf(path, sizeof path, MAC_ROM_DIR "/%s", fi.fname);
            FIL f;
            if (f_open(&f, path, FA_READ) != FR_OK) continue;
            uint8_t h[4];
            UINT got = 0;
            bool match = false;
            if (f_read(&f, h, 4, &got) == FR_OK && got == 4) {
                uint32_t s = (uint32_t)h[0] << 24 | h[1] << 16 | h[2] << 8 | h[3];
                for (int i = 0; i < 3; i++)
                    if (sums[i] && s == sums[i]) match = true;
            }
            if (match && f_size(&f) >= size) {
                f_lseek(&f, 0);
                FRESULT r = f_read(&f, dst, size, &got);
                f_close(&f);
                f_closedir(&d);
                mh_log("ROM: %s, %lu bytes", path, (unsigned long)got);
                return r == FR_OK && got == size;
            }
            f_close(&f);
        }
        f_closedir(&d);
    }
    mh_message("No ROM", "This Macintosh's ROM is not in /mac/roms on the card. "
                         "Put it there (any file name), or pick another Macintosh (F12).");
    return false;
}

/* ---- time ---- */

uint64_t mh_time_us(void) { return time_us_64(); }

/* the Mac's clock: no battery clock on the board, so the firmware's build
 * date and the time since power-on (the Mac keeps what it is set to only
 * until the board restarts) */
static uint32_t mac_seconds_at_boot;
static int32_t mac_seconds_set;   /* the console's "date": seconds added */

static uint32_t build_mac_seconds(void) {
    static const char *months = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char *date = __DATE__;   /* "Dec 18 2026" */
    char mon[4] = {date[0], date[1], date[2], 0};
    int m = (int)(strstr(months, mon) - months) / 3 + 1;
    int day = atoi(date + 4), year = atoi(date + 7);
    static const int cum[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    uint32_t days = 0;
    for (int y = 1904; y < year; y++) days += (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 366 : 365;
    days += (uint32_t)cum[m - 1] + (uint32_t)day - 1;
    if (m > 2 && (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))) days++;
    return days * 86400u + 12 * 3600u;
}

uint32_t mh_mac_seconds(void) {
    return mac_seconds_at_boot + (uint32_t)(time_us_64() / 1000000u) + (uint32_t)mac_seconds_set;
}

/* ---- the parameter RAM: /mac/pram/<machine>.bin ---- */

#define PRAM_MAGIC 0x52504D46u   /* "FMPR" */

static void pram_path(char *path, size_t n) {
    snprintf(path, n, MAC_DIR "/pram/%s.bin", ui_machine ? ui_machine->id : "mac");
}

bool mh_pram_load(uint8_t *p, int n) {
    char path[64];
    pram_path(path, sizeof path);
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) return false;
    uint32_t head[2];
    UINT got = 0, got2 = 0;
    bool ok = f_read(&f, head, 8, &got) == FR_OK && got == 8 && head[0] == PRAM_MAGIC &&
              f_read(&f, p, (UINT)n, &got2) == FR_OK && got2 == (UINT)n;
    f_close(&f);
    if (ok) {
        /* the clock goes on from the time it was saved at (no battery clock) */
        uint32_t now = mh_mac_seconds();
        if (head[1] > now) mac_seconds_set += (int32_t)(head[1] - now);
        mh_log("PRAM: %s", path);
    }
    return ok;
}

void mh_pram_save(const uint8_t *p, int n, uint32_t mac_seconds) {
    char path[64];
    pram_path(path, sizeof path);
    f_mkdir(MAC_DIR "/pram");
    FIL f;
    if (f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
    uint32_t head[2] = {PRAM_MAGIC, mac_seconds};
    UINT w;
    f_write(&f, head, 8, &w);
    f_write(&f, p, (UINT)n, &w);
    f_close(&f);
}

void main_zap_pram(void) {
    char path[64];
    pram_path(path, sizeof path);
    f_unlink(path);
}

/* ---- messages ---- */

void mh_log(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

void mh_message(const char *title, const char *text) {
    mh_log("[%s] %s", title, text);
    ui_message(title, text);
}

/* ---- what goes on between the Mac's ticks ---- */

static bool defaults_restored;   /* Del at power-on: told once the Mac runs */
static uint64_t busy_us, idle_us, last_exit_us;
static uint32_t stat_t0_ms, stat_ticks0;
static float load_pct, ticks_per_s, speed_x;
static uint32_t stat_sub0;

void main_poll(void) {
    frank_watchdog_feed();
    frank_crumb_tick();
    frank_console_poll(NULL, NULL);
    frank_prof_dump_if_done();
    input_poll();
    input_service();
    disk_service(false);
    if (settings_dvi_check()) {   /* Del at power-on: the defaults, the sound to the board's output */
        defaults_restored = true;
        sound_init(settings.sound);
        sound_set_volume(settings.volume);
        mh_ctl.speed = (int8_t)settings.speed;
    }
#ifdef MAC_TEST_BOOTSEL_S
    /* a bench image without a console (the USB host one): back to BOOTSEL
     * by itself, the next image can be loaded with nobody at the board;
     * from here, so a menu left open does not keep it */
    if (to_ms_since_boot(get_absolute_time()) > MAC_TEST_BOOTSEL_S * 1000u) {
        disk_service(true);
        frank_reboot_clean(true);
    }
#endif
}

void mh_service(void) {
    uint64_t now = time_us_64();
    if (last_exit_us) busy_us += now - last_exit_us;
    main_poll();
    int h = input_hotkey();
    if (h >= 0) {
        frank_crumb(CRUMB_MENU, (uint32_t)h);
        ui_hotkey(h);
        frank_crumb(CRUMB_RUN, 0);
    }
    uint32_t ms = to_ms_since_boot(get_absolute_time());
    static bool boot_done;
    if (!boot_done && ms > 10000) {   /* the clocks went through a start */
        boot_done = true;
        speed_boot_done();
    }
    if (defaults_restored) {
        defaults_restored = false;
        ui_message("Defaults restored", "Del was held at power-on: the picture is DVI and every setting is back "
                                        "to its default (the clocks from the next start). The machine and its "
                                        "disks stay as they were.");
    }
    if (ms - stat_t0_ms >= 2000) {
        float secs = (float)(ms - stat_t0_ms) / 1000.0f;
        uint64_t tot = busy_us + idle_us;
        load_pct = tot ? 100.0f * (float)busy_us / (float)tot : 0;
        ticks_per_s = (float)(mh_stat_ticks - stat_ticks0) * 1000.0f / (float)(ms - stat_t0_ms);
        busy_us = idle_us = 0;
        stat_t0_ms = ms;
        stat_ticks0 = mh_stat_ticks;
        /* the Mac's time against real time: 16 sub-ticks a 60.15 Hz tick */
        speed_x = (float)(mh_stat_subticks - stat_sub0) / (16.0f * 60.14742f * secs);
        stat_sub0 = mh_stat_subticks;
    }
    last_exit_us = time_us_64();
    idle_us += last_exit_us - now;
}

/* ---- core 0's stack: painted at boot, its deepest use read back (stat) ---- */

#define STACK_PAINT 0x5AC75AC7u
extern uint32_t __StackBottom[], __StackTop[];

static void __attribute__((noinline)) stack_paint(void) {
    uint32_t *p = __StackBottom;
    uint32_t *end = (uint32_t *)((uintptr_t)__builtin_frame_address(0) - 256);   /* well below this frame */
    while (p < end) *p++ = STACK_PAINT;
}

static unsigned stack_used(void) {
    const uint32_t *p = __StackBottom;
    while (p < __StackTop && *p == STACK_PAINT) p++;
    return (unsigned)((const uint8_t *)__StackTop - (const uint8_t *)p);
}

/* ---- the console ---- */

static void cmd_stat(const char *args) {
    (void)args;
    const char *paths[MH_DISKS];
    int n = disk_list(paths, NULL, MH_DISKS);
    printf("machine %s, %.1f ticks/s, CPU busy %.0f%%, speed %.2fx (setting %d)\n", ui_machine ? ui_machine->id : "-",
           (double)ticks_per_s, (double)load_pct, (double)speed_x, mh_ctl.speed);
    printf("frames %lu, sound %s (dropped %lu), disk reads %lu writes %lu flushes %lu errors %lu\n",
           (unsigned long)display_frames(), sound_output_name(), (unsigned long)sound_dropped,
           (unsigned long)disk_reads, (unsigned long)disk_writes, (unsigned long)disk_flushes,
           (unsigned long)disk_errors);
    for (int i = 0; i < n; i++) printf("disk: %s\n", paths[i]);
    {
        const uint8_t *fb;
        int w, h, d, st;
        display_info(&fb, &w, &h, &d, &st);
        extern volatile uint32_t display_line_max_cyc;
        printf("screen %dx%d, %d bpp, stride %d, at %p; line drawn in %lu us at most\n", w, h, 1 << d, st, fb,
               (unsigned long)(display_line_max_cyc / 504));
        display_line_max_cyc = 0;
    }
    printf("SRAM free %u, PSRAM free %u\n", (unsigned)frank_sram_free(), (unsigned)frank_psram_free());
    printf("stack used: core 0 %u of %u, core 1 %u\n", stack_used(),
           (unsigned)((uint8_t *)__StackTop - (uint8_t *)__StackBottom), frank_core1_stack_used());
    printf("OK stat\n");
}

static void cmd_mount(const char *args) {
    while (*args == ' ') args++;
    printf(disk_mount(args, false) ? "OK mount\n" : "ERR mount\n");
}

static void cmd_machine(const char *args) {
    while (*args == ' ') args++;
    if (!*args) {
        for (int i = 0; i < mh_machine_count; i++)
            printf("%c %-12s %s%s\n", ui_machine == &mh_machines[i] ? '*' : ' ', mh_machines[i].id,
                   mh_machines[i].name, ui_rom_available(&mh_machines[i]) ? "" : " (no ROM)");
        printf("OK machine\n");
        return;
    }
    for (int i = 0; i < mh_machine_count; i++)
        if (!strcmp(mh_machines[i].id, args)) {
            snprintf(settings.machine, sizeof settings.machine, "%s", args);
            /* its own boot disks: the defaults for it */
            memset(settings.disks, 0, sizeof settings.disks);
            settings_save();
            printf("OK machine (restarting)\n");
            disk_service(true);
            sleep_ms(100);
            frank_reboot_clean(false);
        }
    printf("ERR machine: no %s\n", args);
}

static void cmd_set(const char *args) {
    /* "set speed N" / "set sound N" / "set screen N" / "set cpu|psram|flash MHZ" (from the next
     * start) / "set disk0 PATH" */
    char k[16] = {0};
    int n = 0;
    while (*args == ' ') args++;
    while (*args && *args != ' ' && n < 15) k[n++] = *args++;
    while (*args == ' ') args++;
    if (!strcmp(k, "speed")) {
        settings.speed = atoi(args);
        mh_ctl.speed = (int8_t)settings.speed;
    } else if (!strcmp(k, "sound")) {
        settings.sound = atoi(args);
        sound_init(settings.sound);
    } else if (!strcmp(k, "screen")) {
        settings.compact_screen = atoi(args);
        display_set_compact_mode(settings.compact_screen);
    } else if (!strcmp(k, "cpu") || !strcmp(k, "psram") || !strcmp(k, "flash")) {
        /* MHz: one of the steps; from the next start */
        const uint16_t *mhz = k[0] == 'c' ? speed_cpu_mhz : k[0] == 'p' ? speed_psram_mhz : speed_flash_mhz;
        int n = k[0] == 'c' ? CPU_STEPS : k[0] == 'p' ? speed_psram_steps() : speed_flash_steps();
        int *dst = k[0] == 'c' ? &settings.cpu : k[0] == 'p' ? &settings.psram : &settings.flash;
        int i = 0;
        while (i < n && mhz[i] != atoi(args)) i++;
        if (i == n) {
            printf("ERR set: %s takes one of", k);
            for (i = 0; i < n; i++) printf(" %u", mhz[i]);
            printf(" MHz\n");
            return;
        }
        *dst = i;
    } else if (!strncmp(k, "disk", 4) && k[4] >= '0' && k[4] < '0' + SETTINGS_DISKS) {
        snprintf(settings.disks[k[4] - '0'], DISK_PATH_MAX, "%s", args);
    } else {
        printf("ERR set: speed|sound|screen|cpu|psram|flash|diskN\n");
        return;
    }
    settings_save();
    printf("OK set\n");
}

static void cmd_reset(const char *args) {
    (void)args;
    mh_ctl.reset = true;
    printf("OK reset\n");
}

static void cmd_shot(const char *args) {
    (void)args;
    display_shot();
}

static void cmd_menu(const char *args) {
    /* opens a menu as F11/F12 would (the console's keys then drive it) */
    input_hid_key(args[0] && strstr(args, "disk") ? 0x44 : 0x45, true);
    printf("OK menu\n");
}

/* ---- core 1: the picture ---- */

static void core1_main(void) {
    display_start_core1();
    for (;;) __wfe();
}

/* the disks a machine starts with when none are set: the first found */
static void default_disks(const mh_machine_t *m) {
    static const char *compact_old[] = {MAC_DISK_DIR "/System1.1/System 1.1 Disk.img",
                                        MAC_DISK_DIR "/System2.0/System 2.0 Disk.img", NULL};
    static const char *plus[] = {MAC_DISK_DIR "/System6.0.8.dsk", MAC_DISK_DIR "/System6.0.8-small.hfv",
                                 MAC_DISK_DIR "/System7.1.1.dsk", NULL};
    static const char *color[] = {MAC_DISK_DIR "/System7.5.5.dsk", MAC_DISK_DIR "/System7.5.3.dsk",
                                  MAC_DISK_DIR "/System7.1.1.dsk", MAC_DISK_DIR "/System6.0.8.dsk", NULL};
    const char **list = m->ram_kb <= 512 ? compact_old : m->depth ? color : plus;
    for (int i = 0; list[i]; i++) {
        FILINFO fi;
        if (f_stat(list[i], &fi) == FR_OK) {
            snprintf(settings.disks[0], DISK_PATH_MAX, "%s", list[i]);
            return;
        }
    }
}

int main(void) {
    stack_paint();
    frank_init(FW_NAME, FW_VERSION);
    frank_crumb(CRUMB_BOOT, 0);
    mac_seconds_at_boot = build_mac_seconds();
    frank_console_add("stat", cmd_stat, "the machine, speed, sound, disks, memory");
    frank_console_add("mount", cmd_mount, "mount PATH: a disk image into the Mac");
    frank_console_add("machine", cmd_machine, "machine [ID]: list, or switch (restarts)");
    frank_console_add("set", cmd_set, "set speed|sound|screen|cpu|psram|flash|diskN VALUE (kept on the card)");
    frank_console_add("reset", cmd_reset, "the Mac's reset switch");
    frank_console_add("shot", cmd_shot, "the frame as shown, the menus on it (tools/shot.py makes a PNG)");
    frank_console_add("menu", cmd_menu, "menu [disk]: opens the settings (or disks) menu");

    /* the settings first: the clocks they choose come before everything
     * that sets its dividers from them (the video, the sound); a hang at
     * them restarts, and speed_apply goes back to the defaults */
    frank_crumb(CRUMB_SD, 0);
    FRESULT sd = frank_sd_mount();
    settings_defaults();
    if (sd == FR_OK) settings_load();
    frank_watchdog_start(4000);
    speed_apply();

    display_init();
    frank_launch_core1(core1_main);
    input_init();

    /* a white screen until the Mac draws: the menus need one under them;
     * the welcome screen over it while the board starts the Mac */
    static uint8_t white_row[128];
    mh_display_set(white_row, 512, 342, 0, 0);
    ui_welcome(64);
    sound_init(settings.sound);
    sound_set_volume(settings.volume);
    display_set_compact_mode(settings.compact_screen);
    mh_ctl.speed = (int8_t)settings.speed;
    frank_boot_ok();

    if (sd != FR_OK) {
        for (;;)
            ui_message("No card", "The microSD card did not answer. Put a FAT32 or exFAT card in "
                                  "with the ROMs in /mac/roms and disk images in /mac/disks, then "
                                  "restart the board.");
    }

    const mh_machine_t *m = NULL;
    for (int i = 0; i < mh_machine_count; i++)
        if (!strcmp(mh_machines[i].id, settings.machine)) m = &mh_machines[i];
    while (!m || !ui_rom_available(m)) {
        m = ui_pick_machine(!m                                ? "Choose a Macintosh:"
                            : !display_fits(m->width, m->height) ? "The last one's screen is too big here. Choose:"
                                                                  : "No ROM on the card for the last one. Choose:");
        if (m) {
            snprintf(settings.machine, sizeof settings.machine, "%s", m->id);
            settings_save();
        }
    }
    ui_machine = m;
    ui_welcome(128);

    bool any = false;
    for (int i = 0; i < SETTINGS_DISKS; i++) any |= settings.disks[i][0] != 0;
    if (!any) {
        default_disks(m);
        settings_save();
    }
    for (int i = 0; i < SETTINGS_DISKS; i++)
        if (settings.disks[i][0]) disk_mount(settings.disks[i], false);
    ui_welcome(192);

    /* the machine's 68k core and data into the SRAM overlay (mac_overlay.ld) */
    extern char __mvfast_start[];
    memcpy(__mvfast_start, m->load_start, (size_t)(m->load_stop - m->load_start));
    mh_log("frank-mac: %s (%u bytes in SRAM)", m->name, (unsigned)(m->load_stop - m->load_start));
    ui_welcome_done(white_row, 512, 342);   /* its SRAM the Mac's */
    frank_crumb(CRUMB_RUN, 0);
    m->run();

    disk_service(true);
    if (!mh_stat_ticks) {   /* it could not start: another one, or the board would come back to the same message */
        mh_log("machine %s did not start: SRAM free %u, PSRAM free %u", m->id, (unsigned)frank_sram_free(), (unsigned)frank_psram_free());
        const mh_machine_t *o = ui_pick_machine("That one does not start on this board. Choose:");
        if (o) {
            snprintf(settings.machine, sizeof settings.machine, "%s", o->id);
            memset(settings.disks, 0, sizeof settings.disks);   /* (its own start-up disks) */
            settings_save();
        }
        frank_reboot_clean(false);
    }
    /* the Mac was switched off */
    ui_message("Switched off", "The Macintosh was switched off. Enter restarts it.");
    frank_reboot_clean(false);
}
