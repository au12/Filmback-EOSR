/*
 * clean.c - takes out what the sensor adds to a picture by itself, before
 * it is developed: hot pixels, and the specks of color of a high ISO.
 *
 * The film's grain goes on top of a clean picture. Noise in the brightness
 * is left alone: under the grain nobody can tell the two apart, and taking
 * it out takes detail with it.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

#define S FB_STRIDE

static int iabs(int x) { return x < 0 ? -x : x; }

/* ----------------------------------------------------------- hot pixels */

/* First a quick look: which of these pairs of rows, 16 samples wide, have one
 * that is clearly brighter than the next ones of its color on both sides,
 * taken together? Bit 0 is the first pair. over: 32768 less twice what counts
 * as clearly, for the two colors of a pair's upper row and of its lower one. */
uint32_t fb_spot_look_c(const uint16_t *at, int pairs, const uint32_t over[2])
{
    const uint32_t *w = (const uint32_t *)(const void *)at; uint32_t found = 0, hit; int x, y;
    for (y = 0; y < pairs; y++, w += S) {
        for (hit = 0, x = 0; x < 8; x++) {
            const uint32_t *v = w + S / 2;
            hit |= (w[x] - w[x - 1]) - (w[x + 1] - w[x]) + over[0];
            hit |= (v[x] - v[x - 1]) - (v[x + 1] - v[x]) + over[1];
        }
        if (hit & 0x80008000u) found |= 1u << y;
    }
    return found;
}

/* Then a close one. A hot pixel stands out from everything of its color
 * around it, and the pixels next to it know nothing about it. A star or a
 * lamp far away falls on them as well, since no lens is that sharp. */
static FB_RENDER void look_close(uint16_t *p, int y, const uint16_t over[3])
{
    int x;
    for (x = 0; x < 16; x++, p++) {
        int green = (x ^ y) & 1, v = *p, top = v - over[green ? 1 : (y & 1) * 2], most, near, a, b;
        if (p[-2] > top || p[2] > top || p[-2 * S] > top || p[2 * S] > top) continue;
        if (p[-2 * S - 2] > top || p[-2 * S + 2] > top || p[2 * S - 2] > top || p[2 * S + 2] > top) continue;
        if (green && (p[-S - 1] > top || p[-S + 1] > top || p[S - 1] > top || p[S + 1] > top)) continue;
        most = FB_MAX(FB_MAX(p[-2], p[2]), FB_MAX(p[-2 * S], p[2 * S]));
        near = 2 * (p[-S] + p[S] + p[-1] + p[1]) - p[-S - 2] - p[-S + 2] - p[S - 2] - p[S + 2]
             - p[-2 * S - 1] - p[-2 * S + 1] - p[2 * S - 1] - p[2 * S + 1];
        if (near * 3 > (v - most) * 4) continue;
        a = iabs(p[-2] - p[2]); b = iabs(p[-2 * S] - p[2 * S]);
        *p = (uint16_t)(a < b ? (p[-2] + p[2] + 1) >> 1 : (p[-2 * S] + p[2 * S] + 1) >> 1);
    }
}

/* Eight pairs of rows, 16 samples wide. at: the first sample, red. */
FB_RENDER void fb_spots(uint16_t *at, const fb_clean *c)
{
    uint32_t found; const uint16_t *g = at + 3 * S + 4; int y, bright = c->bright;
    /* so bright here that a hot pixel can't stand out? */
    if (g[0] > bright && g[6] > bright && g[4 * S] > bright && g[4 * S + 6] > bright && g[8 * S] > bright && g[8 * S + 6] > bright) return;
    found = fb_spot_look(at, 8, c->over2);
    for (y = 0; found; y += 2, found >>= 1) if (found & 1) { look_close(at + y * S, 0, c->over); look_close(at + (y + 1) * S, 1, c->over); }
}

/* ------------------------------------------------------ specks of color */

/* Moves each group's color a part of the way to the ones on its left and
 * above it, which have been through this themselves. The pull never gets
 * stronger than what noise would call for: so specks melt away, and the edge
 * of something red stays where it is.
 *
 * Runs between green and render, on the colors that green has just made.
 * pull: the strongest, on the working scale; a power of two from 16 to 1024. */
void fb_tile_calm_c(fb_tile *t, int half, uint32_t pull)
{
    const int top = (int)(2 * pull) - 1; int x, y;
    const uint32_t mid = (pull + 1) * 0x10001u, over = ~((uint32_t)top * 0x10001u), back = pull * 3 / 8 * 0x10001u;
    for (y = 1; y <= 4; y++) {
        uint32_t *c = t->chroma + y * 10, l = c[0];
        for (x = 1; x <= 8; x++) {
            uint32_t v = c[x], d = l + c[x - 10] - 2 * v + mid;     /* both colors at once; none is mid */
            if (d & over) {
                int a = (int16_t)d, b = (int32_t)d >> 16;
                d = (uint32_t)FB_CLAMP(b, 0, top) << 16 | (uint32_t)FB_CLAMP(a, 0, top);
            }
            c[x] = l = v + (d * 3 >> 3 & 0x1FFF1FFFu) - back;
        }
        t->left[half][10 + 2 * y] = l;  /* the next tiles want them like this */
    }
    memcpy(t->cline, t->chroma + 4 * 10 + 1, 8 * 4);
}

/* As much as the brightness here needs, if anything. */
FB_RENDER void fb_calm(fb_tile *t, int half, const fb_clean *c, const uint32_t *a, const uint32_t *b)
{
    const uint32_t *g = t->green; int at = ((int16_t)g[2 * 9 + 2] + (int16_t)g[2 * 9 + 6] + (int16_t)g[6 * 9 + 2] + (int16_t)g[6 * 9 + 6]) >> 8;
    uint32_t pull = c->pull[FB_CLAMP(at, 0, 31)];
    if (pull) fb_tile_calm(t, half, pull);
    if (a && c->hold[FB_CLAMP(at, 0, 31)]) fb_tile_steady(t, half, a, b, c->hold[FB_CLAMP(at, 0, 31)]);
}

/* ------------------------------------------------------------- how much */

/* What to expect of the sensor in this picture. dark: how much its covered
 * rows vary, in 1/16ths of a step of the raw. range: its steps from black to
 * white. gain: brightness; gr, gb: color balance; all in 1/4096ths. tone: the
 * film's, or NULL if there is none yet. less: how many times less noise there is than in the
 * full raw, x2. Four times in the small one; measured on an EOS R's and an M50's. For half-size prints it
 * is told of more than there is: what gets lost of the colors is smaller than its dots, and at ISO 12800 fewer specks stay. */
void fb_clean_for(fb_clean *c, const fb_raw *r, const int16_t *tone, int range, uint32_t dark, uint32_t gain, uint32_t gr, uint32_t gb, int less)
{
    /* hot pixels are taken out of a smaller print's samples before they are put together */
    const int small = less == 8; const uint32_t still = dark * 2 / (uint32_t)less; uint32_t g[3], least = FB_MAX((small ? still : dark) * 7, 64u * 16), lin; int i;
    const float bright = (float)gain / 4096.0f, red = (float)gr / 4096.0f, base = (float)(still * still) / 256.0f, a = 295.8f * bright / (float)range;
    const float more = (float)r->iso * (1.0f / (112.5f * (float)(less * less)));
    g[0] = gr; g[1] = 4096; g[2] = gb;
    for (i = 0; i < 3; i++) {
        /* light of that many steps, made brighter as this color is, on the scale */
        lin = (uint32_t)((uint64_t)(least * 4096u / (uint32_t)range) * ((uint64_t)g[i] * gain >> 12) >> 12);
        c->over[i] = (uint16_t)(fb_e_of(lin) - FB_E_ZERO);
    }
    c->over2[0] = (32768u - 2u * c->over[1]) << 16 | (32768u - 2u * c->over[0]);
    c->over2[1] = (32768u - 2u * c->over[2]) << 16 | (32768u - 2u * c->over[1]);

    /* In a short exposure even the worst pixel adds only so much. Where the
     * picture is brighter than this, it doesn't show. */
    c->bright = FB_E_MAX + 1;
    if (r->exp_n && r->exp_d && r->exp_n <= r->exp_d / 8 && r->iso) {
        lin = 2500u * FB_MAX(r->iso, 400) / 400;
        if (lin < (uint32_t)range) c->bright = (uint16_t)fb_e_of((uint32_t)((uint64_t)(lin * 65536u / (uint32_t)range) * gain >> 12));
    }

    /* The noise in the colors, at each brightness: the sensor's own, and that
     * of the light itself, which grows with the light. An R counts about 4.5
     * electrons for a step at ISO 100. Red gets the most of it, since it is
     * the most amplified. */
    for (i = 0; i < 32; i++) {
        float x = i < 1 ? 0 : (fb_exp2f((float)(i * 64 + 32 - FB_E_ZERO) * (1.0f / FB_E_STOP)) - 1.0f) * (1.0f / FB_E_KNEE);
        float steps = x * (float)range / bright * more, slope = a / (x + 1.0f / FB_E_KNEE);
        float n = slope * fb_sqrtf(red * (red * base + steps) + 0.4f * (base + steps)); int p = 16;
        /* on the print, in 255ths: less than four of them nobody sees */
        const float seen = tone ? n * (float)(tone[FB_TONE_LO + i * 64 + 64] - tone[FB_TONE_LO + i * 64]) * (1.0f / 512.0f) : n * 0.2f;
        while ((float)p < n * 1.25f && p < 1024) p *= 2;
        c->pull[i] = (uint16_t)(seen < 4.0f ? 0 : p);
        for (p = 16; (float)p < n * 1.4f && p < 1024; p *= 2) { }
        c->hold[i] = (uint16_t)(small || seen < FB_STEADY ? 0 : p);
    }
}
