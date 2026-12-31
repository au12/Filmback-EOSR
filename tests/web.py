#!/usr/bin/env python3
"""web.py - what this camera brings to the Film Lab of all cameras: does its engine make the
same prints in a browser as in the camera, and does the camera itself work there? fbdev stands
in for the EOS R: rolls.py holds those two together. The page is tested where it is, in
https://github.com/au12/Filmback.

Needs `make card host raws`, clang, wasm-ld and node; without them it says so and passes.
GPL-2.0-or-later. Part of Filmback.
"""
import glob
import json
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

from rig import BUILD, FBDEV, HERE, raw

bad = 0


def check(ok, name, more=""):
    global bad
    if not ok:
        bad += 1
        print("  FAILED:", name, more)


need = [n for n in ("clang", "wasm-ld", "node") if not shutil.which(n)]
if need:
    print("web: left out, there is no", " and no ".join(need))
    sys.exit(0)
ROOT = os.path.join(HERE, "..")
TEST = os.path.join(ROOT, "web/test.mjs")
lab = os.path.join(BUILD, "lab")
r = subprocess.run(["sh", os.path.join(ROOT, "web/lab.sh"), lab], capture_output=True, text=True)
check(r.returncode == 0 and "warning" not in r.stderr, "it is made", r.stderr[-800:])
films = sorted(glob.glob(os.path.join(ROOT, "films/*.FLM")))


def scan(b):
    """The picture in a JPEG: from the start of its scan on. In front of it are the notes."""
    return b[b.rindex(b"\xff\xda"):]


def same(job):
    """Both make a print. extra: brightness, white balance, evened out, date, size."""
    i, film, photo, extra = job
    out = os.path.join(BUILD, f"web{i}.jpg")
    ev, wb, even, stamp, size = extra
    flags = ["--ev", str(ev / 100), "--stamp", str(stamp)] + ["--wb", "film"] * wb + ["--auto"] * even + [[], ["--phone"], ["--half"]][size]
    subprocess.run([FBDEV, film, photo, out, "--seed", str(i + 1)] + flags, check=True, capture_output=True)
    r = subprocess.run(["node", TEST, "print", lab, photo, film, out, str(i + 1)] + [str(x) for x in extra], capture_output=True, text=True)
    os.remove(out)
    return r.returncode == 0, f"{os.path.basename(film)}, {os.path.basename(photo)}, {extra}: the same print, dot for dot", r.stdout + r.stderr[-400:]


jobs = [(i, film, raw(i), (0, 0, 0, 0, (0, 2, 1)[i % 3])) for i, film in enumerate(films)] + [(len(films), films[0], raw("big"), (0,) * 5)]
jobs += [(len(films) + 1 + i, films[i * 3], raw(i), extra) for i, extra in enumerate([(33, 0, 0, 1, 0), (-100, 1, 0, 2, 0), (0, 0, 1, 3, 1), (66, 1, 1, 0, 2)])]
with ThreadPoolExecutor(4) as pool:
    for ok, name, more in pool.map(same, jobs):
        check(ok, name, more)

# the camera on the page: a film goes in, three photos are taken and developed
out = os.path.join(BUILD, "webroll")
shutil.rmtree(out, ignore_errors=True)
os.makedirs(out)
own = os.path.join(ROOT, "films/GOLD200.FLM")
r = subprocess.run(["node", TEST, "camera", lab, own, out, raw(0), raw(1), raw(2)], capture_output=True, text=True)
prints = sorted(os.listdir(out))
check(r.returncode == 0 and len(prints) == 3, "the camera on the page develops a roll", r.stdout + r.stderr[-600:])
for name, i in zip(prints, range(3)):
    want = os.path.join(BUILD, "web.jpg")
    subprocess.run([FBDEV, own, raw(i), want, "--seed", str(1000000 + int(name[-8:-4]))], check=True, capture_output=True)
    check(scan(open(os.path.join(out, name), "rb").read()) == scan(open(want, "rb").read()), f"{name}: as the camera makes it, dot for dot")

# and what lies beside the engine
about = json.load(open(f"{lab}/camera.json"))
check(about["version"] == open(os.path.join(ROOT, "VERSION")).read().strip() and about["id"] == "eosr", "it says which version it is", about)
scenes = re.findall(r'"(\w+)"', open(f"{lab}/screen.js").read().partition("SCENES = [")[2].partition("]")[0])
check(len(scenes) > 2 and not [s for s in scenes if not os.path.exists(f"{lab}/raw/{s}.CR3") or not os.path.exists(f"{lab}/view/{s}.jpg")], "every photo that it can take is there", scenes)
print("web: all is well" if not bad else f"web: {bad} failed")
sys.exit(bad > 0)
