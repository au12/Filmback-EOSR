/*
 * prints.c - all rolls, newest first, five to a page.
 *
 * On film it waits, with a white edge it is printed. The roll in the camera is there as
 * soon as some of it has been printed.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

#define ROWS 5
static int chosen, top, count;
static uint8_t list[ROLLS];             /* places in st.r[]               */

static void gather(void)
{
    int i;
    for (i = count = 0; i < ROLLS; i++) if (st.r[i].number && (st.r[i].is != ROLL_LOADED || st.r[i].prints)) list[count++] = (uint8_t)i;
    chosen = MAX(MIN(chosen, count - 1), 0);
    top = chosen / ROWS * ROWS;
}

static void enter(void) { if (!ui_came_back) chosen = 0; }

/* A few of its photos, from all over it: the first ones are often one picture. */
static int some(const roll *r, int printed, uint32_t *to, int room)
{
    int first, i, k = 0, n = 0, all = looks ? roll_photos(r, &first) : 0;
    for (i = 0; i < all; i++) n += !printed || lab_is_done(r, photo[first + i] & 0xFFFFFF);
    for (i = 0, all = 0; k < MIN(n, room); i++) {
        if (printed && !lab_is_done(r, photo[first + i] & 0xFFFFFF)) continue;
        if (all++ == (n > room ? k * n / room : k)) to[k++] = photo[first + i] & 0xFFFFFF;
    }
    return k;
}

static void row(int i, int y, int on)
{
    const roll r = st.r[list[i]]; const int is = film_find(r.file), waits = r.is == ROLL_WAITING; const image *im; uint32_t key[5]; int n, k; char t[48], day[12];
    if (on) { d_box(23, y + 1, 978, 112, 14, BOX); d_outline(23, y + 1, 978, 112, 14, 6, ui_color); }
    n = some(&r, !waits, key, waits ? 5 : 3);
    if (waits) {
        d_film(88, y + 17, 508, 81, r.kind, 18, 5);
        for (k = 0; k < n; k++) photo_at(112 + k * 96, y + 28, 88, 59, key[k], is, r.ev + mark_ev(key[k]));
    } else for (k = 0; k < n; k++) print_at(106 + k * 164, y + 7, 156, 100, 6, key[k], is, r.ev + mark_ev(key[k]));
    if ((im = want_can(is, CAN_ROW)) != NULL) d_image_over(36, y + 7, im, 256);
    d_text(616, y + 50, 40, WHITE, r.name);
    day_text(r.day, day, sizeof day);
    if (waits) put(t, sizeof t, "Roll %d waits, %d frames", r.number, lab_left(&r));
    else if (r.is == ROLL_LOADED) put(t, sizeof t, "Roll %d, %d print%s so far", r.number, r.prints, r.prints == 1 ? "" : "s");
    else if (r.prints) put(t, sizeof t, "Roll %d, %d print%s, %s", r.number, r.prints, r.prints == 1 ? "" : "s", day);
    else put(t, sizeof t, "Roll %d, prints deleted", r.number);
    d_text(616, y + 91, 32, waits || on ? WHITE : QUIET, t);
    spot(i - top + 1, 23, y + 1, 978, 112);
}

static void draw(void)
{
    char t[24]; int i;
    gather();
    d_clear();
    if (!count) { head_line("Prints", NULL); ui_color = 0xFABA1A; d_text(97, 180, 40, QUIET, "No prints yet."); return; }
    put(t, sizeof t, "%d to %d of %d", top + 1, MIN(top + ROWS, count), count);
    head_line("Prints", count > ROWS ? t : NULL);
    ui_at = chosen - top + 1; ui_color = roll_color(&st.r[list[chosen]]);
    for (i = 0; i < ROWS && top + i < count; i++) row(top + i, 92 + i * 118, top + i == chosen);
}

static void act(int id)
{
    gather();
    if (id < 1 || top + id > count) return;
    chosen = top + id - 1;
    sheet_roll = st.r[list[chosen]].number; sheet_frame = 0;
    ui_go(&sheet);
}

static int key(int k)
{
    if (!count) return k != K_BACK;
    switch (k) {
    case K_DOWN: case K_NEXT: chosen = (chosen + 1) % count; return 1;
    case K_UP: case K_PREV: chosen = (chosen + count - 1) % count; return 1;
    case K_RIGHT: chosen = MIN(chosen + ROWS, count - 1); return 1;
    case K_LEFT: chosen = MAX(chosen - ROWS, 0); return 1;
    case K_PLAY: photo_roll = st.r[list[chosen]].number; photo_frame = 1; ui_go(&one_photo); return 1;
    }
    return 0;
}

const ui_page prints = { enter, draw, act, key, NULL, NULL };
