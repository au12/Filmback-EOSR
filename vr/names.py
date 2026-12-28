#!/usr/bin/env python3
"""names.py - where the names inside filmback.mo are in the camera's memory.

    names.py build/cam/one.o build/vr/filmback > build/vr/filmback.nm

The file for the camera has lost them. one.o is the same file before that; Magic Lantern's
linker puts its parts one behind the other in the order .text, .data, .bss and then the rest.
This says where each name must be then, and checks it against what is really there.

GPL-2.0-or-later. Part of Filmback.
"""
import re
import struct
import subprocess
import sys

obj, image = sys.argv[1:3]
tool = sys.argv[3] if len(sys.argv) > 3 else "arm-none-eabi-"


def run(*a):
    return subprocess.run(a, capture_output=True, text=True, check=True).stdout


known = {n: int(a, 16) for a, n in (x.split() for x in open(image + ".map"))}
data = open(image + ".bin", "rb").read()
raw = open(obj, "rb").read()
parts = []
for m in re.finditer(r"^\s*\d+ (\S+)\s+(\w+)\s+\w+\s+\w+\s+(\w+)\s+2\*\*(\d+)\n\s+(.*)$", run(tool + "objdump", "-h", obj), re.M):
    if "ALLOC" in m[5]:
        parts.append((m[1], int(m[2], 16), int(m[3], 16), "CONTENTS" in m[5]))
order = {".text": 0, ".data": 1, ".bss": 2}
parts.sort(key=lambda p: order.get(p[0], 3))
at, base = known["place"], {}
for name, size, off, real in parts:
    at = (at + 15) & -16        # it takes 16 for each of them, whatever they ask for
    base[name] = at
    if real:        # everything that no relocation changes has to be there: most of the words
        here = at - known["place"]
        a, b = struct.unpack_from("<%dI" % (size // 4), raw, off), struct.unpack_from("<%dI" % (size // 4), data, here)
        same = sum(x == y for x, y in zip(a, b))
        if same < size // 4 * (0.05 if name == ".data" else 0.6):
            raise SystemExit("names.py: %s isn't at %08x: %d of %d words are the same" % (name, at, same, size // 4))
    at += size
for line in run(tool + "objdump", "-t", obj).splitlines():
    m = re.match(r"^(\w{8}) (.{7}) (\S+)\s+(\w{8}) (\S+)$", line)
    if m and m[3] in base and not m[5].startswith("$") and "d" not in m[2]:
        print("%08x %s %s %d" % (base[m[3]] + int(m[1], 16), "t" if m[3].startswith(".text") and "O" not in m[2] else "d", m[5], int(m[4], 16)))
have = re.search(r"^(\w{8}) .{7} (\S+)\s+\w{8} __module_cbr_filmback$", run(tool + "objdump", "-t", obj), re.M)
if base[have[2]] + int(have[1], 16) != known["__module_cbr_filmback"]:
    raise SystemExit("names.py: the parts lie elsewhere")
