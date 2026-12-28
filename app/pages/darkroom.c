/*
 * darkroom.c - while a roll is being developed: the print comes up on the paper, from
 * the top, and below it the film goes by, frame by frame.
 *
 * Above the line the print is as it will be. Below it, it still lies in the red light.
 * The shutter closes this page like any other; then the roll waits, and goes on when
 * Filmback is opened again.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

enum { STOP = 1, GO_ON, SEE, ALL_OF_IT = ONLY_TOUCH + 1 };

#define SOFT 0xBF8D83                   /* letters in the red light       */
#define PX 34                           /* the paper: 742 x 508, with an edge of 20 */
#define PY 26
#define EDGE 20
#define PW 702
#define PH 468

static int asking, dark, started, waiting, line, line_ms, minutes; /* line: how far the print on the screen is, in units of the paper, and since when */
static uint32_t shown;                  /* the photo on the screen        */

static void enter(void) { asking = dark = 0; line = -1; ui_at = STOP; }

void darkroom_go(int number, uint32_t one)
{
    lab_roll = st.set.job_roll = (uint16_t)number; lab_one = st.set.job_one = one; st.set.at_work = 2; changed();      /* a photo may come before it has even begun */
    lab.result = -1; lab.stop = 0; started = 1;
    lab.frame = lab.frames = lab.total = lab.done = lab.prints = lab.failed = lab.row = lab.rows = 0; lab.key = 0;
    maker_do(DO_DEVELOP);
    ui_only(&darkroom);
}

static int working(void) { return lab.result < 0 && (lab.on || maker_doing() & DO_DEVELOP); }
static int line_now(void) { return EDGE + (lab.rows ? (int)((int64_t)PH * lab.row / lab.rows) : 0); }

/* Will the camera stay on for that long? Only the person can see to that. */
static int sleeps_too_soon(void)
{
    const int s = cam_sleeps(), need = lab_guess(lab.total);
    return s && need > s && lab.done == 0;
}

static void strip(void)
{
    const int y = 562, h = 103, mm = 294;           /* 1/100 units to a mm */
    const int busy = working(), pitch = 38 * mm, x0 = 51200 - 18 * mm - (lab.frame - 1) * pitch; roll r; int i, first, n; char t[8];
    if (!roll_get(lab.roll, &r)) return;
    n = roll_photos(&r, &first);
    d_film(0, y, 1024, h, r.kind, 0, 2);
    for (i = 0; i < n; i++) {
        const int x = (x0 + i * pitch) / 100, w = 106, high = 71, top = y + 16; const uint32_t key = photo[first + i] & 0xFFFFFF;
        if (x <= -w || x >= PAGE_W) continue;
        d_fill(x, top, w, high, 0x0C0B0A);
        { const image *im = want_photo(key, lab.film, r.ev + mark_ev(key), w, high); if (im) d_image(x + (w - im->w * PAGE_W / page.w) / 2, top + (high - im->h * PAGE_W / page.w) / 2, im); }
        if (busy && i + 1 >= lab.frame) d_red(x, top, w, high, i + 1 == lab.frame ? 0 : -1, 0, 205);
        if (busy && i + 1 == lab.frame) d_outline(x - 6, top - 6, w + 12, high + 12, 6, 5, film_color(lab.accent));
        put(t, sizeof t, "%d", i + 1); d_center(x + 53, y + h - 2, 14, 0xEFA23E, t);
    }
}

/* The paper from one row of it to another, with the print as far as it is. */
static void paper(int from, int to)
{
    const image *im = want_photo(lab.key, lab.film, lab.ev, PW, PH); const int y0 = d_dots(PY + from), y1 = d_dots(PY + to), keep = page.h;
    page.h = y1;                        /* only these rows: the page is cut there for the time being */
    d_fill(PX, PY + from, PW + 2 * EDGE, to - from, PAPER);
    if (im) d_image_rows(PX + EDGE, PY + EDGE, PW, PH, im, y0, y1);
    else if ((im = small_photo(lab.key, lab.film, lab.ev, PW, PH)) != NULL) d_image_wide(PX + EDGE, PY + EDGE, PW, PH, im, y0, y1);
    d_red_rows(PX, PY, PW + 2 * EDGE, PH + 2 * EDGE, line, 26, 256, y0, y1);
    page.h = keep;
}

static void right_side(void)
{
    char t[40]; const int X = 812; int k, n;
    if (!lab.on && lab.result < 0) {    /* it hasn't begun: usually for a moment only */
        const int why = not_yet();
        if (why) text_lines(X, 132, 32, 36, WHITE, why < 0 ? "No memory\nto spare.\nSwitch the\ncamera off\nand on." : "The camera\nis still saving\nyour photos.\nThen it begins.");
        button_in(STOP, X, 446, 178, 88, "Stop", 0x43110C);
        return;
    }
    if (working() || lab.result < 0) {
        put(t, sizeof t, "%d", lab.frame ? lab.frame : 1); k = d_text(X - 3, 132, len(t) > 2 ? 104 : 152, WHITE, t);
        put(t, sizeof t, "/%d", lab.frames); if (lab.frames) d_text(k + 4, 132, 56, SOFT, t);
        n = minutes = lab_minutes();
        if (lab.total) { put(t, sizeof t, "%d min", n); d_text(X - 2, 226, 74, WHITE, t); d_text(X, 264, 32, SOFT, "until it" APOSTROPHE "s done"); }
        if (asking) {
            d_text(X, 334, 32, WHITE, "Stop? Finished"); d_text(X, 370, 32, WHITE, "prints stay.");
            button_in(STOP, X, 446, 178, 88, "Stop", 0x43110C); button_in(GO_ON, X, 392 - 34, 178, 74, "Go on", 0x43110C);
        } else {
            text_lines(X, 344, 32, 36, SOFT, "Take photos at\nany time. This\nwaits for you.");
            spot(STOP, X, 446, 178, 88);
            d_box(X, 446, 178, 88, 18, 0x43110C); d_center(X + 89, 504, 40, WHITE, "Stop");
        }
        return;
    }
    /* it is over */
    put(t, sizeof t, "%d", lab.prints); d_text(X - 3, 132, len(t) > 2 ? 104 : 152, WHITE, t);
    d_text(X, 178, 40, WHITE, lab.prints == 1 ? "print" : "prints");
    if (lab.result == FB_E_WRITE) text_lines(X, 260, 32, 36, WHITE, cam_room() >= 0 && cam_room() < 40 ? "Card full.\nMake room\nfor prints." : "The card didn" APOSTROPHE "t\ntake it. Switch\noff and on.");
    else if (lab.result == FB_E_READ) text_lines(X, 260, 32, 36, WHITE, "The card doesn" APOSTROPHE "t\nanswer. Switch\noff and on.");
    else if (lab.result == FB_E_MEMORY) text_lines(X, 260, 32, 36, WHITE, "No memory.\nSwitch off\nand on.");
    else if (lab.result == FB_E_RECIPE) text_lines(X, 260, 32, 36, WHITE, "Its film isn" APOSTROPHE "t\non the card.");
    else if (lab.result == FB_STOPPED) text_lines(X, 260, 32, 36, SOFT, "Stopped. The\nrest waits.");
    else if (lab.failed) {
        if (lab.failed == 1) put(t, sizeof t, "Frame %d\nis damaged.", lab.bad_frame); else put(t, sizeof t, "%d frames\nare damaged.", lab.failed);
        text_lines(X, 260, 32, 36, WHITE, t);
    } else text_lines(X, 260, 32, 36, SOFT, "On the card,\nready to share.");
    button(SEE, X, 446, 178, 88, lab.prints ? "See them" : "Back");
}

static void draw(void)
{
    d_glow(404, 250, 0x380A06, 0x1B0503, 0x040101);
    if (!working() && lab.result >= 0) ui_at = SEE;
    ui_color = film_color(lab.accent);
    if (dark) {                         /* only how far it is */
        char t[8]; d_clear();
        put(t, sizeof t, "%d", working() ? lab.frame : lab.prints); d_text(809, 132, len(t) > 2 ? 104 : 152, 0xD8402E, t);
        spot(ALL_OF_IT, 0, 0, 1024, 682); spot(STOP, 0, 0, 0, 0);
        return;
    }
    line = working() ? line_now() : PH + 2 * EDGE + 60; line_ms = (int)now(); shown = lab.key;
    paper(0, PH + 2 * EDGE);
    spot(ALL_OF_IT, PX, PY, PW + 2 * EDGE, PH + 2 * EDGE);
    if (sleeps_too_soon() && working()) {
        d_text(34, 602, 32, WHITE, "Will the camera stay on? Canon" APOSTROPHE "s menu, Power saving:");
        d_text(34, 640, 32, WHITE, "Auto power off: Disable. Display off: longest.");
    } else strip();
    right_side();
}

/* The print comes up: only the rows that have changed are drawn, and not more than twice a second. */
static int round_(void)
{
    int to, from; const int why = not_yet();
    if (started && !working() && lab.result == FB_OK && !lab.total) {       /* nothing was waiting after all */
        started = 0;
        if (ui_by_itself) ui_leave(); else ui_only(&home);
        return 0;
    }
    if (why != waiting) { waiting = why; return 1; }
    if (dark || !working() || !shown || shown != lab.key || line < 0) return 0;
    if (lab.rows && lab_minutes() != minutes) return 1;
    to = line_now();
    if (to - line < 6 || (int)now() - line_ms < 450) return to < line;
    from = MAX(line - 30, 0); line = to; line_ms = (int)now(); to = MIN(to + 30, PH + 2 * EDGE);
    paper(from, to);
    from = d_dots(PY + from); to = d_dots(PY + to);
    d_spoil(from, to);
    show(d_dots(PX) & ~7, from, MIN((d_dots(PX + PW + 2 * EDGE) + 8) & ~7, page.w), to);
    screen_shown();
    return 0;
}

static void act(int id)
{
    switch (id) {
    case STOP:
        if (dark) { dark = 0; return; }
        if (!working()) { act(SEE); return; }
        if (!lab.on) { lab.stop = 1; maker_undo(DO_DEVELOP); st.set.at_work = 0; changed(); ui_only(&home); }       /* it had hardly begun, or not yet */
        else if (asking) { lab.stop = 1; asking = 0; } else { asking = 1; ui_at = GO_ON; }
        break;
    case GO_ON: asking = 0; ui_at = STOP; break;
    case ALL_OF_IT: dark = !dark; break;
    case SEE:
        if (!lab.prints || !lab.roll) { ui_only(&home); return; }
        sheet_roll = lab.roll; sheet_frame = lab_one ? lab.frame : 0;
        ui_only(&sheet);
        break;
    }
}

static int key(int k)
{
    if (dark) { dark = 0; return 1; }
    if (k == K_INFO) { dark = 1; return 1; }
    if (k == K_BACK) {
        if (!working()) ui_only(&home); else if (asking) act(GO_ON); else act(STOP);
        return 1;
    }
    if (!working() && ui_at != SEE) {   /* it has just ended, and the page still says Stop */
        ui_at = SEE;
        if (k == K_SET) { act(SEE); return 1; }
    }
    return k == K_PLAY || (!asking && k != K_SET);
}

static void leave(void) { shown = 0; }

const ui_page darkroom = { enter, draw, act, key, round_, leave };
