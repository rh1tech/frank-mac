#!/usr/bin/env python3
"""frank-mac: one machine variant's objects into one relocatable object.

    mv_link.py CC OBJCOPY OBJDUMP VARIANT OUT OBJ...

Every global but mac_run_<variant> is made local, so the 15 machines'
Mini vMac globals never meet. On the board (OBJCOPY given) the hot part of
the machine is renamed into one section, .mvfast_<variant>: the 68k core's
functions (MINEM68K.c, but for its floating point and set-up code) and all
of the machine's data, tables and zeroed data. The linker puts every
machine's .mvfast at one address in SRAM (mac_overlay.ld, an overlay) and
main.c copies the chosen machine's in from flash before it runs: the core
then runs from SRAM, and the 15 machines' data take the room of one.

SPDX-License-Identifier: GPL-2.0-only
"""
import os
import re
import subprocess
import sys

# functions of MINEM68K.c left in flash: rare (FPU, set-up, exceptions)
COLD = re.compile(r"(?i)(float|fpu|fp_|fpcp|x80|bit64|softfloat|roundandpack|propagate|normalize|"
                  r"estimate|shift64|shift128|add128|sub128|mul64|div64|sqrt|countleading|packfloat|"
                  r"extractfloat|int32_to|int64_to|_to_int|disasm|m68k_init|minem68k_init|"
                  r"reserveall|itab_setup|m68kitab|setup|_reset|Exception|DoPrivilegeViolation|"
                  r"op_illg|DoCodeA$|DoCodeF$|LocalMemAccessNtfy|Stop)")


def sections(objdump, obj):
    out = subprocess.run([objdump, "-h", obj], capture_output=True, text=True, check=True).stdout
    names = []
    for line in out.splitlines():
        f = line.split()
        if len(f) >= 7 and f[0].isdigit():
            names.append(f[1])
    return names


def main():
    cc, objcopy, objdump, variant, out = sys.argv[1:6]
    objs = sys.argv[6:]
    fast = ".mvfast_" + variant
    tmpdir = out + ".d"
    os.makedirs(tmpdir, exist_ok=True)
    renamed = []
    if objcopy != "-":
        for o in objs:
            base = os.path.basename(o)
            core = base.startswith("MINEM68K")
            args = []
            for s in sections(objdump, o):
                hot = False
                if s.startswith((".data", ".bss", ".rodata")):
                    hot = True
                elif core and s.startswith(".text.") and not COLD.search(s[6:]):
                    hot = True
                if hot:
                    flags = "alloc,load,contents,data" if not s.startswith(".text") else "alloc,load,contents,readonly,code"
                    args += ["--rename-section", "%s=%s,%s" % (s, fast, flags)]
            r = os.path.join(tmpdir, base)
            subprocess.run([objcopy] + args + [o, r], check=True)
            renamed.append(r)
        merged = out + ".r"
        subprocess.run([cc, "-nostdlib", "-Wl,-r", "-o", merged] + renamed, check=True)
        subprocess.run([objcopy, "--keep-global-symbol=mac_run_" + variant, merged, out], check=True)
    else:
        # the desktop (Mach-O): only the symbols made local
        subprocess.run(["ld", "-r", "-o", out, "-exported_symbol", "_mac_run_" + variant] + objs, check=True)


if __name__ == "__main__":
    main()
