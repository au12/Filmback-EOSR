/*
 * less.c - smaller prints from the full raw: each dot from 2 x 2 or 3 x 3 samples.
 *
 * On a full print two of a dot's three colors are guessed from its neighbors. Here none is.
 * All of the raw goes into it, before the film sees anything of it, as if the sensor had fewer and
 * larger dots.
 *
 * Taking the nearest red and green for each dot is not enough. It was tried, and the fine stripes of a
 * metal wall turned pink and green: red and green see such stripes at different places. So red
 * and the green it is compared with are taken from the same area, a little larger than the dot, with
 * the same weights and the same middle. Then stripes add up to the same in both, and the noise
 * in the colors is less, too. With the colors known, a red or a blue sample says as much about the
 * brightness as a green one, so a dot's brightness comes from all of its samples.
 *
 * fb_tile_less() leaves what fb_tile_green() leaves for a full print, green for every dot and the
 * colors for every group of four, and the rest of the way is the same. fb_tile_render() looks for red
 * in the middle of a group's first dot and for blue in that of its last, so that is where they are.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

#define S (FB_STRIDE / 2)               /* a row, in words */
#define LO(v) ((v) & 0xFFFF)
#define HI(v) ((v) >> 16)
#define ALL(v) (int)(LO(v) + HI(v))
#define NINTH(v) (((int)(v) * 7282 + 32768) >> 16)
#define WIDE 28                         /* pairs of samples across, at most */

/* Rows added up, two samples to a word. No sum gets larger than 8 x 2047. o: the group's first row
 * on the left. An even row has red and green in each word, an odd one green and blue. */
typedef struct { uint32_t rg[WIDE], gx[WIDE], gb[WIDE], xg[WIDE]; } sums;

static inline void add2(sums *s, const uint32_t *o)
{
    int x;
    for (x = 0; x < 16 + 3; x++, o++) {
        const uint32_t a = o[-2 * S], b = o[-S], c = o[0], d = o[S], e = o[2 * S], f = o[3 * S], g = o[4 * S], h = o[5 * S];
        s->rg[x] = a + 4 * c + 3 * e; s->gx[x] = 3 * b + 4 * d + f;             /* for red   */
        s->gb[x] = 3 * d + 4 * f + h; s->xg[x] = c + 4 * e + 3 * g;             /* for blue  */
    }
}
static inline void add3(sums *s, const uint32_t *o)
{
    int x;
    for (x = 0; x < 24 + 3; x++, o++) {
        const uint32_t a = o[-2 * S], b = o[-S], c = o[0], d = o[S], e = o[2 * S], f = o[3 * S], g = o[4 * S], h = o[5 * S], i = o[6 * S], j = o[7 * S];
        s->rg[x] = a + 3 * (c + e) + g; s->gx[x] = b + 2 * d + f;
        s->gb[x] = d + 3 * (f + h) + j; s->xg[x] = e + 2 * g + i;
    }
}

/* Two dots. In the deepest black they could come out a little below zero, and fb_tile_render() doesn't expect that. */
static inline uint32_t pair(int a, int b) { return (uint32_t)FB_MAX(a, 0) | (uint32_t)FB_MAX(b, 0) << 16; }

/* raw: the block; for the lower half, by x 8 rows farther down. */
FB_RENDER void fb_tile_less(fb_tile *t, const uint16_t *raw, int half, int by)
{
    uint32_t *left = t->left[half]; sums s; int x, y, i;
    const uint32_t *o = (const uint32_t *)(const void *)raw + 2 * S + 1;        /* the first group's first sample */

    for (y = 0; y < 10; y++) t->green[y * 9] = left[y];
    for (y = 0; y < 6; y++) { t->chroma[y * 10] = left[10 + 2 * y]; t->chroma[y * 10 + 1] = left[11 + 2 * y]; }
    for (x = 1; x <= 8; x++) {
        t->green[x] = t->gline[x - 1];   t->green[9 + x] = t->gline[7 + x];
        t->chroma[x] = t->cline[x - 1];  t->chroma[10 + x] = t->cline[7 + x];
    }
    for (y = 1; y <= 4; y++, o += 2 * by * S) {
        uint32_t *g = t->green + 2 * y * 9 + 1, *c = t->chroma + y * 10 + 1; const uint32_t *p = o, *r = s.rg, *a = s.gx, *b = s.gb, *d = s.xg; int dr, db; uint32_t a0, a1, a2;
        if (by == 2) add2(&s, o - 1); else add3(&s, o - 1);
        for (x = 0; x < 8; x++, g++, c++, p += by, r += by, a += by, b += by, d += by) {
            if (by == 2) {
                dr = (int)(LO(r[0]) + 4 * LO(r[1]) + 3 * LO(r[2])) * 2 - (int)(3 * HI(r[0]) + 4 * HI(r[1]) + HI(r[2])) - (int)(LO(a[0]) + 4 * LO(a[1]) + 3 * LO(a[2]));
                db = (int)(3 * HI(b[1]) + 4 * HI(b[2]) + HI(b[3])) * 2 - (int)(LO(b[1]) + 4 * LO(b[2]) + 3 * LO(b[3])) - (int)(3 * HI(d[1]) + 4 * HI(d[2]) + HI(d[3]));
                dr = (dr + 64) >> 7; db = (db + 64) >> 7;
                /* a dot: its red, its blue and its two greens */
                i = 2 - dr - db;
                g[0] = pair((ALL(p[0] + p[S]) + i) >> 2, (ALL(p[1] + p[S + 1]) + i) >> 2);
                g[9] = pair((ALL(p[2 * S] + p[3 * S]) + i) >> 2, (ALL(p[2 * S + 1] + p[3 * S + 1]) + i) >> 2);
            } else {
                dr = (int)(LO(r[0]) + 3 * (LO(r[1]) + LO(r[2])) + LO(r[3])) - (int)(HI(r[0]) + 2 * HI(r[1]) + HI(r[2])) - (int)(LO(a[0]) + 3 * (LO(a[1]) + LO(a[2])) + LO(a[3]));
                db = (int)(HI(b[1]) + 3 * (HI(b[2]) + HI(b[3])) + HI(b[4])) - (int)(LO(b[2]) + 2 * LO(b[3]) + LO(b[4])) - (int)(HI(d[1]) + 3 * (HI(d[2]) + HI(d[3])) + HI(d[4]));
                dr = (dr + 32) >> 6; db = (db + 32) >> 6;
                /* the first dot has four reds and a blue, the last one a red and four blues, the others two of each */
                a0 = p[0] + p[S] + p[2 * S]; a1 = p[1] + p[S + 1] + p[2 * S + 1]; a2 = p[2] + p[S + 2] + p[2 * S + 2];
                g[0] = pair(NINTH(ALL(a0) + LO(a1) - 4 * dr - db), NINTH(HI(a1) + ALL(a2) - 2 * (dr + db)));
                a0 = p[3 * S] + p[4 * S] + p[5 * S]; a1 = p[3 * S + 1] + p[4 * S + 1] + p[5 * S + 1]; a2 = p[3 * S + 2] + p[4 * S + 2] + p[5 * S + 2];
                g[9] = pair(NINTH(ALL(a0) + LO(a1) - 2 * (dr + db)), NINTH(HI(a1) + ALL(a2) - dr - 4 * db));
            }
            c[0] = (c[0] & 0xFFFF) | (uint32_t)dr << 16;
            c[11] = (c[11] & 0xFFFF0000u) | ((uint32_t)db & 0xFFFF);
        }
    }
    for (i = 0; i < 8; i++) {
        t->gline[i] = t->green[8 * 9 + 1 + i];   t->gline[8 + i] = t->green[9 * 9 + 1 + i];
        t->cline[i] = t->chroma[4 * 10 + 1 + i]; t->cline[8 + i] = t->chroma[5 * 10 + 1 + i];
    }
    for (y = 0; y < 10; y++) left[y] = t->green[y * 9 + 8];
    for (y = 0; y < 6; y++) { left[10 + 2 * y] = t->chroma[y * 10 + 8]; left[11 + 2 * y] = t->chroma[y * 10 + 9]; }
}
