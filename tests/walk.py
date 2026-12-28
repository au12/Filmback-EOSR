#!/usr/bin/env python3
"""walk.py - somebody presses this and that, for a long time, and every photo has to come up.

What the pages show shares 14 MB with what is made ahead of time. Which of it is there, and
where it lies, depends on everything that was pressed before.

    python3 tests/walk.py [WALKS]

Needs `make host card raws`. GPL-2.0-or-later. Part of Filmback.
"""
import os
import random
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

from rig import BUILD, CARD, HERE, raw

DESK = os.path.join(BUILD, "desk")
# as often as they are really pressed, more or less
KEYS = ["prev", "next"] * 6 + ["left", "right"] * 4 + ["up", "down"] * 2 + ["set"] * 2 + ["info", "back", "play", "zoom"]


def walk(n):
    dice = random.Random(n)
    with tempfile.TemporaryDirectory() as d:
        card = os.path.join(d, "card")
        shutil.copytree(CARD, card)
        films = card + "/FILMBACK/FILMS"
        own = 21 if n % 10 == 7 else n % 3 * 2          # 56 films in all is as many as the shelf holds
        if own:                         # films of one's own: nothing is ready for them
            text = open(films + "/GOLD200.FLM").read().replace("Gold 200", "My own")
            for i in range(own):
                open(f"{films}/OWN{i}.FLM", "w").write(text.replace("My own", f"My own {i}"))
            order = open(films + "/ORDER.TXT").read().split()
            for i in range(own):
                order.insert(dice.randrange(len(order)), f"OWN{i}.FLM")
            open(films + "/ORDER.TXT", "w").write("\n".join(order) + "\n")
        if n % 5 == 4:
            os.remove(card + "/FILMBACK/FILMS.PAK")
        words = ["open", "wait"]
        photos = [0, 0, 3, 9, 40][n % 5]
        if photos:
            words += ["set", "wait", "set", "wait", "close"] + [f"photo:{raw(dice.randrange(8))}" for _ in range(photos)] + ["open", "wait"]
        for _ in range(150):
            words.append(dice.choice(KEYS))
            if dice.random() < 0.7:
                words += [f"work:{dice.randrange(1, 9)}"] if dice.random() < 0.4 else ["wait"]
            words += ["fine", "same"]
        r = subprocess.run([DESK, card, "1024" if n % 4 else "720", d] + words, capture_output=True, text=True)
        return n, r.returncode, r.stderr[-300:]


if __name__ == "__main__":
    many = int(sys.argv[1]) if len(sys.argv) > 1 else 60
    bad = 0
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        for n, rc, said in pool.map(walk, range(many)):
            if rc:
                bad += 1
                print(f"  FAILED: walk {n}: {rc} {said}")
    print(f"walk: {many - bad} of {many} walks went well")
    sys.exit(bad > 0)
