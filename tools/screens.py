#!/usr/bin/env python3
"""screens.py - takes the pictures in the documentation again.

    make screens [ONLY=home,sheet]      docs/screenshots
    make samples                        docs/films. screens.py samples GOLD200.FLM ...: only what shows those

The screens come out of the virtual EOS R, which runs the file that goes on the camera's card: what
is on the display, dot for dot. The raws are made from the photos in docs/photos.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import re
import shutil
import subprocess
import sys

from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
sys.path.insert(0, os.path.join(ROOT, "tests"))
import rig  # noqa: E402
from rolls import FRAME, LESS, MORE, OUT, done, settings, tap, to  # noqa: E402

PHOTOS = os.path.join(ROOT, "docs", "photos")
SHOTS = os.path.join(ROOT, "docs", "screenshots")
SAMPLES = os.path.join(ROOT, "docs", "films")
RAWS = os.path.join(rig.BUILD, "screens")

# A roll, as people take one: some things once, some a few times. The photo, how much of it, where that
# is, and by how much it is off in light.
ROLL = [("dunes", 1, .5, .5), ("dunes", .62, .9, .55), ("flowers", 1, .5, .5), ("flowers", .55, .2, .7), ("owl", 1, .5, .5), ("owl", .7, .45, .3), ("coffee", 1, .5, .5), ("bridge", 1, .5, .5),
        ("bridge", .6, .3, .2, -.7), ("rocket", 1, .5, .5), ("cat", 1, .5, .5), ("valley", .6, .35, .3), ("valley", 1, .5, .5), ("hall", 1, .5, .4), ("cat", .8, .5, .4), ("hall", .55, .25, .3),
        ("hall", .5, .75, .5), ("flowers", .4, .7, .3), ("pad", 1, .5, .5), ("fireworks", 1, .5, .5), ("fireworks", .65, .4, 0), ("station", 1, .5, .5), ("aurora", 1, .5, .5), ("station", .6, .2, .6)]
NIGHT = [("bridge", 1, .5, .5), ("bridge", .6, .3, .2), ("fireworks", 1, .5, .5), ("pad", 1, .5, .5), ("aurora", 1, .5, .5), ("fireworks", .7, .4, .1), ("station", 1, .5, .5)]


def raw(name, part=1.0, x=.5, y=.5, off=0.0):
    """That photo as a raw of the EOS R, small: the screens are made from the small copy in it."""
    path, src, mkcr3 = os.path.join(RAWS, f"{name}-{part}-{x}-{y}-{off}.CR3"), os.path.join(PHOTOS, name + ".jpg"), os.path.join(rig.BUILD, "mkcr3")
    if not os.path.exists(path) or os.path.getmtime(path) < max(os.path.getmtime(src), os.path.getmtime(mkcr3)):
        os.makedirs(RAWS, exist_ok=True)
        im = Image.open(src).convert("RGB")
        w, h = int(im.width * part), int(im.height * part)
        left, top = int((im.width - w) * x), int((im.height - h) * y)
        # as soft as a lens draws it: such fine lines as in a finished picture would shimmer
        im.crop((left, top, left + w, top + h)).resize((2100, 1400), Image.LANCZOS).filter(ImageFilter.GaussianBlur(1.3)).save(path + ".ppm")
        subprocess.run([mkcr3, path + ".ppm", path, "--size", "2100", "1400", "--seed", str(1 + len(os.listdir(RAWS))), "--iso", "200", *(["--ev", str(-off)] if off else [])], check=True, stdout=subprocess.DEVNULL)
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

    def take(self, photos):
        for x in photos:
            self(f"shoot {raw(*x)}", "run 700")
            self.at += 1

    def scene(self, *what):
        """What is in front of the camera: Canon's own picture, while Filmback is closed."""
        path = os.path.join(RAWS, "scene.ppm")
        os.makedirs(RAWS, exist_ok=True)
        im = Image.open(os.path.join(PHOTOS, what[0] + ".jpg")).convert("RGB")
        im.resize((720, 480), Image.LANCZOS).save(path)
        self("scene " + path)

    def develop(self):
        to(self, 1)
        self("press set", "run 400")
        if self.page == "sheet":
            self("press set")


KINDS = ["NEGATIVE", "SLIDE", "BW", "CINE", "other"]


def kind(film):
    """Which row of the kinds it is in: as film_group() in app/films.c."""
    if film in ("HIE", "AEROCHR", "PLAIN"):
        return 4
    with open(os.path.join(ROOT, "films", film + ".FLM")) as f:
        return 3 if film == "CINE400D" else KINDS.index(re.search(r"^KIND +(\w+)", f.read(), re.M)[1])


def way(a, b):
    """The keys from one film to another of the same kind."""
    with open(os.path.join(ROOT, "films", "ORDER.TXT")) as f:
        shelf = [x.split(".")[0] for x in f.read().split()]
    shelf = [x for x in shelf if kind(x) == kind(b)]
    n = shelf.index(b) - (shelf.index(a) if a in shelf else 0)
    return ["next" if n > 0 else "prev"] * abs(n)


def choose(r, a, b):
    """From the page with the kinds, where a's is chosen, to film b on the shelf."""
    n = kind(b) - kind(a)
    r.press(*["next" if n > 0 else "prev"] * abs(n), "set", *way(a, b))


def load(r, a, b, shorter=0):
    """From Home, with film a loaded: loads film b."""
    to(r, 2)
    r.press("set")
    choose(r, a, b)
    r.press(*["down" if shorter > 0 else "up"] * abs(shorter), "set")
    r.close()


def rolls(only):
    """A card and its rolls, from the first start on."""
    t, r = Fine(), Camera(only)
    r.scene("dunes")
    r("press trash", "run 420")
    r.shot("start")
    r.until("quiet", 20000)
    r.press("set", "set")
    settings(r, {1: 1})                 # phone size: this isn't about the prints
    r.close()
    r.take(ROLL[:13])
    r.scene("hall")
    r.take(ROLL[13:14])
    r.until("var notice_up 1", 20000)
    r("run 300")
    r.shot("count")
    r("run 4000")
    r.open()
    r.shot("home")
    r.press("play")
    r.shot("photo")
    r.press("menu")
    to(r, 2)
    r.press("set")
    r.shot("kinds")
    choose(r, "GOLD200", "PORTR800")
    r.shot("shelf")
    r.press("info")
    r.shot("shelf-all")
    r.press("info", "menu")
    choose(r, "GOLD200", "HP5")
    r.shot("shelf-bw")
    r.press("menu", "menu")
    to(r, 1)
    r.press("set")
    if r.page == "sheet":
        tap(r, FRAME[2], OUT, FRAME[5], MORE, MORE)
        r.shot("sheet")
        r.press("menu")
    r.close()
    r.take(ROLL[14:24] + ROLL[:11])
    r.scene("cat")
    r.take(ROLL[11:12])
    r.until("var notice_up 3", 90000)
    r("run 3300")
    r.shot("full")
    r.until("page darkroom", 40000)
    done(t, r, "the first roll")
    r.until("quiet", 20000)
    r.shot("developed")
    r.press("menu")
    # two short rolls, one of them not developed yet, and then another film, at night
    load(r, "GOLD200", "TRIX400", 2)
    r.take([ROLL[i] for i in (6, 12, 13, 14, 4, 5, 11, 7, 0, 1, 23, 22)])
    r("run 8000")
    r.open()
    if r.page != "darkroom":
        r.develop()
    done(t, r, "the second roll")
    r.until("quiet", 20000)
    r.press("menu")
    load(r, "TRIX400", "VISION5")
    r.take([ROLL[i] for i in (2, 10, 3, 17, 4, 0, 6)])
    r("run 8000")
    r.open()
    load(r, "VISION5", "CINE800T", -2)
    r.take(NIGHT)
    r("run 4000")
    r.open()
    r.shot("home-night")
    to(r, 3)
    r.press("set")
    r.shot("prints")
    r.press("next", "set")
    r.shot("roll")
    r.press("menu", "menu")
    to(r, 4)
    r.press("set", "set", "set")        # full size from here on
    r.shot("settings")
    to(r, 11, "next", "prev")
    r.press("set")
    r.shot("help")
    r.press("menu", "menu")
    r.develop()
    while r.lab["frame"] < 2 or r.lab["rows"] == 0 or r.lab["row"] * 100 < r.lab["rows"] * 58:
        r("run 50")
    r.shot("darkroom")
    r.end()


def samples(only=()):
    """Every film on the same four photos, and six films on one photo each."""
    os.makedirs(SAMPLES, exist_ok=True)

    def printed(film, photo, w, h):
        out = os.path.join(RAWS, f"{film}-{photo}.jpg")
        subprocess.run([os.path.join(rig.BUILD, "fbdev"), os.path.join(ROOT, "films", film), raw(photo), out, "--phone", "--quality", "95"], check=True, capture_output=True)
        im = Image.open(out).convert("RGB").resize((w, h), Image.LANCZOS)
        os.remove(out)
        return im

    with open(os.path.join(ROOT, "films", "ORDER.TXT")) as f:
        order = [x for x in f.read().split() if not only or x in only]
    for film in order:
        s = Image.new("RGB", (360 * 4 + 18, 240), (255, 255, 255))
        for i, n in enumerate(["coffee", "cat", "rocket", "station"]):
            s.paste(printed(film, n, 360, 240), (i * 366, 0))
        s.save(os.path.join(SAMPLES, film.split(".")[0].lower() + ".jpg"), quality=86)
    six = ["PORTR400.FLM", "GOLD200.FLM", "VELVIA50.FLM", "KODACHRM.FLM", "CINE800T.FLM", "TRIX400.FLM"]
    if only and not set(six) & set(only):
        return
    s = Image.new("RGB", (480 * 3 + 16, 320 * 2 + 8), (255, 255, 255))
    for i, film in enumerate(six):
        s.paste(printed(film, "cat" if i < 3 else "rocket", 480, 320), (i % 3 * 488, i // 3 * 328))
    s.save(os.path.join(SAMPLES, "sheet.jpg"), quality=88)


def for_the_lab(only):
    """The same roll as files, named as the camera does it. The Film Lab in au12/Filmback takes its pictures with them."""
    to_ = os.path.join(RAWS, "roll")
    os.makedirs(to_, exist_ok=True)
    for i, x in enumerate(ROLL):
        shutil.copyfile(raw(*x), os.path.join(to_, f"IMG_{i + 1:04d}.CR3"))


PARTS = [rolls, for_the_lab]

if __name__ == "__main__":
    os.makedirs(SHOTS, exist_ok=True)
    if sys.argv[1:2] == ["samples"]:
        samples(sys.argv[2:])
        sys.exit()
    words = [w for a in sys.argv[1:] for w in a.split(",") if w]
    for part in PARTS:
        part(words)
