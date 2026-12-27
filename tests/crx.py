#!/usr/bin/env python3
"""crx.py - reading raws: is every number in them the one that LibRaw finds, is a print the
same with the assembly as without, and what do damaged files do?

    python3 tests/crx.py [RAW.CR3 ...]

It looks at the raws that raws.py has made, and at those that are named: real ones, RAW or
C-RAW. They stay where they are; nothing of them is kept. Needs rawpy for LibRaw's part.
GPL-2.0-or-later. Part of Filmback.
"""
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np

from rig import BUILD, FBDEV, HERE, raw

try:
    import rawpy
except ImportError:
    rawpy = None
GOLD = os.path.join(HERE, "..", "films", "GOLD200.FLM")
bad = 0


def check(ok, name, more=""):
    global bad
    if not ok:
        bad += 1
        print("  FAILED:", name, more)


def libraw(path, out):
    """All of the photo, dot for dot."""
    subprocess.run([FBDEV, "--raw", path, out], check=True, capture_output=True)
    with rawpy.imread(path) as r:
        theirs = r.raw_image.astype(np.uint16)
    ours = np.fromfile(out, np.uint16)
    os.remove(out)
    return ours.size == theirs.size and np.array_equal(ours.reshape(theirs.shape), theirs), f"{theirs.size} numbers"


LAYERS = "NAME Layers\nCONTRAST 92\nLAYERS 70 26 4 -6 104 2 3 12 85\nMIX 110 -8 -2 0 100 0 0 -4 104\nCURVE 0 6 128 126 255 250\nHALATION 60 232 26\nGRAIN 20\n"


def assembly(path, out, *more, film=GOLD):
    """The program for the camera's processor and the one for this computer."""
    one, two = out + ".jpg", out + ".arm.jpg"
    subprocess.run([FBDEV, film, path, one, *more], check=True, capture_output=True)
    subprocess.run(["qemu-arm", os.path.join(BUILD, "fbdev-arm"), film, path, two, *more], check=True, capture_output=True)
    same = open(one, "rb").read() == open(two, "rb").read()
    os.remove(one)
    os.remove(two)
    return same, ""


SIZES = (), ("--phone",), ("--half",), ("--third",)


def damaged(seed, out):
    """Cut off, or with numbers in it that don't belong there. It may say no; it may not go astray."""
    dice = random.Random(seed)
    b = bytearray(open(raw(seed % 8), "rb").read())
    how = seed % 3
    if how == 0:
        del b[dice.randrange(len(b)):]
    else:
        for _ in range(dice.choice([1, 4, 40])):
            at = dice.randrange(len(b) if how == 1 else 4096)
            b[at] = dice.randrange(256)
    path = out + ".CR3"
    open(path, "wb").write(b)
    r = subprocess.run([os.path.join(BUILD, "fbdev-san"), GOLD, path, out + ".jpg", *SIZES[1 + seed // 3 % 3]], capture_output=True, text=True, timeout=300, env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0"))
    for f in (path, out + ".jpg"):
        if os.path.exists(f):
            os.remove(f)
    return "Sanitizer" not in r.stderr and "runtime error" not in r.stderr and 0 <= r.returncode < 10, f"{r.returncode} {r.stderr[-300:]}"


if __name__ == "__main__":
    mine = [raw(i) for i in range(8)] + [raw("big")]
    with tempfile.TemporaryDirectory() as d, ThreadPoolExecutor(os.cpu_count()) as pool:
        jobs = [(f"{os.path.basename(p)}: as LibRaw reads it", pool.submit(libraw, p, f"{d}/r{i}")) for i, p in enumerate(mine + sys.argv[1:])] if rawpy else []
        jobs += [(f"{os.path.basename(p)} {' '.join(more)}: the same print from both", pool.submit(assembly, p, f"{d}/a{i}", *more)) for i, (p, more) in enumerate([(raw(i), SIZES[(i + k) % 4]) for i in range(8) for k in (0, 2)])]
        with open(f"{d}/layers.flm", "w") as f:             # a film whose layers see each other's light
            f.write(LAYERS)
        jobs += [("LAYERS: the same print from both", pool.submit(assembly, raw(2), f"{d}/l", film=f"{d}/layers.flm"))]
        jobs += [(f"damaged file {i}", pool.submit(damaged, i, f"{d}/d{i}")) for i in range(int(os.environ.get("DAMAGED", 90)))]
        for name, job in jobs:
            check(*[job.result()[0], name, job.result()[1]])
    print(f"crx: {len(jobs) - bad} of {len(jobs)} are right" + ("" if rawpy else ". LibRaw was not asked, there is no rawpy"))
    sys.exit(bad > 0)
