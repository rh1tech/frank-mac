/*
 * frank-mac — the menus, drawn over the Mac's screen as the Mac's own
 * windows (ui_draw.c on display.c's overlay):
 *   F12  settings: categories at the left (the machine, sound, keyboard,
 *        mouse, screen, disks, about), their items at the right
 *   F11  disks: the card's /mac/disks, mounted into the running Mac
 * The Mac waits while a menu is open. And the welcome screen, shown while
 * the board starts the Mac.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "disk.h"
#include "display.h"
#include "frank/platform.h"
#include "frank/storage.h"
#include "hardware/clocks.h"
#include "input.h"
#include "machost.h"
#include "pico/stdlib.h"
#include "settings.h"
#include "sound.h"
#include "speed.h"
#include "ui_draw.h"

/* HID usages the menus read */
#define K_ENTER 0x28
#define K_ESC 0x29
#define K_BS 0x2A
#define K_TAB 0x2B
#define K_SPACE 0x2C
#define K_HOME 0x4A
#define K_END 0x4D
#define K_RIGHT 0x4F
#define K_LEFT 0x50
#define K_DOWN 0x51
#define K_UP 0x52
#define K_PGUP 0x4B
#define K_PGDN 0x4E
#define K_KPENTER 0x58
#define K_F11 0x44
#define K_F12 0x45

/* the welcome screen's foot and the settings' About */
#define MAC_COPYRIGHT MG_CH_COPYRIGHT " 2026 Mikhail Matveev, https://rh1.tech"
#define MAC_SOURCE_URL "https://github.com/rh1tech/frank-mac"

const mh_machine_t *ui_machine;   /* the one running (or chosen) */
static bool rom_ok[32];
static bool rom_scanned;

static bool drawn;   /* a picture drawn and not shown yet */
static int canvas_w = UID_WIN_W, canvas_h = UID_WIN_H;

/* the canvas for the next picture */
static mac_canvas_t *begin(int w, int h) {
    mac_canvas_t *c = display_overlay_canvas(w, h);
    mg_target(c);
    canvas_w = c->w, canvas_h = c->h;
    drawn = true;
    return c;
}

/* ---- the keyboard and the mouse ---- */

enum { EV_KEY, EV_CLICK, EV_MOVE };
typedef struct {
    int kind;
    int key;     /* EV_KEY: its HID usage */
    int x, y;    /* the pointer, on the canvas */
    bool dbl;    /* EV_CLICK: the second of a double click */
} ev_t;

static int ptr_x = UID_WIN_W / 2, ptr_y = UID_WIN_H / 2;
static uint32_t last_click_ms;
static int last_click_x = -100, last_click_y;

#define DCLICK_MS 450

/* the next key, click (or, moves, a move of the pointer), the picture drawn
 * shown first; everything else kept going meanwhile */
static ev_t wait_event(bool moves) {
    if (ptr_x >= canvas_w) ptr_x = canvas_w - 1;
    if (ptr_y >= canvas_h) ptr_y = canvas_h - 1;
    display_overlay_pointer(ptr_x, ptr_y);
    if (drawn) display_overlay_flush();
    drawn = false;
    for (;;) {
        main_poll();
        int h = input_hotkey();
        if (h == K_F11 || h == K_F12) return (ev_t){EV_KEY, h, ptr_x, ptr_y, false};
        int k = input_menu_key();
        if (k >= 0) return (ev_t){EV_KEY, k == K_KPENTER ? K_ENTER : k, ptr_x, ptr_y, false};
        int dx, dy, wheel, presses, releases;
        bool down;
        if (input_menu_mouse(&dx, &dy, &wheel, &presses, &releases, &down)) ptr_x = dx, ptr_y = dy;
        else ptr_x += dx, ptr_y += dy;
        ptr_x = ptr_x < 0 ? 0 : ptr_x >= canvas_w ? canvas_w - 1 : ptr_x;
        ptr_y = ptr_y < 0 ? 0 : ptr_y >= canvas_h ? canvas_h - 1 : ptr_y;
        if (dx || dy) display_overlay_pointer(ptr_x, ptr_y);
        if (presses) {
            uint32_t now = to_ms_since_boot(get_absolute_time());
            bool dbl = presses > 1 || (now - last_click_ms < DCLICK_MS && abs(ptr_x - last_click_x) < 5 &&
                                       abs(ptr_y - last_click_y) < 5);
            last_click_ms = dbl ? 0 : now;   /* a third click starts again */
            last_click_x = ptr_x, last_click_y = ptr_y;
            return (ev_t){EV_CLICK, 0, ptr_x, ptr_y, dbl};
        }
        if (wheel) return (ev_t){EV_KEY, wheel > 0 ? K_UP : K_DOWN, ptr_x, ptr_y, false};
        if (moves && (dx || dy)) return (ev_t){EV_MOVE, 0, ptr_x, ptr_y, false};
        sleep_ms(5);
    }
}

/* a list's next key: the keyboard's, or what a click means there (a row
 * chosen: -1, the list to be drawn again; a double click: the row chosen
 * and Enter; a button: its key) */
static int list_key(int *sel, int n_rows, const int *button_keys, int n_buttons) {
    for (;;) {
        ev_t e = wait_event(false);
        if (e.kind == EV_KEY) return e.key;
        int h = uid_hit(e.x, e.y);
        if (h >= UID_HIT_ROW(0) && h < UID_HIT_ROW(n_rows)) {
            *sel = h - UID_HIT_ROW(0);
            return e.dbl ? K_ENTER : -1;
        }
        if (h >= UID_HIT_BUTTON(0) && h < UID_HIT_BUTTON(n_buttons)) return button_keys[h - UID_HIT_BUTTON(0)];
        switch (h) {
        case UID_HIT_CLOSE: return K_ESC;
        case UID_HIT_SCROLL_UP: return K_UP;
        case UID_HIT_SCROLL_DOWN: return K_DOWN;
        case UID_HIT_PAGE_UP: return K_PGUP;
        case UID_HIT_PAGE_DOWN: return K_PGDN;
        }
    }
}

/* dir/name into out (DISK_PATH_MAX), the name cut to fit */
static void join(char *out, const char *dir, const char *name) {
    size_t a = strnlen(dir, DISK_PATH_MAX - 2), b = strlen(name);
    if (a + 1 + b > DISK_PATH_MAX - 1) b = DISK_PATH_MAX - 1 - a - 1;
    memcpy(out, dir, a);
    out[a] = '/';
    memcpy(out + a + 1, name, b);
    out[a + 1 + b] = 0;
}

static const char *base_name(const char *path) {
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}

/* ---- ROMs: which machines can run ---- */

static void scan_roms(void) {
    FFDIR d;
    FILINFO fi;
    memset(rom_ok, 0, sizeof rom_ok);
    if (f_opendir(&d, MAC_ROM_DIR) != FR_OK) return;
    while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
        if (fi.fattrib & AM_DIR) continue;
        char path[300];
        snprintf(path, sizeof path, MAC_ROM_DIR "/%s", fi.fname);
        FIL f;
        uint8_t h[4];
        UINT got;
        if (f_open(&f, path, FA_READ) != FR_OK) continue;
        if (f_read(&f, h, 4, &got) == FR_OK && got == 4) {
            uint32_t s = (uint32_t)h[0] << 24 | h[1] << 16 | h[2] << 8 | h[3];
            for (int m = 0; m < mh_machine_count && m < 32; m++)
                for (int i = 0; i < 3; i++)
                    if (mh_machines[m].rom_sums[i] && mh_machines[m].rom_sums[i] == s &&
                        f_size(&f) >= mh_machines[m].rom_size)
                        rom_ok[m] = true;
        }
        f_close(&f);
    }
    f_closedir(&d);
    rom_scanned = true;
}

static bool rom_present(const mh_machine_t *m) {
    if (!rom_scanned) scan_roms();
    int i = (int)(m - mh_machines);
    return i >= 0 && i < 32 && rom_ok[i];
}

/* its ROM on the card, and its screen one the output shows whole */
bool ui_rom_available(const mh_machine_t *m) { return rom_present(m) && display_fits(m->width, m->height); }

/* ---- the machine list ---- */

/* returns the machine picked, NULL for none (Esc) */
static const mh_machine_t *choose_machine(const char *why) {
    static uid_row_t rows[UID_LIST_ROWS];
    static const uid_button_t buttons[] = {
        {"Start", "Enter", true, false},
        {"Cancel", "Esc", false, false},
    };
    int sel = ui_machine ? (int)(ui_machine - mh_machines) : 0, top = 0;
    for (;;) {
        if (sel < top) top = sel;
        if (sel >= top + UID_LIST_ROWS) top = sel - UID_LIST_ROWS + 1;
        for (int i = 0; i < UID_LIST_ROWS && top + i < mh_machine_count; i++) {
            const mh_machine_t *m = &mh_machines[top + i];
            bool rom = rom_present(m), fits = display_fits(m->width, m->height);
            rows[i] = (uid_row_t){m->name, !rom ? "no ROM" : !fits ? "not on this output" : m->systems,
                                  UID_ICON_NONE, m == ui_machine, false, !rom || !fits};
        }
        const mh_machine_t *s = &mh_machines[sel];
        char status[96];
        if (!rom_present(s))
            snprintf(status, sizeof status, "Its ROM is not in %s on the card.", MAC_ROM_DIR);
        else if (!display_fits(s->width, s->height))
            snprintf(status, sizeof status, "Its %dx%d screen is bigger than the %s output's.", s->width, s->height,
                     display_backend());
        else
            snprintf(status, sizeof status, "%d KB of memory, %dx%d, %d colours. Starting restarts the board.",
                     s->ram_kb, s->width, s->height, 1 << (1 << s->depth));
        uid_list_t v = {
            .title = "Choose a Macintosh",
            .note = why ? why : "The ROMs on the card (" MAC_ROM_DIR ") say which can start.",
            .rows = rows,
            .n_rows = mh_machine_count,
            .top = top,
            .sel = sel,
            .buttons = buttons,
            .n_buttons = 2,
            .status = status,
        };
        begin(UID_WIN_W, UID_WIN_H);
        uid_list(&v);
        static const int keys[] = {K_ENTER, K_ESC};
        int k = list_key(&sel, mh_machine_count, keys, 2);
        if (k == K_UP && sel > 0) sel--;
        else if (k == K_DOWN && sel < mh_machine_count - 1) sel++;
        else if (k == K_HOME || k == K_PGUP) sel = 0;
        else if (k == K_END || k == K_PGDN) sel = mh_machine_count - 1;
        else if (k == K_ESC || k == K_F12 || k == K_F11) return NULL;
        else if (k == K_ENTER && ui_rom_available(s)) return s;
    }
}

/* ---- the disk browser ---- */

#define MAX_ENTRIES 128
typedef struct {
    char name[128];
    bool dir;
    uint32_t kb;
} entry_t;

static entry_t *entries;   /* in PSRAM: the listing */
static int n_entries;
static char cwd[DISK_PATH_MAX] = MAC_DISK_DIR;

static int cmp_entry(const void *a, const void *b) {
    const entry_t *x = a, *y = b;
    if (x->dir != y->dir) return x->dir ? -1 : 1;
    return strcasecmp(x->name, y->name);
}

static bool is_image(const char *n) {
    const char *dot = strrchr(n, '.');
    if (!dot) return true;   /* Mac archives often name images without one */
    static const char *ext[] = {".dsk", ".img", ".image", ".hfv", ".hda", ".hfs", ".dc42", ".diskcopy",
                                ".iso", ".toast", ".cdr", ".po"};
    for (unsigned i = 0; i < sizeof ext / sizeof ext[0]; i++)
        if (!strcasecmp(dot, ext[i])) return true;
    return false;
}

static void list_dir(void) {
    if (!entries) entries = frank_psram_malloc(sizeof(entry_t) * MAX_ENTRIES);
    n_entries = 0;
    if (!entries) return;
    FFDIR d;
    FILINFO fi;
    if (strcmp(cwd, MAC_DISK_DIR) != 0) {
        snprintf(entries[0].name, sizeof entries[0].name, "..");
        entries[0].dir = true;
        n_entries = 1;
    }
    if (f_opendir(&d, cwd) != FR_OK) return;
    while (n_entries < MAX_ENTRIES && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
        if (fi.fname[0] == '.') continue;
        bool dir = (fi.fattrib & AM_DIR) != 0;
        if (!dir && !is_image(fi.fname)) continue;
        entry_t *e = &entries[n_entries++];
        strncpy(e->name, fi.fname, sizeof e->name - 1);
        e->name[sizeof e->name - 1] = 0;
        e->dir = dir;
        e->kb = (uint32_t)(fi.fsize / 1024);
    }
    f_closedir(&d);
    int skip = n_entries && !strcmp(entries[0].name, "..") ? 1 : 0;
    qsort(entries + skip, (size_t)(n_entries - skip), sizeof(entry_t), cmp_entry);
}

static bool in_boot_list(const char *path) {
    for (int i = 0; i < SETTINGS_DISKS; i++)
        if (!strcmp(settings.disks[i], path)) return true;
    return false;
}

static void boot_list_toggle(const char *path) {
    for (int i = 0; i < SETTINGS_DISKS; i++)
        if (!strcmp(settings.disks[i], path)) {
            settings.disks[i][0] = 0;
            settings_save();
            return;
        }
    for (int i = 0; i < SETTINGS_DISKS; i++)
        if (!settings.disks[i][0]) {
            snprintf(settings.disks[i], DISK_PATH_MAX, "%s", path);
            settings_save();
            return;
        }
}

static void size_text(char *buf, size_t n, uint32_t kb) {
    if (kb >= 10 * 1024) snprintf(buf, n, "%lu MB", (unsigned long)((kb + 512) / 1024));
    else snprintf(buf, n, "%lu K", (unsigned long)kb);
}

static void disk_menu(void) {
    static uid_row_t rows[UID_LIST_ROWS];
    static char sizes[UID_LIST_ROWS][16];
    int sel = 0, top = 0;
    list_dir();
    for (;;) {
        if (sel < top) top = sel;
        if (sel >= top + UID_LIST_ROWS) top = sel - UID_LIST_ROWS + 1;
        for (int i = 0; i < UID_LIST_ROWS && top + i < n_entries; i++) {
            entry_t *e = &entries[top + i];
            char path[DISK_PATH_MAX];
            join(path, cwd, e->name);
            sizes[i][0] = 0;
            if (!e->dir) size_text(sizes[i], sizeof sizes[i], e->kb);
            rows[i] = (uid_row_t){e->name, sizes[i], e->dir ? UID_ICON_FOLDER : UID_ICON_DISK,
                                  !e->dir && disk_is_mounted(path), !e->dir && in_boot_list(path), false};
        }
        bool on_dir = n_entries && entries[sel].dir;
        char sel_path[DISK_PATH_MAX] = "";
        if (n_entries) join(sel_path, cwd, entries[sel].name);
        bool mounted = n_entries && !on_dir && disk_is_mounted(sel_path);
        const uid_button_t buttons[] = {
            {on_dir ? "Open" : "Insert", "Enter", true, !n_entries || mounted},
            {in_boot_list(sel_path) ? "Not at Power-on" : "At Power-on", "Space", false, !n_entries || on_dir},
            {"Up a Folder", "Backspace", false, !strcmp(cwd, MAC_DISK_DIR)},
            {"Done", "Esc", false, false},
        };
        const char *mounted_paths[MH_DISKS];
        int nm = disk_list(mounted_paths, NULL, MH_DISKS);
        char note[32];
        snprintf(note, sizeof note, "In the Mac: %d of %d", nm, MH_DISKS);
        uid_list_t v = {
            .title = "Disks",
            .place = strcmp(cwd, MAC_DISK_DIR) ? base_name(cwd) : "disks",
            .note = note,
            .rows = rows,
            .n_rows = n_entries,
            .top = top,
            .sel = sel,
            .buttons = buttons,
            .n_buttons = 4,
            .status = MG_CH_CHECK " in the Mac    " MG_CH_DIAMOND " inserted at power-on",
            .empty = "No disk images here",
        };
        begin(UID_WIN_W, UID_WIN_H);
        uid_list(&v);
        static const int keys[] = {K_ENTER, K_SPACE, K_BS, K_ESC};
        int k = list_key(&sel, n_entries, keys, 4);
        if (k == K_ESC || k == K_F11 || k == K_F12) return;
        if (k == K_UP && sel > 0) sel--;
        else if (k == K_DOWN && sel < n_entries - 1) sel++;
        else if (k == K_PGUP) sel = sel > UID_LIST_ROWS ? sel - UID_LIST_ROWS : 0;
        else if (k == K_PGDN) sel = sel + UID_LIST_ROWS < n_entries ? sel + UID_LIST_ROWS : n_entries - 1;
        else if (k == K_HOME) sel = 0;
        else if (k == K_END) sel = n_entries ? n_entries - 1 : 0;
        else if (k == K_BS || k == K_LEFT || ((k == K_ENTER || k == K_RIGHT) && on_dir)) {
            if (k == K_BS || k == K_LEFT || !strcmp(entries[sel].name, "..")) {
                char *s = strrchr(cwd, '/');
                if (!s || !strcmp(cwd, MAC_DISK_DIR)) continue;
                *s = 0;
            } else {
                char sub[DISK_PATH_MAX];
                join(sub, cwd, entries[sel].name);
                memcpy(cwd, sub, sizeof cwd);
            }
            sel = top = 0;
            list_dir();
        } else if ((k == K_ENTER || k == K_SPACE) && n_entries && !on_dir) {
            if (k == K_SPACE) boot_list_toggle(sel_path);
            else if (!mounted && disk_mount(sel_path, false)) return;
        }
    }
}

/* ---- the settings ---- */

enum { C_MACHINE, C_SOUND, C_KEYBOARD, C_MOUSE, C_SCREEN, C_CLOCKS, C_DISKS, C_ABOUT, C_COUNT };
static const char *const cat_names[C_COUNT] = {"Machine", "Sound",  "Keyboard", "Mouse",
                                               "Screen",  "Clocks", "Disks",    "About"};

/* what an item does when changed (dir -1 / +1) or pressed (dir 0) */
enum {
    A_NONE, A_MACHINE, A_SPEED, A_INTERRUPT, A_RESET, A_ZAP, A_SOUND, A_VOLUME, A_KEYBOARD, A_MOUSE,
    A_INVERT, A_SCREEN, A_DISKS, A_CPU, A_PSRAM, A_FLASH, A_RESTART,
};

/* ---- the choices: their options, which is chosen, choosing one ---- */

static const char *const speed_opts[] = {"1x (real time)", "2x", "4x", "8x", "16x", "32x", "As fast as it goes"};
static const char *const sound_opts[] = {"Auto", "I2S DAC", "HDMI", "PWM", "Off"};
static const char *const keyboard_opts[] = {"Mac: Alt is Option", "PC: Alt is Command"};
static const char *const mouse_opts[] = {"Half speed", "As it moves", "Double speed"};
static const char *const invert_opts[] = {"Off", "Up and down", "Left and right", "Both"};
static const char *const screen_opts[] = {"Doubled on 1024x768", "As it is on 640x480"};

static int choice_opts(int a, const char *const **opts) {
#define OPTS(x) (*opts = (x), (int)(sizeof(x) / sizeof(x)[0]))
    switch (a) {
    case A_SPEED: return OPTS(speed_opts);
    case A_SOUND: return OPTS(sound_opts);
    case A_KEYBOARD: return OPTS(keyboard_opts);
    case A_MOUSE: return OPTS(mouse_opts);
    case A_INVERT: return OPTS(invert_opts);
    case A_SCREEN: return OPTS(screen_opts);
    case A_CPU: return OPTS(speed_cpu_names);
    case A_PSRAM: *opts = speed_psram_names; return speed_psram_steps();
    case A_FLASH: *opts = speed_flash_names; return speed_flash_steps();
    }
#undef OPTS
    *opts = NULL;
    return 0;
}

static int choice_get(int a) {
    switch (a) {
    case A_SPEED: return settings.speed < 0 ? 6 : settings.speed;
    case A_SOUND: return settings.sound;
    case A_KEYBOARD: return settings.pc_keyboard ? 1 : 0;
    case A_MOUSE: return settings.mouse;
    case A_INVERT: return settings.mouse_invert & 3;
    case A_SCREEN: return settings.compact_screen ? 1 : 0;
    case A_CPU: return settings.cpu;
    case A_PSRAM: return settings.psram;
    case A_FLASH: return settings.flash;
    }
    return 0;
}

static void choice_set(int a, int v) {
    switch (a) {
    case A_SPEED:
        settings.speed = v == 6 ? -1 : v;
        mh_ctl.speed = (int8_t)settings.speed;
        break;
    case A_SOUND:
        if (v != settings.sound) {
            settings.sound = v;
            sound_init(settings.sound);
        }
        break;
    case A_KEYBOARD: settings.pc_keyboard = v != 0; break;
    case A_MOUSE: settings.mouse = v; break;
    case A_INVERT: settings.mouse_invert = v; break;
    case A_SCREEN:
        if (v != settings.compact_screen) {
            settings.compact_screen = v;
            display_set_compact_mode(settings.compact_screen);
        }
        break;
    case A_CPU: settings.cpu = v; break;
    case A_PSRAM: settings.psram = v; break;
    case A_FLASH: settings.flash = v; break;
    }
}

static const char *choice_name(int a) {
    const char *const *o;
    int n = choice_opts(a, &o);
    int v = choice_get(a);
    return n && v >= 0 && v < n ? o[v] : "-";
}

typedef struct {
    uid_item_t item;
    int action;
    const char *help;
} item_t;

static char txt[UID_MAX_ITEMS][48];   /* the items' values made up */

/* a category's items as they are now */
static int make_items(int cat, item_t *it) {
    int n = 0;
#define ADD(label, kind, value, act, help)                                   \
    do {                                                                     \
        const char *v_ = (value);                                            \
        it[n] = (item_t){{label, kind, v_, 0, 0, false, false, false}, act, help};         \
        n++;                                                                 \
    } while (0)
    switch (cat) {
    case C_MACHINE:
        ADD("Model:", UID_CHOICE, ui_machine ? ui_machine->name : "-", A_MACHINE,
            "The list of Macintosh models. Another model restarts the board; the ROMs on the card say "
            "which can start.");
        ADD("Speed:", UID_CHOICE, choice_name(A_SPEED), A_SPEED,
            "Above 1x only the Mac's processor runs faster: its clock and its sound keep real time.");
        ADD("", UID_ACTION, "Interrupt", A_INTERRUPT,
            "The programmer's switch: into a debugger, if the Mac has one (MacsBug).");
        ADD("", UID_ACTION, "Reset", A_RESET, "The reset switch: the Mac starts again, its disks stay in.");
        ADD("", UID_ACTION, "Zap PRAM and Restart", A_ZAP,
            "The Mac's own settings (its parameter RAM: the startup disk, the sound, the desk) back to the "
            "defaults; the board restarts.");
        break;
    case C_SOUND:
        ADD("Output:", UID_CHOICE, choice_name(A_SOUND), A_SOUND,
            "Where the sound goes. Auto: the board's own DAC; HDMI: in the cable (the picture then HDMI, not DVI).");
        it[n] = (item_t){{"Volume:", UID_RANGE, NULL, 8, 8 - settings.volume, false, false, false}, A_VOLUME,
                         "The master volume."};
        n++;
        ADD("Playing on:", UID_INFO, sound_output_name(), A_NONE, "Where the sound goes now.");
        break;
    case C_KEYBOARD:
        ADD("Layout:", UID_CHOICE, choice_name(A_KEYBOARD), A_KEYBOARD,
            settings.pc_keyboard ? "A PC keyboard: Alt is the Command key, Win the Option key."
                                 : "A Mac keyboard: Option and Command where the Mac has them.");
        ADD("F12:", UID_INFO, "these settings", A_NONE, "F12 opens and closes the settings, from anywhere.");
        ADD("F11:", UID_INFO, "the disks", A_NONE, "F11 opens the disks: an image into the Mac, at once.");
        break;
    case C_MOUSE:
        ADD("Speed:", UID_CHOICE, choice_name(A_MOUSE), A_MOUSE, "The USB mouse's speed, in the Mac and here.");
        ADD("Invert:", UID_CHOICE, choice_name(A_INVERT), A_INVERT,
            "Some USB mice report their moves upside down: turn them the right way.");
        break;
    case C_SCREEN: {
        int w, h;
        display_mode(&w, &h);
#if MAC_VIDEO_PIO
        ADD("512x342:", UID_INFO, "As it is on 640x480", A_NONE,
            "The PIO output has one mode, 640x480: the compact Macs' screen in its middle.");
#else
        ADD("512x342:", UID_CHOICE, choice_name(A_SCREEN), A_SCREEN,
            "The compact Macs' screen: each pixel 2x2 on 1024x768, or 1:1 on 640x480 for screens that "
            "do not take 1024x768.");
#endif
        snprintf(txt[n], sizeof txt[n], "%s, %dx%d", display_backend(), w, h);
        ADD("HDMI:", UID_INFO, txt[n], A_NONE, "The HDMI output: its driver and the mode it sends now.");
        if (ui_machine) {
            snprintf(txt[n], sizeof txt[n], "%dx%d, %d colours", ui_machine->width, ui_machine->height,
                     1 << (1 << ui_machine->depth));
            ADD("The Mac's:", UID_INFO, txt[n], A_NONE, "The Mac's screen, at its most colours.");
        }
        break;
    }
    case C_CLOCKS:
        ADD("CPU:", UID_CHOICE, choice_name(A_CPU), A_CPU,
            "The processor's clock, from the next start. Del held at power-on brings the default clocks back.");
        ADD("PSRAM:", UID_CHOICE, choice_name(A_PSRAM), A_PSRAM,
            "The Mac's memory (PSRAM) clock, from the next start. A start that hangs, or whose PSRAM fails "
            "its test, comes back at the defaults.");
        ADD("Flash:", UID_CHOICE, choice_name(A_FLASH), A_FLASH,
            "The flash's clock (the emulator's code), from the next start.");
        speed_text(txt[n], sizeof txt[n]);
        ADD("Now:", UID_INFO, txt[n], A_NONE, "");
        ADD("", UID_ACTION, "Restart with These", A_RESTART,
            "The board restarts now with the clocks chosen (the Mac's disks written first).");
        break;
    case C_DISKS: {
        const char *paths[MH_DISKS];
        int nm = disk_list(paths, NULL, MH_DISKS);
        ADD("", UID_ACTION, "Open the Disks... (F11)", A_DISKS,
            "The card's disk images: one into the Mac at once, or marked to go in at power-on.");
        snprintf(txt[n], sizeof txt[n], "%d of %d drives", nm, MH_DISKS);
        ADD("In the Mac:", UID_INFO, txt[n], A_NONE, "The disks the Mac has now.");
        for (int i = 0; i < nm && n < UID_MAX_ITEMS; i++)
            ADD("", UID_INFO, base_name(paths[i]), A_NONE, "In the Mac now. Drag it to the Trash to eject it.");
        break;
    }
    case C_ABOUT:
        ADD("Version:", UID_INFO, "v" FW_VERSION, A_NONE,
            "frank-mac: Mini vMac (Paul C. Pratt and contributors) on frank-sdk, for the RP2350 boards. GPL-2.0.");
        snprintf(txt[n], sizeof txt[n], "%s, %u MHz", MAC_BOARD, (unsigned)(clock_get_hz(clk_sys) / 1000000u));
        ADD("Board:", UID_INFO, txt[n], A_NONE, "The board this firmware is built for, and its clock.");
        ADD("Video:", UID_INFO, MAC_VIDEO_PIO ? "HDMI by PIO" : "HDMI by HSTX", A_NONE,
            "The HDMI output's driver, chosen when the firmware is built.");
        snprintf(txt[n], sizeof txt[n], "%u K SRAM, %u K PSRAM free", (unsigned)(frank_sram_free() / 1024),
                 (unsigned)(frank_psram_free() / 1024));
        ADD("Memory:", UID_INFO, txt[n], A_NONE, "The board's memory not taken by the Mac.");
        ADD("", UID_INFO, MAC_COPYRIGHT, A_NONE, "");
        it[n - 1].item.wide = true;
        ADD("", UID_INFO, MAC_SOURCE_URL, A_NONE, "");
        it[n - 1].item.wide = true;
        break;
    }
#undef ADD
    return n;
}

static void restart(void) {
    settings_save();
    disk_service(true);
    sleep_ms(200);
    frank_reboot_clean(false);
}

/* returns true when the menu should close */
static bool act(int action, int dir) {
    const char *const *opts;
    int n = choice_opts(action, &opts);
    if (n && dir) {   /* the next option: the speed stops at its ends, the rest go round */
        int v = choice_get(action) + dir;
        if (action == A_SPEED) v = v < 0 ? 0 : v >= n ? n - 1 : v;
        else v = (v + n) % n;
        choice_set(action, v);
        return false;
    }
    switch (action) {
    case A_MACHINE:
        if (dir) return false;
        {
            const mh_machine_t *m = choose_machine(NULL);
            if (m && m != ui_machine) {
                snprintf(settings.machine, sizeof settings.machine, "%s", m->id);
                restart();
            }
        }
        return false;
    case A_INTERRUPT:
        if (dir) return false;
        mh_ctl.interrupt = true;
        return true;
    case A_RESET:
        if (dir) return false;
        mh_ctl.reset = true;
        return true;
    case A_ZAP:
        if (dir) return false;
        main_zap_pram();
        restart();
        return true;
    case A_VOLUME:
        settings.volume -= dir;
        if (settings.volume < 0) settings.volume = 0;
        if (settings.volume > 8) settings.volume = 8;
        sound_set_volume(settings.volume);
        return false;
    case A_DISKS:
        if (dir) return false;
        disk_menu();
        return true;
    case A_RESTART:
        if (dir) return false;
        restart();
        return true;
    }
    return false;
}

/* a choice's pop-up menu over the settings v (item i): the option taken, -1 none */
static int popup(const uid_settings_t *v, int i, int action) {
    const char *const *opts;
    int n = choice_opts(action, &opts);
    int cur = choice_get(action), sel = cur;
    if (!n) return -1;
    for (;;) {
        begin(UID_WIN_W, UID_WIN_H);
        uid_settings(v);
        uid_popup_menu(i, opts, n, cur, sel);
        display_overlay_flush();
        for (;;) {
            ev_t e = wait_event(true);
            int h = e.kind == EV_KEY ? UID_HIT_NONE : uid_hit(e.x, e.y);
            bool on = h >= UID_HIT_MENU(0) && h < UID_HIT_MENU(n);
            if (e.kind == EV_MOVE) {   /* the option under the pointer, highlighted */
                if (on && h - UID_HIT_MENU(0) != sel) {
                    sel = h - UID_HIT_MENU(0);
                    break;
                }
                continue;
            }
            if (e.kind == EV_CLICK) return on ? h - UID_HIT_MENU(0) : -1;
            if (e.key == K_UP && sel > 0) sel--;
            else if (e.key == K_DOWN && sel < n - 1) sel++;
            else if (e.key == K_ENTER || e.key == K_SPACE) return sel;
            else if (e.key == K_ESC || e.key == K_LEFT || e.key == K_RIGHT || e.key == K_F11 || e.key == K_F12)
                return -1;
            else continue;
            break;
        }
    }
}

static void settings_menu(void) {
    static int cat, item;
    static item_t items[UID_MAX_ITEMS];
    bool in_items = false;
    int pressed = -1;   /* a button drawn pressed, a moment */
    for (;;) {
        int n = make_items(cat, items);
        if (item >= n) item = n ? n - 1 : 0;
        uid_settings_t v = {
            .title = "frank-mac Settings",
            .cats = cat_names,
            .n_cats = C_COUNT,
            .cat = cat,
            .in_items = in_items,
            .n_items = n,
            .item = item,
            .help = in_items && n ? items[item].help : "F12 opens these settings, F11 the disks. "
                                                       "They are kept on the card.",
            .keys = in_items ? "Arrows: choose, change   Esc: back" : "Up, Down: choose   Right: in   Esc: done",
        };
        for (int i = 0; i < n; i++) v.items[i] = items[i].item;
        if (pressed >= 0) v.items[pressed].pressed = true;
        begin(UID_WIN_W, UID_WIN_H);
        uid_settings(&v);
        if (pressed >= 0) {   /* the press seen, then what it does */
            display_overlay_flush();
            sleep_ms(120);
            pressed = -1;
            if (act(items[item].action, 0)) break;
            continue;
        }
        ev_t e = wait_event(false);
        int k = e.key;
        if (e.kind == EV_CLICK) {
            int h = uid_hit(e.x, e.y);
            if (h == UID_HIT_CLOSE || h == UID_HIT_DONE) break;
            if (h >= UID_HIT_CAT(0) && h < UID_HIT_CAT(C_COUNT)) {
                if (cat != h - UID_HIT_CAT(0)) item = 0;
                cat = h - UID_HIT_CAT(0);
                in_items = false;
                continue;
            }
            if (h < UID_HIT_ITEM(0) || h >= UID_HIT_ITEM(n)) continue;
            item = h - UID_HIT_ITEM(0);
            in_items = true;
            if (items[item].item.kind == UID_RANGE) {
                settings.volume = 8 - uid_slider_value(e.x, 8);
                sound_set_volume(settings.volume);
                continue;
            }
            if (items[item].item.kind == UID_ACTION) {
                pressed = item;
                continue;
            }
            k = K_ENTER;   /* a pop-up: as Enter opens it */
        }
        if (k == K_F12 || (k == K_ESC && !in_items)) break;
        if (k == K_F11) {
            disk_menu();
            break;
        }
        if (!in_items) {
            if (k == K_UP) cat = (cat + C_COUNT - 1) % C_COUNT, item = 0;
            else if (k == K_DOWN) cat = (cat + 1) % C_COUNT, item = 0;
            else if (k == K_RIGHT || k == K_ENTER || k == K_TAB) {
                /* the first that can be changed (a page of facts only: stay) */
                for (item = 0; item < n && items[item].action == A_NONE; item++) {}
                if (item < n) in_items = true;
                else item = 0;
            }
            continue;
        }
        if (k == K_ESC || k == K_TAB) {
            in_items = false;
            continue;
        }
        int a = items[item].action;
        const char *const *opts;
        bool choice = choice_opts(a, &opts) > 0;
        if (k == K_UP || k == K_DOWN) {   /* the next that can be changed */
            int d = k == K_UP ? -1 : 1;
            for (int i = item + d; i >= 0 && i < n; i += d)
                if (items[i].action != A_NONE) {
                    item = i;
                    break;
                }
        } else if (k == K_LEFT && !choice && a != A_VOLUME) {
            in_items = false;   /* Left on what has no values: back to the categories */
        } else if (k == K_LEFT || k == K_RIGHT) {
            act(a, k == K_LEFT ? -1 : 1);
        } else if ((k == K_ENTER || k == K_SPACE) && choice) {
            v.in_items = true, v.item = item;
            v.help = items[item].help;
            v.keys = "Up, Down: choose   Enter: take it   Esc: leave it";
            int o = popup(&v, item, a);
            if (o >= 0) choice_set(a, o);
        } else if ((k == K_ENTER || k == K_SPACE) && items[item].item.kind == UID_ACTION) {
            pressed = item;
        } else if ((k == K_ENTER || k == K_SPACE) && a != A_NONE && act(a, 0)) {
            break;
        }
    }
    settings_save();
}

static void enter(void) {
    disk_service(true);   /* the Mac's writes on the card before it waits */
    input_menu_mode(true);
    display_overlay(true);   /* (no memory for it: the menus still work, unseen) */
}

static void leave(void) {
    display_overlay(false);
    input_menu_mode(false);
}

void ui_hotkey(int hid) {
    enter();
    if (hid == K_F11) disk_menu();
    else settings_menu();
    leave();
}

const mh_machine_t *ui_pick_machine(const char *why) {
    enter();
    const mh_machine_t *m = choose_machine(why);
    leave();
    return m;
}

void ui_message(const char *t, const char *text) {
    enter();
    int w, h;
    uid_alert_size(text, &w, &h);
    begin((w + 7) & ~7, h);
    uid_alert(t, text, "OK");
    display_overlay_flush();
    for (;;) {
        ev_t e = wait_event(false);
        if (e.kind == EV_CLICK && uid_hit(e.x, e.y) == UID_HIT_OK) break;
        if (e.kind == EV_KEY && (e.key == K_ENTER || e.key == K_ESC || e.key == K_SPACE)) break;
    }
    leave();
}

/* ---- the welcome screen: a Mac's screen of its own while the board starts ---- */

static uint8_t *welcome_fb;   /* SRAM: the line IRQ reads it */
static mac_canvas_t welcome_canvas;
static uint32_t welcome_t0;
static int welcome_shown;     /* the bar's progress drawn */

/* shown at least this long from power-on: a monitor takes a second or two
 * to show the picture at all */
#ifndef MAC_WELCOME_MS
#define MAC_WELCOME_MS 3000
#endif

void ui_welcome(int progress) {
    if (!welcome_fb) {
        if (welcome_t0) return;   /* it has been and gone */
        welcome_fb = frank_sram_malloc(UID_WELCOME_W / 8 * UID_WELCOME_H);
        welcome_t0 = to_ms_since_boot(get_absolute_time());
        if (!welcome_fb) return;
        welcome_canvas = (mac_canvas_t){welcome_fb, UID_WELCOME_W, UID_WELCOME_H, UID_WELCOME_W / 8};
        mg_target(&welcome_canvas);
        static char version[48];
        snprintf(version, sizeof version, "v%s  " MG_CH_DOT "  %s  " MG_CH_DOT "  %u MHz", FW_VERSION, MAC_BOARD,
                 (unsigned)(clock_get_hz(clk_sys) / 1000000u));
        static const char *foot[] = {version, MAC_COPYRIGHT, MAC_SOURCE_URL};
        uid_welcome(progress, NULL, foot, 3);
        welcome_shown = progress;
        mh_display_set(welcome_fb, UID_WELCOME_W, UID_WELCOME_H, 0, UID_WELCOME_W / 8);
        return;
    }
    /* the bar moves on smoothly, a frame at a time */
    mg_target(&welcome_canvas);
    while (welcome_shown < progress) {
        welcome_shown += 8;
        if (welcome_shown > progress) welcome_shown = progress;
        uid_welcome_progress(welcome_shown);
        main_poll();
        sleep_ms(16);
    }
}

void ui_welcome_done(const uint8_t *next_fb, int w, int h) {
    if (!welcome_fb) return;
    /* the rest of the bar over what is left of its time */
    uint32_t now = to_ms_since_boot(get_absolute_time()), left = 0;
    if (now - welcome_t0 < MAC_WELCOME_MS) left = MAC_WELCOME_MS - (now - welcome_t0);
    int steps = (int)(left / 16);
    mg_target(&welcome_canvas);
    for (int i = 1; i <= steps; i++) {
        uid_welcome_progress(welcome_shown + (256 - welcome_shown) * i / steps);
        main_poll();
        sleep_ms(16);
    }
    uid_welcome_progress(256);
    main_poll();
    sleep_ms(250);
    /* off the screen before its memory goes */
    mh_display_set(next_fb, w, h, 0, 0);
    uint32_t f = display_frames();
    absolute_time_t until = make_timeout_time_ms(100);
    while (display_frames() < f + 2 && !time_reached(until)) tight_loop_contents();
    free(welcome_fb);
    welcome_fb = NULL;
}
