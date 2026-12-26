/*
 * show.c - photos on the screen, on any film, in an instant.
 *
 * What takes long about a photo is unpacking it. So that is done once, and
 * what comes out is kept as a negative: small, and before any film. Laying a
 * film over it is a matter of looking up its colors: a few hundredths of a
 * second. It uses the same tables as the print, so it shows the same colors,
 * the same exposure and the same glow round the lights.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

int fb_negative(const fb_work *w, const fb_io *io, fb_raw *r, fb_neg *neg, int n, fb_seen *s)
{
    static fb_light l; fb_neg some[4]; int rc, i, all = -1;
    memset(s, 0, sizeof *s); memset(&l, 0, sizeof l);
    rc = fb_raw_open(w, io, r);
    if (rc) return rc;
    if (!r->small.w) return FB_E_LAYOUT;
    for (i = 0; i < n; i++) {
        if (!neg[i].h) {
            const int by = neg[i].w;
            if (r->small.out_w > 1620 || r->small.out_h > 1080) return FB_E_LAYOUT;        /* there is no room for more */
            neg[i].w = (uint16_t)(r->small.out_w / by); neg[i].h = (uint16_t)(r->small.out_h / by);
        }
        if (neg[i].light) l.map = neg[i].light;
        if (neg[i].w == r->small.out_w || neg[i].all_w) all = i; else if (l.n < 4) some[l.n++] = neg[i];
    }
    l.neg = some;
    fb_levels(r, &l.black, &l.white);
    fb_balance(r, 0, &l.gr, &l.gb);
    rc = fb_light_read(&l, io, r, w->mem, w->len);
    if (!rc && all >= 0) rc = fb_dots(w, io, r, &neg[all]);
    if (rc) return rc;
    s->meter = (int16_t)fb_meter(l.hist, r->base); s->base = r->base;
    s->orientation = (uint8_t)r->orientation; s->ok = 1;
    for (i = 0; i < 6; i++) if (r->wb_set[i][1]) {
        uint32_t gr, gb;
        fb_balance(r, i + 1, &gr, &gb);
        s->gain[i][0] = (uint16_t)FB_MIN(gr * 4096 / l.gr, 65535u); s->gain[i][1] = (uint16_t)FB_MIN(gb * 4096 / l.gb, 65535u);
    }
    return FB_OK;
}

/* --------------------------------------------------------------- one color */

/* As fb_tile_render_c works it out for four dots at once. */
static inline uint32_t color(const fb_tables *t, int clip, int g, int r, int b)
{
    int dr = r - g, db = b - g, m = 0, i, f[3], step[3], y, cb, cr, o[3]; uint32_t eg, er, eb, cc = 0; int32_t cs = 0; const uint8_t *at;
    if (g >= clip && FB_MIN(dr, db) > 0) m = FB_MIN((FB_MIN(dr, db) * FB_MIN(g - clip, 32)) >> 5, 320);
    eg = t->axis_g[FB_MIN((g + m) >> 2, 1023)];
    er = t->axis_d[(dr - m) >> 2 & 1023]; eb = t->axis_d[(db - m) >> 2 & 1023];
    at = (const uint8_t *)t->node + ((eg + er + (eb & 0xFFFF) * FB_NODES) & 0xFFFF);
    f[0] = (int)(eg >> 16); f[1] = (int)(er >> 16); f[2] = (int)(eb >> 16);
    step[0] = (int)sizeof(fb_node) * FB_NODES * FB_NODES; step[1] = (int)sizeof(fb_node); step[2] = (int)sizeof(fb_node) * FB_NODES;
#define ORDER(a, b) if (f[b] > f[a]) { i = f[a]; f[a] = f[b]; f[b] = i; i = step[a]; step[a] = step[b]; step[b] = i; }
    ORDER(0, 1) ORDER(0, 2) ORDER(1, 2)
#undef ORDER
#define NODE(weight) { const fb_node *k = (const fb_node *)(const void *)at; cc += k->cc * (uint32_t)(weight); cs += k->s * (weight); }
    NODE(32 - f[0]) at += step[0];
    NODE(f[0] - f[1]) at += step[1];
    NODE(f[1] - f[2]) at += step[2];
    NODE(f[2])
#undef NODE
    y = g + (cs >> 5) + m;
    y = (t->tone[FB_CLAMP(y, 0, FB_TONE_N - 1)] + 1024) * 256 + 1024;       /* x 2048 */
    cb = (int32_t)(cc << 16) >> 21; cr = (int32_t)cc >> 21;                 /* x 8 */
    o[0] = (y + 359 * cr) >> 11; o[1] = (y - 88 * cb - 183 * cr) >> 11; o[2] = (y + 454 * cb) >> 11;
    for (i = 0; i < 3; i++) o[i] = FB_CLAMP(o[i], 0, 255);
    return 0xFF000000u | (uint32_t)o[0] << 16 | (uint32_t)o[1] << 8 | (uint32_t)o[2];
}

/* ------------------------------------------------------------- the picture */

/* Along one side of the picture: which dot of the negative, how far towards the
 * next one, and which way that is. step: from one to the next on this axis, below zero if
 * it runs backwards. off, have: which of all the dots there are. */
typedef struct { int32_t at; uint32_t part; } place;

static void places(place *p, int n, int32_t from, int32_t len, int dots, int off, int have, int step, int back, int bits)
{
    int i; const int64_t whole = (int64_t)dots << bits;
    for (i = 0; i < n; i++) {
        /* the middle of dot i, in dots of the negative */
        int32_t x = (int32_t)((((int64_t)from * (2 * n) + (int64_t)len * (2 * i + 1)) * whole / (2 * n)) >> 16) - (1 << (bits - 1));
        x = FB_CLAMP(x, 0, ((dots - 1) << bits) - 1);
        p[i].part = (uint32_t)x & ((1u << bits) - 1);
        x = (back ? dots - 1 - (x >> bits) : x >> bits) - off;
        p[i].at = FB_CLAMP(x, back, have - 2 + back) * step;
    }
}

/* Two halves of a dot that can be added up side by side. */
#define HALVES(d) (((d) & 0x3FF) | ((d) & 0xFFC00) << 6)

typedef struct {
    uint8_t  map[FB_LIGHT_W * FB_LIGHT_H], room[FB_GLOW_ROOM];
    uint16_t level[3][FB_E_MAX + 1];
    place    x[1024], y[1024], mx[1024], my[1024];
} shown;
_Static_assert(sizeof(shown) <= FB_SHOW_ROOM, "FB_SHOW_ROOM is too small");

FB_RENDER int fb_show(const fb_tables *t, const fb_neg *n, const fb_seen *s, const fb_opts *o, const fb_part *part, const fb_pic *p, void *room)
{
    shown *k = room; const int turned = s->orientation == 6 || s->orientation == 8, back_x = s->orientation == 3 || s->orientation == 6, back_y = s->orientation == 3 || s->orientation == 8;
    const int dx = turned ? n->w : 1, dy = turned ? 1 : n->w;           /* what a step across and down is in the negative */
    const int sx = back_x ? -dx : dx, sy = back_y ? -dy : dy, mdx = turned ? FB_LIGHT_W : 1, mdy = turned ? 1 : FB_LIGHT_W, msx = back_x ? -mdx : mdx, msy = back_y ? -mdy : mdy;
    const int all_w = n->all_w ? n->all_w : n->w, all_h = n->all_w ? n->all_h : n->h;
    const int wb = o->wb && t->wb && t->wb <= 6 && s->gain[t->wb - 1][0]; int x, y, clip, glow, tint[3]; uint32_t gain;
    if (p->w > 1024 || p->h > 1024 || p->w < 1 || p->h < 1) return FB_E_MEMORY;

    gain = fb_all_light(o->ev + (o->auto_ev ? s->meter : 0), s->base);
    fb_brighter(k->level[0], wb ? gain * (s->gain[t->wb - 1][0] >> 2) >> 10 : gain);
    fb_brighter(k->level[1], gain);
    fb_brighter(k->level[2], wb ? gain * (s->gain[t->wb - 1][1] >> 2) >> 10 : gain);
    clip = fb_e_of(gain << 4) - 32;

    places(k->x, p->w, part->x, part->w, turned ? all_h : all_w, turned ? n->top : n->left, turned ? n->h : n->w, dx, back_x, 8);
    places(k->y, p->h, part->y, part->h, turned ? all_w : all_h, turned ? n->left : n->top, turned ? n->w : n->h, dy, back_y, 8);
    glow = n->light && t->has_glow && !o->no_glow;
    if (glow) {
        memcpy(k->map, n->light, sizeof k->map);
        glow = fb_glow_make(t, k->map, gain, (void *)(((uintptr_t)k->room + 7) & ~(uintptr_t)7));
        places(k->mx, p->w, part->x, part->w, turned ? FB_LIGHT_H : FB_LIGHT_W, 0, turned ? FB_LIGHT_H : FB_LIGHT_W, mdx, back_x, 8);
        places(k->my, p->h, part->y, part->h, turned ? FB_LIGHT_W : FB_LIGHT_H, 0, turned ? FB_LIGHT_W : FB_LIGHT_H, mdy, back_y, 8);
        for (x = 0; x < 3; x++) tint[x] = t->hal_tint[x] + FB_E_ZERO + FB_LIT_LOW - FB_GLOW_NONE;
    }

    for (y = 0; y < p->h; y++) {
        const fb_dot *row = n->dots + k->y[y].at; const uint32_t down = k->y[y].part >> 5; uint32_t *out = p->at + y * p->pitch;
        if (fb_tick && !(y & 15) && fb_tick()) return FB_STOPPED;
        for (x = 0; x < p->w; x++) {
            const fb_dot *q = row + k->x[x].at, a = q[0], b = q[sx], c = q[sy], d = q[sx + sy]; const uint32_t over = k->x[x].part >> 5;
            const uint32_t wa = (8 - over) * (8 - down), wb2 = over * (8 - down), wc = (8 - over) * down, wd = over * down;
            const uint32_t u = HALVES(a) * wa + HALVES(b) * wb2 + HALVES(c) * wc + HALVES(d) * wd;
            int g = (int)(((a >> 20) * wa + (b >> 20) * wb2 + (c >> 20) * wc + (d >> 20) * wd) >> 6);
            int r = g + (((int)(u >> 16) - 32768) >> 4), l = g + (((int)(u & 0xFFFF) - 32768) >> 4);
            r = k->level[0][FB_CLAMP(r, 0, FB_E_MAX)]; l = k->level[2][FB_CLAMP(l, 0, FB_E_MAX)]; g = k->level[1][FB_MIN(g, FB_E_MAX)];
            if (glow) {
                const uint8_t *m = k->map + k->my[y].at + k->mx[x].at; const uint32_t e = k->mx[x].part, f = k->my[y].part;
                const uint32_t v = (m[0] * (256 - e) + m[msx] * e) * (256 - f) + (m[msy] * (256 - e) + m[msx + msy] * e) * f;
                if (v) {
                    const int at = (int)(v * FB_GLOW_STEP >> 16); int h;
                    h = at + tint[0] - r; if (h > 0) r = FB_MIN(r + t->lit[h >> 3], FB_E_MAX);
                    h = at + tint[1] - g; if (h > 0) g = FB_MIN(g + t->lit[h >> 3], FB_E_MAX);
                    h = at + tint[2] - l; if (h > 0) l = FB_MIN(l + t->lit[h >> 3], FB_E_MAX);
                }
            }
            out[x] = color(t, clip, g, r, l);
        }
    }
    return FB_OK;
}
