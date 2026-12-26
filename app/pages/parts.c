/*
 * parts.c - what several pages have in common.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

void day_text(int day, char *t, int room)
{
    static const char *const month[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    const int m = (day >> 5 & 15) - 1;
    if (m < 0 || m > 11) { t[0] = 0; return; }
    put(t, room, "%d %s", day & 31, month[m]);
}

/* Thirds of a stop: +1 1/3 */
void ev_text(int ev, char *t, int room)
{
    const int v = ABS(ev); const char *sign = ev < 0 ? MINUS : "+", *part = v % 3 == 1 ? "1/3" : "2/3";
    if (!ev) put(t, room, "0");
    else if (v % 3 == 0) put(t, room, "%s%d", sign, v / 3);
    else if (v < 3) put(t, room, "%s%s", sign, part);
    else put(t, room, "%s%d %s", sign, v / 3, part);
}

const char *trouble_word(uint32_t key)
{
    switch (want_trouble(key)) {
    case 0: return "";
    case FB_E_READ: return key > 1 && key == photo_newest() ? "Still saving" : "Raw deleted";
    case FB_E_MEMORY: return "No memory";
    case FB_E_DAMAGED: return "Damaged";
    default: return "Unknown raw";
    }
}

int not_yet(void)
{
    const int is = cam_lends();
    return is < 0 ? -1 : !is && now() - ui_since > 1500;
}

/* A photo in its frame. A portrait stands upright in the dark. */
int photo_at(int x, int y, int w, int h, uint32_t key, int film_is, int ev)
{
    const image *im = want_photo(key, film_is, ev, w, h);
    d_fill(x, y, w, h, 0x0C0B0A);
    if (im) { d_image_in(x, y, w, h, im); return 1; }
    if (w > 200 && (im = small_photo(key, film_is, ev, w, h)) != NULL) { d_image_wide(x, y, w, h, im, 0, page.h); return 1; }
    if (want_trouble(key)) {
        if (w > 200) d_center(x + w / 2, y + h / 2 + 11, 32, QUIET, trouble_word(key));
        else d_icon(x + w / 2 - 18, y + h / 2 - 18, 36, I_CROSS, 40, LINE);
    }
    return 0;
}

/* The same as a print, with a white edge. */
void print_at(int x, int y, int w, int h, int edge, uint32_t key, int film_is, int ev)
{
    d_fill(x, y, w, h, PAPER);
    photo_at(x + edge, y + edge, w - 2 * edge, h - 2 * edge, key, film_is, ev);
}

/* White letters on a black tag. right: it ends at x. */
void tag_at(int x, int y, int right, const char *s)
{
    const int w = d_width(32, s) + 16;
    if (right) x -= w;
    d_box(x, y, w, 36, 6, 0);
    d_text(x + 8, y + 29, 32, WHITE, s);
}

/* What a roll's film is now: it may have been taken off the card. */
uint32_t roll_color(const roll *r) { return film_color(r->accent); }

void head_line(const char *name, const char *aside)
{
    back_arrow(0, 0, 92, 88);
    d_text(97, 66, 74, WHITE, name);
    if (aside) d_right(990, 66, 32, QUIET, aside);
}
