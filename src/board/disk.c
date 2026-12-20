/*
 * frank-mac — disk images on the card (FatFs): raw floppies and hard disks
 * (.dsk .img .image .hfv .hda) and DiskCopy 4.2 images, read and written in
 * place. Mini vMac's replacement .Sony driver sees each as a drive.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include "disk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "frank/platform.h"
#include "frank/storage.h"
#include "machost.h"
#include "pico/stdlib.h"

typedef struct {
    bool open, taken, locked, dirty;
    uint32_t base, size;
    FIL f;
    char path[DISK_PATH_MAX];
} disk_t;

static disk_t disks[MH_DISKS];
volatile uint32_t disk_reads, disk_writes, disk_errors;

bool disk_mount(const char *path, bool read_only) {
    for (int i = 0; i < MH_DISKS; i++)
        if (disks[i].open && !strcmp(disks[i].path, path)) {
            mh_message("Already mounted", path);
            return false;
        }
    for (int i = 0; i < MH_DISKS; i++) {
        disk_t *d = &disks[i];
        if (d->open) continue;
        bool locked = read_only;
        FRESULT r = f_open(&d->f, path, locked ? FA_READ : FA_READ | FA_WRITE);
        if (r != FR_OK && !locked) {
            locked = true;
            r = f_open(&d->f, path, FA_READ);
        }
        if (r != FR_OK) {
            mh_log("disk: cannot open %s (%d)", path, r);
            return false;
        }
        uint32_t size = (uint32_t)f_size(&d->f), base = 0;
        /* DiskCopy 4.2: an 84-byte header, the data size at 64, 0x0100 at 82 */
        uint8_t h[84];
        UINT got;
        if (size > 84 && f_read(&d->f, h, 84, &got) == FR_OK && got == 84 && h[82] == 1 && h[83] == 0) {
            uint32_t ds = (uint32_t)h[64] << 24 | h[65] << 16 | h[66] << 8 | h[67];
            if (ds + 84 <= size && (ds % 512) == 0) {
                base = 84;
                size = ds;
            }
        }
        d->open = true;
        d->taken = false;
        d->locked = locked;
        d->dirty = false;
        d->base = base;
        d->size = size & ~511u;
        snprintf(d->path, sizeof d->path, "%s", path);
        mh_log("disk %d: %s, %lu KB%s%s", i, path, (unsigned long)(size / 1024), base ? ", DiskCopy 4.2" : "",
               locked ? ", locked" : "");
        return true;
    }
    mh_message("Too many disks", "Eject one first (drag it to the Trash).");
    return false;
}

/* ---- the write-back cache: written sectors in PSRAM, to the card later ----
 * The Mac writes 512-byte blocks one command at a time, and each costs the
 * card a busy wait: Speedometer's disk test stopped the Mac for seconds. Here
 * a write lands in PSRAM and returns; a second after the last write (or when
 * the cache is full, a disk is ejected, a menu opens) the sectors go to the
 * card sorted, consecutive ones in one f_write. Reads see the cached ones. */
#define WB_SLOTS 2048            /* 1 MB of sectors */
#define WB_HASH 4096             /* open addressing, a power of two */
#define WB_STAGE (64 * 1024)     /* a run's bytes, gathered for one write */
typedef struct {
    uint32_t key;                /* (handle + 1) << 26 | sector, 0: empty */
    uint32_t slot;
} wb_ent_t;
static wb_ent_t *wb_hash;
static uint8_t *wb_data, *wb_stage;
static uint32_t *wb_keys;        /* for the flush: the keys, sorted */
static unsigned wb_used;
static uint32_t wb_last_ms;
volatile uint32_t disk_flushes;

static bool wb_init(void) {
    if (wb_hash) return true;
    wb_hash = frank_psram_malloc(sizeof(wb_ent_t) * WB_HASH);
    wb_data = frank_psram_malloc(512u * WB_SLOTS);
    wb_stage = frank_psram_malloc(WB_STAGE);
    wb_keys = frank_psram_malloc(sizeof(uint32_t) * WB_SLOTS);
    if (!wb_hash || !wb_data || !wb_stage || !wb_keys) {
        mh_log("disk: no PSRAM for the write cache, writing through");
        wb_hash = NULL;
        return false;
    }
    memset(wb_hash, 0, sizeof(wb_ent_t) * WB_HASH);
    return true;
}

static inline uint32_t wb_key(int h, uint32_t sector) { return (uint32_t)(h + 1) << 26 | sector; }

static wb_ent_t *wb_find(uint32_t key, bool insert) {
    uint32_t i = (key * 2654435761u) >> 20 & (WB_HASH - 1);
    for (;;) {
        wb_ent_t *e = &wb_hash[i];
        if (e->key == key) return e;
        if (e->key == 0) {
            if (!insert || wb_used >= WB_SLOTS) return NULL;
            e->key = key;
            e->slot = wb_used++;
            return e;
        }
        i = (i + 1) & (WB_HASH - 1);
    }
}

static int cmp_u32(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

static bool raw_rw(disk_t *d, bool write, uint32_t offset, uint32_t n, uint8_t *buf);

/* every cached sector to the card */
static void wb_flush(void) {
    if (!wb_hash || !wb_used) return;
    unsigned n = 0;
    for (unsigned i = 0; i < WB_HASH; i++)
        if (wb_hash[i].key) wb_keys[n++] = wb_hash[i].key;
    qsort(wb_keys, n, sizeof(uint32_t), cmp_u32);
    for (unsigned i = 0; i < n;) {
        unsigned j = i + 1;
        while (j < n && wb_keys[j] == wb_keys[j - 1] + 1 && (j - i) * 512u < WB_STAGE) j++;
        for (unsigned k = i; k < j; k++)
            memcpy(wb_stage + (k - i) * 512u, wb_data + 512u * wb_find(wb_keys[k], false)->slot, 512);
        int h = (int)(wb_keys[i] >> 26) - 1;
        if (h >= 0 && h < MH_DISKS && disks[h].open)
            raw_rw(&disks[h], true, (wb_keys[i] & 0x3FFFFFFu) * 512u, (j - i) * 512u, wb_stage);
        i = j;
    }
    memset(wb_hash, 0, sizeof(wb_ent_t) * WB_HASH);
    wb_used = 0;
    disk_flushes++;
    for (int i = 0; i < MH_DISKS; i++)
        if (disks[i].open && disks[i].dirty) {
            f_sync(&disks[i].f);
            disks[i].dirty = false;
        }
}

static bool raw_rw(disk_t *d, bool write, uint32_t offset, uint32_t n, uint8_t *buf) {
    if (f_lseek(&d->f, d->base + offset) != FR_OK) {
        disk_errors++;
        return false;
    }
    UINT done = 0;
    FRESULT r = write ? f_write(&d->f, buf, n, &done) : f_read(&d->f, buf, n, &done);
    if (r != FR_OK || done != n) {
        disk_errors++;
        mh_log("disk: %s at %lu (%lu bytes) failed (%d)", write ? "write" : "read", (unsigned long)offset,
               (unsigned long)n, r);
        return false;
    }
    if (write) d->dirty = true;
    return true;
}

bool mh_disk_rw(int h, bool write, uint32_t offset, uint32_t n, uint8_t *buf) {
    if (h < 0 || h >= MH_DISKS) return false;
    disk_t *d = &disks[h];
    if (!d->open || offset + n > d->size) return false;
    if (write && d->locked) return false;
    bool aligned = (offset % 512) == 0 && (n % 512) == 0;
    if (write) {
        disk_writes++;
        if (!aligned || !wb_init() || n / 512 > WB_SLOTS) {
            wb_flush();
            return raw_rw(d, true, offset, n, buf);
        }
        if (wb_used + n / 512 > WB_SLOTS) wb_flush();
        for (uint32_t s = 0; s < n / 512; s++) {
            wb_ent_t *e = wb_find(wb_key(h, offset / 512 + s), true);
            memcpy(wb_data + 512u * e->slot, buf + 512u * s, 512);
        }
        wb_last_ms = to_ms_since_boot(get_absolute_time());
        return true;
    }
    disk_reads++;
    if (!aligned && wb_used) wb_flush();
    if (!raw_rw(d, false, offset, n, buf)) return false;
    if (wb_used)   /* the sectors written since: from the cache */
        for (uint32_t s = 0; s < n / 512; s++) {
            wb_ent_t *e = wb_find(wb_key(h, offset / 512 + s), false);
            if (e) memcpy(buf + 512u * s, wb_data + 512u * e->slot, 512);
        }
    return true;
}

uint32_t mh_disk_size(int h) { return (h >= 0 && h < MH_DISKS) ? disks[h].size : 0; }

void mh_disk_close(int h) {
    if (h < 0 || h >= MH_DISKS || !disks[h].open) return;
    wb_flush();
    f_close(&disks[h].f);
    disks[h].open = false;
}

bool mh_disk_take_insert(int *h, bool *locked) {
    for (int i = 0; i < MH_DISKS; i++)
        if (disks[i].open && !disks[i].taken) {
            disks[i].taken = true;
            *h = i;
            *locked = disks[i].locked;
            return true;
        }
    return false;
}

void mh_disk_ejected(int h) {
    if (h >= 0 && h < MH_DISKS) mh_log("disk %d ejected: %s", h, disks[h].path);
    mh_disk_close(h);
}

/* the cached writes to the card a second after the last one (now: at
 * power off, a menu, a restart) */
void disk_service(bool now) {
    if (!wb_used) return;
    uint32_t ms = to_ms_since_boot(get_absolute_time());
    if (now || ms - wb_last_ms > 1000) wb_flush();
}

int disk_list(const char **paths, bool *locked, int max) {
    int n = 0;
    for (int i = 0; i < MH_DISKS && n < max; i++)
        if (disks[i].open) {
            paths[n] = disks[i].path;
            if (locked) locked[n] = disks[i].locked;
            n++;
        }
    return n;
}

bool disk_is_mounted(const char *path) {
    for (int i = 0; i < MH_DISKS; i++)
        if (disks[i].open && !strcmp(disks[i].path, path)) return true;
    return false;
}
