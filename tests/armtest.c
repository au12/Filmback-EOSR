/*
 * armtest.c - holds each assembly loop against its C version, on random and on
 * awkward data, and looks at what a recipe's LAYERS do to a film's tables. An ARM
 * program; qemu-arm runs it.
 *
 *     qemu-arm build/armtest [rounds]
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../engine/fb_int.h"

#include <stdio.h>
#include <stdlib.h>

static uint32_t seed = 1;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static uint32_t upto(uint32_t n) { return rnd() % n; }

static int round_no;
static void same(const char *what, const void *a, const void *b, size_t n)
{
    const uint8_t *p = a, *q = b; size_t i;
    if (!memcmp(a, b, n)) return;
    for (i = 0; p[i] == q[i]; i++) { }
    printf("%s: differs at +%u: C %02X, assembly %02X (round %d)\n", what, (unsigned)i, p[i], q[i], round_no);
    exit(1);
}

/* Every register that a function has to keep, and the stack. */
static uint32_t call(void *fn, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, const char *name)
{
    uint32_t r, bad;
    __asm__ volatile (
        "stmfd sp!, {r4-r11}\n sub sp, sp, #12\n str %7, [sp, #4]\n str %6, [sp]\n"
        "mov r0, %2\n mov r1, %3\n mov r2, %4\n mov r3, %5\n"
        "mov r4, #0x44\n mov r5, #0x55\n mov r6, #0x66\n mov r7, #0x77\n mov r8, #0x88\n mov r9, #0x99\n mov r10, #0xAA\n mov r11, #0xBB\n"
        "ldr r12, [sp, #4]\n str sp, [sp, #8]\n blx r12\n"
        "sub r4, r4, #0x44\n sub r5, r5, #0x55\n sub r6, r6, #0x66\n sub r7, r7, #0x77\n sub r8, r8, #0x88\n sub r9, r9, #0x99\n sub r10, r10, #0xAA\n sub r11, r11, #0xBB\n"
        "orr r4, r4, r5\n orr r4, r4, r6\n orr r4, r4, r7\n orr r4, r4, r8\n orr r4, r4, r9\n orr r4, r4, r10\n orr r4, r4, r11\n"
        "ldr r5, [sp, #8]\n sub r5, r5, sp\n orr r3, r4, r5\n mov r2, r0\n add sp, sp, #12\n ldmfd sp!, {r4-r11}\n mov %0, r2\n mov %1, r3\n"
        : "=&r"(r), "=&r"(bad) : "r"(a), "r"(b), "r"(c), "r"(d), "r"(e), "r"(fn) : "r0", "r1", "r2", "r3", "r12", "lr", "cc", "memory");
    if (bad) { printf("%s: a register isn't as it was\n", name); exit(1); }
    return r;
}
#define A(x) ((uint32_t)(uintptr_t)(x))

/* ---- a packed line, made by packing one */

typedef struct { uint8_t b[16384]; uint32_t acc; int n; uint32_t at; } packer;
static void put(packer *p, uint32_t v, int n) { while (n--) { p->acc = p->acc << 1 | (v >> n & 1); if (++p->n == 8) { p->b[p->at++] = (uint8_t)p->acc; p->n = 0; } } }

static int middle(int a, int b, int c) { const int lo = FB_MIN(a, b), hi = FB_MAX(a, b); return FB_CLAMP(a + b - c, lo, hi); }

static void crx(void)
{
    static uint16_t up[2100], to[2][2100], is[2100]; static packer p; fb_bits s[2]; int i, k = (int)upto(12), n = 6 + (int)upto(2000), kind = round_no % 5, rough = 1 << upto(12), k0 = k, level = (int)upto(16000), got[2], odd = (int)upto(2);
    memset(&p, 0, sizeof p);
    for (i = 0; i < 2100; i++) {
        up[i] = (uint16_t)(kind == 4 ? rnd() & 0x3FFF : (level + (int)upto((uint32_t)rough) + (kind == 1 ? i * 3 : 0)) & 0x3FFF);
        if (kind == 2) up[i] = (uint16_t)(level + (i / 37 % 3));                  /* flat spots */
        is[i] = kind == 2 ? up[i] : (uint16_t)((up[i] + upto((uint32_t)rough)) & 0x3FFF);
        if (kind == 3 && !upto(60)) is[i] = (uint16_t)(rnd() & 0x3FFF);           /* long codes */
    }
    for (i = 1; i < n; i++) {
        const int a = is[i - 1], b = up[i], c = up[i - 1], d = up[i + 1], e = is[i] - middle(a, b, c); const uint32_t v = e < 0 ? (uint32_t)(-e * 2 - 1) : (uint32_t)e * 2; uint32_t q; int z;
        z = (int)(v >> k);
        if (z > 40) { put(&p, 0, 41); put(&p, 1, 1); put(&p, v, 21); } else { put(&p, 0, z); put(&p, 1, 1); put(&p, v, k); }
        q = ((v + 2 * (uint32_t)abs(d - b)) >> 1); { const uint32_t w = q >> k; k += (w > 2) + (w > 5) - (q < (1u << k >> 1)); } if (k > 15) k = 15;
    }
    put(&p, 0, 32);
    memset(to, 0x5A, sizeof to); to[0][0] = to[1][0] = is[0];
    s[0].p = p.b; s[0].lim = p.b + sizeof p.b; s[0].k = k0; s[0].acc = (uint32_t)p.b[0] << 24 | (uint32_t)p.b[1] << 16; s[0].have = 0; s[0].p += 2;
    if (odd) { s[0].acc |= (uint32_t)p.b[2] << 8 | p.b[3]; s[0].p += 2; s[0].have = 16; }
    s[1] = s[0];
    got[0] = fb_crx_run_c(&s[0], up + 1, to[0] + 1, n - 1);
    got[1] = (int)call(fb_crx_run_arm, A(&s[1]), A(up + 1), A(to[1] + 1), (uint32_t)(n - 1), 0, "fb_crx_run");
    if (got[0] != got[1]) { printf("fb_crx_run: did %d, C %d of %d (round %d)\n", got[1], got[0], n - 1, round_no); exit(1); }
    same("fb_crx_run", to[0], to[1], sizeof to[0]); same("fb_crx_run's stream", &s[0], &s[1], sizeof s[0]);
    for (i = 0; i < got[0]; i++) if (to[0][i + 1] != is[i + 1]) { printf("fb_crx_run: sample %d is %d, should be %d (round %d, k %d, kind %d)\n", i, to[0][i + 1], is[i + 1], round_no, k0, kind); exit(1); }
}

/* ---- a tile of the picture */

static fb_node  node[FB_NODES * FB_NODES * FB_NODES];
static int16_t  tones[FB_TONE_N + 1024];
static uint32_t axes[2][1024], grain[136 * 64], tint[132 * 16];
static uint32_t pair(int hi, int lo) { return ((uint32_t)hi << 16) + (uint32_t)lo; }
static int      any(int from, int to) { return from + (int)upto((uint32_t)(to - from + 1)); }

static void tables(void)
{
    int i;
    for (i = 0; i < FB_NODES * FB_NODES * FB_NODES; i++) { node[i].cc = pair(any(-1023, 1023), any(-1023, 1023)); node[i].s = FB_TONE_LO + any(-480, 480); }
    for (i = 0; i < FB_TONE_N + 1024; i++) tones[i] = (int16_t)(i * 2040 / (FB_TONE_N + 1024) - 1024);
    for (i = 0; i < 1024; i++) { axes[0][i] = upto(33) << 16 | upto(16) * 8; axes[1][i] = upto(33) << 16 | upto(16) * 2312; }
    for (i = 0; i < 136 * 64; i++) grain[i] = (rnd() & 0x7F7F7F7Fu) | (i % 97 ? 0 : 0x7F7F7F7Fu);
    for (i = 0; i < 132 * 16; i++) tint[i] = pair(any(-2000, 2000), any(-2000, 2000));
}

/* what a function has to leave behind the same */
typedef struct { fb_tile t; uint32_t lines[32]; int16_t y[128 + 16], c[64 + 16]; } around;

static void tile(void)
{
    static uint16_t raw[2][24 * FB_STRIDE] __attribute__((aligned(32))); static around a[2] __attribute__((aligned(32))); static int32_t lit[FB_LIT_N]; int i, k, t = round_no; const int half = (int)upto(2);
    static fb_tile *tl[2] = { &a[0].t, &a[1].t }; int32_t f[4][3], rb[2]; uint32_t up[3], down[3], hold;
    for (i = 0; i < 24 * FB_STRIDE; i++) {
        int base = any(200, 239); const int x = i % FB_STRIDE, y = i / FB_STRIDE;
        if (t % 4 == 0) base = any(8, 2047);
        else if (t % 4 == 1) base += x * 3 + y * 11;
        else if (t % 4 == 2) base = (x * 7 + y * 5) % 97 > 48 ? 1700 : any(90, 105);
        else base = any(1480, 1539) + ((x & 1) == (y & 1) ? (t & 8 ? 120 : -300) : 0);
        raw[0][i] = (uint16_t)FB_CLAMP(base, 8, 2047);
    }
    memset(a, 0, sizeof a);
    for (i = 0; i < 90; i++) a[0].t.green[i] = pair(any(100, 1599), any(100, 1599));
    for (i = 0; i < 60; i++) a[0].t.chroma[i] = pair(any(-1500, 1500), any(-1500, 1500));
    for (i = 0; i < 44; i++) a[0].t.left[i / 22][i % 22] = i % 22 < 10 ? pair(any(100, 1599), any(100, 1599)) : pair(any(-1500, 1500), any(-1500, 1500));
    for (i = 0; i < 32; i++) a[0].lines[i] = i < 16 ? pair(any(100, 1599), any(100, 1599)) : pair(any(-1500, 1500), any(-1500, 1500));
    a[0].t.node = node; a[0].t.tone = tones + 512; a[0].t.axis_d = axes[0]; a[0].t.axis_g = axes[1];
    a[0].t.dir_thr = (int32_t)(upto(60) << 16); a[0].t.clip_two = (upto(400) + 1300) << 17;
    a[1] = a[0];
    for (k = 0; k < 2; k++) { tl[k]->gline = a[k].lines; tl[k]->cline = a[k].lines + 16; tl[k]->y = (int16_t *)(((uintptr_t)a[k].y + 31) & ~(uintptr_t)31); tl[k]->c = (int16_t *)(((uintptr_t)a[k].c + 15) & ~(uintptr_t)15); }
#define BOTH(name) do { same(name, a[0].t.green, a[1].t.green, sizeof(fb_tile) - offsetof(fb_tile, green)); same(name "'s lines", a[0].lines, a[1].lines, sizeof a[0].lines); same(name "'s picture", tl[0]->y, tl[1]->y, 256); same(name "'s colors", tl[0]->c, tl[1]->c, 128); } while (0)

    fb_tile_green_c(tl[0], raw[0] + 2 * FB_STRIDE + 16, half);
    call(fb_tile_green_arm, A(tl[1]), A(raw[0] + 2 * FB_STRIDE + 16), (uint32_t)half, 0, 0, "fb_tile_green");
    BOTH("fb_tile_green");

    for (i = 0; i < FB_LIT_N; i++) lit[i] = i < 180 ? i * i / 160 : i * 8 - 1240;
    for (i = 0; i < 12; i++) f[i / 3][i % 3] = (int32_t)(i % 3 ? (uint32_t)any(-100, 99) << 16 | (rnd() & 0xFFFF) : (uint32_t)any(-600, 3399) << 16 | (rnd() & 0xFFFF));
    for (i = 0; i < 2; i++) rb[i] = (int32_t)((uint32_t)any(-450, 449) << 16);
    fb_tile_glow_c(tl[0], (const int32_t (*)[3])f, rb, lit);
    call(fb_tile_glow_arm, A(tl[1]), A(f), A(rb), A(lit), 0, "fb_tile_glow");
    BOTH("fb_tile_glow");

    hold = 16u << upto(7);
    fb_tile_calm_c(tl[0], half, hold);
    call(fb_tile_calm_arm, A(tl[1]), (uint32_t)half, hold, 0, 0, "fb_tile_calm");
    BOTH("fb_tile_calm");

    hold = 16u << upto(7);
    for (i = 0; i < 3; i++) { const int r = t & 1 ? any(-1500, 1500) : (int)(a[0].t.chroma[25] >> 16) - (a[0].t.chroma[25] >> 31 ? 65536 : 0), b = t & 1 ? any(-1500, 1500) : (int16_t)a[0].t.chroma[25];
        up[i] = pair(FB_HUE_NONE + FB_CLAMP(r + any(-60, 60), -2000, 2000), FB_HUE_NONE + FB_CLAMP(b + any(-60, 60), -2000, 2000)); down[i] = pair(FB_HUE_NONE + FB_CLAMP(r + any(-60, 60), -2000, 2000), FB_HUE_NONE + FB_CLAMP(b + any(-60, 60), -2000, 2000)); }
    fb_tile_steady_c(tl[0], half, up, down, hold);
    call(fb_tile_steady_arm, A(tl[1]), (uint32_t)half, A(up), A(down), hold, "fb_tile_steady");
    BOTH("fb_tile_steady");

    { const uint32_t *g = grain + 4 * upto(16) + 64 * upto(128), *h = grain + 4 * upto(16) + 64 * (upto(128) + 8), *n = tint + 8 * upto(256);
      fb_tile_render_c(tl[0], g, h, n);
      call(fb_tile_render_arm, A(tl[1]), A(g), A(h), A(n), 0, "fb_tile_render"); }
    same("fb_tile_render", tl[0]->y, tl[1]->y, 256); same("fb_tile_render's colors", tl[0]->c, tl[1]->c, 128);

    /* a few that stick out */
    for (i = 0; i < 6; i++) { uint16_t *p = raw[0] + FB_STRIDE * (int)(8 + upto(16)) + 16 + upto(24); *p = (uint16_t)FB_MIN(*p + upto(500), 2047u); }
    { uint32_t o = upto(400), q = upto(400), w[2], g, h; const int pairs = 1 + (int)upto(8);
      w[0] = (32768u - 2 * o) << 16 | (32768u - 2 * q); w[1] = (32768u - 2 * q) << 16 | (32768u - 2 * o);
      g = fb_spot_look_c(raw[0] + FB_STRIDE * 8 + 20, pairs, w); h = call(fb_spot_look_arm, A(raw[0] + FB_STRIDE * 8 + 20), (uint32_t)pairs, A(w), 0, 0, "fb_spot_look");
      if (g != h) { printf("fb_spot_look: %X, C %X (round %d)\n", h, g, t); exit(1); } }

    memcpy(raw[1], raw[0], sizeof raw[0]);
    { const uint32_t n = 32 * (1 + upto(40)), from = 32 * upto(20);
      fb_copy_c(raw[0], raw[0] + (from + 32) / 2, n); call(fb_copy_arm, A(raw[1]), A(raw[1] + (from + 32) / 2), n, 0, 0, "fb_copy"); same("fb_copy", raw[0], raw[1], sizeof raw[0]); }
}

/* ---- a block, and its code */

static void block(void)
{
    static const uint8_t zz[64] = { 0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63 };
    static int16_t in[128] __attribute__((aligned(32))); static fb_block b[2] __attribute__((aligned(32))); static fb_codes c[2]; static uint8_t out[2][1024]; fb_out o[2]; int dc[2]; int i, k, t = round_no; uint32_t r[64];
    for (i = 0; i < 128; i++) in[i] = (int16_t)(t % 5 == 0 ? any(-1024, 1016) : t % 5 == 1 ? (i & 16 ? 1016 : -1024) : t % 5 == 2 ? any(-700, -692) : (i % 16) * 40 - 300 + (int)upto((uint32_t)(t % 7 * 20 + 1)));
    memset(b, 0, sizeof b);
    for (i = 0; i < 64; i++) { r[i] = (i & 3 ? 16384u : 4096u) / (upto(t % 6 == 0 ? 2 : 24) + 1 + (uint32_t)(i >> 3) + (uint32_t)(i & 7)); b[0].zpos[zz[i]] = (uint8_t)i; }
    for (i = 0; i < 32; i++) b[0].recip[i] = r[(i >> 3) * 16 + (i & 7)] | r[(i >> 3) * 16 + 8 + (i & 7)] << 16;
    b[1] = b[0];
    fb_dct_c(in, &b[0], t & 2); call(fb_dct_arm, A(in), A(&b[1]), (uint32_t)(t & 2), 0, 0, "fb_dct");
    same("fb_dct's list", b[0].mask, b[1].mask, 8);
    for (i = 0; i < 64; i++) if (b[0].mask[i >> 5] & 0x80000000u >> (i & 31) && b[0].coef[i] != b[1].coef[i]) { printf("fb_dct: value %d is %d, C %d (round %d)\n", i, b[1].coef[i], b[0].coef[i], t); exit(1); }
    for (k = 0; k < 2; k++) {           /* made-up codes do as well as real ones here */
        for (i = 0; i < 256; i++) { const uint32_t size = (uint32_t)i & 15, l = 2 + upto(14); c[k].code[i] = ((rnd() & ((1u << l) - 1)) << size) << 5 | (l + size); }
        for (i = 0; i < 256; i++) { const int v = (i & 15) - 8, m = v < 0 ? -v : v; int size = 0; while (m >> size) size++; c[k].small[(i & 15) * 16 + (i >> 4)] = c[k].code[(i & 0xF0) + size] + ((uint32_t)(v < 0 ? v + (1 << size) - 1 : v) << 5); }
    }
    memset(out, 0, sizeof out);
    o[0].acc = t & 1 ? rnd() & 0xFFFF0000u : 0; o[0].room = t & 1 ? 1 + (int)upto(16) : 32; o[1] = o[0]; o[0].p = out[0]; o[1].p = out[1];
    dc[0] = dc[1] = any(-1000, 999);
    b[1] = b[0];
    fb_huff_c(&o[0], &b[0], &dc[0], &c[0], &c[1]); call(fb_huff_arm, A(&o[1]), A(&b[1]), A(&dc[1]), A(&c[0]), A(&c[1]), "fb_huff");
    if (o[0].p - out[0] != o[1].p - out[1] || o[0].acc != o[1].acc || o[0].room != o[1].room || dc[0] != dc[1]) { printf("fb_huff: ends elsewhere (round %d)\n", t); exit(1); }
    same("fb_huff", out[0], out[1], sizeof out[0]);
}

/* ---- what the film's layers see of the light */

static fb_tables *baked(const char *text, int k)
{
    static fb_tables t[2] __attribute__((aligned(32))); static fb_film f; int line;
    memset(&t[k], 0, sizeof t[k]);
    if (fb_film_parse(text, (uint32_t)strlen(text), &f, &line) || fb_film_bake(&f, fb_matrix_r, FB_FULL_W, &t[k])) { printf("LAYERS: no tables from %s", text); exit(1); }
    return &t[k];
}

static void layers(void)
{
    static const char *const wrong[] = { "NAME A\nLAYERS 100 0 0 10 5 0 0 0 100\n", "NAME A\nLAYERS 100 0 0 0 100 0\n" };
    static fb_film f; const fb_tables *a, *b; int i, line;
    same("LAYERS that see one color each", baked("NAME A\n", 0), baked("NAME A\nLAYERS 100 0 0 0 100 0 0 0 100\n", 1), sizeof *a);
    same("LAYERS in black and white", baked("NAME A\nBW 30 59 11\n", 0), baked("NAME A\nBW 30 59 11\nLAYERS 60 30 10 -20 130 -10 5 25 70\n", 1), sizeof *a);
    same("a row of LAYERS is brought to 100", baked("NAME A\nLAYERS 70 30 0 0 100 0 -10 10 100\n", 0), baked("NAME A\nLAYERS 140 60 0 0 200 0 -20 20 200\n", 1), sizeof *a);
    a = baked("NAME A\n", 0); b = baked("NAME A\nLAYERS 60 30 10 -20 130 -10 5 25 70\n", 1);
    if (!memcmp(a->node, b->node, sizeof a->node)) { printf("LAYERS change nothing\n"); exit(1); }
    for (i = 0; i < FB_TONE_N; i++) if (a->tone[i] - b->tone[i] > 1 || b->tone[i] - a->tone[i] > 1) { printf("LAYERS: gray %d is %d, without them %d\n", i, b->tone[i], a->tone[i]); exit(1); }
    for (i = 0; i < FB_NODES; i++) if (b->node[(i * FB_NODES + FB_NODES / 2) * FB_NODES + FB_NODES / 2].cc) { printf("LAYERS: gray %d has a color\n", i); exit(1); }
    for (i = 0; i < 2; i++) if (fb_film_parse(wrong[i], (uint32_t)strlen(wrong[i]), &f, &line) != FB_E_RECIPE || line != 2) { printf("LAYERS: a row that adds up to nothing is taken\n"); exit(1); }
}

int main(int argc, char **argv)
{
    const int rounds = argc > 1 ? atoi(argv[1]) : 2000;
    tables(); layers();
    for (round_no = 0; round_no < rounds; round_no++) { crx(); tile(); block(); }
    printf("armtest: %d rounds, all 10 loops the same as in C\n", rounds);
    return 0;
}
