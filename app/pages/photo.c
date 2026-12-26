/*
 * photo.c - one photo, as large as the screen, on its film.
 *
 * The dial goes to the next one, up and down make it lighter and darker. INFO takes the
 * bar away. A photo that hasn't been printed can be printed by itself; one that has can
 * be printed on another film.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

int photo_roll, photo_frame;

enum { LESS = 1, MORE, MAIN, THE_PHOTO = ONLY_TOUCH + 1 };

static int at, bare, touched, close_up, cx, cy;         /* which, from 1; no bar; its light was changed; in 1/1000ths: where to look */
static roll r;                          /* that it is on; number 0: on none */

/* So many photos to look at, and where they begin. */
static int all_of(int *first)
{
    *first = 0;
    if (!photo_roll) return photos;
    if (!roll_get(photo_roll, &r)) return 0;
    return MAX(roll_photos(&r, first), 0);
}

/* The photo itself, its roll, and its place on that. */
static uint32_t look(int *number)
{
    int first, n = all_of(&first), i, k, f; uint32_t key;
    if (!n) return 0;
    at = MAX(MIN(at, n), 1);
    key = photo[first + at - 1] & 0xFFFFFF;
    *number = at;
    if (photo_roll) return key;
    for (i = 0, r.number = 0; i < ROLLS; i++) {
        const roll q = st.r[i];
        if (!q.number || q.again) continue;
        k = roll_photos(&q, &f);
        if (first + at - 1 >= f && first + at - 1 < f + k) { r = q; *number = at - f; break; }
    }
    return key;
}

static void enter(void) { if (!ui_came_back) { at = photo_frame; bare = 0; } touched = close_up = 0; ui_at = MAIN; }

static int is_print(uint32_t key) { return r.number && lab_is_done(&r, key); }

static const char *main_word(uint32_t key) { return !is_print(key) ? "Print this one" : touched ? "Print again" : "Another film"; }

/* Photos from before the first roll are shown on the film that is in the camera. */
static int film_of(roll *now_)
{
    if (r.number) { *now_ = r; return film_find(r.file); }
    if (roll_get(0, now_)) { now_->ev = 0; return film_find(now_->file); }
    memset(now_, 0, sizeof *now_);
    return films ? 0 : -1;
}

static void draw(void)
{
    char t[40]; int number = 0, is, ev, k, first; const uint32_t key = look(&number); roll q;
    d_clear();
    if (!key) { back_arrow(0, 576, 92, 88); d_text(316, 340, 40, QUIET, looks ? "No photo yet." : "One moment ..."); return; }
    is = film_of(&q); ev = q.ev + mark_ev(key);
    if (q.number) ui_color = roll_color(&q);
    spot(MAIN, 724, 566, 266, 108);     /* it is there for SET, also without the bar */
    if (close_up) {
        const image *im = want_part(key, is, ev, 1024, 682, cx, cy);
        if (im) d_image_in(0, 0, 1024, 682, im);
        spot(THE_PHOTO, 0, 0, 1024, 682);
        return;
    }
    if (bare) { photo_at(0, 0, 1024, 682, key, is, ev); spot(THE_PHOTO, 0, 0, 1024, 682); }
    else {
        photo_at(94, 0, 837, 558, key, is, ev); spot(THE_PHOTO, 94, 0, 837, 558);
        back_arrow(0, 576, 92, 88);
        put(t, sizeof t, "%d", number); k = d_text(97, 630, 74, WHITE, t);
        put(t, sizeof t, "/%d", r.number && (r.is != ROLL_LOADED || r.length) ? (r.is == ROLL_LOADED ? r.length : r.frames) : photos); d_text(k + 4, 630, 40, LINE, t);
        if (r.number) put(t, sizeof t, "%s, %s", r.name, is_print(key) ? "printed" : mark_out(key) ? "left out" : "waits"); else put(t, sizeof t, "Not on a roll");
        d_text(100, 667, 32, QUIET, t);
        button(LESS, 446, 566, 100, 108, MINUS); button(MORE, 606, 566, 100, 108, "+");
        ev_text(mark_ev(key), t, sizeof t); d_center(576, 634, len(t) > 3 ? 32 : 40, WHITE, t);
        button(MAIN, 724, 566, 266, 108, main_word(key));
    }
    /* the next one, ahead of time. Two with 1024 dots across don't fit */
    k = all_of(&first);
    if (at < k && !(bare && page.w == PAGE_W)) { const uint32_t n = photo[first + at] & 0xFFFFFF; if (bare) want_photo(n, is, q.ev + mark_ev(n), 1024, 682); else want_photo(n, is, q.ev + mark_ev(n), 837, 558); }
}

static void lighter(int by)
{
    int number; const uint32_t key = look(&number);
    if (!key) return;
    mark_set(key, mark_ev(key) + by, mark_out(key), mark_printed(key));
    touched = 1;
}

/* Prints this one now. If it is on no roll, it gets one of its own. */
static void print_it(uint32_t key)
{
    roll q; int n;
    if (r.number) { darkroom_go(r.number, key); return; }
    if (!roll_get(0, &q)) { shelf_for = SHELF_LOAD; ui_go(&shelf); return; }
    q.from = key - 1; q.to = key; q.length = q.frames = 1;
    if ((n = roll_again(&q, q.file)) != 0) darkroom_go(n, 0);
}

static void act(int id)
{
    int number; const uint32_t key = look(&number);
    switch (id) {
    case LESS: lighter(-1); break;
    case MORE: lighter(1); break;
    case THE_PHOTO: if (close_up) close_up = 0; else bare = !bare; break;
    case MAIN:
        if (!key || close_up) return;
        if (is_print(key) && !touched) { shelf_for = SHELF_AGAIN; shelf_roll = r.number; shelf_one = key; ui_go(&shelf); }
        else print_it(key);
        break;
    }
}

static int step(int by)
{
    int first; const int n = all_of(&first);
    if (n) at = (at - 1 + by + n) % n + 1;
    touched = 0;
    return 1;
}

static int key(int k)
{
    if (close_up) switch (k) {          /* the arrows move over the photo */
        case K_LEFT: cx = MAX(cx - 160, 0); return 1;
        case K_RIGHT: cx = MIN(cx + 160, 1000); return 1;
        case K_UP: cy = MAX(cy - 160, 0); return 1;
        case K_DOWN: cy = MIN(cy + 160, 1000); return 1;
        case K_NEXT: return step(1);
        case K_PREV: return step(-1);
        case K_BACK: case K_CLOSE_UP: case K_PLAY: case K_INFO: close_up = 0; return 1;
        default: return 1;
    }
    switch (k) {
    case K_NEXT: case K_RIGHT: return step(1);
    case K_PREV: case K_LEFT: return step(-1);
    case K_UP: lighter(1); return 1;
    case K_DOWN: lighter(-1); return 1;
    case K_INFO: bare = !bare; return 1;
    case K_CLOSE_UP: close_up = 1; cx = cy = 500; return 1;
    case K_PLAY: ui_back(); return 1;
    }
    return 0;
}

const ui_page one_photo = { enter, draw, act, key, NULL, NULL };
