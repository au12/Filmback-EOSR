/*
 * home.c - the first page: the film in the camera, and the photos on it.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

enum { DEVELOP = 1, FILM_, PRINTS_, SETUP_, CAMERA, SHELF = ONLY_TOUCH | 1, FRAME = ONLY_TOUCH | 16 };

static int waits, rolls;                /* frames of full rolls without a print */

/* What SET does when the page opens: what makes sense now. */
static void enter(void)
{
    roll r;
    if (ui_came_back && ui_at) return;
    waits = lab_waiting(&rolls);
    ui_at = !roll_get(0, &r) ? FILM_ : waits || lab_left(&r) ? DEVELOP : CAMERA;
}

/* So many prints fit on the card. -1: not known, or more than enough. */
static int fits(int n)
{
    const int mb = cam_room(), each = st.set.size == FB_PHONE ? 1 : st.set.size == FB_HALF ? 4 : 11;
    return mb < 0 || mb / each >= n ? -1 : mb / each;
}

/* What there is to say, if anything. Two lines at most, in letters of 32. */
static void words(const roll *r, char *t, int room)
{
    const int n = waits ? waits : r ? lab_left(r) : 0, f = n ? fits(n) : -1; int i;
    t[0] = 0;
    if (not_yet() < 0) put(t, room, "The camera has no memory free.\nSwitch it off and on.");
    else if (not_yet()) put(t, room, "The camera is still saving\nyour last photos.");
    else if (looks && !films && !(maker_doing() & DO_FILMS)) put(t, room, "No films on this card.\nCopy Filmback to it again.");
    else if (!r) put(t, room, "No film loaded");
    else if (jpeg_only) put(t, room, "JPEG can" APOSTROPHE "t be developed.\nSet Image quality to RAW.");
    else if (!f) put(t, room, "Card full.\nMake room for prints.");
    else if (f > 0) put(t, room, "Room for %d of %d prints", f, n);
    else if (cam_battery() < 2) put(t, room, "Battery low");
    else if (cam_memory() && cam_memory() < 470) put(t, room, "The camera is short of memory.\nKeep bursts short.");
    else if (rolls > 1) put(t, room, "%d rolls wait", rolls);
    else if (rolls) { for (i = 0; i < ROLLS; i++) if (st.r[i].number && st.r[i].is == ROLL_WAITING && lab_left(&st.r[i])) { put(t, room, "Roll %d waits", st.r[i].number); break; } }
    else if (!frames_of(r)) put(t, room, "Loaded. Take photos.");
}

/* The last print, for the button. */
static uint32_t last_print(int *film_is, int *ev)
{
    int i, first, n;
    for (i = 0; i < ROLLS; i++) {
        const roll r = st.r[i];
        if (!r.number || !r.prints) continue;
        n = roll_photos(&r, &first);
        while (n > 0) {
            const uint32_t key = photo[first + --n] & 0xFFFFFF;
            if (!lab_is_done(&r, key)) continue;
            *film_is = film_find(r.file); *ev = r.ev + mark_ev(key);
            return key;
        }
    }
    return 0;
}

static void draw(void)
{
    static const uint8_t art[] = { I_DEVELOP, I_FILM, 0, I_SETTINGS, I_CAMERA }; static const char *const word[] = { "Develop", "Film", "Prints", "Settings", "Camera" };
    char t[72]; const image *can; int i, k, n = 0, first = 0, is = -1, count; roll r; const int loaded = roll_get(0, &r); uint32_t key, newest = 0; can_place c;
    waits = lab_waiting(&rolls);
    d_clear();
    ui_color = loaded ? roll_color(&r) : 0xFABA1A;
    count = loaded ? frames_of(&r) : 0;

    if (loaded) {
        is = film_find(r.file); n = looks ? roll_photos(&r, &first) : 0;
        d_film(269, 100, 755, 307, r.kind, 60, 12);
        for (i = 0; i < 3; i++) {
            const int x = 316 + i * 1000 / 3, w = MIN(316, PAGE_W - x);
            spot(FRAME + i, MAX(x, 316), 100, w, 307);
            if (i >= count) { if (r.length && !count) d_film_words(x, 100, 307, r.name, i + 1); continue; }
            d_film_words(x, 100, 307, r.name, count - i);
            key = looks ? i < n ? photo[first + n - 1 - i] & 0xFFFFFF : 0 : warm_key(i);
            photo_at(x, 148, 316, 211, key, is, key ? r.ev + mark_ev(key) : 0);
            if (!i) newest = key;
        }
        can_size(d_dots(can_units[CAN_LARGE]), &c);
        if ((can = want_can(is, CAN_LARGE)) != NULL) d_image_over(34, 18, can, 256);
        d_text(313, 76, 74, WHITE, r.name);
        put(t, sizeof t, "Roll %d", r.number);
        d_right(990, 76, 32, QUIET, t);
        put(t, sizeof t, "%d", count);
        k = d_text(314, 544, 168, WHITE, t);
        if (r.length) { put(t, sizeof t, "/%d", r.length); d_text(k + 4, 544, 74, LINE, t); }
        for (i = 0; i < r.length; i++) {
            const int gap = r.length > 40 ? 2 : 4, a = 618 + i * (372 + gap) / r.length, b = 618 + (i + 1) * (372 + gap) / r.length - gap;
            d_box(a, 506, b - a, 38, 1, i < count ? ui_color : UNLIT);
        }
    } else {
        d_film(0, 100, 1024, 307, K_NEGATIVE, 0, 12);
        d_text(313, 76, 74, WHITE, "Filmback");
    }
    spot(SHELF, 34, 18, 236, 436);

    words(loaded ? &r : NULL, t, sizeof t);
    for (i = k = 0; t[i]; i++) k += t[i] == '\n';
    text_lines(616, 488 - k * 36, 32, 36, WHITE, t);

    for (i = 0; i < 5; i++) {
        const int x = 34 + i * 385 / 2, on = ui_at == i + 1; const uint32_t ink = on ? (uint32_t)d_ink(ui_color) : ICONS;
        spot(i + 1, x, 562, 186, 106);
        if (on) d_box(x, 562, 186, 106, 18, ui_color);
        copy(t, word[i], sizeof t);
        if (i == 0 && waits) { const int f = fits(waits); put(t, sizeof t, "Develop %d", f > 0 ? f : waits); }
        if (i != 2) d_icon(x + 68, 571, 50, art[i], 36, ink);
        else {
            int f = -1, ev = 0; const uint32_t key = looks ? last_print(&f, &ev) : 0;
            if (key) print_at(x + 52, 567, 82, 57, 4, key, f, ev);
            else d_outline(x + 52, 569, 82, 53, 6, 4, ink);
        }
        d_center(x + 93, 656, 32, ink, t);
    }
    /* the last photo large: for the film page, and for PLAY */
    if (newest && looks) { const int ev = r.ev + mark_ev(newest); want_soon(newest, is, ev, 708, 472); want_soon(newest, is, ev, 837, 558); }
}

static void open_sheet(int frame) { sheet_roll = 0; sheet_frame = frame; ui_go(&sheet); }

static void act(int id)
{
    roll r; const int loaded = roll_get(0, &r), n = loaded ? frames_of(&r) : 0;
    switch (id) {
    case DEVELOP: if (waits) darkroom_go(0, 0); else if (loaded) open_sheet(0); break;
    case FILM_: case SHELF: shelf_go(SHELF_LOAD, 0, 0); break;
    case PRINTS_: ui_go(&prints); break;
    case SETUP_: ui_go(&setup); break;
    case CAMERA: ui_leave(); break;
    default: if (loaded && id >= FRAME) open_sheet(MAX(n - (id - FRAME), n ? 1 : 0));
    }
}

static int key(int k)
{
    roll r;
    if ((k == K_UP || k == K_INFO) && roll_get(0, &r)) { open_sheet(frames_of(&r)); return 1; }
    if (k == K_PLAY && photos) { photo_roll = 0; photo_frame = photos; ui_go(&one_photo); return 1; }
    return k == K_UP || k == K_DOWN;
}

static int round_(void)
{
    static int said; const int is = not_yet();
    if (is == said) return 0;
    said = is;
    return 1;
}

const ui_page home = { enter, draw, act, key, round_, NULL };
