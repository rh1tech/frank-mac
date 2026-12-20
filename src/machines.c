/*
 * frank-mac — the machines in this firmware (one Mini vMac variant each,
 * src/cfg/<id>, tools/gen_cfg.sh).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-2.0-only
 */
#include "machost.h"

/* ROM checksums: the first long of the ROM */
#define ROM_128K   0x28BA61CEu
#define ROM_512K   0x28BA4E50u
#define ROM_PLUS1  0x4D1EEEE1u
#define ROM_PLUS2  0x4D1EEAE1u
#define ROM_PLUS3  0x4D1F8172u
#define ROM_SE     0xB2E362A8u
#define ROM_CLASSIC 0xA49F9914u
#define ROM_SEFDHD 0xB306E171u
#define ROM_II1    0x97851DB6u
#define ROM_II2    0x9779D2C4u
#define ROM_IIX    0x97221136u

#define PLUS_ROMS (ROM_PLUS1, ROM_PLUS2, ROM_PLUS3)
#define ROMLIST(a, b, c) {a, b, c}

/* X(id, name, roms, rom size, w, h, depth, ram KB, systems) */
#define MH_MACHINES(X) \
    X(mac128k,     "Macintosh 128K",             (ROM_128K, ROM_512K, 0), 0x10000, 512, 342, 0, 128,  "System 1.0 - 3.2") \
    X(mac512k,     "Macintosh 512K",             (ROM_128K, ROM_512K, 0), 0x10000, 512, 342, 0, 512,  "System 1.0 - 4.1") \
    X(mac512ke,    "Macintosh 512Ke",            PLUS_ROMS,               0x20000, 512, 342, 0, 512,  "System 1.1 - 6.0.8") \
    X(plus1m,      "Macintosh Plus, 1 MB",       PLUS_ROMS,               0x20000, 512, 342, 0, 1024, "System 1.1 - 7.5.5") \
    X(plus4m,      "Macintosh Plus, 4 MB",       PLUS_ROMS,               0x20000, 512, 342, 0, 4096, "System 1.1 - 7.5.5") \
    X(plus4m_640,  "Macintosh Plus, 640x480",    PLUS_ROMS,               0x20000, 640, 480, 0, 4096, "System 3.0 - 7.5.5") \
    X(plus4m_800,  "Macintosh Plus, 800x600",    PLUS_ROMS,               0x20000, 800, 600, 0, 4096, "System 3.0 - 7.5.5") \
    X(plus4m_1024, "Macintosh Plus, 1024x768",   PLUS_ROMS,               0x20000, 1024, 768, 0, 4096, "System 3.0 - 7.5.5") \
    X(se4m,        "Macintosh SE, 4 MB",         (ROM_SE, 0, 0),          0x40000, 512, 342, 0, 4096, "System 2.0 - 7.5.5") \
    X(se4m_1024,   "Macintosh SE, 1024x768",     (ROM_SE, 0, 0),          0x40000, 1024, 768, 0, 4096, "System 3.0 - 7.5.5") \
    X(sefdhd4m,    "Macintosh SE FDHD, 4 MB",    (ROM_SEFDHD, 0, 0),      0x40000, 512, 342, 0, 4096, "System 6.0.3 - 7.5.5") \
    X(classic4m,   "Macintosh Classic, 4 MB",    (ROM_CLASSIC, 0, 0),     0x80000, 512, 342, 0, 4096, "System 6.0.3 - 7.5.5") \
    X(ii_512x8,    "Macintosh II, 512x384, 256 colours", (ROM_II2, ROM_II1, 0), 0x40000, 512, 384, 3, 5120, "System 4.1 - 7.5.5") \
    X(ii_640x8,    "Macintosh II, 640x480, 256 colours", (ROM_II2, ROM_II1, 0), 0x40000, 640, 480, 3, 5120, "System 4.1 - 7.5.5") \
    X(ii_800x4,    "Macintosh II, 800x600, 16 colours",  (ROM_II2, ROM_II1, 0), 0x40000, 800, 600, 2, 5120, "System 4.1 - 7.5.5") \
    X(ii_1024x2,   "Macintosh II, 1024x768, 4 colours",  (ROM_II2, ROM_II1, 0), 0x40000, 1024, 768, 1, 5120, "System 4.1 - 7.5.5") \
    X(iix_640x8,   "Macintosh IIx, 640x480, 256 colours", (ROM_IIX, 0, 0),     0x40000, 640, 480, 3, 5120, "System 6.0.2 - 7.5.5")

#define X_DECL(id, ...) int mac_run_##id(void);
MH_MACHINES(X_DECL)

/* the machine's fast part in flash (the board: mac_overlay.ld), copied to
 * __mvfast_start before it runs */
#ifdef MH_OVERLAY
#define X_LOAD(id, ...) extern char __load_start_mvfast_##id[], __load_stop_mvfast_##id[];
MH_MACHINES(X_LOAD)
#define LOADSPAN(id) __load_start_mvfast_##id, __load_stop_mvfast_##id
#else
#define LOADSPAN(id) 0, 0
#endif

#define X_ENTRY(id, name, roms, romsz, w, h, d, kb, sys) \
    {#id, name, mac_run_##id, ROMLIST roms, romsz, w, h, d, (kb) / 1024, kb, sys, LOADSPAN(id)},

const mh_machine_t mh_machines[] = {MH_MACHINES(X_ENTRY)};
const int mh_machine_count = sizeof(mh_machines) / sizeof(mh_machines[0]);
