/*
 * crx.c - unpacks the picture in a CR3, line by line.
 *
 * Canon's camera splits the picture into two halves side by side, called tiles
 * here, and each tile into its four colors: red, the green beside it, the green
 * beside blue, and blue. In a RAW each of these eight is a stream of its own.
 * What to expect of a sample follows from the ones to its left and above it;
 * the stream only says how far off that is, in codes that get longer or
 * shorter as the picture gets rougher or smoother.
 *
 * In a C-RAW each color goes through a wavelet first, which sorts it into
 * coarse and fine detail three times over. That makes ten streams of each, and
 * the fine ones were rounded. It takes about twice as long to unpack.
 *
 * It never calls Canon's own unpacker, and it needs no more memory than a few
 * lines and a piece of each stream.
 *
 * How the format works was found out by Alexey Danilchenko and Alex Tutubalin
 * for LibRaw (src/decoders/crx.cpp, LGPL 2.1), and by Laurent Clevy
 * (github.com/lclevy/canon_cr3). The code here is new; tests/crx.py holds it to
 * LibRaw's results, sample by sample.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

/* ------------------------------------------------------------ the bits */

/* The next piece of the stream. Past its end there are zeros. */
static void more(fb_crx *c, fb_stream *s)
{
    static const uint8_t none[64]; uint32_t skip = s->next & 511u, n = FB_MIN(s->room, s->end - s->next + skip); fb_job j;
    if (s->next >= s->end) { s->over++; s->b.p = none; s->b.lim = none + sizeof none; return; }
    memset(&j, 0, sizeof j);
    j.file = FB_FILE_RAW; j.buf = s->buf; j.off = s->next - skip; j.len = n;
    c->io->start(c->io->ctx, &j); c->io->finish(c->io->ctx, &j);
    if (j.got != (int32_t)n) { c->failed = 1; memset(s->buf, 0, n); }
    s->next += n - skip;
    if (n & 1) s->buf[n++] = 0;         /* only at the very end */
    s->b.p = s->buf + skip; s->b.lim = s->buf + n;
    if (skip & 1) {                     /* only at the very start: from here on in twos */
        s->b.acc = (uint32_t)*s->b.p++ << 24; s->b.have = -8;
    }
}

/* So that there are 16 bits to look at. */
static void fill(fb_crx *c, fb_stream *s)
{
    if (s->b.have >= 0) return;
    if (s->b.p == s->b.lim) more(c, s);
    s->b.acc |= (uint32_t)(s->b.p[0] << 8 | s->b.p[1]) << -s->b.have;
    s->b.p += 2; s->b.have += 16;
}

static uint32_t take(fb_crx *c, fb_stream *s, int n)            /* 1..16 */
{
    uint32_t v = s->b.acc >> (32 - n);
    s->b.acc <<= n; s->b.have -= n;
    fill(c, s);
    return v;
}

/* As many zeros as there are, a one, and k more bits. After too many zeros the
 * number follows as it is. */
static uint32_t code(fb_crx *c, fb_stream *s, int k, int many, int plain)
{
    int n = 0, z;
    while (!(s->b.acc >> 16)) {
        if (s->over > 1) { c->bad = 1; return 0; }
        n += 16; take(c, s, 16);
    }
    z = __builtin_clz(s->b.acc);
    n += z; take(c, s, z + 1);
    if (n >= many) { uint32_t v = plain > 16 ? take(c, s, plain - 16) << 16 : 0; return v | take(c, s, plain > 16 ? 16 : plain); }
    return k ? (uint32_t)n << k | take(c, s, k) : (uint32_t)n;
}
#define CODE(c, s) code(c, s, (s)->b.k, 41, 21)

static int unfold(uint32_t v) { return (int)(v >> 1) ^ -(int)(v & 1); }         /* 0 -1 1 -2 2 ... */
static int iabs(int x) { return x < 0 ? -x : x; }

/* How many bits the next code ends with, from how large this one was. */
static int adapt(int k, uint32_t v, int most)
{
    uint32_t q = v >> k;
    k += (q > 2) + (q > 5) - (v < (1u << k >> 1));
    return k > most ? most : k;
}

/* A stretch where nothing changes. left: samples to the end of the line. */
static int stretch(fb_crx *c, fb_stream *s, int left)
{
    static const uint8_t step[32] = { 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 9, 10, 11, 12, 13, 14, 15 };     /* 1 << this */
    int n = 1;
    if (!take(c, s, 1)) return 0;
    while (take(c, s, 1)) {
        n += 1 << step[s->s];
        if (n > left) { n = left; break; }
        if (s->s < 31) s->s++;
        if (n == left) break;
    }
    if (n < left) {
        if (step[s->s]) n += (int)take(c, s, step[s->s]);
        if (s->s > 0) s->s--;
        if (n > left) { c->bad = 1; n = left; }
    }
    return n;
}

/* --------------------------------------- lines that follow from the last */

/* What to expect: the middle one of left, above, and left + above - corner. */
static int expect(int a, int b, int c)
{
    int lo = FB_MIN(a, b), hi = FB_MAX(a, b), p = a + b - c;
    return FB_CLAMP(p, lo, hi);
}

/* The part of a line that needs nothing special, as far as it goes: up to n
 * samples in steps of six, no flat spots, no code longer than 16 bits, two bytes of
 * the stream for each sample there already. Returns how many it did. up and to: the
 * same place in the line above and in this one, with what is to the left of it at [-1]. */
int fb_crx_run_c(fb_bits *s, const uint16_t *up, uint16_t *to, int n)
{
    fb_bits q = *s; int a = to[-1], c = up[-1], b = up[0], i;
    for (n -= n % 6, i = 0; i < n; i++) {
        int d = up[i + 1], z; uint32_t v;
        if (a == b && b == d) break;
        z = q.acc >> 16 ? __builtin_clz(q.acc) : 16;
        if (z + q.k > 15) break;
        v = (uint32_t)(z - 1) << q.k;                   /* the one that ends the zeros counts, too */
        q.acc <<= z; v += q.acc >> (31 - q.k); q.acc <<= q.k; q.acc <<= 1;
        q.have -= z + q.k + 1;
        if (q.have < 0) { q.acc |= (uint32_t)(q.p[0] << 8 | q.p[1]) << -q.have; q.p += 2; q.have += 16; }
        a = expect(a, b, c) + unfold(v);
        to[i] = (uint16_t)a;
        q.k = adapt(q.k, (v + 2 * (uint32_t)iabs(d - b)) >> 1, 15);
        c = b; b = d;
    }
    *s = q;
    return i;
}

/* n samples. to[-1] and up[-1] are there as well. */
static void line(fb_crx *c, fb_stream *s, const uint16_t *up, uint16_t *to, int n)
{
    int i = 0, a, b, d, m; uint32_t v;
    to[-1] = up[0];
    while (i < n - 1) {
        m = FB_MIN(n - 1 - i, (int)(s->b.lim - s->b.p) / 2);
        if (m > 5) i += fb_crx_run(&s->b, up + i, to + i, m);
        if (i == n - 1) break;
        /* one the long way */
        a = to[i - 1]; b = up[i]; d = up[i + 1];
        if (a == b && b == d) {
            for (m = stretch(c, s, n - i); m > 0; m--) to[i++] = (uint16_t)a;
            if (i >= n) return;
            v = CODE(c, s); a = up[i] + unfold(v);
        } else {
            v = CODE(c, s); a = expect(a, b, up[i - 1]) + unfold(v);
        }
        to[i] = (uint16_t)a;
        s->b.k = i < n - 1 ? adapt(s->b.k, (v + 2 * (uint32_t)iabs(up[i + 1] - up[i])) >> 1, 15) : adapt(s->b.k, v, 15);
        i++;
        if (c->bad) return;
    }
    if (i < n) { v = CODE(c, s); to[i] = (uint16_t)(expect(to[i - 1], up[i], up[i - 1]) + unfold(v)); s->b.k = adapt(s->b.k, v, 15); }
}

/* The first line: nothing above. zero: what counts as nothing. */
static void top_line(fb_crx *c, fb_stream *s, uint16_t *to, int n, int zero)
{
    int i = 0, a = zero, m; uint32_t v;
    while (i < n && !c->bad) {
        if (a == zero && i < n - 1) {
            for (m = stretch(c, s, n - i); m > 0; m--) to[i++] = (uint16_t)zero;
            if (i >= n) break;
        }
        v = CODE(c, s); a = (uint16_t)(a + unfold(v));
        to[i++] = (uint16_t)a; s->b.k = adapt(s->b.k, v, 15);
    }
}

/* The same two where the last bits were rounded off: a step is 2 * r. */
static int rounded(uint32_t v, int r) { int d = unfold(v); return r * 2 * d + (d >> 31); }

static void line_rounded(fb_crx *c, fb_stream *s, const int16_t *up, int16_t *to, int n, int r)
{
    int i = 0, m, a = up[0], corner = up[0], b, d, e, moved = 0, bits = 1; uint32_t v;
    while (r >> bits) bits++;
    while (i < n - 1 && !c->bad) {
        b = up[i]; d = up[i + 1];
        if (iabs(d - b) > r || moved || iabs(corner - a) > r) {
            moved = iabs(d - b) > r;
            v = CODE(c, s); a = expect(a, b, corner) + rounded(v, r);
        } else {
            for (m = stretch(c, s, n - i); m > 0; m--) to[i++] = (int16_t)a;
            if (i >= n) return;
            b = up[i];
            v = CODE(c, s); a = b + rounded(v, r);
            if (i == n - 1) { to[i] = (int16_t)a; s->b.k = adapt(s->b.k, v, 15); return; }
            d = up[i + 1]; moved = iabs(d - b) > r;
        }
        e = d > b ? (d - b + r - 1) >> bits : (b - d + r) >> bits;
        s->b.k = adapt(s->b.k, (v + 2 * (uint32_t)e) >> 1, 15);
        a = to[i++] = (int16_t)a; corner = b;
    }
    if (i < n) { v = CODE(c, s); to[i] = (int16_t)(expect(a, up[i], corner) + rounded(v, r)); s->b.k = adapt(s->b.k, v, 15); }
}

static void top_rounded(fb_crx *c, fb_stream *s, int16_t *to, int n, int r)
{
    int i = 0, a = 0, m; uint32_t v;
    while (i < n && !c->bad) {
        if (i < n - 1 && iabs(a) <= r) {
            for (m = stretch(c, s, n - i); m > 0; m--) to[i++] = (int16_t)a;
            if (i >= n) break;
            a = 0;
        } else if (i == n - 1) a = 0;                   /* LibRaw starts the last one from nothing, too */
        v = CODE(c, s); a += rounded(v, r);
        a = to[i++] = (int16_t)a; s->b.k = adapt(s->b.k, v, 15);
    }
}

/* ------------------------------------------- lines of fine detail: C-RAW */

/* Mostly zeros. ks: how long the codes were at each place of the line above. */
static void line_sparse(fb_crx *c, fb_stream *s, const int16_t *up, int16_t *to, uint8_t *ks, int n)
{
    int i = 0, a = 0, m, z; uint32_t v;
    while (i < n - 1 && !c->bad) {
        z = !(up ? up[i + 1] | up[i] | a : a);
        if (z) {
            for (m = stretch(c, s, n - i); m > 0; m--) { ks[i] = 0; to[i++] = 0; }
            if (i >= n) return;
        }
        v = CODE(c, s);
        a = to[i] = (int16_t)unfold(v + (uint32_t)z);
        if (i == n - 1 || !up) s->b.k = adapt(s->b.k, v, 15);
        else { s->b.k = adapt(s->b.k, v, 99); if (ks[i + 1] - s->b.k > 1) s->b.k++; else if (s->b.k > 15) s->b.k = 15; }
        ks[i++] = (uint8_t)s->b.k;
    }
    if (i < n && !c->bad) { v = CODE(c, s); to[i] = (int16_t)unfold(v); s->b.k = adapt(s->b.k, v, 15); ks[i] = (uint8_t)s->b.k; }
}

/* The next line of a stream, wherever it belongs. Its lines take turns. */
static uint16_t *next_line(fb_crx *c, fb_stream *s)
{
    uint16_t *to = s->lines + s->at * s->pitch, *up = s->lines + (s->at ? s->at - 1 : s->turns - 1) * s->pitch;
    s->at = s->at + 1 == s->turns ? 0 : s->at + 1;
    if (!s->y++) {
        s->s = 0; s->b.k = 0;
        if (s->ks) line_sparse(c, s, NULL, (int16_t *)to, s->ks, s->w);
        else if (s->round) top_rounded(c, s, (int16_t *)to, s->w, s->round);
        else top_line(c, s, to, s->w, c->zero);
    }
    else if (s->ks) line_sparse(c, s, (int16_t *)up, (int16_t *)to, s->ks, s->w);
    else if (s->round) line_rounded(c, s, (int16_t *)up, (int16_t *)to, s->w, s->round);
    else line(c, s, up, to, s->w);
    return to;
}

/* ------------------------------------------------------- the wavelet's way back */

/* The next line of a stream of a C-RAW, as large as it was before rounding. */
static int32_t *next_band(fb_crx *c, fb_stream *s)
{
    static const uint8_t step[6] = { 0x28, 0x2D, 0x33, 0x39, 0x40, 0x48 };
    const uint16_t *p; int i, q;
    if (s->end == s->start) return s->wide;                     /* nothing in it: zeros, always */
    if (s->moves) {                                             /* the rounding changes from line to line */
        uint32_t v = code(c, s, s->qk, 23, 8);
        s->q += unfold(v); s->qk = adapt(s->qk, v, 99);
        if (s->qk > 7 || s->q < 0 || s->q > 95) { c->bad = 1; return s->wide; }
    }
    p = next_line(c, s);
    q = s->q / 6 >= 6 ? step[s->q % 6] << (s->q / 6 - 6) : step[s->q % 6] >> (6 - s->q / 6);
    if (s->ks || s->round) for (i = 0; i < s->w; i++) s->wide[i] = (int16_t)p[i] * q;
    else for (i = 0; i < s->w; i++) s->wide[i] = (p[i] - c->zero) * q;
    return s->wide;
}

/* Coarse and fine back into one line of n. first, last: the neighbor's fine
 * detail is there beyond this end; otherwise its own stands in. */
static void across(int32_t *o, const int32_t *l, const int32_t *h, int n, int first, int last)
{
    int i, e, f, before = h[0];
    if (n < 2) { o[0] = l[0]; return; }
    h += first;
    e = *l++ - ((before + h[0] + 2) >> 2);
    for (i = 0; i + 1 < n; i += 2, h++, e = f) {
        f = i + 2 < n || last ? *l++ - ((h[0] + (i + 3 < n || last ? h[1] : h[0]) + 2) >> 2) : e;
        o[i] = e; o[i + 1] = h[0] + ((e + f) >> 1);
    }
    if (n & 1) o[n - 1] = e;
}

/* The next line that level j of a color makes: one coarse one, or one between two. */
static int32_t *next_wave(fb_crx *c, fb_wave *w, int j)
{
    fb_level *v = &w->level[j]; int32_t *t; int i, y = v->y++;
    if (y & 1) {
        if (y + 1 < v->h) {
            across(v->low, j ? next_wave(c, w, j - 1) : next_band(c, &w->s[0]), next_band(c, &w->s[3 * j + 1]), v->w, w->first, w->last);
            if (y + 2 < v->h) { const int32_t *a = next_band(c, &w->s[3 * j + 2]); across(v->fine[1], a, next_band(c, &w->s[3 * j + 3]), v->w, w->first, w->last); }
            else memcpy(v->fine[1], v->fine[0], (size_t)v->w * 4);
            for (i = 0; i < v->w; i++) {
                int e = v->low[i] - ((v->fine[0][i] + v->fine[1][i] + 2) >> 2);
                v->between[i] = v->fine[0][i] + ((v->even[i] + e) >> 1);
                v->even[i] = e;
            }
            t = v->fine[0]; v->fine[0] = v->fine[1]; v->fine[1] = t;
        } else for (i = 0; i < v->w; i++) v->between[i] = v->fine[0][i] + v->even[i];
        return v->between;
    }
    if (!y) {
        across(v->even, j ? next_wave(c, w, j - 1) : next_band(c, &w->s[0]), next_band(c, &w->s[3 * j + 1]), v->w, w->first, w->last);
        if (v->h > 1) {
            const int32_t *a = next_band(c, &w->s[3 * j + 2]);
            across(v->fine[0], a, next_band(c, &w->s[3 * j + 3]), v->w, w->first, w->last);
            for (i = 0; i < v->w; i++) v->even[i] -= (2 * v->fine[0][i] + 2) >> 2;
        }
    }
    return v->even;
}

/* The next n lines of one color of one tile. */
static void some_lines(fb_crx *c, int t, int n)
{
    const int top = (1 << c->pack->bits) - 1; int i, y;
    if (!c->pack->levels) { while (n-- > 0) next_line(c, &c->s[t]); return; }
    for (y = c->y; y < c->y + n; y++) {
        const int32_t *p = next_wave(c, &c->wave[t], c->pack->levels - 1); uint16_t *to = c->line[t] + (y % c->keep) * c->pitch;
        for (i = 0; i < c->tile[t >> 2].w; i++) { int v = p[i] + (top + 1) / 2; to[i] = (uint16_t)FB_CLAMP(v, 0, top); }
    }
}

/* The next n lines of every color, at most c->keep: two rows of the picture each. One color's
 * after another's, so that the line above is still in the processor's cache. */
int fb_crx_next(fb_crx *c, int n, int done, int total)
{
    int t;
    for (t = 0; t < c->tiles * 4; t++) {
        some_lines(c, t, n);
        if (c->io->tick(c->io->ctx, done, total)) return FB_STOPPED;
    }
    c->y += n;
    return FB_OK;
}

/* ------------------------------------------------------------- the lists */

static uint32_t be16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t be32(const uint8_t *p) { return be16(p) << 16 | be16(p + 2); }

/* Whole-number square root. */
static uint32_t root(uint32_t v) { uint32_t s = 0, b = 1u << 15; for (; b; b >>= 1) if ((s + b) * (s + b) <= v) s += b; return s; }

/* How wide and high the ten bands of a C-RAW's color are. What the tile on
 * the right needs to go on without a seam is in there, too. How much that is
 * follows from the width; LibRaw has the table. */
static void band_sizes(int w, int h, int first, int last, uint16_t size[10][2])
{
    static const uint8_t extra[8][6] = {
        { 1, 1, 1, 1, 1, 1 }, { 1, 0, 1, 0, 1, 0 }, { 1, 2, 2, 2, 2, 1 }, { 1, 1, 1, 2, 2, 1 },
        { 1, 1, 1, 2, 2, 1 }, { 1, 0, 1, 1, 1, 1 }, { 1, 2, 2, 1, 1, 1 }, { 1, 1, 1, 1, 1, 1 } };
    const uint8_t *more = extra[w & 7]; int j, odd, k;
    for (j = 0; j < 3; j++) {
        odd = w & 1; w = (w + 1) / 2; k = h / 2; h = (h + 1) / 2;
        size[9 - 3 * j][0] = size[7 - 3 * j][0] = (uint16_t)(w - odd + (last ? more[2 * j] : 0) + first);
        size[8 - 3 * j][0] = (uint16_t)(w + (last ? more[2 * j + 1] : 0));
        size[9 - 3 * j][1] = size[8 - 3 * j][1] = (uint16_t)k;
        size[7 - 3 * j][1] = (uint16_t)h;
    }
    size[0][0] = (uint16_t)(w + (last ? more[5] : 0)); size[0][1] = (uint16_t)h;
}

typedef struct { uint8_t *at, *end; } heap;
static void *get(heap *h, uint32_t n)
{
    uint8_t *p = h->at;
    n = (n + 15) & ~15u;
    if ((uint32_t)(h->end - h->at) < n) { h->at = h->end; return NULL; }
    h->at += n;
    return p;
}

/* Reads the lists in front of the data and sets everything up. keep: how many
 * lines of each color stay in memory, at least 2. mem: on a 64-byte boundary. The
 * more of it, the fewer times the card is asked. */
int fb_crx_open(fb_crx *c, const fb_io *io, const fb_pack *p, int keep, uint8_t *mem, uint32_t len)
{
    const int bands = 3 * p->levels + 1; heap room; const uint8_t *q; uint32_t n, all = 0, base = p->at + p->head, tile_at = 0; fb_job j; int t, i, b, k, streams;
    memset(c, 0, sizeof *c);
    c->io = io; c->pack = p; c->zero = 1 << (p->bits - 1); c->keep = keep;
    c->tiles = (p->w + p->tile_w - 1) / p->tile_w;
    if ((p->levels && p->levels != 3) || p->bits < 10 || p->bits > 14 || c->tiles > FB_CRX_TILES || p->tile_h < p->h || (p->tile_w & 1) || (p->w & 1) || p->tile_w < 64 || p->cfa > 3 || keep < 2 ||
        p->w - (c->tiles - 1) * p->tile_w < 64 || p->head > 8192 || p->head > p->len) return FB_E_LAYOUT;
    streams = c->tiles * 4 * bands;
    room.at = mem; room.end = mem + len;
    c->s = get(&room, (uint32_t)streams * sizeof *c->s);
    c->wave = p->levels ? get(&room, (uint32_t)c->tiles * 4 * sizeof *c->wave) : NULL;
    if (!c->s || (p->levels && !c->wave)) return FB_E_MEMORY;
    memset(c->s, 0, (size_t)streams * sizeof *c->s);

    /* ---- the lists: tile, color, band */
    room.at = (uint8_t *)(((uintptr_t)room.at + 63) & ~(uintptr_t)63);
    n = (p->head + (p->at & 511) + 511) & ~511u;
    if ((uint32_t)(room.end - room.at) < n) return FB_E_MEMORY;
    memset(&j, 0, sizeof j);
    j.file = FB_FILE_RAW; j.buf = room.at; j.off = p->at & ~511u; j.len = n;
    if (j.len > p->at + p->len - j.off) j.len = p->at + p->len - j.off;
    io->start(io->ctx, &j); io->finish(io->ctx, &j);
    if (j.got != (int32_t)j.len) return FB_E_READ;
    q = room.at + (p->at & 511); n = p->head;
#define LIST(kind, size) (n >= (size) + 4 && be16(q) == (kind) && be16(q + 2) == (size))
#define NEXT(size) (q += (size) + 4, n -= (size) + 4)
    for (t = 0; t < c->tiles; t++) {
        uint32_t color_at = 0, tile_len; uint16_t size[10][2];
        c->tile[t].x = (uint16_t)(t * p->tile_w);
        c->tile[t].w = (uint16_t)((t + 1 < c->tiles ? p->tile_w : p->w - c->tile[t].x) / 2);
        if (!LIST(0xFF01, 8) || be16(q + 8) != (uint32_t)t || be16(q + 10)) return FB_E_LAYOUT;
        tile_len = be32(q + 4); NEXT(8);
        size[0][0] = c->tile[t].w; size[0][1] = p->h / 2;
        if (p->levels) band_sizes(c->tile[t].w, p->h / 2, t > 0, t + 1 < c->tiles, size);
        for (k = 0; k < 4; k++) {
            uint32_t color_len, band_at = 0, how; fb_wave *w = p->levels ? &c->wave[t * 4 + k] : NULL;
            if (!LIST(0xFF02, 8) || q[8] >> 4 != k || q[9] || q[10] || q[11]) return FB_E_LAYOUT;
            color_len = be32(q + 4); how = q[8]; NEXT(8);
            if (!(how & 8) && ((how >> 1 & 3) || !p->levels)) return FB_E_LAYOUT;
            if (w) { w->s = &c->s[(t * 4 + k) * bands]; w->first = t > 0; w->last = t + 1 < c->tiles; }
            for (b = 0; b < bands; b++) {
                fb_stream *s = &c->s[(t * 4 + k) * bands + b]; uint32_t band_len, less;
                if (!LIST(0xFF03, 8) || q[8] >> 4 != b) return FB_E_LAYOUT;
                band_len = be32(q + 4); less = be32(q + 8) & 0x7FFFF;
                s->moves = q[8] >> 3 & 1; s->q = (int)(be32(q + 8) >> 19 & 0xFF);
                if (less > band_len || s->q > 95 || (!p->levels && (less >= band_len || s->moves))) return FB_E_LAYOUT;
                if (tile_at > p->len || color_at > p->len || band_at > p->len || band_len > p->len || (uint64_t)base + tile_at + color_at + band_at + band_len > (uint64_t)p->at + p->len) return FB_E_DAMAGED;
                s->next = s->start = base + tile_at + color_at + band_at; s->end = s->start + band_len - less;
                s->w = size[b][0]; s->b.have = -16;
                if (!b) s->round = (how >> 1 & 3) ? 1 << ((how >> 1 & 3) - 1) : 0;
                band_at += band_len; NEXT(8);
            }
            color_at += color_len;
        }
        tile_at += tile_len;
    }
#undef LIST
#undef NEXT

    /* ---- lines to work in. Each has a sample more in front. */
    if (p->levels) c->zero = 32768;             /* the coarsest band of a C-RAW goes both ways from nothing */
    c->pitch = (p->tile_w / 2 + 2 + 15) & ~15;
    for (t = 0; t < c->tiles * 4; t++) {
        if (!(c->line[t] = get(&room, (uint32_t)(keep * c->pitch) * 2))) return FB_E_MEMORY;
        memset(c->line[t], 0, (size_t)(keep * c->pitch) * 2);
        c->line[t]++;
    }
    for (i = 0; i < streams; i++) {
        fb_stream *s = &c->s[i];
        s->lines = c->line[i / bands]; s->pitch = c->pitch; s->turns = keep;
        if (p->levels) {
            s->pitch = (s->w + 2 + 15) & ~15; s->turns = 2;
            if (!(s->lines = get(&room, (uint32_t)s->pitch * 4)) || !(s->wide = get(&room, (uint32_t)s->w * 4)) || (i % bands && !(s->ks = get(&room, (uint32_t)s->w)))) return FB_E_MEMORY;
            memset(s->lines++, 0, (size_t)s->pitch * 4); memset(s->wide, 0, (size_t)s->w * 4);
        }
        all += root((s->end - s->start) >> 4) + 1;
    }
    if (p->levels) for (i = 0; i < c->tiles * 4; i++) for (k = 0; k < 3; k++) {
        fb_wave *w = &c->wave[i]; fb_level *v = &w->level[k];
        memset(v, 0, sizeof *v);
        v->w = k == 2 ? c->tile[i / 4].w : w->s[3 * k + 5].w;
        v->h = p->h / 2; for (b = k; b < 2; b++) v->h = (v->h + 1) / 2;
        n = (uint32_t)v->w * 4;
        if (!(v->even = get(&room, n)) || !(v->low = get(&room, n)) || !(v->between = get(&room, n)) || !(v->fine[0] = get(&room, n)) || !(v->fine[1] = get(&room, n))) return FB_E_MEMORY;
    }

    /* ---- and the rest of the memory for the streams: to the longer ones more */
    room.at = (uint8_t *)(((uintptr_t)room.at + 63) & ~(uintptr_t)63);
    if (room.end < room.at + (uint32_t)streams * 1024) return FB_E_MEMORY;
    len = (uint32_t)(room.end - room.at) - (uint32_t)streams * 1024;
    for (i = 0; i < streams; i++) {
        fb_stream *s = &c->s[i]; const uint32_t whole = (s->end - (s->start & ~511u) + 511) & ~511u;
        s->room = 1024 + ((uint32_t)((uint64_t)len * (root((s->end - s->start) >> 4) + 1) / all) & ~511u);
        if (s->room > whole) s->room = whole;
        s->buf = room.at; room.at += s->room;
        if (s->end > s->start) fill(c, s);
    }
    return c->failed ? FB_E_READ : FB_OK;
}

/* Did it come out even? Every stream has to end where its last sample does. */
int fb_crx_close(fb_crx *c)
{
    const int streams = c->tiles * 4 * (3 * c->pack->levels + 1); int i;
    if (c->failed) return FB_E_READ;
    if (c->bad) return FB_E_DAMAGED;
    for (i = 0; i < streams; i++) {
        const fb_stream *s = &c->s[i]; int left;
        if (s->end == s->start) continue;
        left = (s->b.have + 16) / 8 + (s->over ? -(int)(64 - (s->b.lim - s->b.p)) : (int)(s->b.lim - s->b.p) + (int)(s->end - s->next));
        if (left < 0 || left > 8 || s->over > 1) return FB_E_DAMAGED;
    }
    return FB_OK;
}
