#!/usr/bin/env python3
# frank-mac — the board's frame as a PNG: ./tools/shot.py OUT.png [PORT]
# Asks the console for "shot" (the Mac's screen as shown, the menus on it)
# and writes it at the Mac's own size (2x with --x2). PORT: the board's USB
# CDC console (default: the first /dev/cu.usbmodem*).
# SPDX-License-Identifier: GPL-2.0-only
import glob
import sys
import time

import serial
from PIL import Image


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    x2 = "--x2" in sys.argv
    if not args:
        sys.exit(__doc__ or "usage: shot.py OUT.png [PORT] [--x2]")
    out = args[0]
    port = args[1] if len(args) > 1 else sorted(glob.glob("/dev/cu.usbmodem*"))[0]
    s = serial.Serial(port, 115200, timeout=5)
    s.reset_input_buffer()
    s.write(b"~C shot~")
    w = h = None
    pal = None
    rows = []
    t0 = time.time()
    while time.time() - t0 < 60:
        line = s.readline().decode(errors="replace").strip()
        if not line:
            continue
        if line.startswith("SHOT "):
            w, h = map(int, line.split()[1:3])
        elif line.startswith("PAL "):
            p = bytes.fromhex(line[4:])
            pal = list(p)
        elif line.startswith("ERR"):
            sys.exit(line)
        elif line.startswith("OK shot"):
            break
        elif w and len(line) == 2 * w:
            rows.append(bytes.fromhex(line))
    if not w or len(rows) != h:
        sys.exit("shot: got %s rows of %s" % (len(rows), h))
    im = Image.frombytes("P", (w, h), b"".join(rows))
    im.putpalette(pal)
    im = im.convert("RGB")
    if x2:
        im = im.resize((w * 2, h * 2), Image.NEAREST)
    im.save(out)
    print(out, w, h)


if __name__ == "__main__":
    main()
