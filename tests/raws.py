"""raws.py - raws for the tests, out of the free photos in docs/photos.

    python3 tests/raws.py OUT_FOLDER [NAME ...]

They are small, so that a whole roll of them doesn't take long; big.CR3 is as large as a
real one. mkcr3 packs them as an EOS R does.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import subprocess
import sys

from PIL import Image, ImageOps

HERE = os.path.dirname(os.path.abspath(__file__))
PHOTOS = os.path.join(HERE, "..", "docs", "photos")
MKCR3 = os.path.join(HERE, "..", "build", "mkcr3")
SMALL = ["--size", "2100", "1400"]       # the least that mkcr3 can: a raw of the R has two halves
# name: photo, mirrored, what mkcr3 is told
RAWS = {
    "t0": ("cat", 0, SMALL),
    "t1": ("station", 0, SMALL + ["--iso", "400"]),
    "t2": ("owl", 0, SMALL + ["--iso", "1600", "--light", "3"]),
    "t3": ("coffee", 0, SMALL + ["--light", "4", "--turned", "6"]),
    "t4": ("flowers", 1, SMALL + ["--iso", "800", "--turned", "8"]),
    "t5": ("rocket", 0, SMALL + ["--iso", "12800", "--light", "5"]),
    "t6": ("pad", 0, SMALL + ["--light", "2"]),
    "t7": ("aurora", 1, SMALL + ["--iso", "3200"]),
    "other": ("cat", 1, ["--size", "4176", "2784"]),       # as large as the 1.6x crop of the EOS R
    "big": ("owl", 0, []),
}


def make(out, name):
    photo, mirrored, told = RAWS[name]
    path = os.path.join(out, name + ".CR3")
    src = os.path.join(PHOTOS, photo + ".jpg")
    if os.path.exists(path) and os.path.getmtime(path) > max(os.path.getmtime(src), os.path.getmtime(MKCR3), os.path.getmtime(__file__)):
        return path
    im = Image.open(src).convert("RGB")
    if mirrored:
        im = ImageOps.mirror(im)
    ppm = f"{path}.{os.getpid()}.ppm"
    im.save(ppm)
    subprocess.run([MKCR3, ppm, path + ".new", "--seed", str(1 + sorted(RAWS).index(name)), *told], check=True, stdout=subprocess.DEVNULL)
    os.remove(ppm)
    os.replace(path + ".new", path)
    return path


if __name__ == "__main__":
    os.makedirs(sys.argv[1], exist_ok=True)
    for n in sys.argv[2:] or RAWS:
        make(sys.argv[1], n)
