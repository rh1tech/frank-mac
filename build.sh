#!/bin/bash
# frank-mac — build for one board: ./build.sh [BOARD] [-hid] [-pio] [-clean]
#   BOARD: M2 (default), NA NB OL FN FZ AF PC M1 DV Z0, or HOST (the desktop build, SDL2)
#   -hid:  the release image: the native USB port is the keyboard/mouse host
#          (no console); without it the dev image: the USB CDC console
#   -pio:  HDMI by PIO (frank-sdk's hdmi_pio, as frank-neogeo) in place of the HSTX
# Output: build-<board>[-pio][-hid]/<board>_frank-mac[-pio][-hid].uf2
# SPDX-License-Identifier: GPL-2.0-only
set -e
cd "$(dirname "$0")"
BOARD=M2; CLEAN=0; HID=OFF; SUFFIX=""; PIO=""; PSUF=""
for a in "$@"; do
    case $a in
        -clean) CLEAN=1 ;;
        -hid) HID=ON; SUFFIX="-hid" ;;
        -pio) PIO="-DFRANK_HDMI_BACKEND=pio"; PSUF="-pio" ;;
        -h|--help) sed -n 2,8p "$0"; exit 0 ;;
        *) BOARD=$(echo "$a" | tr a-z A-Z) ;;
    esac
done
if [ "$BOARD" = HOST ]; then
    B=build-host; [ $CLEAN = 1 ] && rm -rf "$B"
    cmake -S host -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null && cmake --build "$B"
    echo "$B/frank-mac-host -m MACHINE [-roms DIR] DISK..."; exit 0
fi
B=build-$(echo "$BOARD" | tr A-Z a-z)$PSUF$SUFFIX
[ $CLEAN = 1 ] && rm -rf "$B"
: "${PICO_SDK_PATH:=$HOME/pico/pico-sdk}"
cmake -S . -B "$B" -G Ninja -DFRANK_BOARD="$BOARD" -DMAC_USB_HID=$HID $PIO -DPICO_SDK_PATH="$PICO_SDK_PATH" \
    ${FRANK_SDK:+-DFRANK_SDK=$FRANK_SDK} >/dev/null
cmake --build "$B"
ls -1 "$B"/*.uf2
