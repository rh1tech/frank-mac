#!/bin/bash
# frank-mac — the release images: ./release.sh [A.BB]
# Output, release/<board>_frank-mac_<A_BB>.uf2 for every board with HDMI and
# PSRAM: M2 (FRANK M2 / Murmulator 2.0), NA and NB (FRANK Next rev A and B),
# OL (Olimex RP2350pc), FN (FRANK Nano), FZ (FRANK Z0), AF (Adafruit Fruit
# Jam), PC (Olimex PICO-PC with a Pico 2), M1 (Murmulator 1 with a Pico 2)
# and DV (Pimoroni Pico DV Demo Base with a Pico Plus 2; M1 and DV: PIO
# HDMI), and m2_frank-mac-pio_<A_BB>.uf2 (the M2 with PIO HDMI). The USB host
# images: the keyboard and mouse on the native port, or on PIO-USB where the
# native port is a device (FN, FZ, AF); no console. Z0 (Waveshare
# RP2350-PiZero) builds (./build.sh Z0 -hid) but is not released yet.
# SPDX-License-Identifier: GPL-2.0-only
set -e
cd "$(dirname "$0")"
[ -n "$1" ] && echo "$1" > version.txt
V=$(tr -d '[:space:]' < version.txt); V=${V//./_}
mkdir -p release
rel() {   # rel BOARD [-pio]
    local l; l=$(echo "$1" | tr A-Z a-z)
    ./build.sh "$1" -hid -clean $2 >/dev/null
    cp "build-$l${2:+-pio}-hid/${l}_frank-mac${2:+-pio}-hid.uf2" "release/${l}_frank-mac${2:+-pio}_$V.uf2"
    echo "release/${l}_frank-mac${2:+-pio}_$V.uf2"
}
for b in M2 NA NB OL FN FZ AF PC M1 DV; do rel $b; done
rel M2 -pio
