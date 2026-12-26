#!/usr/bin/env python3
"""photos.py - the photos of the Film Lab: small ones for its contact sheet, and raws for the
camera on the page, which has a shutter button.

    web/photos.py FOLDER        with the photos in it

GPL-2.0-or-later. Part of Filmback.
"""
import os
import subprocess
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
MKCR3 = os.path.join(HERE, "..", "build", "mkcr3")
RAWS = ["flowers", "station", "owl", "pad", "aurora", "coffee"]      # what lies in front of the camera, in turn

to = sys.argv[1]
for name in sorted(x[:-4] for x in os.listdir(to) if x.endswith(".jpg")):
    im = Image.open(os.path.join(to, name + ".jpg")).convert("RGB")
    small = im.copy()
    small.thumbnail((240, 240), Image.LANCZOS)
    small.save(os.path.join(to, "small", name + ".jpg"), quality=88)
    if name not in RAWS:
        continue
    ppm = os.path.join(to, "raw", name + ".ppm")
    im.save(ppm)
    # small, and without the noise that a sensor adds: noise can't be packed
    subprocess.run([MKCR3, ppm, ppm[:-4] + ".CR3", "--size", "2052", "1368", "--no-noise"], check=True, stdout=subprocess.DEVNULL)
    os.remove(ppm)
