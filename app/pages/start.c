/*
 * start.c - what is on the screen while Filmback opens for the first time.
 *
 * The evening from the icon, in a frame of film. It begins as the raw it was: green, blue
 * and red. Then it is developed, from one corner to the other.
 *
 * It is drawn straight onto the screen, square by square, before there is any memory to
 * draw a page in.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

#define X 37                            /* the picture: 10 x 6 squares    */
#define Y 56
#define SIDE 95
#define ACROSS 10
#define DOWN 6
#define FRONTS (ACROSS + DOWN + 1)      /* so many steps until the last corner is done */
#define STEP_MS 34

static int wide;                        /* the screen, in dots            */
static int k(int u) { return u * wide >> 6; }       /* units to 1/16ths of a dot */
static int dots(int u) { return (u * wide + 512) >> 10; }

/* Two lines of hills: how far across and how far down each corner is. */
static const int16_t far_ones[]  = { 0, 399, 209, 296, 399, 410, 608, 285, 788, 376, 969, 273, 969, 600, 0, 600 };
static const int16_t near_ones[] = { 0, 490, 285, 399, 513, 490, 741, 410, 969, 490, 969, 600, 0, 600, 0, 490 };

static void hills(const int16_t *at, int ox, int oy, uint32_t rgb)
{
    int i;
    path_new(); path_to(k(X + at[0]) - ox, k(Y + at[1]) - oy);
    for (i = 2; i < 16; i += 2) path_line(k(X + at[i]) - ox, k(Y + at[i + 1]) - oy);
    path_fill(rgb);
}

static uint32_t between(uint32_t a, uint32_t b, int t)      /* t: 0..256 */
{
    const uint32_t rb = a & 0xFF00FF, g = a & 0x00FF00;
    return 0xFF000000u | (((((b & 0xFF00FF) - rb) * (uint32_t)t >> 8) + rb) & 0xFF00FF) | (((((b & 0x00FF00) - g) * (uint32_t)t >> 8) + g) & 0x00FF00);
}

/* One square of it, on a page that is just as large. */
#define SUN_X (X + 665)
#define SUN_Y (Y + 245)
static void scene(int x0, int y0)
{
    const int sx = dots(SUN_X) - x0, sy = dots(SUN_Y) - y0, reach = dots(420), all = reach * reach; int x, y;
    for (y = 0; y < page.h && d_go_on(3 * page.w); y++) {   /* the sky, and the light around the sun */
        const uint32_t sky = between(0xE98222, 0xFBC562, MIN((y0 + y) * 256 / dots(Y + 420), 256)); uint32_t *o = page.px + y * page.pitch;
        for (x = 0; x < page.w; x++) {
            const int d = (x - sx) * (x - sx) + (y - sy) * (y - sy), near = d < all ? (all - d) / (all >> 8) : 0;
            o[x] = between(sky, 0xFFE7AC, MIN(near * near >> 8, 256));
        }
    }
    path_new(); path_box(k(SUN_X - 118) - x0 * 16, k(SUN_Y - 118) - y0 * 16, k(236), k(236), k(118)); path_fill(0xFFF3D6);
    hills(far_ones, x0 * 16, y0 * 16, 0xB8431F);
    hills(near_ones, x0 * 16, y0 * 16, 0x4A1813);
}

/* raw: how much of it isn't developed yet, in 1/95ths each way */
static void square(int c, int r, int raw)
{
    const canvas all = page; const int x0 = dots(X + c * SIDE), y0 = dots(Y + r * SIDE), edge = (SIDE - raw) / 2;
    if (raw < SIDE) {
        page.px += y0 * page.pitch + x0; page.w = dots(X + (c + 1) * SIDE) - x0; page.h = dots(Y + (r + 1) * SIDE) - y0;
        scene(x0, y0);
        page = all;
    }
    if (raw) d_fill(X + c * SIDE + edge, Y + r * SIDE + edge, raw, raw, (c + r) & 1 ? r & 1 ? 0xC6402E : 0x3E66AE : 0x4F9B5A);
}

static int raw_at(int front, int c, int r) { const int d = front - c - r; return d >= 3 ? SIDE : d == 2 ? 65 : d == 1 ? 35 : 0; }

void start_draw(int ms)
{
    static int before; const canvas keep = page; const int front = MAX(FRONTS - ms / STEP_MS, 0); int c, r, i;
    if ((page.px = screen(&page.pitch, &page.w, &page.h)) == NULL) { page = keep; return; }
    wide = page.w;
    if (before == front + 1) { page = keep; return; }
    if (!before) {
        d_clear();
        for (i = 0; i < 16; i++) d_box(29 + i % 8 * 128, i < 8 ? 11 : 635, 70, 36, 9, 0xF6F0E2);
    }
    for (r = 0; r < DOWN; r++) for (c = 0; c < ACROSS; c++)
        if (!before || raw_at(front, c, r) != raw_at(before - 1, c, r)) square(c, r, raw_at(front, c, r));
    before = front + 1;                 /* 0: nothing has been drawn yet  */
    page = keep;
    screen_shown();
}
