/*
 * mkcr3.c - makes a raw as an EOS R writes it, out of any picture.
 *
 *     mkcr3 IN.PPM OUT.CR3 [--size 6720 4480] [--iso 100] [--light 1] [--turned 1|3|6|8]
 *           [--date "2026:12:24 18:30:00"] [--ev 0] [--seed 1] [--no-noise] [--linear]
 *
 * A raw holds its camera's serial number and often its owner's name, so there is none of a
 * real camera in this repository. The tests and the pictures in the docs need some. This
 * one takes a picture, works out what the sensor would have seen, adds its noise, and packs
 * that as the camera does: a small raw of 1620 x 1080, the large one, and the notes with the
 * color balance. LibRaw reads it as it reads a real one; tests/crx.py checks.
 *
 * IN.PPM: 8 bits a color, any photo; what a camera did to its contrast is taken back. Or
 * with --linear 16 bits, light as it is. --light: what the scene is lit by, as the camera
 * numbers its color balances: 1 daylight, 2 shade, 3 clouds, 4 lamps, 5 tubes, 6 flash.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* ------------------------------------------------------- bytes that grow */

typedef struct { u8 *p; size_t n, room; } bytes;
static void add(bytes *b, const void *p, size_t n)
{
    if (b->n + n > b->room) { b->room = (b->n + n) * 2 + 256; b->p = realloc(b->p, b->room); }
    if (p) memcpy(b->p + b->n, p, n); else memset(b->p + b->n, 0, n);
    b->n += n;
}
static void a8(bytes *b, u32 v) { u8 c = (u8)v; add(b, &c, 1); }
static void a16(bytes *b, u32 v) { a8(b, v >> 8); a8(b, v); }
static void a32(bytes *b, u32 v) { a16(b, v >> 16); a16(b, v); }
static void l16(bytes *b, u32 v) { a8(b, v); a8(b, v >> 8); }
static void l32(bytes *b, u32 v) { l16(b, v); l16(b, v >> 16); }
static size_t box(bytes *b, const char *name) { a32(b, 0); add(b, name, 4); return b->n - 8; }
static void end(bytes *b, size_t at) { const u32 n = (u32)(b->n - at); u8 *p = b->p + at; p[0] = (u8)(n >> 24); p[1] = (u8)(n >> 16); p[2] = (u8)(n >> 8); p[3] = (u8)n; }

/* ----------------------------------------------------------- the packing: see engine/crx.c */

typedef struct { bytes out; u64 acc; int have, k, s; } packer;
static void bits(packer *p, u32 v, int n)
{
    p->acc = p->acc << n | v; p->have += n;
    while (p->have >= 8) { p->have -= 8; a8(&p->out, (u32)(p->acc >> p->have)); }
}
static void number(packer *p, int d)
{
    const u32 v = d >= 0 ? 2u * (u32)d : 2u * (u32)-d - 1; int n = (int)(v >> p->k);
    if (n >= 41) { bits(p, 0, 20); bits(p, 0, 21); bits(p, 1, 1); bits(p, v, 21); return; }
    for (; n > 20; n -= 20) bits(p, 0, 20);
    bits(p, 1, n + 1);
    if (p->k) bits(p, v & ((1u << p->k) - 1), p->k);
}
static void adapt(packer *p, u32 v) { const u32 q = v >> p->k; const int k = p->k + (q > 2) + (q > 5) - (v < (1u << p->k >> 1)); p->k = MIN(k, 15); }
static u32 folded(int d) { return d >= 0 ? 2u * (u32)d : 2u * (u32)-d - 1; }

static void stretch(packer *p, int m, int left)         /* m times the same, with left samples to the end of the line */
{
    static const u8 step[32] = { 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    int n = 1;
    if (!m) { bits(p, 0, 1); return; }
    bits(p, 1, 1);
    for (;;) {
        const int r = 1 << step[p->s];
        if (m == left) {
            if (n == left) { bits(p, 0, 1); return; }
            bits(p, 1, 1); n += r;
            if (n > left) return;
            if (p->s < 31) p->s++;
            if (n == left) return;
        } else if (n + r <= m) { bits(p, 1, 1); n += r; if (p->s < 31) p->s++; }
        else {
            bits(p, 0, 1);
            if (step[p->s]) bits(p, (u32)(m - n), step[p->s]);
            if (p->s > 0) p->s--;
            return;
        }
    }
}

static int expect(int a, int b, int c) { const int lo = MIN(a, b), hi = MAX(a, b), q = a + b - c; return q < lo ? lo : q > hi ? hi : q; }

/* One color of one tile: every second sample of every second row. */
static void pack(packer *p, const u16 *px, int pitch, int w, int h, int zero)
{
    int x, y, a, m; u32 v;
    memset(p, 0, sizeof *p);
    for (y = 0; y < h; y++) {
        const u16 *r = px + y * 2 * pitch, *u = r - 2 * pitch;
#define R(i) r[2 * (i)]
#define U(i) u[2 * (i)]
        if (!y) {
            for (x = 0, a = zero; x < w; ) {
                if (a == zero && x < w - 1) {
                    for (m = 0; x + m < w && R(x + m) == zero; m++) { }
                    stretch(p, m, w - x); x += m;
                    if (x >= w) break;
                }
                v = folded(R(x) - a); number(p, R(x) - a); a = R(x++); adapt(p, v);
            }
            continue;
        }
        for (x = 0, a = U(0); x < w - 1; ) {
            const int corner = x ? U(x - 1) : U(0); int d;
            if (a == U(x) && U(x) == U(x + 1)) {
                for (m = 0; x + m < w && R(x + m) == a; m++) { }
                stretch(p, m, w - x); x += m;
                if (x >= w) break;
                d = R(x) - U(x);
            } else d = R(x) - expect(a, U(x), corner);
            v = folded(d); number(p, d); a = R(x);
            adapt(p, x < w - 1 ? (v + 2 * (u32)abs(U(x + 1) - U(x))) >> 1 : v);
            x++;
        }
        if (x < w) { const int d = R(x) - expect(a, U(x), x ? U(x - 1) : U(0)); v = folded(d); number(p, d); adapt(p, v); }
    }
    if (p->have) bits(p, 0, 8 - p->have);
}

/* A whole picture in one or two tiles. The four colors come in the same order always: red, the
 * green beside it, the green beside blue, blue. cfa: which of the four places red has. */
static bytes picture(const u16 *px, int w, int h, int tiles, int cfa)
{
    static packer p[8]; bytes out = { 0 }; const int tw = w / tiles; int t, k; u32 len[8], less[8];
#pragma omp parallel for
    for (t = 0; t < tiles * 4; t++) pack(&p[t], px + (t >> 2) * tw + ((t ^ cfa) & 1) + ((t ^ cfa) >> 1 & 1) * w, w, tw / 2, h / 2, 8192);
    for (t = 0; t < tiles * 4; t++) { less[t] = (u32)(-p[t].out.n & 7); len[t] = (u32)p[t].out.n + less[t]; }
    for (t = 0; t < tiles; t++) {
        a16(&out, 0xFF01); a16(&out, 8); a32(&out, len[4 * t] + len[4 * t + 1] + len[4 * t + 2] + len[4 * t + 3]); a16(&out, (u32)t); a16(&out, 0);
        for (k = 0; k < 4; k++) {
            a16(&out, 0xFF02); a16(&out, 8); a32(&out, len[4 * t + k]); a32(&out, (u32)k << 28 | 0x08000000);
            a16(&out, 0xFF03); a16(&out, 8); a32(&out, len[4 * t + k]); a32(&out, 0x00200000 | less[4 * t + k]);
        }
    }
    while (out.n & 7) a8(&out, 0);
    for (t = 0; t < tiles * 4; t++) { add(&out, p[t].out.p, p[t].out.n); add(&out, NULL, less[t]); free(p[t].out.p); }
    return out;
}

/* ---------------------------------------------------- the scene */

static float *scene; static int sw, sh;                 /* light, three colors to a dot */

static float back(float v, int linear)
{
    /* what a camera makes of light, the other way round */
    float light = v <= .04045f ? v / 12.92f : powf((v + .055f) / 1.055f, 2.4f); const float k = powf(.18f, 1.35f) * (1 / .18f - 1);
    if (linear) return v;
    light = MIN(light, .985f);
    return powf(light * k / (1 - light), 1 / 1.35f) * .72f;
}

static int load(const char *path, int linear)
{
    FILE *f = fopen(path, "rb"); int most, i, n; static float is[65536]; u8 *row;
    if (!f || fscanf(f, "P6 %d %d %d", &sw, &sh, &most) != 3 || (most != 255 && most != 65535)) return 0;
    fgetc(f);
    for (i = 0; i <= most; i++) is[i] = back((float)i / (float)most, linear);
    n = sw * 3; row = malloc((size_t)n * 2); scene = malloc(sizeof *scene * (size_t)n * (size_t)sh);
    for (i = 0; i < sh; i++) {
        int k; float *o = scene + (size_t)i * (size_t)n;
        if (fread(row, most == 255 ? 1 : 2, (size_t)n, f) != (size_t)n) return 0;
        for (k = 0; k < n; k++) o[k] = most == 255 ? is[row[k]] : is[row[2 * k] << 8 | row[2 * k + 1]];
    }
    free(row); fclose(f);
    return 1;
}

/* Which dots of the scene go into one of the raw, along one side. */
typedef struct { int from, n; float part[64]; } share;
static float kernel(float x) { x = fabsf(x); return x < 1 ? (1.5f * x - 2.5f) * x * x + 1 : x < 2 ? ((-.5f * x + 2.5f) * x - 4) * x + 2 : 0; }
static share *shares(int from, float at, float size, int to)
{
    share *s = malloc(sizeof *s * (size_t)to); const float step = size / (float)to, wide = MAX(step, 1); int i, k;
    for (i = 0; i < to; i++) {
        const float mid = at + ((float)i + .5f) * step; float all = 0; const int a = (int)ceilf(mid - 2 * wide - .5f);
        s[i].from = a; s[i].n = MIN((int)floorf(mid + 2 * wide - .5f) - a + 1, 64);
        for (k = 0; k < s[i].n; k++) all += s[i].part[k] = kernel(((float)(a + k) + .5f - mid) / wide);
        for (k = 0; k < s[i].n; k++) s[i].part[k] /= all;
    }
    (void)from;
    return s;
}

static u32 dice = 1;
static u32 roll(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return dice; }
static float normal(void) { const u32 a = roll(), b = roll(); return ((float)((a & 0xFFFF) + (a >> 16) + (b & 0xFFFF) + (b >> 16)) / 65536 - 2) * 1.732f; }

typedef struct { float m[3][3], black, white, gain, floor; int noise; } sensor;

/* w x h samples, of which the photo has pw x ph from left, top on. */
static u16 *expose(const sensor *c, int w, int h, int left, int top, int pw, int ph, float calm)
{
    u16 *px = malloc((size_t)w * (size_t)h * 2); const float ratio = MIN((float)sw / (float)pw, (float)sh / (float)ph), cw = ratio * (float)pw, ch = ratio * (float)ph;
    share *sx = shares(sw, ((float)sw - cw) / 2, cw, pw), *sy = shares(sh, ((float)sh - ch) / 2, ch, ph); float *wide = malloc(sizeof *wide * (size_t)pw * 3 * (size_t)sh); int x, y, i, k;
#pragma omp parallel for private(x, i, k)
    for (y = 0; y < sh; y++) for (x = 0; x < pw; x++) {
        const share *s = &sx[x]; float *o = wide + ((size_t)y * (size_t)pw + (size_t)x) * 3; const float *in = scene + (size_t)y * (size_t)sw * 3;
        o[0] = o[1] = o[2] = 0;
        for (k = 0; k < s->n; k++) { const float *q = in + 3 * MIN(MAX(s->from + k, 0), sw - 1); for (i = 0; i < 3; i++) o[i] += q[i] * s->part[k]; }
    }
    for (y = 0; y < h; y++) {
        const int py = y - top; const share *s = py >= 0 && py < ph ? &sy[py] : NULL;
        for (x = 0; x < w; x++) {
            const int qx = x - left, color = ((qx & 1) + (py & 1) + 2) % 2 ? 1 : (py & 1) ? 2 : 0; float v = 0, rgb[3] = { 0, 0, 0 };
            if (s && qx >= 0 && qx < pw) {
                for (k = 0; k < s->n; k++) { const float *q = wide + ((size_t)MIN(MAX(s->from + k, 0), sh - 1) * (size_t)pw + (size_t)qx) * 3; for (i = 0; i < 3; i++) rgb[i] += q[i] * s->part[k]; }
                for (i = 0; i < 3; i++) v += c->m[color][i] * MAX(rgb[i], 0);
                v = MAX(v, 0) * (c->white - c->black);
            }
            if (c->noise) v += normal() * calm * sqrtf(v * c->gain + c->floor * c->floor);
            v += c->black + .5f;
            px[(size_t)y * (size_t)w + (size_t)x] = (u16)(v < 0 ? 0 : v > c->white ? c->white : v);
        }
    }
    free(sx); free(sy); free(wide);
    return px;
}

/* ------------------------------------------------- lists of tags */

typedef struct { u32 id, type, n; bytes v; } tag;
typedef struct { tag t[32]; int n; } tags;
static bytes *more(tags *l, u32 id, u32 type, u32 n) { tag *t = &l->t[l->n++]; t->id = id; t->type = type; t->n = n; memset(&t->v, 0, sizeof t->v); return &t->v; }
static void words(tags *l, u32 id, const char *s) { add(more(l, id, 2, (u32)strlen(s) + 1), s, strlen(s) + 1); }
static void half(tags *l, u32 id, u32 v) { l16(more(l, id, 3, 1), v); }
static void full(tags *l, u32 id, u32 v) { l32(more(l, id, 4, 1), v); }
static void part(tags *l, u32 id, u32 a, u32 b) { bytes *v = more(l, id, 5, 1); l32(v, a); l32(v, b); }
static bytes tiff(const tags *l)
{
    bytes b = { 0 }, far = { 0 }; int i; const u32 at = 8 + 2 + 12 * (u32)l->n + 4;
    add(&b, "II*\0", 4); l32(&b, 8); l16(&b, (u32)l->n);
    for (i = 0; i < l->n; i++) {
        const tag *t = &l->t[i];
        l16(&b, t->id); l16(&b, t->type); l32(&b, t->n);
        if (t->v.n <= 4) { add(&b, t->v.p, t->v.n); add(&b, NULL, 4 - t->v.n); }
        else { l32(&b, at + (u32)far.n); add(&far, t->v.p, t->v.n); if (far.n & 1) a8(&far, 0); }
    }
    l32(&b, 0); add(&b, far.p, far.n);
    return b;
}

/* ------------------------------------------------------ the file */

/* A track: where its one sample lies, and what kind it is. Returns where to write that place later. */
static size_t track(bytes *b, int id, const char *kind, int w, int h, int cfa, int tile_w, int head, const int area[4], u32 len)
{
    const size_t trak = box(b, "trak"); size_t a, mdia, minf, stbl, c, place; const int video = strcmp(kind, "CTMD") != 0;
    a = box(b, "tkhd"); a32(b, 7); add(b, NULL, 8); a32(b, (u32)id); add(b, NULL, 56); a32(b, (u32)w << 16); a32(b, (u32)h << 16); end(b, a);
    mdia = box(b, "mdia");
    a = box(b, "mdhd"); add(b, NULL, 12); a32(b, 1); a32(b, 1); add(b, NULL, 4); end(b, a);
    a = box(b, "hdlr"); add(b, NULL, 8); add(b, video ? "vide" : "meta", 4); add(b, NULL, 13); end(b, a);
    minf = box(b, "minf");
    if (video) { a = box(b, "vmhd"); a32(b, 1); add(b, NULL, 8); end(b, a); } else { a = box(b, "nmhd"); a32(b, 0); end(b, a); }
    a = box(b, "dinf"); c = box(b, "dref"); a32(b, 0); a32(b, 1); { const size_t u = box(b, "url "); a32(b, 1); end(b, u); } end(b, c); end(b, a);
    stbl = box(b, "stbl");
    a = box(b, "stsd"); a32(b, 0); a32(b, 1);
    c = box(b, kind); add(b, NULL, 6); a16(b, 1);
    if (video) {
        size_t q, i;
        add(b, NULL, 16); a16(b, (u32)w); a16(b, (u32)h); a32(b, 0x480000); a32(b, 0x480000); a32(b, 0); a16(b, 1); add(b, NULL, 32); a16(b, 24); a16(b, 0xFFFF); a16(b, 3); a16(b, 0);
        while (b->n < c + 8 + 82) a8(b, 0);
        q = box(b, "CMP1");
        a32(b, 0xFF000030); a32(b, 0x01000000); a32(b, (u32)w); a32(b, (u32)h); a32(b, (u32)tile_w); a32(b, (u32)h);
        a8(b, 14); a8(b, 0x40 | (u32)cfa); a16(b, 0); a32(b, (u32)head); a32(b, 0);
        for (i = 0; i < 4; i++) { a16(b, 0x0101); a16(b, 0); }
        end(b, q);
        q = box(b, "CDI1"); a32(b, 0);
        i = box(b, "IAD1"); a32(b, 0); a16(b, (u32)w); a16(b, (u32)h); a16(b, 1); a16(b, area[0] > 1 ? 2 : 0); a16(b, 1); a16(b, 0);
        a16(b, (u32)area[0]); a16(b, (u32)area[1]); a16(b, (u32)area[2]); a16(b, (u32)area[3]);
        if (area[0] > 1) { a16(b, 0); a16(b, 0); a16(b, (u32)area[0] - 13); a16(b, (u32)h - 1); a16(b, (u32)area[0] - 12); a16(b, 0); a16(b, (u32)w - 1); a16(b, (u32)area[1] - 13); a16(b, (u32)area[0] - 12); a16(b, (u32)area[1] - 12); a16(b, (u32)w - 1); a16(b, (u32)h - 1); }
        else { a16(b, 0); a16(b, 0); a16(b, (u32)w - 1); a16(b, (u32)h - 1); }
        end(b, i); end(b, q);
    } else {
        a32(b, 8); { static const u8 kinds[8] = { 1, 3, 4, 5, 6, 7, 8, 9 }; int k; for (k = 0; k < 8; k++) { a32(b, kinds[k]); a32(b, 0); } }
    }
    end(b, c); end(b, a);
    a = box(b, "stts"); a32(b, 0); a32(b, 1); a32(b, 1); a32(b, 1); end(b, a);
    a = box(b, "stsc"); a32(b, 0); a32(b, 1); a32(b, 1); a32(b, 1); a32(b, 1); end(b, a);
    a = box(b, "stsz"); a32(b, 0); a32(b, 0); a32(b, 1); a32(b, len); end(b, a);
    a = box(b, "co64"); a32(b, 0); a32(b, 1); a32(b, 0); place = b->n; a32(b, 0); end(b, a);
    end(b, stbl); end(b, minf); end(b, mdia); end(b, trak);
    return place;
}

int main(int argc, char **argv)
{
    /* Canon's own numbers for red and blue in each kind of light, against 1024 for green; and the R's colors, from Adobe's table */
    static const int set[6][2] = { { 2044, 1483 }, { 2335, 1279 }, { 2185, 1374 }, { 1456, 2114 }, { 1733, 2048 }, { 2231, 1371 } }, kelvin[6] = { 5200, 7000, 6000, 3200, 3634, 6134 };
    static const float cam[3][3] = { { .8293f, -.1789f, -.1094f }, { -.5025f, 1.2925f, .2327f }, { -.1199f, .2769f, .6108f } }, xyz[3][3] = { { .4124564f, .3575761f, .1804375f }, { .2126729f, .7151522f, .0721750f }, { .0193339f, .1191920f, .9503041f } };
    int i, k, j, pw = 6720, ph = 4480, iso = 100, light = 1, turned = 1, linear = 0, noise = 1, w, h, one, two, three; const char *date = "2026:12:24 18:30:00"; float ev = 0, m[3][3]; sensor c; u16 *px; bytes f = { 0 }, small, large, exif, notes = { 0 }; tags t; size_t moov, uuid, a; FILE *out;
    static const u8 canon[16] = { 0x85, 0xC0, 0xB6, 0x87, 0x82, 0x0F, 0x11, 0xE0, 0x81, 0x11, 0xF4, 0xCE, 0x46, 0x2B, 0x6A, 0x48 };
    for (i = 3; i < argc; i++) {
        const char *n = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(argv[i], "--size") && i + 2 < argc) { pw = atoi(n); ph = atoi(argv[i + 2]); i += 2; }
        else if (!strcmp(argv[i], "--iso")) iso = atoi(n), i++;
        else if (!strcmp(argv[i], "--light")) light = atoi(n), i++;
        else if (!strcmp(argv[i], "--turned")) turned = atoi(n), i++;
        else if (!strcmp(argv[i], "--date")) date = n, i++;
        else if (!strcmp(argv[i], "--ev")) ev = (float)atof(n), i++;
        else if (!strcmp(argv[i], "--seed")) dice = (u32)atoi(n) * 2654435761u + 1, i++;
        else if (!strcmp(argv[i], "--no-noise")) noise = 0;
        else if (!strcmp(argv[i], "--linear")) linear = 1;
        else { fprintf(stderr, "mkcr3: unknown option %s\n", argv[i]); return 2; }
    }
    if (argc < 3 || light < 1 || light > 6 || pw < 2052 || (pw & 3) || (ph & 1)) { fprintf(stderr, "usage: mkcr3 IN.PPM OUT.CR3 [options], see the top of tools/mkcr3.c\n"); return 2; }
    if (!load(argv[1], linear)) { fprintf(stderr, "mkcr3: cannot read %s\n", argv[1]); return 1; }

    for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) for (m[i][k] = 0, j = 0; j < 3; j++) m[i][k] += cam[i][j] * xyz[j][k];
    for (i = 0; i < 3; i++) {           /* white comes out as the camera's own balance for that light says it does */
        const float white = m[i][0] + m[i][1] + m[i][2], want = i == 1 ? 1 : 1024.0f / (float)set[light - 1][i == 2];
        for (k = 0; k < 3; k++) c.m[i][k] = m[i][k] * want / white * powf(2, ev);
    }
    c.noise = noise; c.black = iso >= 3200 ? 2047 : 511; c.white = iso >= 3200 ? 15000 : 14008;
    c.gain = (float)iso / 100 / 4.4f; c.floor = 2 + (float)iso / 100 * .32f;

    /* the two pictures */
    px = expose(&c, 1624, 1080, 1, 0, 1620, 1080, .25f);
    small = picture(px, 1624, 1080, 1, 1); free(px);
    w = pw + 168; h = ph + 66;
    px = expose(&c, w, h, 156, 58, pw, ph, 1);
    large = picture(px, w, h, 2, 0); free(px);

    /* the notes: only what Filmback and LibRaw look at */
    memset(&t, 0, sizeof t);
    { bytes *v = more(&t, 0x4001, 3, 1824); static u16 l[1824];
      l[0] = 17;
      l[71] = (u16)set[light - 1][0]; l[72] = l[73] = 1024; l[74] = (u16)set[light - 1][1]; l[75] = (u16)kelvin[light - 1];
      for (k = 0; k < 6; k++) { u16 *q = l + (k < 5 ? 136 + 5 * k : 166); q[0] = (u16)set[k][0]; q[1] = q[2] = 1024; q[3] = (u16)set[k][1]; q[4] = (u16)kelvin[k]; }
      for (k = 0; k < 4; k++) l[329 + k] = (u16)c.black;
      l[796] = (u16)(c.white - 1273); l[797] = (u16)c.white; l[798] = 10000;
      for (k = 0; k < 1824; k++) l16(v, l[k]); }
    exif = tiff(&t);
    l32(&notes, 24); l16(&notes, 1); add(&notes, "\0\0\0\1\0\0", 6); add(&notes, NULL, 12);
    l32(&notes, 12 + 8 + (u32)exif.n); l16(&notes, 8); add(&notes, "\1\1\0\1\377\377", 6);
    l32(&notes, 8 + (u32)exif.n); l32(&notes, 0x927C); add(&notes, exif.p, exif.n);

    /* the front */
    a = box(&f, "ftyp"); add(&f, "crx \0\0\0\1crx isom", 16); end(&f, a);
    moov = box(&f, "moov");
    uuid = box(&f, "uuid"); add(&f, canon, 16);
    a = box(&f, "CNCV"); add(&f, "CanonCR3_001/00.09.00/00.00.00", 30); end(&f, a);
    memset(&t, 0, sizeof t);
    half(&t, 0x100, (u32)pw); half(&t, 0x101, (u32)ph); { bytes *v = more(&t, 0x102, 3, 3); l16(v, 8); l16(v, 8); l16(v, 8); } half(&t, 0x103, 6);
    words(&t, 0x10F, "Canon"); words(&t, 0x110, "Canon EOS R"); half(&t, 0x112, (u32)turned); part(&t, 0x11A, 72, 1); part(&t, 0x11B, 72, 1); half(&t, 0x128, 2); words(&t, 0x132, date);
    exif = tiff(&t); a = box(&f, "CMT1"); add(&f, exif.p, exif.n); end(&f, a);
    memset(&t, 0, sizeof t);
    part(&t, 0x829A, 1, 125); part(&t, 0x829D, 28, 10); half(&t, 0x8822, 3); half(&t, 0x8827, (u32)MIN(iso, 65535)); half(&t, 0x8830, 2); full(&t, 0x8832, (u32)iso);
    add(more(&t, 0x9000, 7, 4), "0231", 4); words(&t, 0x9003, date); words(&t, 0x9004, date); { bytes *v = more(&t, 0x9204, 10, 1); l32(v, 0); l32(v, 1); } half(&t, 0x9207, 5); half(&t, 0x9209, 16); part(&t, 0x920A, 50, 1);
    exif = tiff(&t); a = box(&f, "CMT2"); add(&f, exif.p, exif.n); end(&f, a);
    memset(&t, 0, sizeof t);
    { bytes *v = more(&t, 0x1, 3, 4); for (k = 0; k < 4; k++) l16(v, k ? 0 : 8); } full(&t, 0x10, 0x80000424);
    exif = tiff(&t); a = box(&f, "CMT3"); add(&f, exif.p, exif.n); end(&f, a);
    end(&f, uuid);
    a = box(&f, "mvhd"); add(&f, NULL, 12); a32(&f, 1); a32(&f, 1); a32(&f, 0x10000); a16(&f, 0x100); add(&f, NULL, 70); a32(&f, 4); end(&f, a);
    { const int s[4] = { 1, 0, 1620, 1079 }, l[4] = { 156, 58, 156 + pw - 1, 58 + ph - 1 };
      one = (int)track(&f, 1, "CRAW", 1624, 1080, 1, 1624, 112, s, (u32)small.n);
      two = (int)track(&f, 2, "CRAW", w, h, 0, w / 2, 216, l, (u32)large.n);
      three = (int)track(&f, 3, "CTMD", 0, 0, 0, 0, 0, s, (u32)notes.n); }
    end(&f, moov);
    a = box(&f, "free"); while ((f.n + 16) % 512 != 509) a8(&f, 0);     /* a real one's pictures begin on an odd byte, too */
    end(&f, a);
    a32(&f, 1); add(&f, "mdat", 4); a32(&f, 0); a32(&f, (u32)(16 + small.n + large.n + notes.n));
#define PLACE(at, v) (f.p[at] = (u8)((v) >> 24), f.p[(at) + 1] = (u8)((v) >> 16), f.p[(at) + 2] = (u8)((v) >> 8), f.p[(at) + 3] = (u8)(v))
    PLACE(one, f.n); PLACE(two, f.n + small.n); PLACE(three, f.n + small.n + large.n);
    if (!(out = fopen(argv[2], "wb")) || fwrite(f.p, 1, f.n, out) != f.n || fwrite(small.p, 1, small.n, out) != small.n || fwrite(large.p, 1, large.n, out) != large.n || fwrite(notes.p, 1, notes.n, out) != notes.n || fclose(out)) { fprintf(stderr, "mkcr3: cannot write %s\n", argv[2]); return 1; }
    return 0;
}
