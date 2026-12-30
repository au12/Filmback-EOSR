"""trouble.py - the battery is empty at any use of the card, and any kind of call to the card
goes wrong. Whatever happens: no raw is touched, no print is wrong, no roll is forgotten, and
the next time Filmback goes on where it was.

LONG=1 looks at each use of the card instead of every few. That takes a while.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import tempfile

import rig
from rolls import develop, loaded, prints_are_right, raws_are_untouched, tap, ALL

LONG = bool(os.environ.get("LONG"))
STEP = 1 if LONG else 7
OURS = {"VERSION.TXT", "FILMS", "FILMS.PAK", "SAMPLE.NEG", "HOME.DAT", "FILMS.IDX", "STATE1.DAT", "STATE2.DAT", "MARKS1.DAT", "MARKS2.DAT", "PROOFS", "LOG1.TXT", "LOG2.TXT", "LOGOLD.TXT", "REPORT.TXT"}


def copies(t, r, first, last, step, commands, what, check):
    """Copies of the camera do these commands; check() sees their states and their card."""
    with tempfile.TemporaryDirectory() as d:
        lines = r(f"copies {first} {last} {step} | {commands}; save {d}/@")
        states, at = {}, None
        for x in lines:
            if x.startswith("@"):
                at, x = x[1:].split(" ", 1)
                states[float(at)] = []
            if x.startswith("t="):
                states[float(at)].append(rig.State(x))
            elif "STOPPED" in x or "  at " in x:
                t(False, f"{what} {at}: the virtual R stops it:", x)
        t(len(states) == -(-(last - first) // step), f"{what}: each of them has been looked at", len(states))
        for n, s in states.items():
            check(f"{what} {n:g}", s, rig.Card(os.path.join(d, f"{n:g}")))


def nothing_strange(t, card, what, prints):
    """prints: how many there may be on roll 1."""
    t(set(card.names("FILMBACK")) <= OURS, f"{what}: nothing strange in FILMBACK", set(card.names("FILMBACK")) - OURS)
    names = card.names("DCIM/ROLL0001")
    t(len(names) <= prints and all(x.endswith(".JPG") for x in names), f"{what}: only prints among the prints", names)


def battery_while_developing(t, how):
    r = loaded(t, shots=2, phone=True)
    r.open()
    r.press("set")

    def check(what, s, c):
        t(s[0].dead == 1 or s[0].page == "darkroom", f"{what}: it was cut off, or done", s[0].d)
        t(s[1].stopped == 0 and s[1].page in ("darkroom", "home"), f"{what}: the next time it goes on", s[1].d)
        begun = s[1].page == "darkroom"         # the very first thing it writes down is that it develops now
        t(begun or float(what.split()[-1]) <= 3, f"{what}: and it had begun", s[1].d)
        prints_are_right(t, c, what, [0, 1] if begun else [None, None], more=("--phone",))
        raws_are_untouched(t, c, what, 2)
        nothing_strange(t, c, what, 2)

    copies(t, r, 1 + how, 90, STEP, f"cut @ {how}; press set; run 14000; state; cut 0 0; boot; run 2500; press trash; run 26000; state",
           ("open files are empty,", "open files are cut off,", "open files are whole,")[how], check)


def test_battery_while_developing_0(t): battery_while_developing(t, 0)
def test_battery_while_developing_1(t): battery_while_developing(t, 1)
def test_battery_while_developing_2(t): battery_while_developing(t, 2)


def test_battery_at_the_first_opening(t):
    """The films are looked at, the first roll is loaded, a frame is marked."""
    for how in (0, 1):
        r = t.R(shot=2)

        def check(what, s, c):
            t(s[1].page == "kinds" and s[1].stopped == 0, f"{what}: the next time the films are there", s[1].d)
            t(s[2].page == "home", f"{what}: and one can be loaded", s[2].d)
            nothing_strange(t, c, what, 0)
            raws_are_untouched(t, c, what, 2)

        copies(t, r, 1 + how, 100, STEP + 2, f"cut @ {how}; press trash; run 9000; state; cut 0 0; boot; run 2500; press trash; run 9000; state; press set; run 1500; press set; run 2000; state", f"first opening, {how},", check)


def test_battery_while_something_is_saved(t):
    """A film is loaded and frames are marked: afterwards it is as before or as after, and never something else."""
    r = loaded(t, shots=3, phone=True)
    r.open()

    def check(what, s, c):
        t(s[1].page == "home" and s[1].stopped == 0, f"{what}: a film is in", s[1].d)
        nothing_strange(t, c, what, 0)

    copies(t, r, 1, 24, 1, "cut @ 0; press set; run 700; tap 98 57; run 200; tap 883 392; run 800; tap 330 57; run 200; tap 938 300; run 800; press menu; run 500; press right; press set; run 700; press set; run 700; press next 3; press set; run 1500; press trash; run 1500; state; "
           "cut 0 0; boot; run 2500; press trash; run 5000; state; words st 1", "saving, at", check)


KINDS = {"open": 40, "create": 12, "read": 60, "write": 20, "seek": 40, "remove": 6, "list": 8, "mkdir": 3, "size": 16}


def one_call_fails(t, kinds, times):
    r = loaded(t, shots=2, phone=True)
    r.open()
    r.press("set")
    for kind in kinds:
        def check(what, s, c):
            t(all(x.stopped == 0 for x in s) and s[1].canons == 1, f"{what}: Canon has everything back", s[1].d)
            prints_are_right(t, c, what, [0, 1], more=("--phone",), thumbs=kind != "write")      # it is the last thing that is written
            raws_are_untouched(t, c, what, 2)
            nothing_strange(t, c, what, 2)

        copies(t, r, 1, KINDS[kind], 1 if LONG else max(KINDS[kind] // 8, 1), f"fail {kind} @ {times}; press set; run 16000; state; fail {kind} 0; press trash; run 1500; state; press trash; run 5000; press set; run 900; press set; run 16000; state",
               f"{kind} fails {times}x, from number", check)


def test_a_call_fails_1(t): one_call_fails(t, ("open", "create", "remove"), 1)
def test_a_call_fails_2(t): one_call_fails(t, ("read", "mkdir"), 1)
def test_a_call_fails_3(t): one_call_fails(t, ("write", "seek"), 1)
def test_a_call_fails_4(t): one_call_fails(t, ("list", "size"), 1)
def test_calls_fail_again_and_again_1(t): one_call_fails(t, ("open", "read", "remove"), 9)
def test_calls_fail_again_and_again_2(t): one_call_fails(t, ("write", "create", "list", "size"), 9)


def test_the_state_cannot_be_read_at_the_start(t):
    """A card that doesn't answer for a while: the roll must not be forgotten, or written over."""
    r = loaded(t, shots=2, phone=True)
    r.open()
    r.press("set")
    tap(r, (98, 57), (883, 392), ALL)          # the first one stays out
    r.close()
    for n in (1, 2, 3, 4, 6, 7):
        r(f"fail open 1 {n}", "boot", "run 4000")
        r.shoot(1, first=5)
        r("run 9000", "press trash")
        r.until("quiet", 30000)
        t(r.page == "home" and r.var("photos") >= 3, f"{n} times: the film is still in", (r.page, r.var("photos")))
        r("press set")
        r.until("quiet", 20000)
        r("press trash", "run 1500", "fail open 0")
        r("boot", "run 2500", "press trash")
        r.until("quiet", 30000)
        t(r.page == "home", f"{n} times: and the next time as well", r.page)
        r("press trash", "run 1500")
    c = r.card()
    r.open()
    develop(t, r, "after all that")
    prints_are_right(t, r.card(), "after all that", [None, 1, 5], more=("--phone",))
    nothing_strange(t, c, "after all that", 0)


def test_a_full_card(t):
    r = loaded(t, shots=3)
    r("knob free_mb 1")
    r.open()
    r.press("set")
    r("press set")
    r("run 30000")
    s = r.state
    t(s.stopped == 0 and s.page == "darkroom", "it says so, and stops", s.d)
    r.press("menu")
    r.close()
    c = r.card()
    t(all(len(c.read("DCIM/ROLL0001/" + x)) > 100000 for x in c.names("DCIM/ROLL0001")), "no half print stays", c.names("DCIM/ROLL0001"))
    r("knob free_mb 20000")
    r.open()
    develop(t, r, "with room again")
    prints_are_right(t, r.card(), "with room again", [0, 1, 2])


if __name__ == "__main__":
    rig.run(globals(), "trouble")
