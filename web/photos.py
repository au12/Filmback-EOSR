#!/usr/bin/env python3
"""photos.py - what lies in front of the camera on the Film Lab's page, which has a shutter
button: raws, and pictures of the same for its display.

    web/photos.py docs/photos build/lab

GPL-2.0-or-later. Part of Filmback.
"""
import os
import shutil
import subprocess
import sys

from PIL import Image, ImageFilter

MKCR3 = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "mkcr3")
SCENES = ["dunes", "hall", "flowers", "bridge", "owl", "valley", "coffee", "fireworks"]    # in turn, as in screen.js

photos, to = sys.argv[1:]
for name in SCENES:
    at = os.path.join(photos, name + ".jpg")
    shutil.copy(at, os.path.join(to, "view"))
    raw = os.path.join(to, "raw", name)
    # as soft as a lens draws it: finer lines would shimmer in color
    Image.open(at).convert("RGB").resize((2052, 1368), Image.LANCZOS).filter(ImageFilter.GaussianBlur(1.1)).save(raw + ".ppm")
    # small, and without the noise that a sensor adds: noise can't be packed
    subprocess.run([MKCR3, raw + ".ppm", raw + ".CR3", "--size", "2052", "1368", "--no-noise"], check=True, stdout=subprocess.DEVNULL)
    os.remove(raw + ".ppm")
