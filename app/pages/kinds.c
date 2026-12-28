/*
 * kinds.c - what kind of film? Then the shelf with only those.
 *
 * Each kind is a row with its cartridges side by side. The one that the roll has now is
 * chosen from the start, so somebody who stays with it presses SET once more.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

static uint8_t row_is[GROUPS];          /* the kinds that have films      */
static int rows, chosen;                /* chosen: GROUP_...              */

static void gather(void)
{
    int g, i;
    for (g = rows = 0; g < GROUPS; g++) { for (i = 0; i < films && film_group(i) != g; i++) { } if (i < films) row_is[rows++] = (uint8_t)g; }
    for (i = 0; i < rows; i++) if (row_is[i] == chosen) return;
    chosen = rows ? row_is[0] : 0;
}

/* To the shelf from anywhere. With only one kind on the card there is nothing to choose. */
void shelf_go(int what, int number, uint32_t one)
{
    shelf_for = what; shelf_roll = number; shelf_one = one;
    memset(shelf_seen, 0, sizeof shelf_seen);
    gather();
    if (rows == 1) { shelf_group = row_is[0]; ui_go(&shelf); } else ui_go(&kinds);
}

static void enter(void)
{
    const int now_ = shelf_film();
    if (!ui_came_back) chosen = now_ >= 0 ? film_group(now_) : 0;
    ui_at = 1;
}

static void row(int g, int y, int on)
{
    static const char *const name[GROUPS] = { "Color negative", "Slide", "Black & white", "Cinema", "Other" };
    const int now_ = shelf_film(); int i, k, n = 0, step; char t[24]; const image *im;
    for (i = 0; i < films; i++) n += film_group(i) == g;
    if (on) { d_box(23, y + 1, 978, 112, 14, BOX); d_outline(23, y + 1, 978, 112, 14, 6, ui_color); }
    d_text(50, y + 52, 40, WHITE, name[g]);
    put(t, sizeof t, n == 1 ? "1 film" : "%d films", n);
    d_text(50, y + 91, 32, on ? WHITE : QUIET, t);
    step = n > 1 ? MIN(586 * 16 / (n - 1), 72 * 16) : 0;                /* more than fit stand closer */
    for (i = k = 0; i < films; i++) if (film_group(i) == g) {
        const int x = 340 + (k++ * step >> 4);
        if ((im = want_can(i, CAN_SMALL)) != NULL) d_image_over(x, y + 18, im, 256);
        if (i == now_) d_box(x, y + 97, 40, 5, 2, film_color(film[i].accent));
    }
    spot(g + 1, 23, y + 1, 978, 112);
}

static void draw(void)
{
    char t[24]; int i;
    gather();
    d_clear();
    if (!films) { d_text(97, 66, 74, WHITE, "Film"); text_lines(97, 200, 40, 46, WHITE, maker_doing() & DO_FILMS || !looks ? "One moment ..." : "No films on this card.\nCopy Filmback to it again."); back_arrow(0, 0, 92, 88); return; }
    put(t, sizeof t, "%d films", films);
    head_line(shelf_first() ? "Pick a film" : "Film", t);
    ui_at = chosen + 1; i = shelf_pick(chosen); ui_color = film_color(film[i].accent);
    for (i = 0; i < rows; i++) row(row_is[i], 92 + i * 118, row_is[i] == chosen);
    shelf_soon(chosen);
}

static void act(int id)
{
    if (id < 1 || id > GROUPS || !films) return;
    chosen = shelf_group = id - 1;
    ui_go(&shelf);
}

static int key(int k)
{
    int i;
    for (i = 0; i < rows && row_is[i] != chosen; i++) { }
    switch (k) {
    case K_DOWN: case K_NEXT: if (rows) chosen = row_is[(i + 1) % rows]; return 1;
    case K_UP: case K_PREV: if (rows) chosen = row_is[(i + rows - 1) % rows]; return 1;
    case K_RIGHT: act(chosen + 1); return 1;
    case K_LEFT: return 1;
    }
    return 0;
}

/* The films have only just been read, and all are of one kind. */
static int round_(void)
{
    gather();
    if (rows != 1) return 0;
    shelf_group = row_is[0]; ui_instead(&shelf);
    return 1;
}

const ui_page kinds = { enter, draw, act, key, round_, NULL };
