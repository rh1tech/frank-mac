#!/bin/bash
# frank-mac — flash the board with nobody at it: ./flash.sh [BOARD] [image.uf2]
# ~BOOT~ over the board's USB CDC console, picotool load -v -x by serial, verify;
# SWD only when the console never answers. Boards and serials: ~/.config/frank/bench.yaml
# SPDX-License-Identifier: MIT
set -e
cd "$(dirname "$0")"
BOARD=$(echo "${1:-M2}" | tr a-z A-Z)
IMG=${2:-$(ls -t build-$(echo "$BOARD" | tr A-Z a-z)/*.uf2 2>/dev/null | head -1)}
[ -f "$IMG" ] || { echo "no image: ./build.sh $BOARD" >&2; exit 1; }
SDK=${FRANK_SDK:-frank-sdk}
F="$SDK/mcp/.venv/bin/frank"   # frank-sdk's bench tool (its mcp/ README), or one on the PATH
[ -x "$F" ] || F=$(command -v frank) || { echo "no frank tool: set up frank-sdk/mcp" >&2; exit 1; }
exec "$F" flash "$BOARD" "$IMG"
