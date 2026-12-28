/*
 * shelf.c - the films of one kind, and your last photo on the one you look at.
 *
 * The dial goes from film to film, and the photo changes in its place. Up and down
 * say how many frames. INFO shows the photo on all of them side by side, PLAY shows it
 * as large as the screen. SET loads. MENU goes back to the kinds, kinds.c.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

int shelf_for, shelf_roll, shelf_group;
uint32_t shelf_one;                     /* SHELF_AGAIN: only this photo of the roll, if not 0 */
uint8_t shelf_seen[GROUPS];             /* where somebody was who goes back and forth: place in film[] + 1 */

enum { GO = 1, LENGTH = ONLY_TOUCH + 2, LARGE, PHOTO, ONE = ONLY_TOUCH + 16 };
enum { BESIDE, ALL_OF_THEM, ALONE };

static int pick, length, view;
static uint8_t list[FILMS]; static int count;           /* this kind's    */
static char pick_is[FILE_NAME];         /* the list may change under us   */

/* The roll that gets the film. 0: there is none yet. */
static int for_roll(roll *r) { return roll_get(shelf_for == SHELF_LOAD ? 0 : shelf_roll, r); }

/* pick: a place in list[] */
static void take(int i)
{
    if (!count) return;
    pick = (i + count) % count;
    copy(pick_is, film[list[pick]].file, FILE_NAME); shelf_seen[shelf_group] = (uint8_t)(list[pick] + 1);
}

static void gather(void)
{
    int i;
    for (i = count = 0; i < films; i++) if (film_group(i) == shelf_group) list[count++] = (uint8_t)i;
    if (!count) for (i = 0; i < films; i++) list[count++] = (uint8_t)i;         /* the card has other films now */
    for (i = 0; i < count; i++) if (same(film[list[i]].file, pick_is)) { pick = i; return; }
    take(MIN(pick, count - 1));
}

/* The roll's film now, as a place in film[]. -1: none */
int shelf_film(void) { roll r; return for_roll(&r) ? film_find(r.file) : -1; }
/* There has never been a roll. */
int shelf_first(void) { return shelf_for == SHELF_LOAD && st.next_number == 1; }

/* The film that the shelf opens with, for a kind: the last one looked at, the roll's, the one most people know, or the first. */
int shelf_pick(int group)
{
    int i = shelf_seen[group] - 1;
    if (i >= 0 && i < films && film_group(i) == group) return i;
    if ((i = shelf_film()) >= 0 && film_group(i) == group) return i;
    if (i < 0 && (i = film_find("GOLD200.FLM")) >= 0 && film_group(i) == group) return i;
    for (i = 0; i < films; i++) if (film_group(i) == group) return i;
    return 0;
}

static void enter(void)
{
    roll r;
    if (ui_came_back && films) { ui_at = GO; return; }
    view = BESIDE;
    length = st.set.length;
    if (shelf_for == SHELF_LOAD && for_roll(&r)) length = r.length;
    pick = 0; pick_is[0] = 0;
    if (films) copy(pick_is, film[shelf_pick(shelf_group)].file, FILE_NAME);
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

/* What the shelf will open with, ahead of time. */
void shelf_soon(int group) { int ev; const uint32_t key = photo_is(&ev); if (key) want_soon(key, shelf_pick(group), ev, 708, 472); }

static const char *button_word(char *t, int room)
{
    roll r; const int there = for_roll(&r);
    if (shelf_for == SHELF_AGAIN) { int first; const int n = there ? roll_photos(&r, &first) : 0; if (shelf_one) return "Print it"; put(t, room, "Print %d", n); return t; }
    if (shelf_for == SHELF_CHANGE) return there && same(r.file, pick_is) ? "Keep" : "Change";
    if (!there || !same(r.file, pick_is)) return "Load";
    return r.length == length ? "Keep" : "Change";
}

static void line_of_text(char *t, int room)
{
    roll r;
    if (shelf_for == SHELF_LOAD && for_roll(&r) && frames_of(&r) && !same(r.file, pick_is)) { if (frames_of(&r) == 1) put(t, room, "Your frame stays on %s.", r.name); else put(t, room, "Your %d frames stay on %s.", frames_of(&r), r.name); }
    else copy(t, film[list[pick]].desc, room);
}

/* Where each cartridge stands. More than fit stand closer. */
static int step_of(void) { return count > 1 ? MIN((958 - 44) * 16 / (count - 1), 66 * 16) : 66 * 16; }
static int place_of(int i) { return 33 + (i * step_of() >> 4); }

/* Side by side: so many in a row that they are as large as they can be. More than 40 films are two pages. */
static int rows_of(int n) { return MIN((count + n - 1) / n, 5); }
static int dots_of(int n) { return MIN(1028 / n - 4, (470 / rows_of(n) - 4) * 3 / 2); }
static int across(void)
{
    int n, best = 8;
    for (n = 7; n > 1; n--) if (count <= n * 5 && dots_of(n) > dots_of(best)) best = n;
    return best;
}

static void draw_all(uint32_t key, int ev)
{
    const int n = across(), rows = rows_of(n), w = 1028 / n - 4, h = MIN(470 / rows - 4, w * 2 / 3), step = h + 4, top = MAX((476 - rows * step) / 2, 0), from = pick - pick % (n * rows);
    int i;
    for (i = from; i < count && i < from + n * rows; i++) {
        const int k = i - from, x = k % n * 1028 / n, y = top + k / n * step;
        photo_at(x, y, w, h, key, list[i], ev);
        spot(ONE + i, x, y, w, h);
        if (i == pick) d_outline(x, y, w, h, 6, 7, ui_color);
    }
}

static void draw(void)
{
    char t[72]; const image *im; int i, k, ev, f; const uint32_t key = photo_is(&ev);
    if (!films) { d_clear(); d_text(313, 76, 74, WHITE, "Film"); text_lines(316, 200, 40, 46, WHITE, maker_doing() & DO_FILMS || !looks ? "One moment ..." : "No films on this card.\nCopy Filmback to it again."); back_arrow(0, 488, 92, 88); return; }
    if (!pick_is[0]) copy(pick_is, film[shelf_pick(shelf_group)].file, FILE_NAME);
    gather(); f = list[pick];
    d_clear();
    ui_color = film_color(film[f].accent);

    if (view == ALONE) {
        photo_at(0, 0, 1024, 682, key, f, ev);
        i = d_width(40, film[f].name) + 32;
        d_box(24, 606, i, 56, 10, 0); d_text(40, 648, 40, WHITE, film[f].name);
        spot(PHOTO, 0, 0, 1024, 682); spot(GO, 0, 0, 0, 0);
        if (count > 1) want_soon(key, list[(pick + 1) % count], ev, 1024, 682);
        return;
    }
    if (view == ALL_OF_THEM) draw_all(key, ev);
    else {
        photo_at(316, 0, 708, 472, key, f, ev);
        spot(PHOTO, 316, 0, 708, 472);
        if ((im = want_can(f, CAN_LARGE)) != NULL) d_image_over(34, 18, im, 256);
        spot(LARGE, 34, 18, 236, 436);
    }
    back_arrow(0, 488, 92, 88);

    if (length) put(t, sizeof t, "%d frames", length); else copy(t, "No limit", sizeof t);
    if (shelf_for == SHELF_LOAD) {
        spot(LENGTH, 100, 488, 200, 88);
        d_box(100, 488, 200, 88, 18, BOX); d_outline(100, 488, 200, 88, 18, 3, LINE);
        d_text(113, 545, 40, WHITE, t); d_icon(255, 510, 44, I_MORE, 38, ICONS);
    }
    d_text(313, 536, 74, WHITE, film[f].name);
    line_of_text(t, sizeof t);
    d_text(316, 571, 32, shelf_for == SHELF_LOAD && !same(t, film[f].desc) ? WHITE : QUIET, t);
    button(GO, 836, 488, 154, 88, button_word(t, sizeof t));

    /* the shelf itself, the chosen one last: it stands in front */
    for (k = 0; k <= count; k++) {
        const int n = k < count ? k : pick, x = place_of(n), on = n == pick, wide = n + 1 < count ? place_of(n + 1) - x : 44;
        if (k < count) { spot(ONE + n, x, 584, wide, 98); if (on) continue; }
        if ((im = want_can(list[n], CAN_SMALL)) != NULL) d_image_over(x, on ? 591 : 597, im, on ? 256 : 203);
        if (on) d_box(x, 672, 40, 5, 2, ui_color);
    }
    /* what the next clicks will show, ahead of time */
    if (view == BESIDE) for (i = 1; i <= 2 && i < count; i++) { want_soon(key, list[(pick + i) % count], ev, 708, 472); want_soon(key, list[(pick + count - i) % count], ev, 708, 472); }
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
        if (shelf_for == SHELF_CHANGE) { if (there && !same(r.file, pick_is)) roll_film(&r, pick_is); ui_back_over(&kinds); return; }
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
    case K_DOWN: if (view == ALL_OF_THEM) { if (pick + across() < count) take(pick + across()); } else next_length(-1); return 1;
    case K_INFO: view = view == ALL_OF_THEM ? BESIDE : ALL_OF_THEM; return 1;
    case K_PLAY: view = view == ALONE ? BESIDE : ALONE; return 1;
    case K_BACK: if (view != BESIDE) { view = BESIDE; return 1; } return 0;
    }
    return 0;
}

const ui_page shelf = { enter, draw, act, key, NULL, NULL };
