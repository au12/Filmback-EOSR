"""rig.py - drive the virtual EOS R from a test.

    r = R(shot=5)                       a card with Filmback, and five photos on it
    r("press trash", "run 500")         what it answers, line by line
    r.page, r.state.lent, r.var("stage")

A test is a function whose name begins with test_. run(globals()) runs those of a file side
by side, each with a camera of its own.

GPL-2.0-or-later. Part of Filmback.
"""
import inspect
import multiprocessing
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import traceback
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, "..", "build")
VR = os.path.join(BUILD, "vr", "vr")
PROGRAM = os.path.join(BUILD, "vr", "filmback")
CARD = os.path.join(BUILD, "card")
RAWS = os.path.join(BUILD, "raws")
FBDEV = os.path.join(BUILD, "fbdev")


def raw(i):
    """A small raw; there are eight of them."""
    return os.path.join(RAWS, f"t{i % 8}.CR3" if isinstance(i, int) else i + ".CR3")


class Stopped(Exception):
    """The virtual R has stopped the program: a real one might not have liked it."""


class State:
    def __init__(self, line):
        self.d = dict(x.split("=", 1) for x in line.split())

    def __getattr__(self, name):
        try:
            v = self.d[name]
        except KeyError:
            raise AttributeError(name) from None
        try:
            return int(v, 16) if name == "mode" else int(v)
        except ValueError:
            return v


class R:
    """A camera and its card."""

    def __init__(self, shot=0, boot=True, card=CARD, **knobs):
        self.p = subprocess.Popen([VR, PROGRAM], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=dict(os.environ, VR_JOBS=os.environ.get("VR_JOBS", "1")))
        self.log = []
        self.taken = 0
        if card:
            self("card " + card)
        for k, v in knobs.items():
            self(f"knob {k} {v}")
        if boot:
            self("boot", "run 2000")
            if shot:
                self.shoot(shot)
                self("run 3000")        # Canon has shown the last one, and written them all

    def __call__(self, *commands):
        out = []
        for c in commands:
            for line in c.split("\n"):
                if not line.strip():
                    continue
                self.log.append("> " + line)
                self.p.stdin.write(line + "\n")
                self.p.stdin.flush()
                while True:
                    a = self.p.stdout.readline()
                    if not a:
                        raise RuntimeError("the virtual R has ended: " + line)
                    if a == ".\n":
                        break
                    a = a.rstrip("\n")
                    self.log.append(a)
                    if a.startswith("STOPPED"):
                        why = a + "\n" + self.p.stdout.readline().rstrip("\n")
                        raise Stopped(why)
                    out.append(a)
        return out

    @property
    def state(self):
        return State(self("state")[-1])

    @property
    def page(self):
        return self.state.page

    def var(self, name, n=1):
        v = [int(x) for x in self(f"var {name} {n}")[-1].split()]
        return v[0] if n == 1 else v

    def words(self, name):
        return self("words " + name)[-1]

    def until(self, what, ms):
        """How long it took in ms, or None."""
        a = self(f"until {what} {ms}")[-1].split()
        return int(a[1]) if a[0] == "yes" else None

    # ---- what somebody does with it
    def shoot(self, n=1, every=700, first=None):
        for i in range(n):
            self(f"shoot {raw(self.taken if first is None else first + i)}", f"run {every}")
            self.taken += 1

    def open(self, wait=True):
        self("press trash")
        if wait and self.until("quiet", 20000) is None:
            raise AssertionError("it doesn't come to rest")

    def close(self):
        self("press trash")
        if self.until("canons", 1000) is None:
            raise AssertionError("it doesn't close")
        self("run 1200")

    def press(self, *names, wait=True):
        for n in names:
            self("press " + n)
            if wait and self.until("quiet", 60000) is None:
                raise AssertionError(f"it doesn't come to rest after {n}")

    def load(self, film=0, length=0):
        """From taking pictures to a new roll and back. film: how many steps to the right on the shelf; length: steps from 36 on."""
        self.open()
        if self.page != "kinds":
            self.press("down", "right", "set")
        if self.page != "kinds":
            raise AssertionError("not choosing a film but on " + self.page)
        self.press("set")
        for _ in range(film):
            self.press("next", wait=False)
        self.until("quiet", 20000)
        self.press("set")
        if self.state.stage in (1, 2):
            self.close()

    LAB = ("on", "stop", "roll", "frame", "frames", "key", "ev", "film", "total", "done", "row", "rows", "prints", "failed", "result")

    @property
    def lab(self):
        """What the darkroom knows."""
        d = dict(zip(self.LAB, self.var("lab", len(self.LAB))))
        d["result"] -= (d["result"] >> 31) << 32
        return d

    @property
    def working(self):
        """Is it developing, or about to?"""
        s = self.state
        return s.stage in (1, 2) and s.page == "darkroom" and (self.var("lab") == 1 or self.lab["result"] < 0)

    # ---- the card
    def card(self):
        """What is on it now, as a folder; it goes away with the test."""
        d = tempfile.mkdtemp(prefix="fbr-", dir=os.environ.get("FB_TMP"))
        self("save " + d)
        return Card(d)

    def files(self, folder):
        return {x.rsplit(" ", 1)[0]: int(x.rsplit(" ", 1)[1]) for x in self("ls B:/" + folder)}

    def picture(self, path):
        self("show " + path)

    def end(self):
        if self.p.poll() is None:
            self.p.stdin.close()
            self.p.wait(60)
        self.p.stdout.close()


class Card:
    def __init__(self, folder):
        self.dir = folder

    def path(self, name):
        return os.path.join(self.dir, name)

    def read(self, name):
        try:
            return open(self.path(name), "rb").read()
        except FileNotFoundError:
            return None

    def names(self, folder=""):
        try:
            return sorted(os.listdir(self.path(folder)))
        except FileNotFoundError:
            return []

    def gone(self):
        shutil.rmtree(self.dir, ignore_errors=True)


# ------------------------------------------------------------- the runner

class Test:
    """What a test function gets: it says what holds, and it makes cameras."""

    def __init__(self, name):
        self.name, self.good, self.bad, self.cameras, self.said = name, 0, [], [], []

    def __call__(self, ok, what, more=""):
        if ok:
            self.good += 1
        else:
            self.bad.append(f"{what} {more}".strip())
        return ok

    def R(self, *a, **k):
        r = R(*a, **k)
        self.cameras.append(r)
        return r

    def say(self, *words):
        self.said.append(" ".join(map(str, words)))


def one(job):
    file, name, fn = job
    t, began = Test(name), time.time()
    try:
        fn(t)
    except Stopped as e:
        t.bad.append(f"the virtual R stops it: {e}")
    except Exception:
        t.bad.append(traceback.format_exc())
    for r in t.cameras:
        if t.bad and "-v" in sys.argv:
            tail = [x[:900] for x in r.log[-14:]]
            t.bad.append("its last lines:\n      " + "\n      ".join(tail))
        try:
            r.end()
        except Exception:
            r.p.kill()
    return file, name, t.good, t.bad, t.said, time.time() - began


JOBS = []


def tests_of(names, file):
    return [(file, n, f) for n, f in names.items() if n.startswith("test_") and inspect.isfunction(f)]


def run(names, title):
    """All tests of a file, or those whose names contain one of the words given."""
    words = [a for a in sys.argv[1:] if not a.startswith("-")]
    jobs = [j for j in tests_of(names, title) if not words or any(w in j[1] for w in words)]
    raise SystemExit(run_jobs(jobs))


def _nth(i):
    return one(JOBS[i])


def run_jobs(jobs):
    good = 0
    failed = []
    began = time.time()
    JOBS[:] = jobs
    n = int(os.environ.get("JOBS", os.cpu_count() or 1))
    with multiprocessing.get_context("fork").Pool(min(n, max(1, len(jobs)))) as pool:
        for file, name, ok, bad, said, took in pool.imap_unordered(_nth, range(len(jobs))):
            good += ok
            print(f"{'FAILED' if bad else 'ok':6} {file} {name[5:].replace('_', ' ')} ({ok} checks, {took:.0f} s)", flush=True)
            for s in said:
                print("       " + s)
            for b in bad[:None if "-v" in sys.argv else 6]:
                print("    " + (b if "-v" in sys.argv else b[:700]))
            if len(bad) > 6 and "-v" not in sys.argv:
                print(f"    ... and {len(bad) - 6} more; -v shows all of them, and what the camera did last")
            if bad:
                failed.append(name)
    print(f"{good} checks passed in {time.time() - began:.0f} s" + (f"; {len(failed)} tests FAILED: {' '.join(failed)}" if failed else ""))
    return 1 if failed else 0
