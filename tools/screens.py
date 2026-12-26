#!/usr/bin/env python3
"""screens.py - takes the pictures in the documentation again.

    make screens [ONLY=home,sheet]      docs/screenshots
    make samples                        docs/films

The screens come out of the virtual EOS R, which runs the file that goes on the camera's card: what
is on the display, dot for dot. The raws are made from the photos in docs/photos.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import subprocess
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
sys.path.insert(0, os.path.join(ROOT, "tests"))
import rig  # noqa: E402
from rolls import FRAME, LESS, MORE, OUT, done, settings, tap, to  # noqa: E402

PHOTOS = os.path.join(ROOT, "docs", "photos")
SHOTS = os.path.join(ROOT, "docs", "screenshots")
SAMPLES = os.path.join(ROOT, "docs", "films")
RAWS = os.path.join(rig.BUILD, "screens")
NAMES = sorted(x[:-4] for x in os.listdir(PHOTOS) if x.endswith(".jpg"))


def raw(name):
    """That photo as a raw of the EOS R, small: the screens are made from the small copy in it."""
    path, src, mkcr3 = os.path.join(RAWS, name + ".CR3"), os.path.join(PHOTOS, name + ".jpg"), os.path.join(rig.BUILD, "mkcr3")
    if not os.path.exists(path) or os.path.getmtime(path) < max(os.path.getmtime(src), os.path.getmtime(mkcr3)):
        os.makedirs(RAWS, exist_ok=True)
        im = Image.open(src).convert("RGB")
        turned = im.height > im.width
        if turned:
            im = im.rotate(90, expand=True)
        im.save(path + ".ppm")
        subprocess.run([mkcr3, path + ".ppm", path, "--size", "2100", "1400", "--seed", str(NAMES.index(name) + 1), "--iso", "200", *(["--turned", "6"] if turned else [])], check=True, stdout=subprocess.DEVNULL)
        os.remove(path + ".ppm")
    return path


class Fine:
    """What a test would check is only said here."""
    def __call__(self, ok, what, more=""):
        if not ok:
            print("  !", what, more)
        return ok


class Camera(rig.R):
    def __init__(self, only, **k):
        super().__init__(**k)
        self.only, self.at = only, 0

    def shot(self, name):
        if self.only and name not in self.only:
            return
        out = os.path.join(SHOTS, name + ".png")
        self.picture(out + ".ppm")
        Image.open(out + ".ppm").save(out, optimize=True)
        os.remove(out + ".ppm")
        print("  " + name, flush=True)

    def take(self, n):
        for _ in range(n):
            self(f"shoot {raw(NAMES[self.at % len(NAMES)])}", "run 700")
            self.at += 1
        self("run 3000")

    def scene(self, name):
        """What is in front of the camera."""
        path = os.path.join(RAWS, "scene.ppm")
        im = Image.open(os.path.join(PHOTOS, name + ".jpg")).convert("RGB")
        im.resize((720, 480), Image.LANCZOS).save(path)
        self("scene " + path)


def rolls(only):
    """A card and its rolls, from the first start on."""
    t, r = Fine(), Camera(only)
    r.scene(NAMES[0])
    r("press trash", "run 420")
    r.shot("start")
    r.until("quiet", 20000)
    r.shot("shelf")
    r.press("next", "next")
    r.shot("shelf-2")
    r.press("prev", "prev", "prev", "down", "down")        # Portra 400, 12 frames
    r.press("set")
    settings(r, {1: 1})                 # phone size: this isn't about the prints
    r.close()
    r.take(12)
    r.open()
    to(r, 1)
    r("press set", "run 400")
    if r.page == "sheet":
        r("press set")
    r.until("file B:/DCIM/ROLL0001/IMG_0006.JPG", 90000)
    r("run 900")
    r.shot("darkroom")
    done(t, r, "the first roll")
    r.until("quiet", 20000)
    r.shot("developed")
    r.press("menu")
    r.end()


def samples():
    """Every film on the same four photos, and six films on one photo each."""
    os.makedirs(SAMPLES, exist_ok=True)

    def printed(film, photo, w, h):
        out = os.path.join(RAWS, f"{film}-{photo}.jpg")
        subprocess.run([os.path.join(rig.BUILD, "fbdev"), os.path.join(ROOT, "films", film), raw(photo), out, "--phone", "--quality", "95"], check=True, capture_output=True)
        im = Image.open(out).convert("RGB").resize((w, h), Image.LANCZOS)
        os.remove(out)
        return im

    with open(os.path.join(ROOT, "films", "ORDER.TXT")) as f:
        order = f.read().split()
    for film in order:
        s = Image.new("RGB", (360 * 4 + 18, 240), (255, 255, 255))
        for i, n in enumerate(["coffee", "cat", "rocket", "station"]):
            s.paste(printed(film, n, 360, 240), (i * 366, 0))
        s.save(os.path.join(SAMPLES, film.split(".")[0].lower() + ".jpg"), quality=86)
    s = Image.new("RGB", (480 * 3 + 16, 320 * 2 + 8), (255, 255, 255))
    for i, film in enumerate(["PORTR400.FLM", "GOLD200.FLM", "VELVIA50.FLM", "KODACHRM.FLM", "CINE800T.FLM", "TRIX400.FLM"]):
        s.paste(printed(film, "cat" if i < 3 else "rocket", 480, 320), (i % 3 * 488, i // 3 * 328))
    s.save(os.path.join(SAMPLES, "sheet.jpg"), quality=88)


PARTS = [rolls]

if __name__ == "__main__":
    os.makedirs(SHOTS, exist_ok=True)
    if sys.argv[1:] == ["samples"]:
        samples()
        sys.exit()
    words = [w for a in sys.argv[1:] for w in a.split(",") if w]
    for part in PARTS:
        part(words)
