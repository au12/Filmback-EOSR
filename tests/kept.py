#!/usr/bin/env python3
"""kept.py - the first page's pictures are kept on the card, in HOME.DAT. They may be old, half a
file or nonsense: when everything has come to rest, the page is what it is without them.

    python3 tests/kept.py

Needs `make host card raws`. GPL-2.0-or-later. Part of Filmback.
"""
import os
import shutil
import subprocess
import sys
import tempfile

from rig import BUILD, CARD, raw

DESK = os.path.join(BUILD, "desk")
bad = 0


def desk(card, out, *words):
    r = subprocess.run([DESK, card, "720", out, *words], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"desk: {r.stderr}")


def shot(folder, name):
    with open(f"{folder}/{name}.ppm", "rb") as f:
        return f.read()


def change(path, at, what):
    with open(path, "r+b") as f:
        f.seek(at)
        f.write(what)


def cut(path, share):
    os.truncate(path, int(os.path.getsize(path) * share))


def another_raw(card):
    p = f"{card}/DCIM/100EOS_R/IMG_0003.CR3"
    os.remove(p)
    shutil.copy(raw(6), p)
    os.utime(p, (1500000000, 1500000000))


def another_recipe(card):
    p = card + "/FILMBACK/FILMS/GOLD200.FLM"
    with open(p) as f:
        s = f.read()
    with open(p, "w") as f:
        f.write(s.replace("GRAIN ", "SHARP 0\n# GRAIN "))
    os.utime(p, (1500000000, 1500000000))


with tempfile.TemporaryDirectory() as d:
    first = d + "/card"
    shutil.copytree(CARD, first)
    desk(first, d, "open", "wait", "set", "wait", "set", "wait", "close", *(f"photo:{raw(i)}" for i in range(3)), "open", "wait", "shot:there", "close")
    kept = first + "/FILMBACK/HOME.DAT"
    size = os.path.getsize(kept) if os.path.exists(kept) else 0
    assert size > 200000, "nothing has been kept"

    # what the first page has before anything has been read or unpacked
    card = d + "/quick"
    shutil.copytree(first, card)
    desk(card, d, "open", "work:1", "prev", "shot:soon")
    a, b = shot(d, "soon"), shot(d, "there")
    row = 720 * 3
    part = lambda p, y0, y1: p[len(p) - 480 * row:][y0 * row:y1 * row]         # canister and photos
    if part(a, 10, 280) != part(b, 10, 280):
        bad += 1
        print("  FAILED: the canister and the photos aren't there at once")

    cases = {
        "as it was": lambda c: None,
        "half of it": lambda c: cut(c + "/FILMBACK/HOME.DAT", 0.5),
        "nearly all of it": lambda c: cut(c + "/FILMBACK/HOME.DAT", 0.9999),
        "empty": lambda c: cut(c + "/FILMBACK/HOME.DAT", 0),
        "its head is damaged": lambda c: change(c + "/FILMBACK/HOME.DAT", 100, b"\xff" * 40),
        "nonsense": lambda c: change(c + "/FILMBACK/HOME.DAT", 0, os.urandom(size)),
        "its end is missing": lambda c: change(c + "/FILMBACK/HOME.DAT", size - 64, bytes(64)),
        "another raw has that number": another_raw,
        "a raw is gone": lambda c: os.remove(c + "/DCIM/100EOS_R/IMG_0002.CR3"),
        "another recipe": another_recipe,
        "the film is gone": lambda c: os.remove(c + "/FILMBACK/FILMS/GOLD200.FLM"),
        "no films made ready": lambda c: os.remove(c + "/FILMBACK/FILMS.PAK"),
    }
    for what, do in cases.items():
        one, two = d + "/one", d + "/two"
        shutil.copytree(first, one)
        do(one)
        shutil.copytree(one, two)
        if os.path.exists(two + "/FILMBACK/HOME.DAT"):
            os.remove(two + "/FILMBACK/HOME.DAT")
        desk(one, d, "open", "wait", "shot:with")
        desk(two, d, "open", "wait", "shot:without")
        if shot(d, "with") != shot(d, "without"):
            bad += 1
            print(f"  FAILED: {what}: the page isn't what it is without the file")
        shutil.rmtree(one)
        shutil.rmtree(two)
print(f"kept: {len(cases) + 1 - bad} of {len(cases) + 1} went well")
sys.exit(bad > 0)
