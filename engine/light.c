/*
 * light.c - what the small raw says about a photo.
 *
 * Every CR3 holds the photo twice: all of it, and once more with 1620 x 1080
 * dots, each one put together from about seventeen samples. That one is unpacked in no
 * time. Three things are taken from it: how bright the photo is, where the lights
 * are that glow, and small copies of the photo for the screen.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

/* ------------------------------------------------------- black and white */

/* What the camera says about itself; and if it doesn't, what fits every one so far. */
void fb_levels(const fb_raw *r, uint16_t *black, uint16_t *white)
{
    *black = r->black ? r->black : 2048;
    *white = r->white > *black + 4000 ? r->white : 15000;
}

int fb_print_w(int size) { return size == FB_PHONE ? FB_PHONE_W : size == FB_HALF ? FB_HALF_W : size == FB_THIRD ? FB_THIRD_W : FB_FULL_W; }

static uint32_t ratio12(uint32_t a, uint32_t b) { return b ? (a * 4096u + b / 2) / b : 4096; }

void fb_balance(const fb_raw *r, int film, uint32_t *gr, uint32_t *gb)
{
    const uint16_t *w = film && film <= 6 && r->wb_set[film - 1][1] ? r->wb_set[film - 1] : r->wb;
    if (!w[0] || !w[1] || !w[3]) { *gr = 7900; *gb = 5900; return; }      /* daylight, roughly */
    *gr = ratio12(w[0], (uint32_t)(w[1] + w[2] + 1) / 2); *gb = ratio12(w[3], (uint32_t)(w[1] + w[2] + 1) / 2);
    *gr = FB_CLAMP(*gr, 1024u, 32768u); *gb = FB_CLAMP(*gb, 1024u, 32768u);
}

uint32_t fb_limit(uint32_t gr, uint32_t gb) { return FB_CLAMP(FB_MIN(gr, gb), 4096u, 8192u); }

uint32_t fb_all_light(int ev, int base)
{
    return (uint32_t)(fb_exp2f((float)(FB_CLAMP(ev, -300, 300) + base) * 0.01f) * 4096.0f + 0.5f);
}

/* From one level of the working scale to where it goes when there is gain
 * times as much light, in 1/4096ths. */
void fb_brighter(uint16_t *t, uint32_t gain)
{
    static uint32_t part[FB_E_STOP]; int i;             /* 2^(i / 205), x 65536 */
    if (!part[0]) for (i = FB_E_STOP - 1; i >= 0; i--) part[i] = (uint32_t)(fb_exp2f((float)i * (1.0f / FB_E_STOP)) * 65536.0f + 0.5f);
    for (i = 0; i <= FB_E_MAX; i++) {
        const int d = i - FB_E_ZERO;
        t[i] = d <= 0 || gain == 4096 ? (uint16_t)i : (uint16_t)fb_e_of((uint32_t)(((uint64_t)(((part[d % FB_E_STOP] << (d / FB_E_STOP)) - 65536) >> 7) * gain) >> 12));
    }
}

/* How much lighter or darker to print, in 1/100 stop: moves the picture's
 * middle part of the way to middle gray, and never blows out highlights. */
int fb_meter(const uint32_t hist[64], int base)
{
    uint32_t n = 0, s = 0; int i, mid, high, want, room;
    for (i = 0; i < 64; i++) n += hist[i];
    for (i = 0; i < 63 && s + hist[i] < n / 2; i++) s += hist[i];
    base = base * FB_E_STOP / 100;
    mid = i * 32 + 16 + base;
    for (; i < 63 && s + hist[i] < n - n / 50; i++) s += hist[i];
    high = i * 32 + 16 + base;
    want = (864 - mid) * 100 / FB_E_STOP * 55 / 100;     /* 864: middle gray */
    room = (1420 - high) * 100 / FB_E_STOP;
    if (want > 0 && want > room) want = room > 0 ? room : 0;
    return FB_CLAMP(want, -70, 120);
}

/* ------------------------------------------------------------ reading it */

/* The four colors of a line, starting where the photo does. In order: red, both
 * greens, blue. */
typedef struct { const uint16_t *r, *g, *h, *b; } line4;

static line4 look_at(const fb_crx *c, int y)
{
    const fb_pack *p = c->pack; const int odd = p->left & 1, first = p->cfa ^ odd; line4 l; const uint16_t *q[4]; int i;
    /* q: the group of four as it lies in the photo. A step to the right trades places in both rows. */
    for (i = 0; i < 4; i++) q[i] = fb_crx_line(c, 0, i ^ odd, y) + ((p->left + (i & 1)) >> 1);
    /* first: which of the four is red */
    l.r = q[first]; l.g = q[first ^ 1]; l.h = q[first ^ 2]; l.b = q[first ^ 3];
    return l;
}

/* Adds up a line for one of the copies, k groups of four to a dot. */
static FB_RENDER void add_up(uint32_t *sum, const line4 *l, int w, int k)
{
    const uint16_t *r = l->r, *g = l->g, *h = l->h, *b = l->b; int x, i;
    for (x = 0; x < w; x++, sum += 3) for (i = 0; i < k; i++) { sum[0] += *r++; sum[1] += (uint32_t)*g++ + *h++; sum[2] += *b++; }
}

static fb_dot dot(int r, int g, int b)
{
    const int dr = ((r - g + 2) >> 2) + 512, db = ((b - g + 2) >> 2) + 512;
    return (uint32_t)g << 20 | (uint32_t)FB_CLAMP(dr, 0, 1023) << 10 | (uint32_t)FB_CLAMP(db, 0, 1023);
}

/* And a finished row of it. many: how many groups went into a dot. */
static FB_RENDER void make_dots(fb_dot *out, uint32_t *sum, int w, uint32_t many, const uint16_t *tr, const uint16_t *tg, const uint16_t *tb)
{
    const uint32_t part = (65536 + many / 2) / many; int x;
    if (many == 1) {
        for (x = 0; x < w; x++, sum += 3) { const uint32_t r = sum[0], g = sum[1] >> 1, b = sum[2]; out[x] = dot(FB_CHAN(tr, r), FB_CHAN(tg, g), FB_CHAN(tb, b)); sum[0] = sum[1] = sum[2] = 0; }
        return;
    }
    for (x = 0; x < w; x++, sum += 3) {
        const uint32_t r = (sum[0] >> 2) * part >> 14, g = (sum[1] >> 3) * part >> 14, b = (sum[2] >> 2) * part >> 14;
        out[x] = dot(FB_CHAN(tr, r), FB_CHAN(tg, g), FB_CHAN(tb, b)); sum[0] = sum[1] = sum[2] = 0;
    }
}

/* For steady.c: four by four dots of the small raw to a cell. Its reds lie half a dot
 * to the upper left of the middle of their group of four, its blues to the lower right.
 * Next to an edge that would make a color out of nothing. So a cell takes them from three
 * groups across and three down: 3 4 1 of red, 1 4 3 of blue. */
typedef struct { uint32_t red[FB_HUE_W], green[FB_HUE_W], blue[FB_HUE_W], before[FB_HUE_W]; } hues;

static uint16_t level_of(const uint16_t *t, uint32_t sum)
{
    const uint32_t v = sum >> 6, part = sum & 63;
    return (uint16_t)((FB_CHAN(t, v) * (64 - part) + FB_CHAN(t, FB_MIN(v + 1, 16383u)) * part + 32) >> 6);
}

static FB_RENDER void add_hues(hues *s, uint16_t *hue, const line4 *l, int y, uint16_t *const *t)
{
    const uint16_t *r = l->r, *g = l->g, *h = l->h, *b = l->b; const int last = FB_HUE_W - 1; int x;
    hue += (y >> 1) * FB_HUE_W * 3;
    for (x = 0; x <= last; x++, r += 2, g += 2, h += 2, b += 2, hue += 3) {
        const uint32_t red = 3u * r[0] + 4u * r[1] + r[x < last ? 2 : 1], blue = b[x ? -1 : 0] + 4u * b[0] + 3u * b[1], green = (uint32_t)g[0] + g[1] + h[0] + h[1];
        if (!(y & 1)) {
            if (y) hue[-3 * FB_HUE_W] = level_of(t[0], s->red[x] + red);
            s->red[x] = 3 * red; s->green[x] = green; s->blue[x] = (y ? s->before[x] : blue) + 4 * blue;
        } else {
            s->red[x] += 4 * red; s->before[x] = blue;
            hue[1] = level_of(t[1], (s->green[x] + green) * 8); hue[2] = level_of(t[2], s->blue[x] + 3 * blue);
            if (y == 2 * FB_HUE_H - 1) hue[0] = level_of(t[0], s->red[x] + red);
        }
    }
}

/* Reads all of the small raw. l says what is wanted. Leaves the size of the glow's map
 * out of a picture of any size: each of its cells looks at two by two groups. */
int fb_light_read(fb_light *l, const fb_io *io, const fb_raw *r, uint8_t *mem, uint32_t len)
{
    const fb_pack *p = &r->small; hues *hue = NULL; const int gw = p->out_w / 2, gh = p->out_h / 2; fb_crx *c = (fb_crx *)(void *)mem; uint16_t *table[3]; uint32_t *sum[4], lim, gr, gb, scale; int i, x, y, cell = 0, rc;
    uint32_t used = (sizeof *c + 63) & ~63u;
    memset(l->hist, 0, sizeof l->hist);
    if (!p->w || gw < FB_GLOW_W || gh < FB_GLOW_H || p->tile_w < p->w || l->n > 4) return FB_E_LAYOUT;
    if (len < 512u * 1024) return FB_E_MEMORY;
    fb_balance(r, 0, &gr, &gb);         /* the meter and the copies see a photo as the camera did */
    for (i = 0; i < 3; i++) { table[i] = (uint16_t *)(void *)(mem + used); used += FB_CHAN_N * 2; }
    if (l->hue) {
        if (gw != 2 * FB_HUE_W || gh != 2 * FB_HUE_H) return FB_E_LAYOUT;
        hue = (hues *)(void *)(mem + used); used += sizeof *hue;
    }
    if (l->n || hue) {
        const uint32_t red = hue ? l->gr : gr, blue = hue ? l->gb : gb;
        lim = fb_limit(red, blue);
        fb_channel_table(table[0], l->black, l->white, red, lim);
        fb_channel_table(table[1], l->black, l->white, 4096, 4096);
        fb_channel_table(table[2], l->black, l->white, blue, lim);
    }
    for (i = 0; i < l->n; i++) {
        const fb_neg *q = &l->neg[i];
        if (!q->w || gw % q->w || gh % q->h || gw / q->w != gh / q->h || gw / q->w > 60) return FB_E_LAYOUT;
        sum[i] = (uint32_t *)(void *)(mem + used); used += (uint32_t)q->w * 12;
        memset(sum[i], 0, (size_t)q->w * 12);
    }
    used = (used + 63) & ~63u;
    rc = fb_crx_open(c, io, p, 2, mem + used, len - used);
    if (rc) return rc;
    for (y = 0; y < p->top / 2; y++) if (fb_crx_next(c, 1, 0, 0)) return FB_STOPPED;

    scale = (4096u * 1024 + (uint32_t)(l->white - l->black) / 2) / (uint32_t)(l->white - l->black);     /* four samples of a color to light: x 2^-6 */
    for (y = 0; y < gh; y++) {
        line4 q;
        if (fb_crx_next(c, 1, 0, 0)) return FB_STOPPED;
        q = look_at(c, y + p->top / 2);
        for (i = 0; i < l->n; i++) {
            const int k = gw / l->neg[i].w;
            add_up(sum[i], &q, l->neg[i].w, k);
            if ((y + 1) % k == 0) make_dots(l->neg[i].dots + (y / k) * l->neg[i].w, sum[i], l->neg[i].w, (uint32_t)(k * k), table[0], table[1], table[2]);
        }
        if (hue) add_hues(hue, l->hue, &q, y, table);
        /* the meter and the map: this line and the one before */
        if (cell < FB_GLOW_H && y == cell * gh / FB_GLOW_H + 1) {
            const line4 o = look_at(c, y + p->top / 2 - 1); const int black4 = l->black * 4, full = (l->white - l->black) * 63 / 64 + l->black;
            const uint32_t most = fb_limit(l->gr, l->gb) << 4;
            for (x = 0; x < FB_GLOW_W; x++) {
                const int a = x * gw / FB_GLOW_W, b = a + 1; int sr, sg, sb; uint32_t lr, lg, lb, s;
                sr = o.r[a] + o.r[b] + q.r[a] + q.r[b] - black4;
                sg = ((o.g[a] + o.g[b] + q.g[a] + q.g[b] + o.h[a] + o.h[b] + q.h[a] + q.h[b]) >> 1) - black4;
                sb = o.b[a] + o.b[b] + q.b[a] + q.b[b] - black4;
                lr = sr > 0 ? (uint32_t)sr * scale >> 8 : 0; lg = sg > 0 ? (uint32_t)sg * scale >> 8 : 0; lb = sb > 0 ? (uint32_t)sb * scale >> 8 : 0;    /* 65536: green clips */
                if (cell >= 8 && cell < FB_GLOW_H - 8 && x >= 12 && x < FB_GLOW_W - 12) {
                    /* the edges don't count, the center counts double */
                    s = ((lr * (gr >> 4) >> 8) * 64 + lg * 166 + (lb * (gb >> 4) >> 8) * 26) >> 8;
                    l->hist[fb_e_of(s) >> 5] += x > 96 && x < 288 && cell > 64 && cell < 200 ? 2 : 1;
                }
                if (l->map) {
                    /* the glow exposes the film's red layer: so 7/4 of the red less 3/4 of the
                     * green, since a good part of a green light gets through a sensor's red */
                    const int red = FB_MAX(FB_MAX(o.r[a], o.r[b]), FB_MAX(q.r[a], q.r[b]));
                    lr = lr * (l->gr >> 4) >> 8;
                    l->map[cell * FB_GLOW_W + x] = fb_glow_cell((uint32_t)FB_MAX((int)FB_MIN(lr, most) * 7 - (int)FB_MIN(lg, most) * 3, 0) >> 2, red >= full);
                }
            }
            cell++;
        }
    }
    /* what lies below the photo doesn't matter, but the end does: it tells whether all of it was right */
    for (y += p->top / 2; y < p->h / 2; y++) if (fb_crx_next(c, 1, 0, 0)) return FB_STOPPED;
    return fb_crx_close(c);
}
