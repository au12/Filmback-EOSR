/*
 * sheet.c - the contact sheet: all photos of a roll, six strips of six. A shorter roll
 * has shorter strips, so its photos are larger.
 *
 * Choose a frame and SET leaves it out, or puts it back. Or make it lighter or darker,
 * or print only this one. With Develop chosen, lighter and darker are for all of them.
 * A roll that has been printed has the same page, for looking at it, for another film,
 * and for making room on the card.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

int sheet_roll, sheet_frame;

#define A_PAGE 36
/* The frames of this page are 1 to 36, so they come first for the dial. */
enum { ONE = 100, ALL, LESS, MORE, OUT, PRINT, OTHER, THE_END, DELETE_, YES, NO, GO };

static int frame, frames, first, all, asking, touched;
static roll r;

static uint32_t photo_of(int n) { return n >= 1 && n <= frames ? photo[first + n - 1] & 0xFFFFFF : 0; }

static void enter(void)
{
    asking = 0;
    if (ui_came_back) return;
    frame = sheet_frame; all = !frame; touched = 0;
    ui_at = all ? GO : (frame - 1) % A_PAGE + 1;
}

static int look(void)
{
    frames = first = 0;
    if (!roll_get(sheet_roll, &r)) return 0;
    if (looks) frames = MAX(roll_photos(&r, &first), 0);
    return 1;
}

/* With a frame chosen: the button that is filled. */
static int set_does(uint32_t key)
{
    if (r.is == ROLL_DONE) return touched || mark_out(key) ? PRINT : OTHER;
    return lab_is_done(&r, key) ? PRINT : OUT;
}

static void one_frame(int n, int x, int y, int w, int h, int film_is)
{
    const uint32_t key = photo_of(n); const int out = mark_out(key), ev = mark_ev(key), on = ui_at == (n - 1) % A_PAGE + 1; char t[12];
    if (lab_is_done(&r, key)) print_at(x - 3, y - 3, w + 6, h + 6, 3, key, film_is, r.ev + ev); else photo_at(x, y, w, h, key, film_is, r.ev + ev);
    if (out) {
        const int q = MM(h * 35 / 24, 32);
        d_veil(x, y, w, h, 0, 160);
        path_new(); path_stroke(d_dots(x + q) * 16, d_dots(y + q) * 16, d_dots(x + w - q) * 16, d_dots(y + h - q) * 16, d_dots(6) * 16); path_fill(0xE0342A);
        path_new(); path_stroke(d_dots(x + w - q) * 16, d_dots(y + q) * 16, d_dots(x + q) * 16, d_dots(y + h - q) * 16, d_dots(6) * 16); path_fill(0xE0342A);
    }
    if (ev) { ev_text(ev, t, sizeof t); tag_at(x + w, y + h - 36, 1, t); }
    if (on) d_outline(x - 6, y - 6, w + 12, h + 12, 8, 6, WHITE);
    spot((n - 1) % A_PAGE + 1, x - 2, y - 14, w + 4, h + 28);
}

static void strips(int film_is)
{
    const int all_of = r.is == ROLL_LOADED ? MAX(frames, r.length) : MAX(frames, 1), from = frame ? (frame - 1) / A_PAGE * A_PAGE : 0;
    const int across = all_of <= 12 ? 4 : all_of <= 25 ? 5 : 6, most = MAX(across, 5) - 2 * (across == 4), rows = MIN((all_of - from + across - 1) / across, most);
    const int w = 672 / across, h = w * 2 / 3, high = h * 35 / 24, apart = MIN((678 - high) * 10 / (most - 1), high * 10 + 60); int row, i; char t[8];
    for (row = 0; row < rows; row++) {
        const int y = 4 + row * apart / 10;
        d_film(22, y, 721, high, r.kind, 0, 4);
        for (i = 0; i < across; i++) {
            const int n = from + row * across + i + 1, x = 31 + i * 7068 / across / 10;
            if (n > all_of) break;
            put(t, sizeof t, "%d", n);
            d_center(x + w / 2, y + high - 2, 15 * high / 109, 0xEFA23E, t);
            if (n <= frames) one_frame(n, x, y + (high - h) / 2, w, h, film_is);
        }
    }
}

/* a switch: this frame, or all */
static void half(int id, int x, int on, const char *s)
{
    const int at = ui_at == id;
    spot(id, x, 172, 107, 74);
    if (at || on) d_box(x, 172, 107, 74, 18, at ? ui_color : UNLIT);
    d_center(x + 53, 223, 40, at ? (uint32_t)d_ink(ui_color) : on ? WHITE : QUIET, s);
}

static void draw(void)
{
    char t[32], v[12]; int film_is, left, ev; uint32_t key; const int there = look();
    d_clear();
    if (!there) { back_arrow(736, 576, 70, 88); return; }
    if (all) frame = MIN(frame, frames); else frame = MAX(MIN(frame, frames), frames ? 1 : 0);
    if (!frame) all = 1;
    if (ui_at >= 1 && ui_at <= A_PAGE) { if (frames) all = 0; else ui_at = GO; }
    if (ui_at == GO) all = 1;
    ui_color = roll_color(&r); film_is = film_find(r.file);
    strips(film_is);

    key = photo_of(all ? (frame ? frame : MAX(frames, 1)) : frame);
    ev = r.ev + (all ? 0 : mark_ev(key));
    if (key) photo_at(776, 18, 214, 143, key, film_is, all ? r.ev + mark_ev(key) : ev);
    if (ev) { ev_text(ev, v, sizeof v); tag_at(990, 18, 1, v); }

    if (frames) {
        d_box(776, 172, 214, 74, 18, BOX); d_outline(776, 172, 214, 74, 18, 3, LINE);
        put(t, sizeof t, "%d", frame ? frame : frames);
        half(ONE, 776, !all, t); half(ALL, 883, all, "All");
    }
    left = r.is == ROLL_DONE && r.prints ? 0 : lab_left(&r);
    if (asking) {
        put(t, sizeof t, "Delete %d prints?", r.prints);
        d_text(776, 290, 32, WHITE, t); d_text(776, 326, 32, QUIET, "The raws stay.");
        button(YES, 776, 350, 214, 84, "Delete"); button(NO, 776, 442, 214, 84, "Keep");
    } else if (frames) {
        button(LESS, 776, 258, 103, 84, MINUS); button(MORE, 887, 258, 103, 84, "+");
        if (all) {
            if (r.is != ROLL_DONE || r.prints || r.again) button(OTHER, 776, 350, 214, 84, "Another film");
            if (r.is == ROLL_LOADED) button(THE_END, 776, 442, 214, 84, "End this roll");
            else if (r.is == ROLL_DONE && r.prints && !st.set.beside) button(DELETE_, 776, 442, 214, 84, "Delete prints");
        } else if (r.is == ROLL_DONE) {
            if (ui_at <= A_PAGE) ui_fill = set_does(key);
            button(OTHER, 776, 350, 214, 84, "Another film"); button(PRINT, 776, 442, 214, 84, mark_out(key) ? "Print it" : "Print again");
        } else {
            const int done = lab_is_done(&r, key);
            if (ui_at <= A_PAGE) ui_fill = set_does(key);
            if (!done) button(OUT, 776, 350, 214, 84, mark_out(key) ? "Put back" : "Leave out");
            button(PRINT, 776, 442, 214, 84, done ? "Print again" : "Print this one");
        }
    } else text_lines(776, 290, 32, 38, QUIET, looks ? "No photos on\nthis roll yet." : "One moment ...");
    back_arrow(736, 576, 70, 88);
    if (left) { put(t, sizeof t, "Develop %d", left); button(GO, 806, 576, 184, 88, t); }
    else if (r.is == ROLL_DONE) {
        put(t, sizeof t, "Roll %d", r.number); d_right(990, 616, 32, QUIET, t);
        day_text(r.day, t, sizeof t); d_right(990, 654, 32, QUIET, t);
    }
    else if (frames) { d_right(990, 630, 32, QUIET, "All printed"); }
}

static void lighter(int by)
{
    uint32_t key;
    if (all) { r.ev = (int8_t)MAX(-EV_MOST, MIN(r.ev + by, EV_MOST)); roll_put(&r); return; }
    key = photo_of(frame);
    if (key) { mark_set(key, mark_ev(key) + by, mark_out(key), mark_printed(key)); touched = 1; }
}

static void large(void) { photo_roll = r.number; photo_frame = frame ? frame : frames; ui_go(&one_photo); }

static void act(int id)
{
    uint32_t key;
    if (!look()) return;
    if (id >= 1 && id <= A_PAGE) {      /* the frame itself. A tap chooses it, a second one shows it large; SET does what is filled */
        const int n = (frame ? (frame - 1) / A_PAGE * A_PAGE : 0) + id;
        if (all || n != frame) { frame = n; all = 0; touched = 0; if (ui_tapped) return; }
        if (ui_tapped) { large(); return; }
        id = set_does(photo_of(n));
    }
    key = photo_of(frame);
    switch (id) {
    case ONE: all = 0; if (!frame) frame = frames; ui_at = (frame - 1) % A_PAGE + 1; break;
    case ALL: all = 1; break;
    case LESS: lighter(-1); break;
    case MORE: lighter(1); break;
    case OUT: if (key) mark_set(key, mark_ev(key), !mark_out(key), 0); break;
    case PRINT: if (key) darkroom_go(r.number, key); break;
    case OTHER:
        shelf_roll = r.number; shelf_one = all ? 0 : key;
        shelf_for = r.is == ROLL_DONE || !all ? SHELF_AGAIN : SHELF_CHANGE;
        ui_go(&shelf);
        break;
    case THE_END: { const roll was = r; roll_end(); roll_load(was.file, was.length); ui_only(&home); } break;
    case DELETE_: asking = 1; ui_at = NO; break;
    case YES: lab_roll = r.number; maker_do(DO_DELETE); asking = 0; ui_at = ALL; break;
    case NO: asking = 0; ui_at = DELETE_; break;
    case GO: if (lab_left(&r)) darkroom_go(r.number, 0); break;
    }
}

static int key(int k)
{
    const int in_grid = ui_at >= 1 && ui_at <= A_PAGE;
    if (asking && k == K_BACK) { act(NO); return 1; }
    if (k == K_INFO) { act(all ? ONE : ALL); if (all) ui_at = r.is == ROLL_DONE ? OTHER : GO; return 1; }
    if (k == K_PLAY && frames) { large(); return 1; }
    /* more than a page: over its end to the next */
    if (in_grid && (k == K_NEXT || k == K_RIGHT) && ui_at == A_PAGE && frame < frames) { frame++; ui_at = 1; touched = 0; return 1; }
    if (in_grid && (k == K_PREV || k == K_LEFT) && ui_at == 1 && frame > 1) { frame--; ui_at = A_PAGE; touched = 0; return 1; }
    return 0;
}

/* The chosen frame follows the button that is chosen. */
static int round_(void)
{
    const int n = (frame ? (frame - 1) / A_PAGE * A_PAGE : 0) + ui_at;
    if (ui_at < 1 || ui_at > A_PAGE || (n == frame && !all) || !frames) return 0;
    frame = MIN(n, frames); all = 0; touched = 0;
    return 1;
}

const ui_page sheet = { enter, draw, act, key, round_, NULL };
