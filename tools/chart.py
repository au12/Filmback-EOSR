"""chart.py - what films.py has to know about this camera: how to make a raw of color patches, and how to
develop it. GPL-2.0-or-later. Part of Filmback.
"""
import os
import re
import subprocess

import numpy as np

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
REPO = "https://github.com/au12/Filmback-EOSR"
SEEN = "They ran in the virtual EOS R. Filmback has never run on a real one."


def raw(light, folder):
    """A raw as the EOS R writes it. light: rows of patches, each red, green, blue, where 1 fills the sensor."""
    w, h, path = 2400, 1800, os.path.join(folder, "chart.CR3")
    with open(os.path.join(ROOT, "engine", "fb_int.h")) as f:       # a print is lighter by this much than what the sensor saw
        base = int(re.search(r"define FB_BASE (\d+)", f.read()).group(1)) / 100
    with open(os.path.join(folder, "chart.ppm"), "wb") as f:
        f.write(b"P6\n%d %d\n65535\n" % (w, h) + np.clip(np.repeat(np.repeat(light, h // light.shape[0], 0), w // light.shape[1], 1) * 65535 + .5, 0, 65535).astype(">u2").tobytes())
    subprocess.run([os.path.join(ROOT, "build", "mkcr3"), f.name, path, "--linear", "--size", str(w), str(h), "--ev", str(-base)], check=True)
    return path


def develop(film, raw_, out):
    subprocess.run([os.path.join(ROOT, "build", "fbdev"), film, raw_, out, "--no-grain", "--no-glow"], check=True, capture_output=True)
