/*
 * steady.c - quiet colors at a high ISO, with the help of the small raw.
 *
 * Every dot of the small raw that a CR3 brings along was put together from some
 * seventeen samples, so it has a quarter of their noise. Its colors, once more
 * averaged over 4 x 4 dots, are what the full raw's have to be nearly everywhere.
 * What is off by no more than noise would be is put right; what is off by more is
 * something small and colorful, and stays.
 *
 * The brightness is left alone. So what a high ISO adds to a print looks like
 * grain, without a color of its own.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

#define W FB_HUE_W
#define H FB_HUE_H
#define BOTH 0x10001u                   /* the same in both halves of a word */
#define HALF 0x0FFF0FFFu

void fb_hue_make(uint16_t *hue, uint32_t gain)
{
    uint16_t *level = hue + W * H * 3, v[3]; uint8_t *to = (uint8_t *)hue; int i;
    fb_brighter(level, gain);
    for (i = 0; i < W * H; i++, hue += 3, to += 4) {
        uint32_t both; int g;
        if (fb_tick && !(i % (W * 32))) fb_tick();      /* others want to work as well. If it is to stop, the next one says so again */
        memcpy(v, hue, sizeof v);
        g = level[v[1]] - FB_HUE_NONE;
        both = (uint32_t)(level[v[0]] - g) << 16 | (uint32_t)(level[v[2]] - g);
        memcpy(to, &both, 4);
    }
}

/* Where along a row of the map the places are that lie step dots apart in a photo w dots
 * wide, in 1/16ths. A dot x of the small raw is the photo's x * w / 1620 + 1/2; and
 * a color belongs half a dot in front of its group of four, between red and blue. */
static int32_t place(int x, int w, int cells) { return FB_CLAMP((x - 1) * 16 * cells / w - 6, 0, (cells - 1) * 16 - 1); }

void fb_hue_cross(uint32_t *cross, int n, int from, int step, int w)
{
    for (; n > 0; n--, from += step) *cross++ = (uint32_t)place(from, w, W);
}

/* The colors at those places along line y of a photo h dots high. */
void fb_hue_line(const uint32_t *hue, uint32_t *out, const uint32_t *cross, int n, int y, int h)
{
    const uint32_t at = (uint32_t)place(y, h, H), down = at & 15, up = 16 - down; const uint32_t *p = hue + (at >> 4) * W; int x;
    for (x = 0; x < n; x++) {
        const uint32_t *a = p + (cross[x] >> 4), v = cross[x] & 15;
        const uint32_t l = (a[0] * up + a[W] * down + 8 * BOTH) >> 4 & HALF, r = (a[1] * up + a[W + 1] * down + 8 * BOTH) >> 4 & HALF;
        out[x] = (l * (16 - v) + r * v + 8 * BOTH) >> 4 & HALF;
    }
}

/* Runs between green and render. a, b: the small raw's colors at the left end, the middle
 * and the right end of the lines above and below. hold: how far noise can carry a
 * color away; a power of two from 16 to 1024. */
void fb_tile_steady_c(fb_tile *t, int half, const uint32_t *a, const uint32_t *b, uint32_t hold)
{
    const int top = (int)(2 * hold) - 1; const uint32_t over = ~((uint32_t)top * BOTH), back = hold * BOTH, mid = back - FB_HUE_NONE * BOTH; uint32_t y, s, x;
    for (y = 0; y < 4; y++) {
        uint32_t *c = t->chroma + (y + 1) * 10 + 1;
        for (s = 0; s < 2; s++) {
            const uint32_t l = a[s] * (4 - y) + b[s] * y, step = a[s + 1] * (4 - y) + b[s + 1] * y - l; uint32_t at = l * 4;
            for (x = 0; x < 4; x++, c++, at += step) {
                uint32_t d = (at >> 4 & HALF) - *c + mid;       /* both colors at once, as in fb_tile_calm_c */
                if (d & over) {
                    const int e = (int16_t)d, f = (int32_t)d >> 16;
                    d = (uint32_t)FB_CLAMP(f, 0, top) << 16 | (uint32_t)FB_CLAMP(e, 0, top);
                }
                *c += d - back;
            }
        }
        t->left[half][12 + 2 * y] = c[-1];      /* the next tiles want them like this */
    }
    memcpy(t->cline, t->chroma + 4 * 10 + 1, 8 * 4);
}
