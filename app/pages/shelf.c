/*
 * shelf.c - all films, and your last photo on the one you look at.
 *
 * The dial goes from film to film, and the photo changes in its place. Up and down
 * say how many frames. INFO shows the photo on all of them side by side, PLAY shows it
 * as large as the screen. SET loads.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

int shelf_for, shelf_roll;
uint32_t shelf_one;                     /* SHELF_AGAIN: only this photo of the roll, if not 0 */

enum { GO = 1, LENGTH = ONLY_TOUCH + 2, LARGE, PHOTO, ONE = ONLY_TOUCH + 16 };
enum { BESIDE, ALL_OF_THEM, ALONE };

static int pick, length, view, first_time;
static char pick_is[FILE_NAME];         /* the list may change under us   */

/* The roll that gets the film. 0: there is none yet. */
static int for_roll(roll *r) { return roll_get(shelf_for == SHELF_LOAD ? 0 : shelf_roll, r); }

static void take(int i) { if (films) { pick = (i + films) % films; copy(pick_is, film[pick].file, FILE_NAME); } }

static void enter(void)
{
    roll r; int i;
    if (ui_came_back && films) { ui_at = GO; return; }
    view = BESIDE;
    first_time = shelf_for == SHELF_LOAD && st.next_number == 1;        /* there has never been a roll */
    length = st.set.length;
    pick = 0; pick_is[0] = 0;
    if (for_roll(&r)) { if (shelf_for == SHELF_LOAD) length = r.length; copy(pick_is, r.file, FILE_NAME); i = film_find(r.file); if (i >= 0) pick = i; }
    ui_at = GO;
}

/* The photo to look at: the roll's last one, or the card's, or the one that comes with Filmback. */
static uint32_t photo_is(int *ev)
{
    roll r; int first, n; uint32_t key;
    *ev = 0;
    if (!looks) return 0;
    if (shelf_for != SHELF_LOAD && shelf_one) { *ev = mark_ev(shelf_one); return shelf_one; }
    if (for_roll(&r)) {
        n = roll_photos(&r, &first);
        if (n > 0) { key = photo[first + n - 1] & 0xFFFFFF; if (!want_trouble(key)) { *ev = (shelf_for == SHELF_AGAIN ? 0 : r.ev) + mark_ev(key); return key; } }
    }
    for (n = photos; n > 0 && n > photos - 5; n--) if (!want_trouble(key = photo[n - 1] & 0xFFFFFF)) return key;
    return A_SAMPLE;
}

static const char *button_word(char *t, int room)
{
    roll r; const int there = for_roll(&r);
    if (shelf_for == SHELF_AGAIN) { int first; const int n = there ? roll_photos(&r, &first) : 0; if (shelf_one) return "Print it"; put(t, room, "Print %d", n); return t; }
    if (shelf_for == SHELF_CHANGE) return there && same(r.file, pick_is) ? "Keep" : "Change";
    if (!there || !same(r.file, pick_is)) return "Load";
    return r.length == length ? "Keep" : "Change";
}

static void line_of_text(char *t, int room, uint32_t key)
{
    roll r;
    if (first_time) put(t, room, key == A_SAMPLE ? "%d films. Pick one." : "Your last photo on %d films. Pick one.", films);
    else if (shelf_for == SHELF_LOAD && for_roll(&r) && frames_of(&r) && !same(r.file, pick_is)) { if (frames_of(&r) == 1) put(t, room, "Your frame stays on %s.", r.name); else put(t, room, "Your %d frames stay on %s.", frames_of(&r), r.name); }
    else copy(t, film[pick].desc, room);
}

/* Where each cartridge stands: with a little room between one kind of film and the next. More than fit stand closer. */
static int place_of(int i)
{
    int k, gaps = 0, before = 0, step;
    for (k = 1; k < films; k++) if (film[k].kind != film[k - 1].kind) { gaps++; before += k <= i; }
    step = films > 1 ? MIN((958 - 44 - gaps * 11) * 16 / (films - 1), 868) : 0;
    return 33 + (i * step >> 4) + before * 11;
}

/* Side by side, as large as they can be. More than 40 films are two pages. */
static int across(void) { return films <= 24 ? 6 : films <= 35 ? 7 : 8; }

static void draw_all(uint32_t key, int ev)
{
    const int n = across(), rows = n == 6 ? 4 : 5, w = 1028 / n - 4, h = n == 6 ? 111 : n == 7 ? 91 : 83, step = rows == 4 ? 116 : h + 4, from = pick - pick % (n * rows);
    int i;
    for (i = from; i < films && i < from + n * rows; i++) {
        const int k = i - from, x = k % n * 1028 / n, y = 6 + k / n * step;
        photo_at(x, y, w, h, key, i, ev);
        spot(ONE + i, x, y, w, h);
        if (i == pick) d_outline(x, y, w, h, 6, 7, ui_color);
    }
}

static void draw(void)
{
    char t[72]; const image *im; int i, k, ev; const uint32_t key = photo_is(&ev);
    if (!films) { d_clear(); d_text(313, 76, 74, WHITE, "Film"); text_lines(316, 200, 40, 46, WHITE, maker_doing() & DO_FILMS || !looks ? "One moment ..." : "No films on this card.\nCopy Filmback to it again."); back_arrow(0, 488, 92, 88); return; }
    /* the very first time it opens on the one that most people know */
    if (!pick_is[0] && (i = film_find("GOLD200.FLM")) >= 0) take(i);
    i = film_find(pick_is); if (i >= 0) pick = i; else take(MIN(pick, films - 1));
    d_clear();
    ui_color = film_color(film[pick].accent);

    if (view == ALONE) {
        photo_at(0, 0, 1024, 682, key, pick, ev);
        i = d_width(40, film[pick].name) + 32;
        d_box(24, 606, i, 56, 10, 0); d_text(40, 648, 40, WHITE, film[pick].name);
        spot(PHOTO, 0, 0, 1024, 682); spot(GO, 0, 0, 0, 0);
        want_soon(key, (pick + 1) % films, ev, 1024, 682);
        return;
    }
    if (view == ALL_OF_THEM) draw_all(key, ev);
    else {
        photo_at(316, 0, 708, 472, key, pick, ev);
        spot(PHOTO, 316, 0, 708, 472);
        if ((im = want_can(pick, CAN_LARGE)) != NULL) d_image_over(34, 18, im, 256);
        spot(LARGE, 34, 18, 236, 436);
    }
    if (!first_time) back_arrow(0, 488, 92, 88);

    if (length) put(t, sizeof t, "%d frames", length); else copy(t, "No limit", sizeof t);
    if (shelf_for == SHELF_LOAD) {
        spot(LENGTH, 100, 488, 200, 88);
        d_box(100, 488, 200, 88, 18, BOX); d_outline(100, 488, 200, 88, 18, 3, LINE);
        d_text(113, 545, 40, WHITE, t); d_icon(255, 510, 44, I_MORE, 38, ICONS);
    }
    d_text(313, 536, 74, WHITE, film[pick].name);
    line_of_text(t, sizeof t, key);
    d_text(316, 571, 32, first_time || (shelf_for == SHELF_LOAD && !same(t, film[pick].desc)) ? WHITE : QUIET, t);
    button(GO, 836, 488, 154, 88, button_word(t, sizeof t));

    /* the shelf itself, the chosen one last: it stands in front */
    for (k = 0; k <= films; k++) {
        const int f = k < films ? k : pick, x = place_of(f), on = f == pick, wide = f + 1 < films ? place_of(f + 1) - x : 44;
        if (k < films) { spot(ONE + f, x, 584, wide, 98); if (on) continue; }
        if ((im = want_can(f, CAN_SMALL)) != NULL) d_image_over(x, on ? 591 : 597, im, on ? 256 : 203);
        if (on) d_box(x, 672, 40, 5, 2, ui_color);
    }
    /* what the next clicks will show, ahead of time */
    if (view == BESIDE) for (i = 1; i <= 2; i++) { want_soon(key, (pick + i) % films, ev, 708, 472); want_soon(key, (pick + films - i) % films, ev, 708, 472); }
}

static void next_length(int by)
{
    static const uint8_t is[] = { 12, 24, 36, 72, 0 }; int i;
    if (shelf_for != SHELF_LOAD) return;
    for (i = 0; i < COUNT(is) && is[i] != length; i++) { }
    i = by > 0 ? (i + 1) % COUNT(is) : (i + COUNT(is) - 1) % COUNT(is);
    length = is[i];
}

static void act(int id)
{
    roll r; const int there = for_roll(&r);
    if (!films) return;
    switch (id) {
    case GO:
        if (shelf_for == SHELF_AGAIN) {
            int n;
            if (!there) return;
            if (shelf_one) { r.from = shelf_one - 1; r.to = shelf_one; r.length = r.frames = 1; }
            if ((n = roll_again(&r, pick_is)) != 0) darkroom_go(n, 0);
            return;
        }
        if (shelf_for == SHELF_CHANGE) { if (there && !same(r.file, pick_is)) roll_film(&r, pick_is); ui_back(); return; }
        if (there && same(r.file, pick_is)) { if (r.length != length) { r.length = (uint8_t)length; roll_put(&r); maker_do(DO_LOOK); } }
        else roll_load(pick_is, length);
        st.set.length = (uint8_t)length; changed();
        ui_only(&home);
        break;
    case LENGTH: next_length(1); break;
    case LARGE: view = ALL_OF_THEM; break;
    case PHOTO: view = view == ALONE ? BESIDE : ALONE; break;
    default: if (id >= ONE) take(id - ONE);
    }
}

static int key(int k)
{
    if (!films) return k != K_BACK && k != K_CLOSE_UP;
    switch (k) {
    case K_NEXT: case K_RIGHT: take(pick + 1); return 1;
    case K_PREV: case K_LEFT:  take(pick - 1); return 1;
    case K_UP:   if (view == ALL_OF_THEM) { if (pick >= across()) take(pick - across()); } else next_length(1); return 1;
    case K_DOWN: if (view == ALL_OF_THEM) { if (pick + across() < films) take(pick + across()); } else next_length(-1); return 1;
    case K_INFO: view = view == ALL_OF_THEM ? BESIDE : ALL_OF_THEM; return 1;
    case K_PLAY: view = view == ALONE ? BESIDE : ALONE; return 1;
    case K_BACK: if (view != BESIDE) { view = BESIDE; return 1; } return 0;
    }
    return 0;
}

const ui_page shelf = { enter, draw, act, key, NULL, NULL };
