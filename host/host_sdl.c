/*
 * frank-mac — the desktop build: the same machines in an SDL2 window, for
 * work away from the board.
 *
 *   frank-mac-host [-m MACHINE] [-roms DIR] [-shot SECS FILE.bmp] [-quit SECS]
 *                  [-speed N] [-type SECS TEXT] [DISK...]
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include <SDL.h>
#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "keymap.h"
#include "machost.h"

mh_control_t mh_ctl;
volatile uint32_t mh_stat_ticks, mh_stat_subticks;

static const mh_machine_t *machine;
static const char *rom_dir = "bench/roms";

/* ---- memory ---- */

void *mh_alloc_big(size_t n) { return calloc(1, n); }
void *mh_alloc_fast(size_t n, size_t reserve) { (void)reserve; return calloc(1, n); }

/* ---- ROM ---- */

bool mh_load_rom(uint8_t *dst, uint32_t size, const uint32_t sums[3])
{
    DIR *d = opendir(rom_dir);
    struct dirent *e;
    while (d && (e = readdir(d))) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", rom_dir, e->d_name);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        uint8_t h[4];
        if (fread(h, 1, 4, f) == 4) {
            uint32_t s = (uint32_t)h[0] << 24 | h[1] << 16 | h[2] << 8 | h[3];
            for (int i = 0; i < 3; i++)
                if (sums[i] && s == sums[i]) {
                    fseek(f, 0, SEEK_SET);
                    size_t got = fread(dst, 1, size, f);
                    fclose(f);
                    closedir(d);
                    mh_log("ROM %s (%08X, %u bytes)", path, s, (unsigned)got);
                    return got == size;
                }
        }
        fclose(f);
    }
    if (d) closedir(d);
    mh_message("No ROM", "no ROM for this machine in the ROM folder");
    return false;
}

/* ---- disks ---- */

static struct {
    FILE *f;
    uint32_t base, size;
    bool taken, locked;
} disks[MH_DISKS];

static bool disk_open(const char *path)
{
    for (int i = 0; i < MH_DISKS; i++) {
        if (disks[i].f) continue;
        bool locked = false;
        FILE *f = fopen(path, "r+b");
        if (!f) { f = fopen(path, "rb"); locked = true; }
        if (!f) { mh_log("cannot open %s", path); return false; }
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        uint32_t base = 0;
        /* DiskCopy 4.2: an 84-byte header, the data size at 64 */
        uint8_t h[84];
        fseek(f, 0, SEEK_SET);
        if (n > 84 && fread(h, 1, 84, f) == 84 && h[82] == 1 && h[83] == 0) {
            uint32_t ds = (uint32_t)h[64] << 24 | h[65] << 16 | h[66] << 8 | h[67];
            if (ds + 84 <= (uint32_t)n) { base = 84; n = ds; }
        }
        disks[i] = (typeof(disks[i])){f, base, (uint32_t)n, false, locked};
        mh_log("disk %d: %s, %ld bytes%s", i, path, n, base ? " (DiskCopy 4.2)" : "");
        return true;
    }
    return false;
}

bool mh_disk_rw(int h, bool write, uint32_t offset, uint32_t n, uint8_t *buf)
{
    if (h < 0 || h >= MH_DISKS || !disks[h].f) return false;
    if (offset + n > disks[h].size) return false;
    fseek(disks[h].f, disks[h].base + offset, SEEK_SET);
    return (write ? fwrite(buf, 1, n, disks[h].f) : fread(buf, 1, n, disks[h].f)) == n;
}

uint32_t mh_disk_size(int h) { return disks[h].size; }

void mh_disk_close(int h)
{
    if (disks[h].f) fclose(disks[h].f);
    disks[h].f = NULL;
}

bool mh_disk_take_insert(int *h, bool *locked)
{
    for (int i = 0; i < MH_DISKS; i++)
        if (disks[i].f && !disks[i].taken) {
            disks[i].taken = true;
            *h = i;
            *locked = disks[i].locked;
            return true;
        }
    return false;
}

void mh_disk_ejected(int h) { mh_disk_close(h); }

/* ---- parameter RAM: not kept on the desktop ---- */

bool mh_pram_load(uint8_t *p, int n) { (void)p; (void)n; return false; }
void mh_pram_save(const uint8_t *p, int n, uint32_t s) { (void)p; (void)n; (void)s; }

/* ---- screen ---- */

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static const uint8_t *fb;
static int fb_w, fb_h, fb_depth, fb_stride;
static uint32_t pal[256];

void mh_display_set(const uint8_t *p, int w, int h, int depth, int stride)
{
    fb = p; fb_w = w; fb_h = h; fb_depth = depth; fb_stride = stride;
    if (depth == 0) { pal[0] = 0xFFFFFFFF; pal[1] = 0xFF000000; }
}

void mh_display_palette(int n, const uint16_t *r, const uint16_t *g, const uint16_t *b)
{
    for (int i = 0; i < n && i < 256; i++)
        pal[i] = 0xFF000000u | (uint32_t)(r[i] >> 8) << 16 | (uint32_t)(g[i] >> 8) << 8 | (b[i] >> 8);
}

static uint32_t *rgb;

static void render(void)
{
    if (!fb) return;
    if (!tex) {
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, fb_w, fb_h);
        rgb = malloc((size_t)fb_w * fb_h * 4);
    }
    int bpp = 1 << fb_depth, ppb = 8 / bpp, mask = (1 << bpp) - 1;
    for (int y = 0; y < fb_h; y++) {
        const uint8_t *row = fb + (size_t)y * fb_stride;
        for (int x = 0; x < fb_w; x++) {
            int v = (row[x / ppb] >> ((ppb - 1 - x % ppb) * bpp)) & mask;
            rgb[y * fb_w + x] = fb_depth == 0 ? (v ? 0xFF000000 : 0xFFFFFFFF) : pal[v];
        }
    }
    SDL_UpdateTexture(tex, NULL, rgb, fb_w * 4);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
}

static void save_bmp(const char *path)
{
    if (!fb || !rgb) return;
    render();
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(rgb, fb_w, fb_h, 32, fb_w * 4, SDL_PIXELFORMAT_ARGB8888);
    SDL_SaveBMP(s, path);
    SDL_FreeSurface(s);
    long nz = 0;
    for (int i = 0; i < fb_h * fb_stride; i++) nz += fb[i] != 0;
    mh_log("saved %s (%dx%d depth %d, pal0 %08X pal1 %08X pal255 %08X, %ld bytes non-zero)", path, fb_w, fb_h,
           fb_depth, pal[0], pal[1], pal[255], nz);
}

/* ---- sound ---- */

static SDL_AudioDeviceID audio;

void mh_sound_write(const uint8_t *s, int n)
{
    if (audio && SDL_GetQueuedAudioSize(audio) < 22255)
        SDL_QueueAudio(audio, s, n);
}

/* ---- input ---- */

#define EVQ 256
static mh_event_t evq[EVQ];
static unsigned evq_in, evq_out;

static void push(mh_event_t e)
{
    if (evq_in - evq_out < EVQ) evq[evq_in++ % EVQ] = e;
}

bool mh_event(mh_event_t *e)
{
    if (evq_in == evq_out) return false;
    *e = evq[evq_out++ % EVQ];
    return true;
}

static void key(uint8_t hid, bool down)
{
    uint8_t k = mh_key_to_mac(hid, false);
    if (k != MH_KEY_NONE) push((mh_event_t){MH_EV_KEY, k, down, 0, 0});
}

/* typing a text by script: ASCII to HID with shift */
static const char *type_text;
static double type_at;

static void type_char(char c)
{
    static const char *lc = "abcdefghijklmnopqrstuvwxyz1234567890";
    const char *p;
    bool sh = false;
    uint8_t hid = 0;
    if (c >= 'A' && c <= 'Z') { sh = true; c += 32; }
    if ((p = strchr(lc, c)) && c) hid = (uint8_t)(0x04 + (p - lc));
    else if (c == ' ') hid = 0x2C;
    else if (c == '\n') hid = 0x28;
    else if (c == '.') hid = 0x37;
    if (!hid) return;
    if (sh) key(0xE1, true);
    key(hid, true);
    key(hid, false);
    if (sh) key(0xE1, false);
}

/* ---- time ---- */

uint64_t mh_time_us(void)
{
    return SDL_GetPerformanceCounter() * 1000000ull / SDL_GetPerformanceFrequency();
}

uint32_t mh_mac_seconds(void)
{
    time_t t = time(NULL);
    struct tm *l = localtime(&t);
    return (uint32_t)(t + l->tm_gmtoff + 2082844800u);
}

/* ---- control ---- */

static double shot_at = -1, quit_at = -1;
static const char *shot_file;
static uint64_t t0, last_render, last_service;

void mh_service(void)
{
    SDL_Event ev;
    uint64_t now = mh_time_us();
    if (now - last_service < 1000) SDL_Delay(1);
    last_service = now;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_QUIT: mh_ctl.power_off = true; break;
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            if (!ev.key.repeat) key((uint8_t)ev.key.keysym.scancode, ev.type == SDL_KEYDOWN);
            break;
        case SDL_MOUSEMOTION:
            push((mh_event_t){MH_EV_DELTA, 0, 0, (int16_t)ev.motion.xrel, (int16_t)ev.motion.yrel});
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            push((mh_event_t){MH_EV_BUTTON, 0, ev.type == SDL_MOUSEBUTTONDOWN, 0, 0});
            break;
        }
    }
    double secs = (now - t0) / 1e6;
    if (type_text && secs >= type_at) {
        type_char(*type_text++);
        type_at = secs + 0.15;
        if (!*type_text) type_text = NULL;
    }
    if (now - last_render > 16000) { render(); last_render = now; }
    if (shot_at >= 0 && secs >= shot_at) { save_bmp(shot_file); shot_at = -1; }
    if (quit_at >= 0 && secs >= quit_at) mh_ctl.power_off = true;
}

void mh_message(const char *title, const char *text) { fprintf(stderr, "[%s] %s\n", title, text); }

void mh_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

int main(int argc, char **argv)
{
    const char *want = "plus4m";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-m") && i + 1 < argc) want = argv[++i];
        else if (!strcmp(argv[i], "-roms") && i + 1 < argc) rom_dir = argv[++i];
        else if (!strcmp(argv[i], "-shot") && i + 2 < argc) { shot_at = atof(argv[++i]); shot_file = argv[++i]; }
        else if (!strcmp(argv[i], "-quit") && i + 1 < argc) quit_at = atof(argv[++i]);
        else if (!strcmp(argv[i], "-speed") && i + 1 < argc) mh_ctl.speed = (int8_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "-type") && i + 2 < argc) { type_at = atof(argv[++i]); type_text = argv[++i]; }
        else disk_open(argv[i]);
    }
    for (int i = 0; i < mh_machine_count; i++)
        if (!strcmp(mh_machines[i].id, want)) machine = &mh_machines[i];
    if (!machine) {
        fprintf(stderr, "machines:\n");
        for (int i = 0; i < mh_machine_count; i++)
            fprintf(stderr, "  %-12s %s\n", mh_machines[i].id, mh_machines[i].name);
        return 1;
    }
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    win = SDL_CreateWindow(machine->name, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           machine->width, machine->height, 0);
    ren = SDL_CreateRenderer(win, -1, 0);
    SDL_AudioSpec want_a = {.freq = 22255, .format = AUDIO_U8, .channels = 1, .samples = 512};
    audio = SDL_OpenAudioDevice(NULL, 0, &want_a, NULL, 0);
    if (audio) SDL_PauseAudioDevice(audio, 0);
    t0 = mh_time_us();
    int r = machine->run();
    mh_log("%s: %u ticks in %.1f s", machine->id, mh_stat_ticks, (mh_time_us() - t0) / 1e6);
    SDL_Quit();
    return r;
}
