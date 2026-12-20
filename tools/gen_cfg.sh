#!/bin/bash
# frank-mac — generate Mini vMac's per-machine configuration headers.
# Each variant is one compile-time machine (model, RAM, screen); the setup
# tool (third_party/minivmac-setup) writes the headers, we keep the four that
# depend on the machine: CNFUDPIC.h CNFUDOSG.h CNFUDALL.h STRCONST.h.
# Usage: tools/gen_cfg.sh            (all variants into src/cfg/<variant>/)
# SPDX-License-Identifier: GPL-2.0-only
set -e
cd "$(dirname "$0")/.."
TOOL=$(mktemp -d)/mvm_setup
cc -O1 -w third_party/minivmac-setup/tool.c -o "$TOOL"

# name | setup options
VARIANTS="
mac128k|-m 128K
mac512k|-m 128K -mem 512K
mac512ke|-m 512Ke
plus1m|-m Plus -mem 1M
plus4m|-m Plus -mem 4M
plus4m_640|-m Plus -mem 4M -hres 640 -vres 480
plus4m_800|-m Plus -mem 4M -hres 800 -vres 600
plus4m_1024|-m Plus -mem 4M -hres 1024 -vres 768
se4m|-m SE -mem 4M
se4m_1024|-m SE -mem 4M -hres 1024 -vres 768
classic4m|-m Classic -mem 4M
sefdhd4m|-m SEFDHD -mem 4M
ii_512x8|-m II -mem 5M -hres 512 -vres 384 -depth 3
ii_640x8|-m II -mem 5M -hres 640 -vres 480 -depth 3
ii_800x4|-m II -mem 5M -hres 800 -vres 600 -depth 2
ii_1024x2|-m II -mem 5M -hres 1024 -vres 768 -depth 1
iix_640x8|-m IIx -mem 5M -hres 640 -vres 480 -depth 3
"
echo "$VARIANTS" | while IFS='|' read -r name opts; do
    [ -n "$name" ] || continue
    out=src/cfg/$name; w=$(mktemp -d)
    (cd third_party/minivmac-setup/.. && "$TOOL" -t ndsa -sound 1 -drives 6 $opts > "$w/s.sh") \
        || { echo "setup failed: $name ($opts)"; cat "$w/s.sh"; exit 1; }
    (cd "$w" && my_project_d="./" bash s.sh >/dev/null 2>&1)
    mkdir -p "$out"
    for f in CNFUDPIC.h CNFUDOSG.h CNFUDALL.h STRCONST.h; do cp "$w/cfg/$f" "$out/"; done
    rm -rf "$w"
    # the split video memory takes more address-table entries (GLOBGLUE.c)
    sed -i '' 's/^#define MaxATTListN .*/#define MaxATTListN 48/' "$out/CNFUDPIC.h"
    # the glue (osglu_frank.c) sees no CNFUDPIC.h: what it needs of it
    { echo; echo "/* frank-mac: from CNFUDPIC.h, for the glue */";
      grep -E "^#define (IncludeVidMem|kVidMemRAM_Size|EmVidCard) " "$out/CNFUDPIC.h"; } >> "$out/CNFUDOSG.h"
    echo "$name: $(grep -h 'define CurEmMd\|define vMacScreen\|define kRAMa_Size\|define kRAMb_Size' $out/*.h | awk '{print $3}' | tr '\n' ' ')"
done
