/*
 * lab.c - Filmback's engine, for the film maker's web page.
 *
 * Nothing about a film is worked out a second time for the page. This file calls the
 * functions the camera calls: the same recipe reader, the same film, the same grain, the
 * same glow. A raw from an EOS R is developed by the very same fb_develop(), dot for dot.
 * The camera itself, with its screen, is in cam.c.
 *
 * The page sees plain functions that take addresses. All memory comes from lab_room(),
 * which is one big piece that starts over with lab_clear().
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app/app.h"
#include "../engine/fb_int.h"

#define PAGE __attribute__((visibility("default")))

/* ------------------------------------------------------------- memory */

extern uint8_t __heap_base;
static uintptr_t used, kept_up_to;

PAGE void *lab_room(uint32_t n)
{
    uintptr_t at, end = (uintptr_t)__builtin_wasm_memory_size(0) << 16;
    if (!used) used = (uintptr_t)&__heap_base;
    at = (used + 63) & ~(uintptr_t)63;
    if (at + n > end && __builtin_wasm_memory_grow(0, ((at + n - end) >> 16) + 1) == (size_t)-1) return NULL;
    used = at + n;
    return (void *)at;
}
PAGE void lab_keep(void) { kept_up_to = used; }       /* what is there now stays */
PAGE void lab_clear(void) { if (kept_up_to) used = kept_up_to; }

/* ------------------------------------------------- what every camera's engine answers
 *
 * The Film Lab in au12/Filmback talks to the engines of all cameras in the same words. The
 * list is in its docs/film-lab.md, and its lab/test.mjs tries them. Whoever changes what
 * one of these functions means or takes, counts lab_api() up. */

PAGE int lab_api(void) { return 1; }
PAGE int lab_wide(int size) { return size == FB_FULL ? FB_FULL_W : size == FB_PHONE ? FB_PHONE_W : 0; }    /* the longer side of a print; 0: no such size */
PAGE uint32_t lab_print_room(int size) { return size == FB_FULL ? 60000000 : 8000000; }                    /* what the largest print may need */
/* The grain that the camera gives a photo. KEY in app/rolls.c */
PAGE uint32_t lab_seed(int folder, int number, int adobe) { (void)adobe; return (uint32_t)folder * 10000u + (uint32_t)number; }

/* ------------------------------------------------------------- the film */

static fb_film the_film;
static fb_tables tables __attribute__((aligned(32)));
#define N 33
static float cube_in[N * N * N * 3], cube[N * N * N * 3];
static float step_of[256];              /* how much a step of grain shows at each brightness */

/* A finished picture, back on the engine's scale: which light made this
 * brightness on a plain print, and what brightness any light makes. */
static int16_t scale_of[256]; static uint8_t print_of[FB_E_MAX + 1]; static uint32_t light_of[256];

static void plain_print(void)
{
    static fb_film plain; static fb_tables t __attribute__((aligned(32))); int i, e, line; static const char text[] = "NAME Plain\n";
    if (scale_of[255] || fb_film_parse(text, sizeof text - 1, &plain, &line) || fb_film_bake(&plain, fb_matrix_r, FB_FULL_W, &t)) return;
    for (e = 0; e <= FB_E_MAX; e++) print_of[e] = (uint8_t)FB_CLAMP((t.tone[e + FB_TONE_LO] + 1024 + 4) >> 3, 0, 255);
    for (i = e = 0; i < 256; i++) {
        int first;
        while (e < FB_E_MAX && print_of[e] < i) e++;
        for (first = e; e < FB_E_MAX && print_of[e + 1] == i; e++) { }
        scale_of[i] = (int16_t)(i == 0 ? FB_E_ZERO : i == 255 ? first : (first + e) / 2);
        light_of[i] = (uint32_t)((fb_exp2f((float)(scale_of[i] - FB_E_ZERO) * (1.0f / FB_E_STOP)) - 1.0f) * (65536.0f / FB_E_KNEE));
    }
}

/* 0, or the number of the line with the mistake; -1: it has no name. */
PAGE int lab_film(const char *text, uint32_t n)
{
    int line = 0, r, g, b, i; float *c = cube_in;
    if (fb_film_parse(text, n, &the_film, &line)) return line ? line : -1;
    if (fb_film_bake(&the_film, fb_matrix_r, FB_FULL_W, &tables)) return -1;
    plain_print();
    if (cube_in[3] == 0) for (b = 0; b < N; b++) for (g = 0; g < N; g++) for (r = 0; r < N; r++, c += 3) {
        c[0] = (float)r * 255.0f / (N - 1); c[1] = (float)g * 255.0f / (N - 1); c[2] = (float)b * 255.0f / (N - 1);
    }
    fb_film_look(&the_film, cube_in, N * N * N, cube);
    for (i = 0; i < 256; i++) step_of[i] = 0;
    for (i = 8; i < FB_TONE_N - 8; i++) {
        int y = (tables.tone[i] >> 3) + 128; float s = (float)(tables.tone[i + 8] - tables.tone[i - 8]) / 128.0f;
        if (y >= 0 && y < 256 && s > step_of[y]) step_of[y] = s;
    }
    return 0;
}

/* From a plain print to this film. in, out: red, green, blue, anything. */
PAGE void lab_colors(const uint8_t *in, uint8_t *out, uint32_t n)
{
    static const float k = (N - 1) / 255.0f;
    for (; n--; in += 4, out += 4) {
        float r = in[0] * k, g = in[1] * k, b = in[2] * k; int i = (int)r, j = (int)g, l = (int)b, c; const float *p;
        if (i > N - 2) i = N - 2;
        if (j > N - 2) j = N - 2;
        if (l > N - 2) l = N - 2;
        r -= (float)i; g -= (float)j; b -= (float)l;
        p = cube + ((l * N + j) * N + i) * 3;
        for (c = 0; c < 3; c++, p++) {
            float a0 = p[0] + (p[3] - p[0]) * r, a1 = p[N * 3] + (p[N * 3 + 3] - p[N * 3]) * r;
            const float *q = p + N * N * 3;
            float b0 = q[0] + (q[3] - q[0]) * r, b1 = q[N * 3] + (q[N * 3 + 3] - q[N * 3]) * r;
            a0 += (a1 - a0) * g; b0 += (b1 - b0) * g;
            out[c] = (uint8_t)(a0 + (b0 - a0) * b + 0.5f);
        }
        out[3] = 255;
    }
}

static int clamp8(float v) { return v < 0 ? 0 : v > 255.0f ? 255 : (int)(v + 0.5f); }

/* ---- glow and grain on a finished picture
 *
 * The picture is a whole print, or a part of one: x0, y0 say where on the
 * print it begins, and big how many dots of the print, of the 6720 along its
 * longer side, go into one of these. So a look through the loupe shows the
 * very grain and the very glow that this spot has on the print. */

/* The light in a plain print, for the glow: as the camera takes it from the
 * small picture in a raw. which: 0 for the photo, 1 for the page's own use. */
static uint8_t light_map[2][FB_GLOW_W * FB_GLOW_H]; static int lit_up[2], upright[2];
static const float cell = (float)FB_FULL_W / FB_GLOW_W;      /* dots of the print */

PAGE void lab_light(const uint8_t *px, int w, int h, float big, int which)
{
    static uint32_t sum[FB_GLOW_W * FB_GLOW_H], room[FB_GLOW_ROOM / 4]; static uint16_t cnt[FB_GLOW_W * FB_GLOW_H], white[FB_GLOW_W * FB_GLOW_H];
    uint8_t *map = light_map[which]; uint32_t hist[256]; int x, y, i, middle, turn = h > w, n = 0; float c;
    lit_up[which] = 0;
    if (!tables.has_glow) return;
    if (turn) { i = w; w = h; h = i; }
    c = cell / big; upright[which] = turn;
    memset(sum, 0, sizeof sum); memset(cnt, 0, sizeof cnt); memset(white, 0, sizeof white);
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        const uint8_t *p = px + (turn ? x * h + y : y * w + x) * 4;
        i = FB_MIN((int)(((float)y + 0.5f) / c), FB_GLOW_H - 1) * FB_GLOW_W + FB_MIN((int)(((float)x + 0.5f) / c), FB_GLOW_W - 1);
        sum[i] += light_of[p[0]] >> 3; cnt[i]++;                       /* its red is what glows */
        white[i] = (uint16_t)(white[i] + (p[0] >= print_of[1499]));
    }
    /* where there is no picture, or not enough of one, as bright as most of it */
    memset(hist, 0, sizeof hist);
    for (i = 0; i < FB_GLOW_W * FB_GLOW_H; i++) if (cnt[i]) {
        const int full = white[i] * 3 > cnt[i] * 2;         /* a raw holds more red than a print: 11/8 */
        map[i] = fb_glow_cell(sum[i] / cnt[i] * (full ? 11 : 8), full); hist[map[i]]++; n++;
    }
    for (middle = 0, x = 0; middle < 223 && x < n / 2; middle++) x += (int)hist[middle];
    for (i = 0; i < FB_GLOW_W * FB_GLOW_H; i++) if (!cnt[i]) map[i] = c < 1 && i ? map[i - 1] : (uint8_t)middle;
    lit_up[which] = fb_glow_make(&tables, map, 4096, room);
}

PAGE void lab_glow(uint8_t *px, int w, int h, float x0, float y0, float big, int which)
{
    const uint8_t *map = light_map[which]; const int W1 = FB_GLOW_W - 1, H1 = FB_GLOW_H - 1; int x, y, c, shift[3];
    if (!lit_up[which]) return;
    for (c = 0; c < 3; c++) shift[c] = tables.hal_tint[c] + FB_E_ZERO + FB_LIT_LOW - FB_GLOW_NONE;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        float u = (x0 + ((float)x + 0.5f) * big) / cell - 0.5f, v = (y0 + ((float)y + 0.5f) * big) / cell - 0.5f, g; int i, j, k; const uint8_t *m; uint8_t *p = px + (y * w + x) * 4;
        if (upright[which]) { g = u; u = v; v = g; }
        u = FB_CLAMP(u, 0, (float)W1 - 0.001f); v = FB_CLAMP(v, 0, (float)H1 - 0.001f);
        i = (int)u; j = (int)v; u -= (float)i; v -= (float)j; m = map + j * FB_GLOW_W + i;
        g = ((float)m[0] * (1 - u) + (float)m[1] * u) * (1 - v) + ((float)m[FB_GLOW_W] * (1 - u) + (float)m[FB_GLOW_W + 1] * u) * v;
        if (g < 2.0f) continue;
        for (c = 0; c < 3; c++) {
            int e = scale_of[p[c]];
            k = (int)(g * FB_GLOW_STEP) + shift[c] - e;
            if (k > 0) p[c] = print_of[FB_MIN(e + tables.lit[k >> 3], FB_E_MAX)];
        }
    }
}

/* Many dots of grain even each other out, as they do for the eye. x0, y0: whole
 * dots, no less than 0. */
PAGE void lab_grain(uint8_t *px, int w, int h, int x0, int y0, float big, uint32_t seed)
{
    enum { MOST = FB_FULL_W + 64, WIDE = 2048 };
    static uint16_t one[MOST / 16 + 1], two[MOST / 16 + 1], hue[MOST / 16 + 1], to[MOST]; static int32_t sum[WIDE], red[WIDE], blue[WIDE], cols[WIDE];
    const uint8_t *g = (const uint8_t *)tables.grain; int x, y, i, top = -1, past, rows;
    if (!tables.has_grain || x0 < 0 || y0 < 0 || w > WIDE) return;
    /* which of these does each dot along a row of the print go into? */
    past = FB_MIN(x0 + (int)((float)w * big), MOST - 16);
    memset(cols, 0, sizeof cols);
    for (x = x0; x < past; x++) { to[x] = (uint16_t)FB_MIN((int)(((float)(x - x0) + 0.5f) / big), w - 1); cols[to[x]]++; }
    for (y = 0; y < h; y++, px += w * 4) {
        int Y = y0 + (int)((float)y * big), end = FB_MAX(y0 + (int)((float)(y + 1) * big), Y + 1);
        memset(sum, 0, (size_t)w * 4); memset(red, 0, (size_t)w * 4); memset(blue, 0, (size_t)w * 4);
        for (rows = end - Y; Y < end; Y++) {
            if (Y >> 3 != top) { top = Y >> 3; fb_grain_row((uint32_t)top, seed, (past + 15) >> 4, one, two, hue); }
            for (i = x0 >> 4, x = x0; x < past; i++) {
                static const uint8_t place[16] = { 0, 2, 1, 3, 4, 6, 5, 7, 8, 10, 9, 11, 12, 14, 13, 15 };
                const uint8_t *a = g + one[i] * 4 + (Y & 7) * 16, *b = g + two[i] * 4 - (Y & 7) * 16; const uint32_t *t = tables.tint + hue[i] + (Y >> 1 & 3) * 16; int stop = FB_MIN((i + 1) << 4, past), q = x;
                for (; x < stop; x++) sum[to[x]] += a[place[x & 15]] + b[place[x & 15]] - 128;
                if (!the_film.bw) for (x = q; x < stop; x++) { uint32_t c = t[x >> 1 & 7]; int l = (int16_t)c; red[to[x]] += (int)(c - (uint32_t)l) >> 16; blue[to[x]] += l; }
            }
        }
        for (x = 0; x < w; x++) {
            uint8_t *p = px + x * 4; float k = 1.0f / (float)(FB_MAX(cols[x], 1) * rows), l, r, u;
            /* the brightness of the dot says how much a step shows, for all three */
            k *= step_of[(77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8];
            l = (float)sum[x] * 2.0f * k; r = (float)red[x] * k * (1.0f / 16); u = (float)blue[x] * k * (1.0f / 16);
            p[0] = (uint8_t)clamp8((float)p[0] + l + r); p[1] = (uint8_t)clamp8((float)p[1] + l); p[2] = (uint8_t)clamp8((float)p[2] + l + u);
        }
    }
}

/* ---- what the camera's settings do, on a finished picture */

/* How bright the whole is: what "Even out brightness" would add, 1/100 stop. */
PAGE int lab_meter(const uint8_t *px, int w, int h)
{
    static uint32_t hist[64]; int x, y, dx = FB_MAX(w / 384, 1), dy = FB_MAX(h / 256, 1);
    plain_print();
    memset(hist, 0, sizeof hist);
    for (y = h / 32; y < h - h / 32; y += dy) for (x = w / 32; x < w - w / 32; x += dx) {
        const uint8_t *p = px + (y * w + x) * 4; int e = scale_of[(77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8];
        hist[FB_CLAMP(e, 0, FB_E_MAX) >> 5] += x > w / 4 && x < w * 3 / 4 && y > h / 4 && y < h * 25 / 32 ? 2 : 1;
    }
    return fb_meter(hist, 0);
}

/* Lighter or darker, before the film sees it. */
PAGE void lab_lighter(uint8_t *px, uint32_t n, int ev)
{
    uint8_t to[256]; int i, add = ev * FB_E_STOP / 100;
    if (!add) return;
    plain_print();
    for (i = 0; i < 256; i++) to[i] = i ? print_of[FB_CLAMP(scale_of[i] + add, 0, FB_E_MAX)] : 0;
    for (; n--; px += 4) { px[0] = to[px[0]]; px[1] = to[px[1]]; px[2] = to[px[2]]; }
}

/* The date, burned in like the camera burns it in. pw, ph: the whole print, as
 * wide as the camera was held upright; turned: the raw's orientation. */
PAGE void lab_stamp(uint8_t *px, int w, int h, float x0, float y0, float big, int pw, int ph, int style, const char *date, int turned)
{
    static fb_stamp s; static uint32_t room[4096]; static char is[20]; static int now[3]; int x, y, c, m;
    if (!style || turned > 8) return;
    if (now[0] != style || now[1] != pw || now[2] != ph || memcmp(is, date, 10)) {
        memcpy(is, date, 10); now[1] = pw; now[2] = ph;
        now[0] = fb_stamp_make(&s, style, date, pw, ph, room) ? style : 0;
        if (!now[0]) return;
    }
    plain_print();
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        int u = (int)(x0 + ((float)x + 0.5f) * big), v = (int)(y0 + ((float)y + 0.5f) * big), t; uint8_t *p = px + (y * w + x) * 4;
        if (turned == 6) { t = u; u = v; v = ph - 1 - t; }
        else if (turned == 8) { t = u; u = pw - 1 - v; v = t; }
        else if (turned == 3) { u = pw - 1 - u; v = ph - 1 - v; }
        if ((m = fb_stamp_at(&s, u, v)) > 2) for (c = 0; c < 3; c++) p[c] = print_of[fb_stamp_add(scale_of[p[c]], s.e[c][m], tables.lit)];
    }
}

/* ------------------------------------------- a raw, as the camera does it */

static const uint8_t *raw_at; static uint32_t raw_size;
static uint8_t *to_at; static uint32_t to_room;

static void io_start(void *ctx, fb_job *j)
{
    (void)ctx;
    j->got = -1;
    if (j->write) {
        if (j->off + j->len <= to_room) { memcpy(to_at + j->off, j->buf, j->len); j->got = (int32_t)j->len; }
    } else if (j->off < raw_size) {
        uint32_t n = FB_MIN(j->len, raw_size - j->off);
        memcpy(j->buf, raw_at + j->off, n); j->got = (int32_t)n;
    } else j->got = 0;
}
static void io_finish(void *ctx, fb_job *j) { (void)ctx; (void)j; }
static int io_tick(void *ctx, int done, int total) { (void)ctx; (void)done; (void)total; return 0; }
static fb_result last; static fb_opts opts;

/* The camera's settings. ev: 1/100 stop; size: FB_FULL, FB_PHONE. */
PAGE void lab_opts(int ev, int wb, int even, int no_grain, int no_glow, int stamp, int size)
{
    memset(&opts, 0, sizeof opts);
    opts.ev = (int16_t)ev; opts.wb = (uint8_t)wb; opts.auto_ev = (uint8_t)even;
    opts.no_grain = (uint8_t)no_grain; opts.no_glow = (uint8_t)no_glow; opts.stamp = (uint8_t)stamp; opts.size = (uint8_t)size;
}

static int bench(fb_work *w) { w->len = FB_MAX(fb_need(), 2u << 20); return (w->mem = lab_room(w->len)) != NULL; }

/* The size of the print, or minus what went wrong. */
PAGE int lab_develop(const uint8_t *raw, uint32_t n, uint8_t *print, uint32_t room, int quality, uint32_t seed)
{
    fb_work w; fb_opts o = opts; int rc; static const fb_io io = { NULL, io_start, io_finish, io_tick };
    raw_at = raw; raw_size = n; to_at = print; to_room = room;
    if (!bench(&w)) return -FB_E_MEMORY;
    o.quality = (uint8_t)quality; o.seed = seed; o.software = "Filmback " VERSION; o.note = the_film.name;
    if (o.size == FB_PHONE && fb_film_grain(&the_film, FB_PHONE_W, &tables, w.mem)) return -FB_E_RECIPE;      /* grain is made for prints of one size */
    rc = fb_develop(&w, &io, &tables, &o, &last);
    if (o.size == FB_PHONE && fb_film_grain(&the_film, FB_FULL_W, &tables, w.mem)) return -FB_E_RECIPE;
    return rc ? -rc : (int)last.bytes;
}
PAGE const char *lab_error(int code) { return fb_error(code); }

/* A small picture of a raw for the contact sheet, as the camera's own is made: red, green,
 * blue, at most side x side, turned as the camera was held. 0, or what went wrong. */
static int looked_w, looked_h;
PAGE int lab_look(const uint8_t *raw, uint32_t n, uint8_t *px, int side)
{
    fb_work k; fb_neg neg; fb_seen seen; fb_pic pic; fb_opts o = opts; const fb_part all = { 0, 0, 65536, 65536 }; uint32_t *q = (uint32_t *)(void *)px; int i, rc, turned; static const fb_io io = { NULL, io_start, io_finish, io_tick };
    raw_at = raw; raw_size = n; to_room = 0;
    memset(&neg, 0, sizeof neg); neg.w = 4;
    if (!bench(&k) || !(neg.dots = lab_room(1620 * 1080 / 16 * 4))) return FB_E_MEMORY;
    if ((rc = fb_negative(&k, &io, &last.raw, &neg, 1, &seen)) != FB_OK) return rc;
    turned = seen.orientation == 6 || seen.orientation == 8;
    pic.w = turned ? neg.h : neg.w; pic.h = turned ? neg.w : neg.h;
    if (pic.w > pic.h) { pic.h = (pic.h * side + pic.w / 2) / pic.w; pic.w = side; } else { pic.w = (pic.w * side + pic.h / 2) / pic.h; pic.h = side; }
    pic.pitch = looked_w = pic.w; looked_h = pic.h; pic.at = q;
    if (k.len < FB_SHOW_ROOM) return FB_E_MEMORY;
    rc = fb_show(&tables, &neg, &seen, &o, &all, &pic, k.mem);
    for (i = 0; !rc && i < pic.w * pic.h; i++) q[i] = (q[i] & 0xFF00FF00u) | (q[i] >> 16 & 255) | (q[i] & 255) << 16;
    return rc;
}
PAGE int lab_looked_w(void) { return looked_w; }
PAGE int lab_looked_h(void) { return looked_h; }

/* About the raw that was last looked at or developed. */
PAGE int lab_turned(void) { return last.raw.orientation; }
PAGE const char *lab_date(void) { return last.raw.date; }

/* ------------------------------------------------------ the cartridge */

/* Its label rolled out flat, once around, by the camera's own can.c. The left edge is its
 * back, the middle its front. lab_film() first. */
PAGE int lab_label(uint8_t *px, int wide, int tall)
{
    void *room = lab_room(can_label_room(wide, tall));
    if (!room) return 0;
    can_label(&the_film, px, wide, tall, room);
    return 1;
}
