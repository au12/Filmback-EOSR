#!/usr/bin/env python3
"""web.py - does the Film Lab make the same prints as the camera? Its engine and its camera
are Filmback's own, built for the browser. fbdev stands in for the EOS R: rolls.py holds
those two together.

Needs `make card host raws`, clang, wasm-ld and node; without them it says so and passes.
GPL-2.0-or-later. Part of Filmback.
"""
import glob
import os
import re
import shutil
import subprocess
import sys
import zipfile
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
UI = os.path.join(ROOT, "web/ui.cjs")
site = os.path.join(BUILD, "site")
r = subprocess.run(["sh", os.path.join(ROOT, "web/build.sh"), site], capture_output=True, text=True)
check(r.returncode == 0 and "warning" not in r.stderr, "the page builds", r.stderr[-800:])
films = sorted(glob.glob(os.path.join(ROOT, "films/*.FLM")))


def scan(b):
    """The picture in a JPEG: from the start of its scan on. In front of it are the notes."""
    return b[b.rindex(b"\xff\xda"):]


def same(job):
    """Both make a print. extra: brightness, white balance, evened out, date, for the phone."""
    i, film, photo, extra = job
    out = os.path.join(BUILD, f"web{i}.jpg")
    ev, wb, even, stamp, phone = extra
    flags = ["--ev", str(ev / 100), "--stamp", str(stamp)] + ["--wb", "film"] * wb + ["--auto"] * even + ["--phone"] * phone
    subprocess.run([FBDEV, film, photo, out, "--seed", str(i + 1)] + flags, check=True, capture_output=True)
    r = subprocess.run(["node", TEST, "print", site, photo, film, out, str(i + 1)] + [str(x) for x in extra], capture_output=True, text=True)
    os.remove(out)
    return r.returncode == 0, f"{os.path.basename(film)}, {os.path.basename(photo)}, {extra}: the same print, dot for dot", r.stdout + r.stderr[-400:]


jobs = [(i, film, raw(i), (0, 0, 0, 0, int(i % 3 == 2))) for i, film in enumerate(films)] + [(29, films[0], raw("big"), (0,) * 5)]
jobs += [(30 + i, films[i * 3], raw(i), extra) for i, extra in enumerate([(33, 0, 0, 1, 0), (-100, 1, 0, 2, 0), (0, 0, 1, 3, 1), (66, 1, 1, 0, 0)])]
with ThreadPoolExecutor(4) as pool:
    for ok, name, more in pool.map(same, jobs):
        check(ok, name, more)
out = os.path.join(BUILD, "web.jpg")
subprocess.run([FBDEV, films[0], raw(0), out], check=True, capture_output=True)
r = subprocess.run(["node", TEST, "page", site, raw(0), out], capture_output=True, text=True)
check(r.returncode == 0, "the page's own parts", r.stdout + r.stderr[-800:])
with zipfile.ZipFile(os.path.join(BUILD, "web.zip")) as z:
    check(z.testzip() is None and z.namelist() == ["Gold 200/IMG_0000.JPG", "Gold 200/IMG_0001.JPG"] and z.read("Gold 200/IMG_0001.JPG") == b"two and more", "a zip that others can read")

# and used like a person does, where there is a browser
r = subprocess.run(["node", UI, site, raw(0), raw(1), raw(2), raw(4)], capture_output=True, text=True)
if r.returncode == 77:
    print("web: the page was not tried in a browser, there is no playwright")
else:
    check(r.returncode == 0, "the page in a browser", r.stdout + r.stderr[-800:])
    if r.returncode == 0:
        with zipfile.ZipFile(os.path.join(BUILD, "roll.zip")) as z:
            check(z.testzip() is None and len(z.namelist()) == 3, "a roll from the page", z.namelist())
        # what the camera on the page has made is what the camera in the hand makes
        with zipfile.ZipFile(os.path.join(BUILD, "camera.zip")) as z:
            names = sorted(z.namelist())
            check(z.testzip() is None and len(names) == 3, "three prints from the camera on the page", names)
            for name, photo in zip(names, ("flowers", "station", "owl")):
                key = 1000000 + int(re.search(r"(\d{4})\.JPG$", name).group(1))
                subprocess.run([FBDEV, os.path.join(BUILD, "own.flm"), f"{site}/photos/raw/{photo}.CR3", out, "--seed", str(key)], check=True, capture_output=True)
                check(scan(z.read(name)) == scan(open(out, "rb").read()), f"{name}, {photo}: as the camera makes it, dot for dot")
page = open(site + "/index.html").read()
check("@VERSION@" not in page, "the page says which version it is")
listed = open(site + "/films/list.txt").read().split()
check(sorted(x for x in listed if x.endswith(".FLM")) == [os.path.basename(f) for f in films], "every film is on its shelf", listed)
script = open(site + "/lab.js").read()
wanted = set(re.findall(r'\$\("([\w-]+)"\)', script)) - {"all"}      # that one is made by the page
check(not [x for x in wanted if f'id="{x}"' not in page], "everything that the page asks for is there", [x for x in wanted if f'id="{x}"' not in page])
for name in re.findall(r'\["(\w+)", "', script.partition("SAMPLES = ")[2].partition(";")[0]):
    check(os.path.exists(f"{site}/photos/{name}.jpg") and os.path.exists(f"{site}/photos/small/{name}.jpg"), f"the sample {name} is there")
print("web: all is well" if not bad else f"web: {bad} failed")
sys.exit(bad > 0)
