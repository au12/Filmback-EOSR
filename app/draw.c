/*
 * draw.c - letters, boxes, lines, film and pictures, on a page in memory.
 *
 * All shapes are closed lines. For each dot it is worked out how much of it lies
 * inside, so edges are smooth, and letters look the same at any size.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "draw.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
static int limit(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

canvas page;
volatile int d_enough;
void (*d_rest)(void);

int d_go_on(int dots)
{
    static int work;
    if ((work += dots) > 30000) { work = 0; if (d_rest) d_rest(); }
    return !d_enough;
}

void d_page(uint32_t *px, int pitch, int w, int h) { page.px = px; page.pitch = pitch; page.w = w; page.h = h; d_forget(); }
int  d_dots(int u) { return (u * page.w + PAGE_W / 2) >> 10; }
static int fine(int u) { return u * page.w >> 6; }          /* units to 1/16ths of a dot */

int d_ink(uint32_t c) { return (int)((c >> 16 & 255) * 77 + (c >> 8 & 255) * 150 + (c & 255) * 29) > 110 * 256 ? INK : 0xFFFFFF; }

/* ------------------------------------------------------ only what has changed
 *
 * Whatever changes on a page, all of it is drawn anew: that is what keeps the pages simple. But
 * most of it looks as before, and drawing takes time. So a page is gone through twice. The first
 * time nothing is drawn. Each thing leaves a number in all the squares that it touches, made
 * from what it is and where. The second time only the squares are drawn whose number isn't what
 * it was the last time. So nothing may be drawn that depends on more than what goes into that number. */

#define SQUARE 48                       /* dots each way; the copying to the display likes a multiple of 8 */
#define ACROSS ((PAGE_W + SQUARE - 1) / SQUARE)
#define DOWN   ((PAGE_H + SQUARE - 1) / SQUARE)
static uint32_t is_now[DOWN][ACROSS], it_was[DOWN][ACROSS];
static int noting;                      /* this is the first time         */
static struct { int x0, y0, x1, y1; } only = { 0, 0, 32767, 32767 };       /* the second: what lies outside of this stays as it is */

static uint32_t stir(uint32_t h, uint32_t v) { h = (h ^ v) * 0x01000193u; return h ^ h >> 15; }

/* 1: whoever draws this has nothing more to do. x0 .. y1: dots that it stays within; h: all that it depends on */
static int pass(int x0, int y0, int x1, int y1, uint32_t h)
{
    int x, y;
    if (!noting) return x1 <= only.x0 || x0 >= only.x1 || y1 <= only.y0 || y0 >= only.y1;
    x0 = MAX(x0, 0); y0 = MAX(y0, 0); x1 = MIN(x1, page.w); y1 = MIN(y1, page.h);
    if (x0 >= x1 || y0 >= y1) return 1;
    h = stir(stir(stir(h, (uint32_t)(x0 << 16 | y0)), (uint32_t)(x1 << 16 | y1)), 0x9E3779B9u);
    for (y = y0 / SQUARE; y <= (y1 - 1) / SQUARE; y++) for (x = x0 / SQUARE; x <= (x1 - 1) / SQUARE; x++) is_now[y][x] = stir(is_now[y][x], h);
    return 1;
}
/* the same for a box in units */
static uint32_t of(int kind, int a, int b, int c, int d) { return stir(stir(stir(stir((uint32_t)kind * 0x85EBCA6Bu, (uint32_t)a), (uint32_t)b), (uint32_t)c), (uint32_t)d); }
static int pass_box(int x, int y, int w, int h, uint32_t what)
{
    const uint32_t all = noting ? stir(stir(what, (uint32_t)(x << 16 ^ y)), (uint32_t)(w << 16 ^ h)) : 0;
    return pass(d_dots(x) - 1, d_dots(y) - 1, d_dots(x + w) + 2, d_dots(y + h) + 2, all);
}

void d_note(int on) { noting = on; if (on) memset(is_now, 0, sizeof is_now); }
void d_only(const area *r) { if (r) { only.x0 = r->x0; only.y0 = r->y0; only.x1 = r->x1; only.y1 = r->y1; } else { only.x0 = only.y0 = 0; only.x1 = only.y1 = 32767; } }
void d_forget(void) { memset(it_was, 0, sizeof it_was); d_only(0); }     /* no square is ever 0, once something has been drawn on it */

/* These rows were drawn over without all this. */
void d_spoil(int from, int to)
{
    int y, x;
    for (y = MAX(from, 0) / SQUARE; y < DOWN && y * SQUARE < to; y++) for (x = 0; x < ACROSS; x++) it_was[y][x] = 0;
}

static int size_of(const area *a) { return (a->x1 - a->x0) * (a->y1 - a->y0); }
static area both(const area *a, const area *b) { area c; c.x0 = MIN(a->x0, b->x0); c.y0 = MIN(a->y0, b->y0); c.x1 = MAX(a->x1, b->x1); c.y1 = MAX(a->y1, b->y1); return c; }

/* What has changed, as a few boxes that don't lie over each other. Going through the page once more costs as much as some squares. */
int d_changed(area *to, int most)
{
    int n = 0, x, y, i, k, end; const int across = (page.w + SQUARE - 1) / SQUARE, down = (page.h + SQUARE - 1) / SQUARE;
    for (y = 0; y < down; y++) for (x = 0; x < across; x = end) {
        area s;
        end = x + 1;
        if (is_now[y][x] == it_was[y][x]) continue;
        while (end < across && is_now[y][end] != it_was[y][end]) end++;
        s.x0 = x; s.y0 = y; s.x1 = end; s.y1 = y + 1;
        for (;;) {                      /* together with the one that this costs least for */
            int best = -1, least = 0;
            for (i = 0; i < n; i++) {
                const area c = both(&to[i], &s); int more = size_of(&c) - size_of(&to[i]) - size_of(&s);
                if (to[i].x0 < s.x1 && s.x0 < to[i].x1 && to[i].y0 < s.y1 && s.y0 < to[i].y1) more = -1000;
                if (best < 0 || more < least) { best = i; least = more; }
            }
            if (best < 0 || (least > 8 && n < most)) break;
            s = both(&to[best], &s);
            for (k = best; k < n - 1; k++) to[k] = to[k + 1];
            n--;
        }
        to[n++] = s;
    }
    for (i = 0; i < n; i++) { to[i].x0 *= SQUARE; to[i].y0 *= SQUARE; to[i].x1 = MIN(to[i].x1 * SQUARE, page.w); to[i].y1 = MIN(to[i].y1 * SQUARE, page.h); }
    memcpy(it_was, is_now, sizeof it_was);
    return n;
}

/* so much of b over a, 0..256 */
static inline uint32_t mix(uint32_t a, uint32_t b, uint32_t much)
{
    const uint32_t rb = a & 0xFF00FF, g = a & 0x00FF00;
    return 0xFF000000u | (((((b & 0xFF00FF) - rb) * much >> 8) + rb) & 0xFF00FF) | (((((b & 0x00FF00) - g) * much >> 8) + g) & 0x00FF00);
}

/* -------------------------------------------------------------- shapes
 *
 * Every edge of a shape leaves in the dots that it crosses how much of them lies to
 * its right. Added up from left to right, that is how much of each dot is covered. */

#define EDGES 2000
#define CELLS 4096
#define FULL  8192                      /* a dot that is covered          */
static struct { int16_t x0, y0, x1, y1; } edge[EDGES];
static int16_t cell[CELLS + 2];
static uint8_t cover[2048];
static int edges, from_x, from_y, at_x, at_y;
static int left, right, top, low;       /* in between it all lies         */

void path_new(void) { edges = 0; left = top = 32767; right = low = -32768; }

void path_line(int x, int y)
{
    x = limit(x, -32000, 32000); y = limit(y, -32000, 32000);
    if (y != at_y && edges < EDGES) {
        edge[edges].x0 = (int16_t)at_x; edge[edges].y0 = (int16_t)at_y; edge[edges].x1 = (int16_t)x; edge[edges].y1 = (int16_t)y;
        edges++;
    }
    left = MIN(left, MIN(x, at_x)); right = MAX(right, MAX(x, at_x)); top = MIN(top, MIN(y, at_y)); low = MAX(low, MAX(y, at_y));
    at_x = x; at_y = y;
}

static void path_close(void) { if (edges && (at_x != from_x || at_y != from_y)) path_line(from_x, from_y); }

void path_to(int x, int y)
{
    path_close();
    from_x = at_x = limit(x, -32000, 32000); from_y = at_y = limit(y, -32000, 32000);
}

void path_curve(int cx, int cy, int x, int y)
{
    const int x0 = at_x, y0 = at_y, ax = x0 - 2 * cx + x, ay = y0 - 2 * cy + y, far = (ax < 0 ? -ax : ax) + (ay < 0 ? -ay : ay); int n = 1, i;
    while (n < 16 && n * n * 6 < far) n++;                  /* never more than a tenth of a dot off */
    for (i = 1; i < n; i++) {
        const int t = i * 256 / n, s = 256 - t;
        path_line((x0 * s * s + 2 * cx * s * t + x * t * t + 32768) >> 16, (y0 * s * s + 2 * cy * s * t + y * t * t + 32768) >> 16);
    }
    path_line(x, y);
}

/* A quarter of a circle is two curves; pulled to these places they are round to a thousandth. */
static void quarter(int x, int y, int cx, int cy)           /* from where we are, round the corner cx, cy, to x, y */
{
    const int dx = at_x - cx, dy = at_y - cy, ex = x - cx, ey = y - cy, mx = cx + ((dx + ex) * 75 >> 8), my = cy + ((dy + ey) * 75 >> 8), bx = at_x, by = at_y;
    path_curve(bx - (dx * 106 >> 8), by - (dy * 106 >> 8), mx, my);
    path_curve(x - (ex * 106 >> 8), y - (ey * 106 >> 8), x, y);
}

void path_box(int x, int y, int w, int h, int r)
{
    r = MIN(r, MIN(w, h) / 2);
    path_to(x + r, y); path_line(x + w - r, y); quarter(x + w, y + r, x + w, y);
    path_line(x + w, y + h - r); quarter(x + w - r, y + h, x + w, y + h);
    path_line(x + r, y + h); quarter(x, y + h - r, x, y + h);
    path_line(x, y + r); quarter(x + r, y, x, y);
}

static int root(int v) { int s = 0, b = 1 << 15; for (; b; b >>= 1) if ((s + b) * (int64_t)(s + b) <= v) s += b; return s; }

void path_stroke(int x0, int y0, int x1, int y1, int thick)
{
    /* half a circle at each end, in five steps */
    static const int16_t c[6] = { 256, 207, 79, -79, -207, -256 }, s[6] = { 0, 150, 243, 243, 150, 0 };
    const int dx = x1 - x0, dy = y1 - y0, far = root(dx * dx + dy * dy); int nx, ny, i;         /* nx, ny: sideways, half as far as it is thick, x 16 */
    if (far) { nx = -dy * thick * 8 / far; ny = dx * thick * 8 / far; } else { nx = thick * 8; ny = 0; }
    for (i = 0; i < 6; i++) {
        const int x = x1 + ((nx * c[i] + ny * s[i] + 2048) >> 12), y = y1 + ((ny * c[i] - nx * s[i] + 2048) >> 12);
        if (i) path_line(x, y); else path_to(x, y);
    }
    for (i = 0; i < 6; i++) path_line(x0 - ((nx * c[i] + ny * s[i] + 2048) >> 12), y0 - ((ny * c[i] - nx * s[i] + 2048) >> 12));
}

/* One edge within one row of dots: down by h from xa to xb. way: 1 or -1. */
static void cross_row(int16_t *c, int xa, int xb, int h, int way, int wide)
{
    int all = h * (FULL / 16), i, end, done = 0, total;
    if (xa > xb) { i = xa; xa = xb; xb = i; }
    xa = limit(xa, 0, wide); xb = limit(xb, 0, wide);
    i = xa >> 4; end = xb >> 4;
    if (i == end) {
        const int part = all * (32 - (xa & 15) - (xb & 15)) >> 5;
        c[i] = (int16_t)(c[i] + way * part); c[i + 1] = (int16_t)(c[i + 1] + way * (all - part));
        return;
    }
    for (total = xb - xa; i <= end; i++) {
        const int a = i == xa >> 4 ? xa & 15 : 0, b = i == end ? xb & 15 : 16, upto = all * ((i << 4) + b - xa) / total, here = upto - done, part = here * (32 - a - b) >> 5;
        c[i] = (int16_t)(c[i] + way * part); c[i + 1] = (int16_t)(c[i + 1] + way * (here - part));
        done = upto;
    }
}

static void color_row(void *ctx, int y, int x, int n, const uint8_t *c)
{
    const uint32_t rgb = *(const uint32_t *)ctx | 0xFF000000u; uint32_t *o = page.px + y * page.pitch + x; int i = MAX(only.x0 - x, 0);
    if (y < only.y0 || y >= only.y1) return;
    n = MIN(n, only.x1 - x);
    for (; i < n; i++) if (c[i] == 255) o[i] = rgb; else if (c[i]) o[i] = mix(o[i], rgb, c[i] + (c[i] >> 7));
}

void path_rows(int w, int h, path_row *fn, void *ctx)
{
    int x0, wide, y, y0, y1, rows, i, k, r;
    path_close();
    if (!edges) return;
    x0 = limit(left >> 4, 0, w); wide = limit((right >> 4) + 1, x0, MIN(w, x0 + COUNT(cover))) - x0;
    y0 = MAX(top >> 4, 0); y1 = MIN((low + 15) >> 4, h);
    if (fn == color_row) { y0 = MAX(y0, only.y0); y1 = MIN(y1, only.y1); }
    if (!wide) return;
    rows = MAX(CELLS / (wide + 2), 1);
    for (y = y0; y < y1 && d_go_on(edges * 16); y += rows) {
        const int upto = MIN(y + rows, y1);
        memset(cell, 0, sizeof cell);
        for (i = 0; i < edges; i++) {
            int xa = edge[i].x0, ya = edge[i].y0, xb = edge[i].x1, yb = edge[i].y1, way = 1, turn, a, b;
            if (ya > yb) { k = xa; xa = xb; xb = k; k = ya; ya = yb; yb = k; way = -1; }
            if (yb <= y << 4 || ya >= upto << 4) continue;
            turn = (xb - xa) * 4096 / (yb - ya);
            for (r = MAX(ya >> 4, y); r < upto && r << 4 < yb; r++) {
                a = MAX(ya, r << 4); b = MIN(yb, (r + 1) << 4);
                cross_row(cell + (r - y) * (wide + 2), xa + ((a - ya) * turn >> 12) - (x0 << 4), xa + ((b - ya) * turn >> 12) - (x0 << 4), b - a, way, wide << 4);
            }
        }
        for (r = y; r < upto; r++) {
            const int16_t *c = cell + (r - y) * (wide + 2); int sum = 0;
            for (i = 0; i < wide; i++) { int v = sum += c[i]; if (v < 0) v = -v; cover[i] = (uint8_t)((MIN(v, FULL) * 255 + FULL / 2) / FULL); }
            fn(ctx, r, x0, wide, cover);
            if (!d_go_on(2 * wide)) break;
        }
    }
    edges = 0;
}

void path_fill(uint32_t rgb)
{
    uint32_t h = rgb; int i;
    path_close();
    if (!edges) return;
    if (noting) for (i = 0; i < edges; i++) h = stir(stir(h, (uint32_t)edge[i].x0 << 16 ^ (uint16_t)edge[i].y0), (uint32_t)edge[i].x1 << 16 ^ (uint16_t)edge[i].y1);
    if (pass((left >> 4) - 1, (top >> 4) - 1, (right >> 4) + 2, (low >> 4) + 2, h)) { edges = 0; return; }
    path_rows(page.w, page.h, color_row, &rgb);
}

/* ------------------------------------------------------------- letters */

static int which_one(char c) { const int i = (unsigned char)c; return i == 1 ? 95 : i == 2 ? 96 : i >= 32 && i < 127 ? i - 32 : '?' - 32; }

/* how much closer or farther the next one stands */
static int closer(const face *f, int a, int b)
{
    int i;
    for (i = f->pair_at[a]; i < f->pair_at[a + 1]; i++) if (f->pair[i * 2] == b) return (int8_t)f->pair[i * 2 + 1];
    return 0;
}

int text_far(int which, const char *s)
{
    const face *f = &faces[which]; int far = 0;
    for (; *s; s++) far += f->far[which_one(*s)] + (s[1] ? closer(f, which_one(*s), which_one(s[1])) : 0);
    return far;
}

int path_text(int which, const slant *m, int x, int y, const char *s, void (*each)(void *ctx), void *ctx)
{
    const face *f = &faces[which]; int far = 0;
    for (; *s; s++) {
        const int g = which_one(*s), end = f->at[g + 1]; int i = f->at[g];
        while (i < end) {                               /* one closed line after the other */
            const int first = i; int k, n, from, px = 0, py = 0, pulled = 0;
            while (!(f->line[i] >> 25 & 1)) i++;
            i++; n = i - first;
            for (from = 0; from < n - 1 && !(f->line[first + from] >> 24 & 1); from++) { }
            for (k = 0; k <= n; k++) {
                const uint32_t v = f->line[first + (from + k) % n]; const int u = (int)(v & 0xFFF) - 2048 + far, w = (int)(v >> 12 & 0xFFF) - 1024;
                const int qx = x + ((u * m->ax + w * m->ux + 32768) >> 16), qy = y + ((u * m->ay + w * m->uy + 32768) >> 16);
                if (!k) path_to(qx, qy);
                else if (v >> 24 & 1) { if (pulled) path_curve(px, py, qx, qy); else path_line(qx, qy); pulled = 0; }
                else { if (pulled) path_curve(px, py, (px + qx) >> 1, (py + qy) >> 1); px = qx; py = qy; pulled = 1; }
            }
        }
        far += f->far[g] + (s[1] ? closer(f, g, which_one(s[1])) : 0);
        if (each) each(ctx);
    }
    return far;
}

typedef struct { uint32_t rgb; } fill;
static void fill_one(void *ctx) { path_fill(((fill *)ctx)->rgb); path_new(); }

static int text(int x16, int y, int size, uint32_t rgb, const char *s)          /* x16: 1/16ths of a dot */
{
    const int k = (size * page.w << 10) / 1000, high = d_dots(size) + 2, end = text_far(SEMI, s); const slant m = { k, 0, 0, -k }; fill f; int far; const char *c; uint32_t is = 0;
    if (noting) for (is = of(1, x16, y, size, (int)rgb), c = s; *c; c++) is = stir(is, (uint8_t)*c);
    if (pass((x16 >> 4) - high / 4, d_dots(y) - high, (x16 >> 4) + (int)((int64_t)end * k >> 20) + high / 4, d_dots(y) + high / 2, is)) return end;
    f.rgb = rgb;
    path_new();
    far = path_text(SEMI, &m, x16, fine(y), s, fill_one, &f);
    return far;
}

int  d_width(int size, const char *s) { return (text_far(SEMI, s) * size + 500) / 1000; }
int  d_text(int x, int y, int size, uint32_t rgb, const char *s) { return x + (text(fine(x), y, size, rgb, s) * size + 500) / 1000; }
int  d_right(int x, int y, int size, uint32_t rgb, const char *s) { x -= d_width(size, s); d_text(x, y, size, rgb, s); return x; }
void d_center(int x, int y, int size, uint32_t rgb, const char *s) { d_text(x - (d_width(size, s) + 1) / 2, y, size, rgb, s); }

/* ------------------------------------------------------- boxes and icons */

void d_clear(void)
{
    int y, x; const int x0 = MAX(only.x0, 0), x1 = MIN(only.x1, page.w), y1 = MIN(only.y1, page.h);
    if (pass(0, 0, page.w, page.h, 2)) return;
    for (y = MAX(only.y0, 0); y < y1 && d_go_on(x1 - x0); y++) { uint32_t *o = page.px + y * page.pitch; for (x = x0; x < x1; x++) o[x] = 0xFF000000u; }
}

void d_fill(int x, int y, int w, int h, uint32_t rgb)
{
    const int x1 = MIN(MIN(d_dots(x + w), page.w), only.x1), y1 = MIN(MIN(d_dots(y + h), page.h), only.y1); int i;
    if (pass_box(x, y, w, h, of(3, (int)rgb, 0, 0, 0))) return;
    x = MAX(MAX(d_dots(x), 0), only.x0);
    for (y = MAX(MAX(d_dots(y), 0), only.y0); y < y1 && d_go_on(x1 - x); y++) { uint32_t *o = page.px + y * page.pitch; for (i = x; i < x1; i++) o[i] = rgb | 0xFF000000u; }
}

void d_box(int x, int y, int w, int h, int r, uint32_t rgb)
{
    if (pass_box(x, y, w, h, of(4, r, (int)rgb, 0, 0))) return;
    path_new(); path_box(fine(x), fine(y), fine(w), fine(h), fine(r)); path_fill(rgb);
}

void d_outline(int x, int y, int w, int h, int r, int thick, uint32_t rgb)
{
    /* a box and, the other way round, the one inside of it: what lies between them */
    const int t = fine(thick), x0 = fine(x) + t, y0 = fine(y) + t, x1 = fine(x) + fine(w) - t, y1 = fine(y) + fine(h) - t, q = MAX(MIN(fine(r) - t, MIN(x1 - x0, y1 - y0) / 2), 0);
    if (pass_box(x, y, w, h, of(5, r, thick, (int)rgb, 0))) return;
    path_new(); path_box(fine(x), fine(y), fine(w), fine(h), fine(r));
    path_to(x0 + q, y0); quarter(x0, y0 + q, x0, y0); path_line(x0, y1 - q); quarter(x0 + q, y1, x0, y1);
    path_line(x1 - q, y1); quarter(x1, y1 - q, x1, y1); path_line(x1, y0 + q); quarter(x1 - q, y0, x1, y0);
    path_fill(rgb);
}

/* Lines on a field of 48, in tenths: x, y, x, y ... An 888 lifts the pen, a 999 ends it; 777, x, y, r is a circle. */
#define UP 888
#define END 999
#define RING 777
static const int16_t icon_lines[] = {
    /* a tray with a print in it: developing */
    95, 275, 385, 275, 351, 387, 345, 398, 335, 405, 322, 408, 158, 408, 145, 405, 135, 398, 129, 387, 95, 275, UP, 145, 270, 145, 102, 147, 91, 153, 83, 161, 77, 172, 75, 308, 75, 319, 77, 327, 83, 333, 91, 335, 102, 335, 270, UP, 196, 214, 236, 164, 263, 194, 284, 172, END,
    /* a cartridge with a piece of film */
    112, 124, 258, 124, 267, 126, 275, 131, 280, 139, 282, 148, 282, 382, 280, 391, 275, 399, 267, 404, 258, 406, 112, 406, 103, 404, 95, 399, 90, 391, 88, 382, 88, 148, 90, 139, 95, 131, 103, 126, 112, 124, UP, 150, 120, 150, 74, 220, 74, 220, 120, UP, 284, 186, 392, 186, 392, 344, 284, 344, UP, 330, 232, 330, 233, UP, 330, 297, 330, 298, END,
    /* three sliders */
    70, 134, 224, 134, UP, 316, 134, 410, 134, UP, 70, 240, 124, 240, UP, 216, 240, 410, 240, UP, 70, 346, 224, 346, UP, 316, 346, 410, 346, RING, 270, 134, 43, RING, 170, 240, 43, RING, 270, 346, 43, END,
    /* a camera */
    100, 146, 162, 146, 189, 98, 291, 98, 318, 146, 380, 146, 391, 148, 401, 155, 408, 165, 410, 176, 410, 346, 408, 357, 401, 367, 391, 374, 380, 376, 100, 376, 89, 374, 79, 367, 72, 357, 70, 346, 70, 176, 72, 165, 79, 155, 89, 148, 100, 146, RING, 240, 258, 66, END,
    /* back, a cross, up and down, a check mark */
    290, 95, 145, 240, 290, 385, END,
    110, 110, 370, 370, UP, 370, 110, 110, 370, END,
    150, 190, 240, 90, 330, 190, UP, 150, 290, 240, 390, 330, 290, END,
    90, 250, 200, 360, 390, 130, END,
};

/* An icon is made of many short lines that lie over each other. What counts for a dot is the
 * one that covers it most: added up, every joint would show as a lump. */
#define FIELD 88                        /* dots across, at most           */
static uint8_t field[FIELD * FIELD];
static void most_row(void *ctx, int y, int x, int n, const uint8_t *c)
{
    uint8_t *o = field + y * FIELD + x; int i;
    (void)ctx;
    for (i = 0; i < n; i++) if (c[i] > o[i]) o[i] = c[i];
}
static void line_in_field(int x0, int y0, int x1, int y1, int thick)
{
    path_new(); path_stroke(x0, y0, x1, y1, thick); path_rows(FIELD, FIELD, most_row, NULL);
}

void d_icon(int x, int y, int size, int icon, int thick, uint32_t rgb)
{
    const int16_t *p = icon_lines; const int x0 = d_dots(x) - 2, y0 = d_dots(y) - 2, ox = fine(x) - x0 * 16, oy = fine(y) - y0 * 16, k = fine(size), t = MAX(thick * k / 480, 12); int i, px = 0, py = 0, down = 0;
    if (pass_box(x - 3, y - 3, size + 6, size + 6, of(6, icon, thick, (int)rgb, 0))) return;
    while (icon) if (*p++ == END) icon--;
    memset(field, 0, sizeof field);
    while (*p != END) {
        if (*p == UP) { down = 0; p++; continue; }
        if (*p == RING) {
            static const int16_t c[25] = { 256, 247, 222, 181, 128, 66, 0, -66, -128, -181, -222, -247, -256, -247, -222, -181, -128, -66, 0, 66, 128, 181, 222, 247, 256 };
            const int r = p[3] * k / 480, cx = ox + p[1] * k / 480, cy = oy + p[2] * k / 480;
            for (i = 0; i < 24; i++) line_in_field(cx + c[i] * r / 256, cy + c[(i + 18) % 24] * r / 256, cx + c[i + 1] * r / 256, cy + c[(i + 19) % 24] * r / 256, t);
            p += 4; down = 0;
            continue;
        }
        { const int qx = ox + p[0] * k / 480, qy = oy + p[1] * k / 480;
          if (down) line_in_field(px, py, qx, qy, t);
          px = qx; py = qy; down = 1; p += 2; }
    }
    for (i = MAX(-y0, 0); i < FIELD && y0 + i < page.h; i++) if (x0 >= 0 && x0 + FIELD <= page.pitch) color_row(&rgb, y0 + i, x0, MIN(FIELD, page.w - x0), field + i * FIELD);
}

/* ------------------------------------------------------------ pictures */

/* which picture it is */
static uint32_t of_image(int kind, const image *p, int more) { return of(kind, (int)p->id, p->w << 16 | p->h, more, 0); }

/* From where to where on the page a picture goes that begins at x0, y0. */
static int first_row(int y0) { return MAX(-y0, only.y0 - y0) > 0 ? MAX(-y0, only.y0 - y0) : 0; }
static int last_row(void) { return MIN(page.h, only.y1); }

void d_image(int x, int y, const image *p)
{
    int i; const int x0 = d_dots(x), y0 = d_dots(y), a = MAX(MAX(-x0, only.x0 - x0), 0), n = MIN(p->w, MIN(page.w, only.x1) - x0) - a;
    if (!p->px || pass(x0, y0, x0 + p->w, y0 + p->h, of_image(7, p, 0)) || n <= 0) return;
    for (i = first_row(y0); i < p->h && y0 + i < last_row() && d_go_on(n); i++) memcpy(page.px + (y0 + i) * page.pitch + x0 + a, p->px + i * p->w + a, (size_t)n * 4);
}

void d_image_in(int x, int y, int w, int h, const image *p)
{
    const int x0 = d_dots(x), y0 = d_dots(y), wide = d_dots(w), high = d_dots(h), dx = MAX((wide - p->w) / 2, 0), dy = MAX((high - p->h) / 2, 0), a = MAX(only.x0 - x0 - dx, 0), n = MIN(MIN(p->w, wide), MIN(page.w, only.x1) - x0 - dx) - a; int i;
    if (!p->px || x0 < 0 || pass(x0, y0, x0 + wide, y0 + high, of_image(8, p, 0)) || n <= 0) return;
    for (i = first_row(y0 + dy); i < p->h && i < high && y0 + dy + i < last_row() && d_go_on(n); i++) memcpy(page.px + (y0 + dy + i) * page.pitch + x0 + dx + a, p->px + i * p->w + a, (size_t)n * 4);
}

void d_image_over(int x, int y, const image *p, int dim)
{
    int i, k; const int x0 = d_dots(x), y0 = d_dots(y), end = MIN(p->w, MIN(page.w, only.x1) - x0), from = MAX(MAX(-x0, only.x0 - x0), 0);
    if (!p->px || pass(x0, y0, x0 + p->w, y0 + p->h, of_image(9, p, dim)) || from >= end) return;
    for (i = first_row(y0); i < p->h && y0 + i < last_row() && d_go_on(2 * (end - from)); i++) {
        const uint32_t *s = p->px + i * p->w; uint32_t *o = page.px + (y0 + i) * page.pitch + x0;
        for (k = from; k < end; k++) {
            uint32_t v = s[k], a = v >> 24, under = o[k];
            if (!a) continue;
            if (dim < 256) v = (((v & 0xFF00FF) * (uint32_t)dim >> 8) & 0xFF00FF) | (((v & 0x00FF00) * (uint32_t)dim >> 8) & 0x00FF00);
            else v &= 0xFFFFFF;
            if (a < 255) { a = 256 - a - (a >> 7); v += (((under & 0xFF00FF) * a >> 8) & 0xFF00FF) + (((under & 0x00FF00) * a >> 8) & 0x00FF00); }
            o[k] = v | 0xFF000000u;
        }
    }
}

void d_veil(int x, int y, int w, int h, uint32_t rgb, int much)
{
    const int x1 = MIN(MIN(d_dots(x) + d_dots(w), page.w), only.x1), y1 = MIN(MIN(d_dots(y) + d_dots(h), page.h), only.y1); int i;
    if (pass_box(x, y, w, h, of(10, (int)rgb, much, 0, 0))) return;
    x = MAX(MAX(d_dots(x), 0), only.x0);
    for (y = MAX(MAX(d_dots(y), 0), only.y0); y < y1 && d_go_on(2 * (x1 - x)); y++) { uint32_t *o = page.px + y * page.pitch; for (i = x; i < x1; i++) o[i] = mix(o[i], rgb, (uint32_t)much); }
}

/* ---------------------------------------------------------------- film */

static const uint32_t base[5][3] = { { 0x6B3519, 0x4A2210, 0x341608 }, { 0x34343A, 0x232327, 0x161618 }, { 0x3C3B3E, 0x29282B, 0x19191B }, { 0x6B3519, 0x4A2210, 0x341608 }, { 0x34343A, 0x232327, 0x161618 } };

/* between two colors, t of n */
static uint32_t between(uint32_t a, uint32_t b, int t, int n) { return mix(a, b, (uint32_t)(limit(t, 0, n) * 256 / MAX(n, 1))); }

void d_film(int x, int y, int w, int h, int kind, int slot, int holes)
{
    const uint32_t *c = base[kind < 0 || kind > 4 ? 0 : kind]; const int x0 = d_dots(x), x1 = MIN(d_dots(x + w), page.w), y0 = d_dots(y), rows = d_dots(h), dark = d_dots(slot), from = MAX(MAX(x0, 0), only.x0), end = MIN(x1, only.x1); int i, k;
    if (pass_box(x, y, w, h, of(11, kind, slot, holes, 0))) return;
    for (i = MAX(only.y0 - y0, 0); i < rows && y0 + i < last_row() && d_go_on(end - from + 4 * dark); i++) {
        const int t = i * 1000 / rows; const uint32_t v = t < 180 ? between(c[1], c[0], t, 180) : t < 550 ? between(c[0], c[1], t - 180, 370) : between(c[1], c[2], t - 550, 450); uint32_t *o = page.px + (y0 + i) * page.pitch;
        if (y0 + i < 0) continue;
        for (k = from; k < end; k++) o[k] = v;
        /* it comes out of the slot in the dark, and bends a little */
        for (k = from; k < end && k < x0 + dark; k++) {
            const int s = (k - x0) * 1000 / dark;
            if (s < 350) o[k] = mix(v, 0, (uint32_t)(220 - (220 - 77) * s / 350));
            else if (s < 620) { o[k] = mix(v, 0, (uint32_t)(77 - 77 * (s - 350) / 270)); o[k] = mix(o[k], 0xFFD6AA, (uint32_t)(26 * (s - 350) / 270)); }
            else o[k] = mix(v, 0xFFD6AA, (uint32_t)(26 - 26 * (s - 620) / 380));
        }
    }
    /* its holes: 4.75 mm apart, 2 wide, 2.8 tall, 2 from the edge */
    if (holes < 0) return;
    {
        const int tall = fine(h), wide = tall * 198 / 3500, high = tall * 279 / 3500, edge_ = tall * 2 / 35, end = MIN(fine(x + w), page.w * 16);
        for (k = 0; ; k++) {
            const int at = fine(x) + fine(holes) + k * (tall * 19) / 140;
            if (at >= end) break;
            path_new(); path_box(at, fine(y) + edge_, MIN(wide, end - at), high, tall / 70); path_box(at, fine(y) + tall - edge_ - high, MIN(wide, end - at), high, tall / 70); path_fill(0);
        }
    }
}

static char *number_in(char *o, int v) { char t[8]; int n = 0; do t[n++] = (char)('0' + v % 10); while (v /= 10); while (n) *o++ = t[--n]; *o = 0; return o; }

void d_film_words(int x, int y, int h, const char *film, int number)
{
    const uint32_t light = 0xEFA23E; const int size = MM(h, 18), low = y + h - MM(h, 4); char t[40], n[12], *e; int i;
    e = number_in(n, number);
    d_text(x + MM(h, 132), low, size, light, n);
    *e++ = 'A'; *e = 0;
    d_text(x + MM(h, 320), low, size, light, n);
    for (i = 0; i < 2; i++) {               /* the little triangles that point to a frame */
        const int a = fine(x) + fine(h) * (i ? 118 : 306) / 350, m = fine(h), b = fine(y + h);
        path_new(); path_to(a, b - m * 15 / 350); path_line(a + m * 17 / 700, b - m * 98 / 3500); path_line(a, b - m * 46 / 3500); path_fill(light);
    }
    for (i = 0; film[i] && i < 39; i++) t[i] = film[i] >= 'a' && film[i] <= 'z' ? (char)(film[i] - 32) : film[i];
    t[i] = 0;
    d_text(x + MM(h, 64), y + MM(h, 16), size, light, t);
    d_text(x + MM(h, 220), y + MM(h, 16), size, light, "SAFETY FILM");
}

/* ---------------------------------------------------------- the darkroom */

/* Rows y0 to y1 of a picture that lies in the middle of a box. */
void d_image_rows(int x, int y, int w, int h, const image *p, int from, int to)
{
    const int x0 = d_dots(x) + MAX((d_dots(w) - p->w) / 2, 0), top = d_dots(y) + MAX((d_dots(h) - p->h) / 2, 0), a = MAX(only.x0 - x0, 0), n = MIN(p->w, MIN(page.w, only.x1) - x0) - a; int i;
    if (!p->px || pass(x0, MAX(top, from), x0 + p->w, MIN(top + p->h, to), of_image(12, p, top)) || n <= 0) return;
    for (i = MAX(from - top, first_row(top)); i < p->h && top + i < MIN(to, last_row()) && d_go_on(n); i++) memcpy(page.px + (top + i) * page.pitch + x0 + a, p->px + i * p->w + a, (size_t)n * 4);
}

/* A small picture where a large one is going to be. It keeps its shape, unless that was only rounded. */
void d_image_wide(int x, int y, int w, int h, const image *p, int from, int to)
{
    uint32_t line[400]; int x0 = d_dots(x), y0 = d_dots(y), wide = d_dots(w), high = d_dots(h), i, k;
    if (!p->px || p->w < 2 || p->h < 2 || p->w >= 400) return;
    i = wide * p->h / p->w;
    if (i > high + high / 16) { k = high * p->w / p->h; x0 += (wide - k) / 2; wide = k; } else if (i < high - high / 16) { y0 += (high - i) / 2; high = i; }
    if (x0 < 0 || y0 < 0 || x0 + wide > page.w || wide < 2 || high < 2 || pass(x0, MAX(y0, from), x0 + wide, MIN(y0 + high, to), of_image(13, p, y0 << 16 | high))) return;
    for (i = MAX(from - y0, first_row(y0)); i < high && y0 + i < MIN(to, last_row()) && d_go_on(3 * wide); i++) {
        const uint32_t down = (uint32_t)i * ((uint32_t)(p->h - 1) * 65536 / (uint32_t)high), part = down >> 8 & 255, step = (uint32_t)(p->w - 1) * 65536 / (uint32_t)wide; const uint32_t *s = p->px + (down >> 16) * (uint32_t)p->w; uint32_t *o = page.px + (y0 + i) * page.pitch + x0, at = 0;
        for (k = 0; k < p->w; k++) line[k] = mix(s[k], s[k + p->w], part);
        for (k = 0; k < wide; k++, at += step) if (k >= only.x0 - x0 && k < only.x1 - x0) o[k] = mix(line[at >> 16], line[(at >> 16) + 1], at >> 8 & 255) | 0xFF000000u;
    }
}

/* In red light, from line on downward, further down darker. line, soft: units from the top of the box;
 * soft: how much of it is in between. much: how dark, 256: all of it. */
void d_red_rows(int x, int y, int w, int h, int line, int soft, int much, int from, int to)
{
    const int x0 = MAX(MAX(d_dots(x), 0), only.x0), x1 = MIN(MIN(d_dots(x) + d_dots(w), page.w), only.x1), top = d_dots(y), high = d_dots(h), at = line < 0 ? -(1 << 20) : d_dots(line), blur = MAX(d_dots(soft), 1); int i, k;
    if (pass(d_dots(x), MAX(top, from), d_dots(x) + d_dots(w), MIN(top + high, to), of(14, line, soft, much, top << 16 | high))) return;
    for (i = MAX(from, MAX(top, first_row(0))); i < MIN(MIN(to, top + high), last_row()) && d_go_on(5 * (x1 - x0)); i++) {
        const int in = i - top - at; uint32_t *o = page.px + i * page.pitch; uint32_t part, light;
        if (in <= -blur) continue;
        part = in >= blur ? 256 : (uint32_t)((in + blur) * 128 / blur);        /* how much of it is red already */
        if (part < 256) part = part * part * (768 - 2 * part) >> 16;
        /* what is taken from the light: a tenth at the top, two thirds at the lower end. Not from the line on: it moves, and only the rows around it are drawn again */
        light = (uint32_t)(256 - (26 + (line < 0 ? 60 : 148 * (i - top) / MAX(high, 1))) * much / 256);
        for (k = x0; k < x1; k++) {
            const uint32_t v = o[k], g = ((v >> 16 & 255) * 77 + (v >> 8 & 255) * 150 + (v & 255) * 29) >> 8, s = g * light >> 8;
            const uint32_t red = 0x1C + (s * (0xAF - 0x14) >> 8), rest = 5 + (s * 0x19 >> 8);
            o[k] = part >= 256 ? 0xFF000000u | red << 16 | rest << 8 | (rest * 3 >> 2) : mix(v, red << 16 | rest << 8 | (rest * 3 >> 2), part);
        }
    }
}
void d_red(int x, int y, int w, int h, int line, int soft, int much) { d_red_rows(x, y, w, h, line, soft, much, 0, page.h); }

/* The whole page in one color that is brightest around one place. */
void d_glow(int cx, int cy, uint32_t a, uint32_t b, uint32_t c)
{
    /* every fourth dot across and down is worked out; it changes that slowly */
    uint32_t way[1024 / 4 + 2]; int y, x, i;
    const int from = first_row(0), x1 = MIN(page.w, only.x1);
    if (pass(0, 0, page.w, page.h, of(15, cx << 16 | cy, (int)a, (int)b, (int)c))) return;
    for (y = from; y < last_row() && d_go_on(2 * page.w); y++) {
        uint32_t *o = page.px + y * page.pitch;
        if (y == from || !(y & 3)) for (i = 0; i <= page.w / 4; i++) {
            const int dx = i * 4 * PAGE_W / page.w - cx, dy = (y & ~3) * PAGE_W / page.w - cy, d = dx * dx + dy * dy;
            int r = 0, bit = 1 << 10; for (; bit; bit >>= 1) if ((r + bit) * (r + bit) <= d) r += bit;
            r = limit(r - 60, 0, 700);
            way[i] = r < 385 ? mix(a, b, (uint32_t)(r * 256 / 385)) : mix(b, c, (uint32_t)((r - 385) * 256 / 315));
        }
        for (x = MAX(only.x0, 0); x < x1; x++) o[x] = way[x >> 2] | 0xFF000000u;
    }
}
