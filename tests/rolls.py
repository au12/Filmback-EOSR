"""rolls.py - from loading a film to the prints on the card, and everything that can come
in between: a photo, an empty battery, a card that fails.

Every print has to be, byte for byte, the one that build/fbdev makes of the same raw.

GPL-2.0-or-later. Part of Filmback.
"""
import functools
import hashlib
import os
import subprocess
import tempfile

import rig

VERSION = open(os.path.join(rig.HERE, "..", "VERSION")).read().strip()
FILMS = os.path.join(rig.CARD, "FILMBACK", "FILMS")
RAW_BYTES = {i: open(rig.raw(i), "rb").read() for i in range(8)}


@functools.lru_cache(None)
def reference(raw, film, name, roll, frame, number, more=(), folder=100):
    """The print that a computer makes."""
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "a.jpg")
        subprocess.run([rig.FBDEV, os.path.join(FILMS, film), rig.raw(raw), out, "--seed", str(folder * 10000 + number), "--by", "Filmback " + VERSION,
                        "--note", f"Roll {roll}, frame {frame}, {name}", *more], check=True, stdout=subprocess.DEVNULL)
        return open(out, "rb").read()


def prints_are_right(t, card, what, raws, film="GOLD200.FLM", name="Gold 200", roll=1, first=1, more=(), ev=None, frame=1, thumbs=True, called="FB_"):
    """raws: which raw each frame is; None: there must be no print. thumbs=False: one without its thumbnail is all right.
    called: what stands before the number in a print's name."""
    for i, raw in enumerate(raws):
        path = f"DCIM/ROLL{roll:04d}/{called}{first + i:04d}.JPG"
        got = card.read(path)
        if raw is None:
            t(got is None, f"{what}: no {path}")
            continue
        light = () if not ev or not ev[i] else ("--ev", str(ev[i]))
        want = reference(raw, film, name, roll, frame + i, first + i, tuple(more) + light)
        if not thumbs and got != want:
            want = reference(raw, film, name, roll, frame + i, first + i, tuple(more) + light + ("--no-thumb",))
        t(got == want, f"{what}: {path} is the computer's, byte for byte", "missing" if got is None else f"{len(got)} bytes, not {len(want)}")


def raws_are_untouched(t, card, what, n, first=1, folder="100EOS_R"):
    for i in range(n):
        t(card.read(f"DCIM/{folder}/IMG_{first + i:04d}.CR3") == RAW_BYTES[i % 8], f"{what}: raw {first + i} is as it was")


def loaded(t, shots=0, length=0, phone=False, **knobs):
    """A camera with Gold 200 in it, and photos on that. length: clicks down from 36 frames."""
    r = t.R(**knobs)
    r.open()
    r.press("set")                          # color negative
    for _ in range(length):
        r("press down")
    r.press("set")
    if phone:
        settings(r, {1: 1})
    r.close()
    if shots:
        r.shoot(shots)
        r("run 3000")
    return r


def settings(r, what):
    """From Home: {which setting, from 1: how many times SET}, and back."""
    to(r, 4)
    r.press("set")
    for i, times in sorted(what.items()):
        to(r, i, "next", "prev")
        r(f"press set {times}")
    r.press("menu")


def to(r, which, on="right", back="left"):
    """The dial or the arrows, until that button is filled."""
    for _ in range(60):
        at = r.var("ui_at")
        if at == which:
            return
        r("press " + (on if at < which else back))
    raise AssertionError(f"button {which} can't be reached from {at}")


def develop(t, r, what, seconds=400):
    """From Home: all that is on the roll, or waits."""
    to(r, 1)
    r("press set", "run 400")
    if r.page == "sheet":
        r.until("quiet", 20000)
        r("press set", "run 400")
    t(r.page == "darkroom", f"{what}: it is in the darkroom", r.page)
    return done(t, r, what, seconds)


def done(t, r, what, seconds=400):
    """Until the job is over. How many seconds that took."""
    was = r.state.t
    while r.working and r.state.t - was < seconds * 1000:
        r("run 500")
    t(not r.working, f"{what}: it comes to an end within {seconds} s", r.lab)
    return (r.state.t - was) // 1000


def test_first_roll(t):
    """Loaded, five photos, five prints. The third is held upright, the fifth is at a high ISO."""
    r = loaded(t)
    order = [0, 1, 3, 2, 5]
    for i in order:
        r.shoot(1, first=i)
    r("run 3000")
    r.open()
    t(r.page == "home", "a film is in: Home", r.page)
    took = develop(t, r, "first roll")
    c = r.card()
    prints_are_right(t, c, "first roll", order)
    t(sorted(c.names("DCIM")) == ["100EOS_R", "ROLL0001"], "nothing else has been made in DCIM", c.names("DCIM"))
    r.press("set")
    t(r.page == "sheet", "See them: the contact sheet", r.page)
    r.close()
    s = r.state
    t(s.stretch < 450, "the maker never works longer than 45 ms without a rest", s.stretch / 10)
    t.say(f"five prints of 3 megapixels in {took} s; the longest stretch {s.stretch / 10} ms")


def test_set_as_the_last_print_ends(t):
    """The page still says Stop then. SET opens the contact sheet, whenever it comes."""
    r = loaded(t, shots=1, phone=True)
    r.open()
    to(r, 1)
    r("press set", "run 400")
    if r.page == "sheet":
        r.press("set", wait=False)
    while r.working:
        r("run 1")
    pages = [x for x in r("moments 0 640 16 | press set; run 900; state") if "page=" in x]
    wrong = [i * 16 for i, x in enumerate(pages) if "page=sheet" not in x]
    t(len(pages) == 40 and not wrong, "SET, right after the last print", wrong)


def test_settings_are_in_the_prints(t):
    for what, more in (({1: 1}, ("--phone",)), ({1: 1, 2: 1, 4: 1, 5: 1}, ("--phone", "--wb", "film", "--no-glow", "--stamp", "1")),
                       ({1: 1, 3: 1, 4: 2, 5: 2}, ("--phone", "--auto", "--no-grain", "--stamp", "2")), ({3: 1, 4: 3, 5: 3}, ("--auto", "--no-grain", "--no-glow", "--stamp", "3")),
                       ({1: 2, 3: 1, 5: 1}, ("--half", "--auto", "--stamp", "1"))):
        r = loaded(t, shots=2)
        r.open()
        settings(r, what)
        develop(t, r, str(what))
        prints_are_right(t, r.card(), " ".join(more), [0, 1], more=more)


# where to tap on the contact sheet
FRAME = {n: (int(31 + (n - 1) * 117.8 + 56), 57) for n in range(1, 7)}
LESS, MORE, OUT, PRINT, ALL, GO = (827, 300), (938, 300), (883, 392), (883, 484), (936, 209), (898, 620)


def tap(r, *places):
    for x, y in places:
        r(f"tap {x} {y}")
        r.until("quiet", 20000)


def test_marks_on_the_contact_sheet(t):
    """With a finger: the second stays out, the first is lighter, all of them are darker."""
    r = loaded(t, shots=4, phone=True)
    r.open()
    r.press("set")
    t(r.page == "sheet", "Develop opens the contact sheet", r.page)
    tap(r, FRAME[2], OUT, FRAME[1], MORE, MORE, ALL, LESS)
    r.close()
    r.open()
    r.press("set")
    tap(r, GO)
    done(t, r, "marks")
    prints_are_right(t, r.card(), "marks", [0, None, 2, 3], more=("--phone",), ev=[0.33, 0, -0.33, -0.33])


def test_print_this_one_and_then_the_rest(t):
    r = loaded(t, shots=3, phone=True)
    r.open()
    r.press("set")
    tap(r, FRAME[2], PRINT)
    done(t, r, "one")
    c = r.card()
    prints_are_right(t, c, "one", [None, 1, None], more=("--phone",))
    r.press("set")
    t(r.page == "sheet", "and back on the sheet", r.page)
    r.close()
    r("knob trace 1")
    r.open()
    develop(t, r, "the rest")
    r("knob trace 0")
    prints_are_right(t, r.card(), "the rest", [0, 1, 2], more=("--phone",))
    t(sum("create B:/DCIM/ROLL0001" in x for x in r.log) == 2, "the one that is printed isn't printed again")


def test_the_one_to_print_is_gone(t):
    r = loaded(t, shots=3, phone=True)
    r.open()
    r.press("set")
    tap(r, FRAME[2])
    r("tap %d %d" % PRINT, "run 1500")
    t(r.working and r.var("lab_one") == 1000002, "it is being printed", r.lab)
    r.shoot(1, first=3)                 # a photo comes first; then somebody deletes the one that was to be printed
    r("run 6000", "rm B:/DCIM/100EOS_R/IMG_0002.CR3")
    r("press trash")
    done(t, r, "nothing to print", 20)
    n = r.state.writes
    r("run 5000")
    s = r.state
    t(s.stage == 2 and s.page == "home" and s.writes - n < 20, "and leaves the card alone", (s.stage, s.page, s.writes - n))
    develop(t, r, "the rest")
    prints_are_right(t, r.card(), "the rest", [0], more=("--phone",))
    prints_are_right(t, r.card(), "the rest", [2, 3], first=3, frame=2, more=("--phone",))


def test_filmback_is_copied_to_the_card_anew(t):
    # The folder FILMBACK was deleted before: it doesn't know its rolls any more, but their prints are there
    r = loaded(t, shots=1, phone=True)
    r.open()
    develop(t, r, "before")
    r("off", *[f"rm B:/FILMBACK/{n}.DAT" for n in ("STATE1", "STATE2", "MARKS1", "MARKS2")], "boot", "run 2000")
    r.open()
    r.press("set", "set")
    settings(r, {1: 1})
    r.close()
    r.shoot(1)
    r("run 3000")
    r.open()
    develop(t, r, "anew")
    c = r.card()
    t(sorted(c.names("DCIM")) == ["100EOS_R", "ROLL0001", "ROLL0002"], "the new roll has a folder of its own", c.names("DCIM"))
    prints_are_right(t, c, "before", [0], more=("--phone",))
    prints_are_right(t, c, "anew", [1], roll=2, first=2, more=("--phone",))


def test_another_film_begins_a_new_roll(t):
    r = loaded(t, shots=2, phone=True)
    r.open()
    r.press("right", "set")
    t(r.page == "kinds", "the kinds of film", r.page)
    r.press("set")
    t(r.page == "shelf", "the shelf", r.page)
    r.press("prev", "set")                  # one to the left of Gold 200 is Portra 400
    r.close()
    r.shoot(2)
    r("run 3000")
    r.open()
    develop(t, r, "two rolls")
    develop(t, r, "the second") if r.page == "home" else None
    if r.page == "darkroom":
        r.press("menu")
    develop(t, r, "the second")
    c = r.card()
    prints_are_right(t, c, "first roll", [0, 1], more=("--phone",))
    prints_are_right(t, c, "second roll", [2, 3], film="PORTR400.FLM", name="Portra 400", roll=2, first=3, more=("--phone",))


def test_no_two_prints_have_the_same_name(t):
    """RAW + JPEG, and then the same photos on two more films: everything can go into one folder."""
    r = loaded(t, phone=True)
    jpeg = os.path.join(rig.HERE, "..", "docs", "photos", "cat.jpg")
    for i in range(2):
        r(f"shoot {rig.raw(i)} {jpeg}", "run 1500")
    r("run 3000")
    r.open()
    develop(t, r, "first film")
    c = r.card()
    prints_are_right(t, c, "first film", [0, 1], more=("--phone",))
    own = [x for x in c.names("DCIM/100EOS_R") if x.endswith(".JPG")]
    t(own == ["IMG_0001.JPG", "IMG_0002.JPG"], "the camera's own JPEGs are there", own)
    r.press("menu")
    to(r, 1)
    r.press("set")
    tap(r, PRINT)                           # there it says "End this roll", which puts in roll 2
    for n, called in ((3, "FB2_"), (4, "FB3_")):
        to(r, 3)
        r.press("set")
        t(r.page == "prints", f"{called}: the prints", r.page)
        r.press("set")
        tap(r, ALL, OUT)                    # "Another film"
        r.press("set", "set")               # the same one again
        t(r.page == "darkroom", f"{called}: it is in the darkroom", r.page)
        done(t, r, called)
        r.press("menu")
        c = r.card()
        prints_are_right(t, c, called, [0, 1], more=("--phone",), roll=n, called=called)
    names = [x for d in c.names("DCIM") for x in c.names("DCIM/" + d)]
    t(len(names) == len(set(names)) == 10, "no name is there twice", names)
    raws_are_untouched(t, c, "all", 2)


def test_a_photo_in_the_middle_of_developing(t):
    """At each moment: Canon has everything back, the photo is taken, and later the roll goes on where it was."""
    r = loaded(t, shots=3)
    r.open()
    r.press("set")
    r("press set")
    with tempfile.TemporaryDirectory() as d:
        lines = r(f"moments 0 17000 1500 | shoot {rig.raw(3)}; state; run 6000; press trash; run 45000; state; save {d}/@")
        s = [rig.State(x.split(" ", 1)[1] if x[0] == "@" else x) for x in lines if "ready=" in x]
        t(len(s) == 24, "every moment has been looked at", len(s))
        for a, b in zip(s[::2], s[1::2]):
            t(a.canons == 1 and a.lent == 0, "Canon has everything back", a.d)
            t(b.stopped == 0 and b.stage == 2, "it is open again", b.d)
        for x in sorted(os.listdir(d), key=float):
            c = rig.Card(os.path.join(d, x))
            prints_are_right(t, c, f"a photo after {x} ms", [0, 1, 2, 3])
            raws_are_untouched(t, c, f"a photo after {x} ms", 4)


def test_a_full_roll_develops_by_itself(t):
    r = loaded(t, length=2, phone=True)     # 12 frames
    r.shoot(11)
    r("run 60000")
    s = r.state
    t(s.tasks == "none" and s.lent == 0 and r.var("notice_up") == 0, "eleven of twelve: nothing happens", s.d)
    r.shoot(1)
    t(r.until("var notice_up 3", 40000) is not None, "after a while it says that the roll is full")
    t(r.state.lent == 0 and r.state.tasks == "none", "and nothing has begun yet")
    took = r.until("task fb_ui", 25000)
    t(took is not None and 18000 <= took <= 22000, "twenty seconds later it opens", took)
    r("run 2000")
    t(r.page == "darkroom", "in the darkroom", r.page)
    done(t, r, "by itself")
    c = r.card()
    prints_are_right(t, c, "by itself", [i % 8 for i in range(12)], more=("--phone",))
    raws_are_untouched(t, c, "by itself", 12)
    r("run 200000")
    s = r.state
    t(s.tasks == "none" and s.canons == 1, "later it closes by itself as well", s.d)
    r("run 60000")
    t(r.state.tasks == "none" and r.var("notice_up") == 0, "and it doesn't begin again")


def test_any_button_stops_the_countdown(t):
    for what in ("press next", "press set", "half 1;half 0", "tap 500 300", "press light"):
        r = loaded(t, length=2, phone=True)
        asks = r.state.asks
        r.shoot(12)
        r.until("var notice_up 3", 40000)
        r("run 7000")
        r(*what.split(";"))
        r("run 1500")
        t(r.var("notice_up") == 0, f"{what}: the words go away")
        r("run 120000")
        s = r.state
        t(s.tasks == "none" and s.asks == asks, f"{what}: and nothing is developed", s.d)
        r.open()
        t(r.page == "home", f"{what}: the roll waits", r.page)


def test_the_countdown_leaves_room_for_canons_own_switch_off(t):
    r = loaded(t, length=2, phone=True, sleeps=60)
    r.shoot(12)
    saw = r.until("var notice_up 3", 40000)
    r("run 30000")
    t(saw is not None and r.state.tasks == "none", "a camera that would fall asleep only says that the roll is full")


def test_the_number_after_a_photo(t):
    r = loaded(t)
    r("knob review 0")
    r.shoot(1)
    took = r.until("var notice_up 1", 6000)
    t(took is not None and took < 4000, "the number is there soon after a photo", took)
    r("run 400")
    s = r.state
    t(0 < s.covered < 80 and s.tasks == "none", "small, in a corner", s.covered)
    t(r.until("var notice_up 0", 4000) is not None, "and goes away")
    r("run 1200")
    t(r.state.covered == 0, "without a trace", r.state.covered)
    r(f"burst 8 130 {rig.raw(1)}")
    seen = False
    for _ in range(40):
        r("run 50")
        seen |= r.state.writing > 0 and r.var("notice_up") > 0
    t(not seen, "never while the camera is still writing")
    t(r.until("var notice_up 1", 9000) is not None, "after a burst once")
    r("half 1", "run 60")
    t(r.var("notice_up") == 0, "a finger on the shutter: gone")
    r("half 0")


def test_jpeg_only(t):
    r = loaded(t)
    r(f"shoot - {os.path.join(rig.HERE, '..', 'docs', 'photos', 'cat.jpg')}", "run 700")
    t(r.until("var notice_up 2", 15000) is not None, "it says that JPEG can't be developed")
    r("run 8000")
    r.open()
    t(r.page == "home" and r.var("photos") == 0, "Home has no photo")


if __name__ == "__main__":
    rig.run(globals(), "rolls")
