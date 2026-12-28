"""opening.py - opening, closing, buttons, touch, the shutter: whose are the picture, the
buttons and the memory at each moment?

GPL-2.0-or-later. Part of Filmback.
"""
import re

import rig
from rig import State

# after the shutter: Canon has everything back, nobody has asked for more, and nothing is left behind
AFTER = "half 1; until canons 400; state; half 0; run 1400; state; press next; run 100; state"


def after_shutter(t, r, start, stop, step, what, most):
    """The shutter at each of these moments. Canon has to have it all back in `most` ms."""
    r("run 1")
    t(r.state.stage in (1, 2), f"{what}: it is open")
    lines = r(f"moments {start} {stop} {step} | where; {AFTER}")
    at, worst, n = None, 0, 0
    doing = ""
    for i, line in enumerate(lines):
        if "fb_make" in line and "<" in line:
            doing = line[:400]
        if line.startswith("@"):
            at = float(line[1:].split()[0])
        m = re.match(r"(?:@[\d.]+ )?(yes|no) (\d+)$", line)
        if line.startswith("STOPPED") or "STOPPED" in line:
            t(False, f"{what}, at {at}:", line + lines[i + 1] if i + 1 < len(lines) else line)
            return
        if not m:
            continue
        took = int(m[2])
        s = [State(x) for x in lines[i + 1:i + 4]]
        n += 1
        worst = max(worst, took)
        if m[1] == "no" or took > most:
            t(False, f"{what}, shutter at {at} ms: Canon has all of it back in {most} ms", f"(took {took}, the memory {s[0].back}; {doing})")
        t(s[0].half == 1 and s[0].back != -1 or s[0].lent == 0, f"{what} at {at}: the memory is back")
        t(s[1].tasks == "none" and s[1].canons == 1 and s[1].mode == 0 and s[1].open == 0, f"{what} at {at}: a second later nothing is left", lines[i + 2])
        t(s[2].reached > s[1].reached and s[2].covered == 0, f"{what} at {at}: buttons are Canon's again", lines[i + 3])
    t(n == -(-(stop - start) // step), f"{what}: every moment has been looked at", f"{n} of {(stop - start) / step}")
    t.say(f"{what}: {n} moments, Canon has all of it back after {worst} ms at most")


def test_closed_filmback_does_nothing(t):
    r = t.R(shot=3)
    r("run 5000")
    before = r.state
    r("press next", "press set", "press up", "press info", "tap 500 300", "run 60000")
    s = r.state
    t(s.tasks == "none" and s.lent == 0 and s.asks == 0, "no task, no memory")
    t(s.reached == before.reached + 8, "every button and every finger goes to Canon", s.reached - before.reached)
    t(s.pushes == 0, "nothing is drawn by it")
    t(s.ops == before.ops, "the card is left alone", s.ops - before.ops)


def test_open_and_close(t):
    r = t.R()
    r("press trash")
    s = r.state
    t(s.reached == 0, "Trash doesn't go to Canon")
    r("run 300")
    s = r.state
    t(s.covered == 1000 and s.mode == 0x68 and s.hold == 1 and s.blocked == 1, "after 0.4 s the page covers the screen", s.d)
    t(r.until("quiet", 20000) is not None, "the page comes to rest")
    s = r.state
    t(s.page == "kinds" and s.lent == 1 and s.flashes == 0, "a new card: the films, and nobody saw Canon's dialog", (s.page, s.flashes))
    r("press trash")
    t((r.until("canons", 500) or 999) < 200, "Trash closes it")
    r("run 1500")
    s = r.state
    t(s.tasks == "none" and s.lent == 0 and s.covered == 0 and s.mode == 0, "nothing is left")
    r("press trash", "run 60")
    t(r.until("canons", 1000) is None, "it opens again")
    took = r.until("quiet", 20000)
    t(took is not None and r.state.page == "kinds", "and is there", took)
    t.say(f"open again: at rest after {took} ms")


def test_no_flash_whatever_canons_dialog_takes(t):
    for ms in (0, 5, 20, 80, 150, 250):
        for sleep in (1, 10):
            r = t.R(mode_ms=ms, tick=sleep)
            r("press trash", "run 1500")
            s = r.state
            t(s.flashes == 0 and s.stage == 2, f"its dialog takes {ms} ms, steps of {sleep} ms: never seen when opening", (s.flashes, s.flash_ms, s.stage))
            r("press trash", "run 1500")
            s = r.state
            t(s.flash_ms <= 50 and s.canons == 1, f"its dialog takes {ms} ms, steps of {sleep} ms: hardly seen when closing", (s.flashes, s.flash_ms, s.canons))


def test_buttons_while_open(t):
    r = t.R(shot=2)
    r.open()
    was = r.state.reached
    r("press next", "press prev", "press info", "press info", "press left", "press right", "press bar-left", "press bar-right", "press loupe", "tap 500 300", "slide 700 300 200 300", "until quiet 20000")
    t(r.state.reached == was, "dials, arrows, SET, INFO and fingers stay with Filmback", r.state.reached - was)
    r("key 85", "key 3d", "key 9d", "key 60", "key b6", "run 300")
    t(r.state.reached == was + 5, "a code that nobody knows is Canon's")
    t(r.state.stage == 2, "and it stays open")


def test_shutter_codes_all_reach_canon(t):
    r = t.R(shot=2)
    r.open()
    was = r.state.reached
    r("half 1", "run 50")
    t(r.state.reached == was + 4, "all four codes of a half-press go to Canon", r.state.reached - was)
    r("half 0")
    for code in ("20", "21", "22", "7d", "81", "8e", "90", "92"):
        r = t.R(shot=1)
        r.open()
        was = r.state.reached
        r("key " + code)
        t(r.until("canons", 300) is not None and r.state.reached == was + 1, f"{code} goes to Canon, and closes")


def test_fingers_belong_to_whoever_had_them_first(t):
    r = t.R(shot=2)
    r.open()
    was = r.state.reached
    r("press trash", "tap 500 300")
    t(r.state.reached == was, "a finger right after closing is kept from Canon")
    r("run 1500", "tap 500 300")
    t(r.state.reached == was + 2, "a second later it is Canon's", r.state.reached - was)


def test_canon_refuses_its_dialog(t):
    r = t.R(mode_dead=1)
    r("press trash", "run 1000")
    s = r.state
    t(s.canons == 1 and s.stage in (0, 4), "it gives up, and holds nothing", s.d)
    r("run 1500")
    was = r.state.reached
    r("press set", "press next")
    t(r.state.reached == was + 3, "all buttons are Canon's")


def test_shutter_while_opening(t):
    r = t.R(shot=2)
    r("key e")
    after_shutter(t, r, 0, 160, 4, "opening", 100)


def test_shutter_while_the_memory_comes(t):
    r = t.R(shot=2)
    r("key e", "run 160")
    after_shutter(t, r, 0, 800, 11, "first page", 100)


def test_shutter_while_pictures_are_made(t):
    r = t.R(shot=6)
    r("key e", "run 500")
    after_shutter(t, r, 0, 2400, 37, "pictures", 105)


def test_shutter_with_slow_waits(t):
    r = t.R(shot=6, tick=10)
    r("key e", "run 100")
    after_shutter(t, r, 0, 1200, 31, "steps of 10 ms", 120)


def test_shutter_while_developing(t):
    r = t.R(shot=4)
    r.open()
    r.close()
    r("knob number 4")
    r.load()
    r.shoot(2)
    r.open()
    r.press("down", wait=False)
    r("press set")
    t(r.page in ("sheet", "darkroom"), "the sheet of the roll, or the darkroom", r.page)
    r("run 300")
    after_shutter(t, r, 0, 5000, 71, "developing", 100)


def test_giving_back_hangs(t):
    r = t.R(shot=2)
    r.open()
    r("knob hang_free 1", "half 1", "run 250")
    s = r.state
    t(s.mode == 0 and s.hold == 0 and s.blocked == 0 and s.covered == 0, "Canon never takes the memory back: picture and buttons are its own all the same", s.d)
    r("half 0", "run 3000", "press trash", "run 5000")
    s = r.state
    t(s.asks == 1, "and it is never asked again", s.asks)


def test_memory_refused(t):
    r = t.R(shot=2, refuse_memory=-1)
    r("press trash", "run 9000")
    s = r.state
    t(s.stage == 2 and s.lent == 0 and s.asks == 2, "asked twice, and the page goes on", (s.stage, s.asks))
    t(s.covered == 1000, "there is something to see")
    r("press next", "press set", "run 500", "press trash")
    t(r.until("canons", 500) is not None, "it closes")
    r = t.R(shot=2, refuse_memory=1)
    r("press trash", "run 6000")
    s = r.state
    t(s.lent == 1 and s.asks == 2, "refused once: it gets it two seconds later", (s.lent, s.asks))


def test_not_while_canon_writes(t):
    r = t.R(shot=1)
    r(f"burst 12 150 {rig.raw(1)}", "press trash", "run 400")
    s = r.state
    t(s.writing > 0 and s.asks == 0 and s.stage == 2, "photos are still being written: open, and not asked for memory", (s.writing, s.asks, s.stage))
    t(r.until("lent", 30000) is not None and r.state.writing == 0, "written: now it is")


def test_not_while_canon_writes_slowly(t):
    # The number may come long after the photo, and at any moment of our look once a second
    for late in (90, 400, 900):
        for moment in (0, 250, 500, 750):
            r = t.R(shot=1, counts_ms=late, photo_kbs=8000)
            r(f"run {8000 + moment}", f"burst 8 200 {rig.raw(1)}", "press trash")
            t(r.until("lent", 60000) is not None and r.state.writing == 0, f"numbers {late} ms late, moment {moment}: every photo is written first")


def test_not_during_a_long_exposure(t):
    for seconds in (4, 15, 30):
        r = t.R(shot=1)
        r(f"knob counts_ms {seconds * 1000}", "run 12000", f"shoot {rig.raw(1)}", "run 3000", "press trash")
        t(r.until("lent", 60000) is not None and r.state.writing == 0 and r.state.photos == 2, f"{seconds} s: the photo comes first")


def test_open_and_forgotten(t):
    r = t.R(shot=2)
    r.open()
    r("run 165000")
    t(r.state.stage == 2, "still open after 2:45")
    r("run 20000")
    t(r.state.canons == 1 and r.state.tasks == "none", "closed after 3 minutes")


def test_our_task_hangs(t):
    for who in ("stuck_ui", "stuck_maker"):
        r = t.R(shot=2)
        r.open()
        r(f"knob {who} 1", "press next", "run 14000", "press next", "run 500")
        s = r.state
        t(s.hold == 0 and s.holds == 0 and s.covered == 0, f"{who}: after a while the next press gives Canon the picture back", (s.hold, s.holds, s.covered))
        if who == "stuck_ui":           # it can't close Canon's dialog any more
            t(s.mode == 0x68, "Canon's dialog is still open", s.mode)
            r("press next", "press set", "tap 300 300")
            t(r.state.reached == s.reached, "no dial changes anything in there")
            r("press menu", "run 300")
        t(r.state.mode == 0, f"{who}: it is closed, by MENU or by the task that still runs")
        was = r.state.reached
        r("press next", "press set", "tap 300 300")
        t(r.state.reached >= was + 5, f"{who}: and then all buttons are Canon's", r.state.reached - was)
        r(f"knob {who} 0", "run 70000")
        s = r.state
        t(s.canons == 1 and s.tasks == "none", f"{who}: when it goes on, it leaves", s.d)


def test_switched_off_while_open(t):
    r = t.R(shot=4)
    r.open()
    r("press next", "off")
    t(r.state.dead == 1, "off")
    r = t.R(shot=4)
    r("press trash")
    r.until("file B:/FILMBACK/FILMS.IDX", 20000)
    r("off")
    c = r.card()
    t(c.read("FILMBACK/FILMS.IDX") is not None, "the films are known")


def test_dark_and_finder(t):
    r = t.R(shot=2)
    r.open()
    r("knob lit 0", "run 2000", "knob lit 1", "run 500")
    t(r.state.stage == 2 and r.state.covered == 1000, "the picture goes to the finder and comes back: still open")
    r("knob lit 0", "run 6000")
    t(r.state.stage in (0, 4) and r.state.lent == 0 and r.state.mode == 0, "dark for longer: closed")
    r("knob lit 1", "run 300")
    t(r.state.canons == 1, "and when the display comes back, it shows Canon's picture", r.state.d)


def test_canon_opens_something_of_its_own(t):
    r = t.R(shot=2)
    r.open()
    r("knob mode_dead 1", "half 1", "run 10", "half 0", "run 1500")
    t(r.state.canons == 1, "gone")


def test_trash_while_canon_shows_the_photo(t):
    r = t.R(shot=1)
    r("run 3000", f"shoot {rig.raw(3)}", "run 400")
    t(r.state.sees == 2, "Canon shows it", r.state.sees)
    was = r.state.reached
    r("press trash")
    t(r.state.reached == was and r.state.stage == 0, "Trash is kept, or the photo would be erased")
    t(r.until("var stage 2", 5000) is not None, "and Filmback opens when that is over")
    r("press trash", "run 2000", "press play", "run 200")
    was = r.state.reached
    r("press trash")
    t(r.state.reached == was + 1 and r.state.stage == 0, "looking at photos with PLAY: Trash is Canon's")


if __name__ == "__main__":
    rig.run(globals(), "opening")
