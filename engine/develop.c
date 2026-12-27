/*
 * develop.c - one frame, start to finish.
 *
 *   read the front of the file -> look at the small raw: how bright is the
 *   photo, where are its lights -> then, sixteen rows at a time: unpack,
 *   render, write -> at the end the header once more, with a thumbnail.
 *
 * The raw is only ever read. Everything the engine keeps is in the memory
 * the caller gave it.
 *
 * A row of a large print is far more than the processor's cache holds. So it goes
 * two pieces at a time through a small block: what they need of twenty rows is
 * brought there, rendered, and coded, while it is at hand.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"
#include "exif.h"

#define GROUP 2                         /* pieces rendered before they are coded */
#define ROWS  20                        /* a piece needs four more than it has */
#define MOST_ROWS (16 * FB_LESS_MOST + FB_LESS_MORE)    /* and one of a smaller print needs this many of the raw's */
#define SLACK 8192                      /* more than one group can take, with a mark */
#define OUTS  2                         /* one is filled while the card takes the other */
#define MAX_MCU (FB_MAX_W / 16 + 1)
#define MAX_ROWS 300

/* A finished 16 x 16 piece of the picture, ready for the coder. */
typedef struct { int16_t y[256], c[128]; } piece;

/* A small copy of the picture, put together from the averages of 8 x 8
 * samples that the coder works out anyway. */
typedef struct {
    int      w, h;
    uint8_t  *y, *c[2];
    uint32_t sum[FB_THUMB_W], sumc[2][FB_THUMB_W / 2];          /* count << 16 | total */
} view;

typedef struct {
    /* the small, busy things first and together */
    fb_tile   tile;
    fb_block  ql, qc;                   /* one for brightness, one for color */
    fb_codes  code[4];
    fb_out    out;
    int       dc[3];
    piece     piece[GROUP] __attribute__((aligned(32)));
    uint16_t  block[MOST_ROWS * FB_STRIDE] __attribute__((aligned(32)));

    uint16_t  chan[3][FB_CHAN_N];       /* raw sample -> working scale    */
    const uint16_t *table[4];           /* for each of a group of four, as it lies in the raw */
    uint16_t  kept[FB_LESS_MORE][FB_MAX_W + 112] __attribute__((aligned(32)));      /* the last rows of the strip above, cleaned; four for a full print */
    uint32_t  gline[MAX_MCU * 16], cline[MAX_MCU * 16], spare[32];
    uint32_t  no_grain[64];
    uint16_t  grain[2][3][MAX_MCU];     /* for each half and layer: where a tile's grain begins */
    int       grainy, shines[3];        /* is there any? and any glow along each of these lines? */
    fb_clean  clean_up;
    int16_t   dcs[2][MAX_MCU * 2], dcc[2][MAX_MCU];
    int16_t   shine[3][MAX_MCU * 2 + 3];                /* the glow along the lines between the tiles */
    uint32_t  cross[MAX_MCU * 2 + 3];
    uint32_t  hue[3][MAX_MCU * 2 + 3], hue_cross[MAX_MCU * 2 + 3];      /* and the small raw's colors there */
    uint8_t   glow[FB_GLOW_W * FB_GLOW_H];
    view      view;                     /* for the print's header */
    uint8_t   small[FB_THUMB_W * FB_THUMB_H * 3 / 2];
    uint8_t   thumb[FB_THUMB_MAX];

    const fb_io *io; const fb_tables *t; const fb_opts *o; fb_result *r;
    const fb_pack *pack; fb_crx crx;
    fb_neg   *neg;                      /* not a print but this; see fb_dots() */
    fb_light  light;
    fb_stamp  stamp; int stamped;
    int       by, pw, ph;               /* so many samples across and down make a dot; and the print's size */
    int       cols, rows, my;
    struct { int odd, at; } row[MOST_ROWS];             /* the block's rows: which kind, and where their lines are */
    uint8_t  *outs; uint32_t chunk;     /* the buffers for the file, and how large the pieces are that go to the card */
    fb_job    write[OUTS]; int cur; uint32_t file_off; int write_failed;
    uint32_t  head;                     /* bytes before the picture data  */
    int       every, until, mark;       /* pieces from mark to mark, how many until the next, and which */
    uint32_t  row_at[MAX_ROWS];         /* where in the file each row begins */
} work;

uint32_t fb_need(void) { return ((sizeof(work) + 63) & ~63u) + ((FB_HUE_ROOM + 63) & ~63u) + 2048u * 1024; }

/* -------------------------------------------------------------- output */

static uint8_t *out_buf(const work *k, int i) { return k->outs + (uint32_t)i * (k->chunk + SLACK); }

static void wait_for(work *k, int i)
{
    fb_job *j = &k->write[i];
    if (!j->len) return;
    k->io->finish(k->io->ctx, j);
    if (j->got != (int32_t)j->len) k->write_failed = 1;
    j->len = 0;
}

static void send(work *k, uint32_t n)
{
    fb_job *j = &k->write[k->cur]; const uint8_t *from = out_buf(k, k->cur); uint8_t *to; const uint32_t more = (uint32_t)(k->out.p - from) - n;
    j->file = FB_FILE_PRINT; j->write = 1; j->buf = out_buf(k, k->cur);
    j->off = k->file_off; j->len = n; j->got = 0; j->busy = 0;
    k->cur = k->cur + 1 == OUTS ? 0 : k->cur + 1;
    wait_for(k, k->cur);
    to = out_buf(k, k->cur);
    memcpy(to, from + n, more);
    k->out.p = to + more;
    k->file_off += n;
    k->io->start(k->io->ctx, j);
}

static void drain(work *k) { int i; for (i = 0; i < OUTS; i++) wait_for(k, (k->cur + i) % OUTS); }

/* ------------------------------------------------------- the thumbnail */

/* One finished row, and the ones up to the next if the picture has fewer
 * pieces than the copy has rows. */
static void view_out(uint8_t *q, uint32_t *sum, int w, int rows)
{
    int x;
    for (x = 0; x < w; x++) {
        uint32_t n = sum[x] >> 16, t = sum[x] & 0xFFFF;
        q[x] = n ? (uint8_t)FB_MIN(t / (n * 8), 255u) : x ? q[x - 1] : 0;
        sum[x] = 0;
    }
    for (; rows > 1; rows--, q += w) memcpy(q + w, q, (size_t)w);
}

/* Adds n averages to a row of w sums. Which one goes where is counted, not
 * divided: dividing is slow. */
static void view_add(uint32_t *sum, int w, const int16_t *dc, int n, int q)
{
    int x, at = 0, over = 0;
    for (x = 0; x < n; x++) {
        /* more of them than a sum can hold: the first ones will do */
        if (sum[at] < 24u << 16) sum[at] += (uint32_t)FB_CLAMP(dc[x] * q + 1024, 0, 2047) + 0x10000u;
        for (over += w; over >= n; over -= n) at++;
    }
}

/* Adds a row of pieces to the small copy. */
static void view_row(const work *k, view *v, int my, int cols, int rows)
{
    int half, c, w = v->w, h = v->h, ty, next;
    for (half = 0; half < 2; half++) {
        int by = my * 2 + half;
        ty = by * h / (rows * 2); next = (by + 1) * h / (rows * 2);
        view_add(v->sum, w, k->dcs[half], cols * 2, k->ql.q[0]);
        if (next > ty) view_out(v->y + ty * w, v->sum, w, next - ty);
    }
    w /= 2; h /= 2;
    ty = my * h / rows; next = (my + 1) * h / rows;
    for (c = 0; c < 2; c++) {
        view_add(v->sumc[c], w, k->dcc[c], cols, k->qc.q[0]);
        if (next > ty) view_out(v->c[c] + ty * w, v->sumc[c], w, next - ty);
    }
}

/* ------------------------------------------------------- into the block */

/* n samples of a raw row, from two lines of colors that lie beside each other. */
static FB_RENDER void fetch(uint16_t *o, const uint16_t *a, const uint16_t *b, int n, const uint16_t *ta, const uint16_t *tb)
{
    for (; n > 0; n -= 2, o += 2) { const uint32_t v = *a++, w = *b++; o[0] = FB_CHAN(ta, v); o[1] = FB_CHAN(tb, w); }
}

/* The same one by one: over a seam between two tiles, and beyond the picture's
 * edge, where what is inside stands in, as in a mirror. */
static FB_RENDER void fetch_slowly(const work *k, uint16_t *o, int x, int line, int odd, int n)
{
    const fb_pack *p = k->pack;
    for (; n > 0; n--, x++, o++) {
        const int c = x < 0 ? -x : x >= p->w ? 2 * (p->w - 1) - x : x, t = c / p->tile_w, at = odd * 2 + (c & 1); const uint32_t v = fb_crx_from(&k->crx, t, at, line)[(c - k->crx.tile[t].x) >> 1];
        *o = FB_CHAN(k->table[at], v);
    }
}

/* The next columns for the block: n of them from x on, in the raw; y is its first row. */
static FB_RENDER void fetch_block(work *k, uint16_t *b, int x, int y, int n, int rows)
{
    const fb_pack *p = k->pack; const int t = x < 0 ? 0 : x / p->tile_w, tx = k->crx.tile[t].x, inside = x >= 0 && x + n <= p->w && x + n <= tx + k->crx.tile[t].w * 2, px = x - p->left; int i;
    const int had = k->my < 0 ? 0 : k->by > 1 ? FB_LESS_MORE : 4, before = k->by > 1 ? 16 * k->by - FB_LESS_FROM(k->by) : 16;
    for (i = had; i < rows; i++) {
        uint16_t *o = b + i * FB_STRIDE; const int odd = k->row[i].odd, at = k->row[i].at;
        if (inside) {
            const int a = odd * 2 + (x & 1), c = a ^ 1;
            fetch(o, fb_crx_from(&k->crx, t, a, at) + ((x - tx) >> 1), fb_crx_from(&k->crx, t, c, at) + ((x + 1 - tx) >> 1), n, k->table[a], k->table[c]);
        } else fetch_slowly(k, o, x, at, odd, n);
        if (k->stamped) fb_stamp_row(&k->stamp, o, px, y + i - p->top, n, k->t->lit);
    }
    /* the first rows were in the strip above, and any hot pixels in them are gone already */
    for (i = 0; i < had; i++) memcpy(b + i * FB_STRIDE, k->kept[i] + px + before, (size_t)n * 2);
}

/* All that a piece of a smaller print is made of. y: the first row, in the raw. What the piece on the
 * left and the strip above have cleaned already comes from there. */
static FB_RENDER void fetch_less(work *k, int mx, int y)
{
    const int n = 16 * k->by, all = n + FB_LESS_MORE, x = k->pack->left + FB_LESS_FROM(k->by) + mx * n; uint16_t *b = k->block; int i, u, v;
    if (mx < 0) fetch_block(k, b, x, y, FB_LESS_MORE, all);
    else for (i = 0; i < all; i++) memcpy(b + i * FB_STRIDE, b + i * FB_STRIDE + n, FB_LESS_MORE * 2);
    fetch_block(k, b + FB_LESS_MORE, x + FB_LESS_MORE, y, n, all);
    for (v = 0; v < n; v += 16) for (u = 0; u < n; u += 16) fb_spots(b + (v + 4) * FB_STRIDE + u + 4, &k->clean_up);
    for (i = 0; i < FB_LESS_MORE; i++) memcpy(k->kept[i] + (mx + 1) * n, b + (n + i) * FB_STRIDE, (size_t)all * 2);
}

/* ------------------------------------------------- a row of the picture */

/* What green has made, as dots of a negative instead of a print. */
static FB_RENDER void keep_dots(const work *k, int mx, int up)
{
    const int x0 = mx * 16 - k->neg->left, y0 = k->my * 16 + up * 8 - k->neg->top, wide = FB_MIN(k->neg->w - x0, 16) / 2, high = FB_MIN(k->neg->h - y0, 8) / 2; int x, y;
    if (x0 < 0 || y0 < 0) return;
    for (y = 0; y < high; y++) {
        const uint32_t *p = k->tile.chroma + y * 10, *g = k->tile.green + y * 18; fb_dot *o = k->neg->dots + (y0 + y * 2) * k->neg->w + x0;
        for (x = 0; x < wide; x++, p++, g++, o += 2) {
            /* the colors in the middle of the group, as fb_tile_render_c takes them */
            const uint32_t z = (p[1] + p[10]) * 3 + p[0] + p[11] + ((p[0] & 0xFFFF0000u) | (p[11] & 0xFFFF)) * 8, a = g[0], b = g[9]; const int r = ((int32_t)z >> 22) + 512, l = ((int16_t)z >> 6) + 512;
            const uint32_t c = (uint32_t)FB_CLAMP(r, 0, 1023) << 10 | (uint32_t)FB_CLAMP(l, 0, 1023);
            o[0] = (a & 0xFFF) << 20 | c; o[1] = (a >> 16 & 0xFFF) << 20 | c;
            o[k->neg->w] = (b & 0xFFF) << 20 | c; o[k->neg->w + 1] = (b >> 16 & 0xFFF) << 20 | c;
        }
    }
}

/* Raw samples to finished pieces, from m0 up to m1. Row -1 and piece -1 are
 * only made for what they leave to their neighbors. at: where the first one begins
 * in the block. */
static FB_RENDER void render_pieces(work *k, uint16_t *at, int m0, int m1)
{
    fb_tile *tl = &k->tile; const fb_tables *t = k->t; piece *pc = k->piece; int mx, up;
    for (mx = m0; mx < m1; mx++, pc++, at += 16) {
        tl->gline = mx < 0 ? k->spare : k->gline + mx * 16;
        tl->cline = mx < 0 ? k->spare + 16 : k->cline + mx * 16;
        if (k->by == 1) fb_spots(at + 2 * FB_STRIDE + 4, &k->clean_up);         /* a little ahead: green looks at its neighbors */
        for (up = 0; up < 2; up++) {
            if (k->by == 1) fb_tile_green(tl, at + up * 8 * FB_STRIDE, up);
            else fb_tile_less(tl, at + up * 8 * k->by * FB_STRIDE, up, k->by);
            if (k->shines[up] | k->shines[up + 1]) fb_glow_tile(tl, up, t, k->shine[up] + 2 * mx + 2, k->shine[up + 1] + 2 * mx + 2);
            fb_calm(tl, up, &k->clean_up, k->light.hue ? k->hue[up] + 2 * mx + 2 : NULL, k->hue[up + 1] + 2 * mx + 2);
            if (mx < 0 || k->my < 0) continue;
            if (k->neg) { keep_dots(k, mx, up); continue; }
            tl->y = pc->y + up * 128; tl->c = pc->c + up * 64;
            if (k->grainy) fb_tile_render(tl, t->grain[0] + k->grain[up][0][mx], t->grain[0] + k->grain[up][1][mx], t->tint + k->grain[up][2][mx]);
            else fb_tile_render(tl, k->no_grain, k->no_grain + 7 * 4, k->no_grain);
        }
    }
}

/* And into the file. pc: the first of them. */
static FB_PRINT int code_pieces(work *k, const piece *pc, int m0, int m1)
{
    int mx, i;
    for (mx = m0; mx < m1; mx++, pc++) {
        if (!k->until) {                                /* from a mark on it can be read by itself */
            fb_mark(&k->out, 0xD0 + k->mark);
            k->mark = (k->mark + 1) & 7; k->until = k->every;
            k->dc[0] = k->dc[1] = k->dc[2] = 0;
        }
        k->until--;
        if (!mx) k->row_at[k->my] = k->file_off + (uint32_t)(k->out.p - out_buf(k, k->cur));
        for (i = 0; i < 4; i++) {
            fb_dct(pc->y + (i & 1) * 8 + (i >> 1) * 128, &k->ql, 0);
            fb_huffman(&k->out, &k->ql, &k->dc[0], &k->code[0], &k->code[1]);
            k->dcs[i >> 1][mx * 2 + (i & 1)] = (int16_t)k->dc[0];
        }
        if (k->t->bw) fb_emit(&k->out, 0, 8);           /* two empty blocks */
        else for (i = 0; i < 2; i++) {
            fb_dct(pc->c + i * 8, &k->qc, k->qc.q[32] >= 8);
            fb_huffman(&k->out, &k->qc, &k->dc[1 + i], &k->code[2], &k->code[3]);
            k->dcc[i][mx] = (int16_t)k->dc[1 + i];
        }
    }
    if (k->out.p >= out_buf(k, k->cur) + k->chunk) {
        send(k, k->chunk);
        if (k->write_failed) return FB_E_WRITE;
    }
    return FB_OK;
}

/* A strip of 16 rows. Row -1 leaves the first two rows of green to the next one. */
static int strip(work *k)
{
    const fb_pack *p = k->pack; const int by = k->by, y = p->top + k->my * 16 * by + (by > 1 ? FB_LESS_FROM(by) : 0), cols = k->cols; uint16_t *b = k->block; int m0, m1, i, r, rc = FB_OK;
    for (i = 0; i < (by > 1 ? 16 * by + FB_LESS_MORE : ROWS); i++) {
        r = y + i;
        if (k->my < 0 && r < p->top - 16) r = p->top - 16 + (r & 1);    /* nobody needs the ones farther up */
        if (r < 0) r = r < -3 ? r & 1 : -r;
        if (r >= p->h) r = 2 * (p->h - 1) - r;
        k->row[i].odd = r & 1; k->row[i].at = (r >> 1) % k->crx.keep * k->crx.pitch;
    }
    for (i = 0; i < 2; i++) {
        /* two dots farther on, as is what green makes */
        if (k->light.map) {
            if (k->my < 0 && !i) k->shines[2] = fb_glow_line(k->glow, k->shine[2], k->cross, cols * 2 + 3, -14, k->ph);
            if (!i) { memcpy(k->shine[0], k->shine[2], sizeof k->shine[0]); k->shines[0] = k->shines[2]; }
            k->shines[i + 1] = fb_glow_line(k->glow, k->shine[i + 1], k->cross, cols * 2 + 3, k->my * 16 + i * 8 + 10, k->ph);
        }
        if (k->light.hue) {
            const uint32_t *hue = (const uint32_t *)(const void *)k->light.hue;
            if (!i) { if (k->my < 0) fb_hue_line(hue, k->hue[0], k->hue_cross, cols * 2 + 3, -16, k->ph); else memcpy(k->hue[0], k->hue[2], sizeof k->hue[0]); }
            fb_hue_line(hue, k->hue[i + 1], k->hue_cross, cols * 2 + 3, k->my * 16 + i * 8 + 8, k->ph);
        }
        if (k->grainy && k->my >= 0) fb_grain_row((uint32_t)(k->my * 2 + i), k->o->seed, cols, k->grain[i][0], k->grain[i][1], k->grain[i][2]);
    }
    if (by > 1) {
        for (m0 = -1; m0 < cols && !rc; m0++) {
            fetch_less(k, m0, y);
            render_pieces(k, b, m0, m0 + 1);
            if (k->my >= 0 && m0 >= 0) rc = code_pieces(k, k->piece, m0, m0 + 1);
            if ((m0 & 3) == 1 && k->io->tick(k->io->ctx, FB_MAX(k->my, 0), k->rows)) return FB_STOPPED;
        }
        return rc;
    }
    for (m0 = -1; m0 < cols && !rc; m0 = m1) {
        m1 = FB_MIN(m0 + GROUP, cols);
        /* the block holds three pieces' width; the last of the ones before is the first of these */
        if (m0 < 0) fetch_block(k, b, p->left - 16, y, 16, ROWS);
        else for (i = 0; i < ROWS; i++) fb_copy(b + i * FB_STRIDE, b + i * FB_STRIDE + GROUP * 16, 32);
        fetch_block(k, b + 16, p->left + m0 * 16 + 16, y, GROUP * 16, ROWS);
        render_pieces(k, b, m0, m1);
        for (i = 0; i < 4; i++) memcpy(k->kept[i] + m0 * 16 + 16, b + (16 + i) * FB_STRIDE, GROUP * 32 + (m1 == cols ? 32u : 0u));
        if (k->my >= 0 && !k->neg) rc = code_pieces(k, k->piece + (m0 < 0), FB_MAX(m0, 0), m1);
        if ((m0 & 15) == 1 && k->io->tick(k->io->ctx, FB_MAX(k->my, 0), k->rows)) return FB_STOPPED;
    }
    return rc;
}

/* ------------------------------------------------------------ develop */

/* How much the sensor's covered edge varies, in 1/16ths of a step: what it adds to every
 * picture by itself. lines: the first ones, unpacked. */
static uint32_t dark_noise(const fb_crx *c, const fb_pack *p, int lines, int iso)
{
    uint32_t n = 0, var = 0, s; int x, y, i;
    if (p->top < lines * 2 || p->left < 64) return (uint32_t)FB_CLAMP(iso, 400, 40000) * 8 / 100;       /* none to be seen: as much as usual */
    for (y = 2; y < lines; y++) for (i = 0; i < 4; i += 3) {
        const uint16_t *q = fb_crx_line(c, 0, i, y);
        for (x = 8; x < p->left / 2 - 12; x += 2, n++) { int d = FB_CLAMP((int)q[x] - (int)q[x + 1], -384, 384); var += (uint32_t)(d * d); }
    }
    /* the square root of 256 times half the difference's square */
    var = (uint32_t)(((uint64_t)var * 128) / FB_MAX(n, 1u));
    for (s = 16; s * s < var && s < 6144; s++) { }
    return s;
}

/* The top of the file: 512 bytes or a multiple. The rows' places are only known in the end. */
static void header(work *k, uint8_t *p, const uint8_t *thumb, uint32_t n)
{
    const int w = k->pw, h = k->ph; uint8_t *q = p + FB_EXIF; int i;
    fb_exif(p, &k->r->raw, k->o, w, h, thumb, n);
    /* where each row begins, so that a piece of the print can be shown in an instant */
    i = 24 + 4 * k->rows;
    q[0] = 0xFF; q[1] = 0xE9; q[2] = (uint8_t)((i - 2) >> 8); q[3] = (uint8_t)(i - 2);
    memcpy(q + 4, "Filmback rows\0\0", 16);
    q[20] = (uint8_t)k->every; q[21] = (uint8_t)(k->every >> 8); q[22] = (uint8_t)k->rows; q[23] = (uint8_t)(k->rows >> 8);
    for (i = 0; i < k->rows; i++) { const uint32_t v = k->row_at[i]; uint8_t *r = q + 24 + i * 4; r[0] = (uint8_t)v; r[1] = (uint8_t)(v >> 8); r[2] = (uint8_t)(v >> 16); r[3] = (uint8_t)(v >> 24); }
    q += 24 + 4 * k->rows;
    n = fb_jpeg_tables(q, &k->ql, &k->qc, w, h, k->every);
    k->head = ((uint32_t)(q - p) + n + 4 + 511) & ~511u;
    i = (int)(k->head - (uint32_t)(q - p) - n);         /* a comment fills it up */
    q[0] = 0xFF; q[1] = 0xFE; q[2] = (uint8_t)((i - 2) >> 8); q[3] = (uint8_t)(i - 2);
    memset(q + 4, ' ', (size_t)(i - 4));
    fb_jpeg_tables(q + i, &k->ql, &k->qc, w, h, k->every);
}

/* Everything between the raw and the working scale: which table for which
 * sample, and what to expect of the sensor. The first lines have to be there. */
static int to_scale(work *k, const int16_t *tone, uint32_t gain, uint32_t gr, uint32_t gb, int lines)
{
    static const uint8_t thr[10] = { 5, 7, 10, 16, 26, 40, 60, 85, 120, 150 };          /* ISO 100, 200, 400 ... */
    const fb_pack *p = k->pack; const fb_raw *raw = &k->r->raw; fb_result *r = k->r; const int small = p == &raw->small;
    const uint32_t lim = (uint32_t)(((uint64_t)fb_limit(gr, gb) * gain) >> 12), red = (uint32_t)(((uint64_t)gr * gain) >> 12), blue = (uint32_t)(((uint64_t)gb * gain) >> 12); int i;
    /* cfa says where red lies in the raw's groups of four; the photo has to begin with it */
    if (p->cfa != (p->left & 1) || (p->top & 1)) return FB_E_LAYOUT;
    r->noise = (uint16_t)dark_noise(&k->crx, p, lines, raw->iso);
    fb_channel_table(k->chan[0], r->black, r->white, red, lim);
    fb_channel_table(k->chan[1], r->black, r->white, gain, gain);
    fb_channel_table(k->chan[2], r->black, r->white, blue, lim);
    k->table[p->cfa] = k->chan[0]; k->table[p->cfa ^ 1] = k->table[p->cfa ^ 2] = k->chan[1]; k->table[p->cfa ^ 3] = k->chan[2];
    fb_clean_for(&k->clean_up, raw, tone, r->white - r->black, r->noise, gain, gr, gb, small ? 8 : k->by == 3 ? 5 : k->by * 2);
    for (i = 0; i < 9 && raw->iso > 100 << i; i++) { }
    k->tile.dir_thr = thr[small ? FB_MAX(i - 3, 0) : i] << 16;
    k->tile.clip_two = (uint32_t)(fb_e_of(gain << 4) - 32) << 17;
    return FB_OK;
}

/* All the strips, one after the other. line: how many lines are there already. */
static int strips(work *k, int line)
{
    const fb_pack *p = k->pack; fb_crx *c = &k->crx; const int down = k->by > 1 ? FB_LESS_FROM(k->by) + 16 * k->by + FB_LESS_MORE : ROWS; int rc;
    for (k->my = -1; k->my < k->rows; k->my++) {
        const int upto = FB_MIN(p->top + k->my * 16 * k->by + down, p->h) / 2;
        while (line < upto) {
            /* never so many that somebody else has to wait for long */
            int to = k->by > 1 ? FB_MIN(line + 8, upto) : upto;
            if (fb_crx_next(c, to - line, FB_MAX(k->my, 0), k->rows)) return FB_STOPPED;
            for (; line < to; line++) k->r->check = k->r->check * 31 + fb_crx_line(c, 0, 0, line)[c->tile[0].w / 2] + fb_crx_line(c, c->tiles - 1, 3, line)[c->tile[c->tiles - 1].w - 1];
        }
        if (c->failed) return FB_E_READ;
        rc = strip(k);
        if (rc) return rc;
        if (k->my >= 0 && !k->neg) view_row(k, &k->view, k->my, k->cols, k->rows);
    }
    /* did the numbers come out even? */
    for (; line * 2 < p->h; line++) if (fb_crx_next(c, 1, k->rows, k->rows)) return FB_STOPPED;
    k->r->stage = 4;
    return fb_crx_close(c);
}

int fb_develop(const fb_work *w, const fb_io *io, const fb_tables *t,
               const fb_opts *o, fb_result *r)
{
    work *k = (work *)(void *)w->mem; const uint32_t used = (sizeof(work) + 63) / 64 * 64; fb_work rest;
    fb_raw *raw = &r->raw; fb_tile *tl = &k->tile; const fb_pack *p;
    uint32_t gr, gb, gain; int rc, i, y, ev, glow;

    memset(r, 0, sizeof *r);
    if (w->len < fb_need()) return FB_E_MEMORY;
    memset(k, 0, sizeof *k);
    rest.mem = w->mem + used; rest.len = w->len - used;
    k->io = io; k->t = t; k->o = o; k->r = r;

    /* ---- what is it? */
    rc = fb_raw_open(&rest, io, raw);
    if (rc) return rc;
    p = k->pack = o->size == FB_PHONE ? &raw->small : &raw->full;
    k->by = o->size == FB_HALF ? 2 : o->size == FB_THIRD ? 3 : 1;
    k->pw = p->out_w / k->by; k->ph = p->out_h / k->by;
    k->cols = (k->pw + 15) / 16; k->rows = (k->ph + 15) / 16;
    if (!p->w || p->out_w > FB_MAX_W || k->rows > MAX_ROWS || k->pw < 256 || k->ph < 256) return FB_E_LAYOUT;
    fb_levels(raw, &r->black, &r->white);
    r->stage = 1;

    /* ---- brightness, color balance, glow */
    fb_balance(raw, o->wb ? t->wb : 0, &gr, &gb);
    ev = o->ev; glow = t->has_glow && !o->no_glow;
    if (p == &raw->full && raw->iso > 1600 && raw->small.w) {
        k->light.hue = (uint16_t *)(void *)rest.mem;
        rest.mem += (FB_HUE_ROOM + 63) & ~63u; rest.len -= (FB_HUE_ROOM + 63) & ~63u;
    }
    if (glow || o->auto_ev || k->light.hue) {
        k->light.gr = gr; k->light.gb = gb; k->light.map = glow ? k->glow : NULL;
        k->light.black = r->black; k->light.white = r->white;
        rc = fb_light_read(&k->light, io, raw, rest.mem, rest.len);
        if (rc == FB_E_LAYOUT) { k->light.map = NULL; k->light.hue = NULL; rc = FB_OK; }    /* no small raw that it knows: without, then */
        else if (rc) return rc;
        else if (o->auto_ev) ev += fb_meter(k->light.hist, raw->base);
    }
    r->ev = (int16_t)(ev - o->ev);
    gain = fb_all_light(ev, raw->base);
    if (k->light.hue) { fb_hue_make(k->light.hue, gain); fb_hue_cross(k->hue_cross, k->cols * 2 + 3, -16, 8, k->pw); }
    if (k->light.map && !fb_glow_make(t, k->glow, gain, rest.mem)) k->light.map = NULL;
    if (k->light.map) fb_glow_cross(k->cross, k->cols * 2 + 3, -14, 8, k->pw);
    k->stamped = o->stamp && fb_stamp_make(&k->stamp, o->stamp, raw->date, p->out_w, p->out_h, rest.mem);
    r->stage = 2;

    /* ---- the memory: a quarter of it for the file that is written */
    k->chunk = FB_CLAMP(rest.len / 8, 65536u, 1024u * 1024) & ~511u;
    k->outs = rest.mem;
    i = (int)(((k->chunk + SLACK) * OUTS + 63) & ~63u);
    rc = fb_crx_open(&k->crx, io, p, k->by > 1 ? MOST_ROWS / 2 : ROWS / 2, rest.mem + i, rest.len - (uint32_t)i);
    if (rc) return rc;
    r->stage = 3;

    /* ---- the first rows are the sensor's covered edge */
    rc = fb_crx_next(&k->crx, ROWS / 2, 0, k->rows);
    if (!rc) rc = to_scale(k, t->tone, gain, gr, gb, ROWS / 2);
    if (rc) return rc;

    /* ---- the print's header */
    fb_quant_init(&k->ql, fb_q_luma, o->quality ? o->quality : 92, t->sharp, k->pw * 256 / 4368);
    fb_quant_init(&k->qc, fb_q_chroma, o->quality ? o->quality : 92, 0, 256);
    fb_codes_init(&k->code[0], &k->code[1], 0); fb_codes_init(&k->code[2], &k->code[3], 1);
    k->every = k->cols > 128 && !(k->cols % 4) ? k->cols / 4 : k->cols;
    k->until = k->every;
    header(k, out_buf(k, 0), NULL, 0);
    k->out.p = out_buf(k, 0) + k->head; k->out.acc = 0; k->out.room = 32;
    k->view.w = FB_THUMB_W; k->view.h = FB_MIN((k->rows * FB_THUMB_W / k->cols) & ~1, FB_THUMB_H);
    k->view.y = k->small; k->view.c[0] = k->small + FB_THUMB_W * FB_THUMB_H;
    k->view.c[1] = k->view.c[0] + FB_THUMB_W * FB_THUMB_H / 4;

    /* ---- the picture */
    k->grainy = t->has_grain && !o->no_grain;
    tl->node = t->node; tl->tone = t->tone - (k->grainy ? 256 : 0);     /* two layers of 64, doubled */
    tl->axis_d = t->axis_d; tl->axis_g = t->axis_g;
    rc = strips(k, ROWS / 2);
    if (rc) { drain(k); return rc; }

    /* ---- finish: the last bits, then the header again with the thumbnail */
    fb_mark(&k->out, 0xD9);
    if (k->out.p > out_buf(k, k->cur)) send(k, (uint32_t)(k->out.p - out_buf(k, k->cur)));
    drain(k);
    r->bytes = k->file_off;
    if (k->write_failed) return FB_E_WRITE;
    if (!o->no_thumb) {
        const int ph = k->view.h; uint8_t *q = out_buf(k, k->cur); uint32_t n;
        for (y = ph; y < FB_THUMB_H; y++) memcpy(k->small + y * FB_THUMB_W, k->small + (ph - 1) * FB_THUMB_W, FB_THUMB_W);
        for (i = 0; i < 2; i++) for (y = ph / 2; y < FB_THUMB_H / 2; y++) {
            uint8_t *c = k->small + FB_THUMB_W * FB_THUMB_H + i * FB_THUMB_W * FB_THUMB_H / 4;
            memcpy(c + y * FB_THUMB_W / 2, c + (ph / 2 - 1) * FB_THUMB_W / 2, FB_THUMB_W / 2);
        }
        n = fb_thumbnail(k->small, ph, k->code, k->thumb, FB_THUMB_MAX);
        header(k, q, k->thumb, n);
        k->file_off = 0; k->out.p = q + k->head;
        send(k, k->head);
        drain(k);                       /* should this fail, the print is as good without */
    }
    r->stage = 5;
    return rc;
}

/* All the dots of the small raw as a negative, or a piece of them: what fb_develop() does
 * up to where the film would come. */
int fb_dots(const fb_work *w, const fb_io *io, const fb_raw *raw, fb_neg *neg)
{
    static fb_result r; work *k = (work *)(void *)w->mem; const uint32_t used = (sizeof(work) + 63) / 64 * 64; uint32_t gr, gb; int rc;
    if (w->len < fb_need()) return FB_E_MEMORY;
    memset(k, 0, sizeof *k); memset(&r, 0, sizeof r);
    r.raw = *raw; k->io = io; k->r = &r; k->neg = neg; k->pack = &r.raw.small;
    if (!k->pack->w || neg->left + neg->w > k->pack->out_w || neg->top + neg->h > k->pack->out_h || (neg->left | neg->top) & 15 || k->pack->out_w > FB_MAX_W) return FB_E_LAYOUT;
    k->by = 1; k->pw = k->pack->out_w; k->ph = k->pack->out_h;
    k->cols = (k->pack->out_w + 15) / 16; k->rows = (neg->top + neg->h + 15) / 16;
    fb_levels(raw, &r.black, &r.white);
    fb_balance(raw, 0, &gr, &gb);
    rc = fb_crx_open(&k->crx, io, k->pack, ROWS / 2, w->mem + used, w->len - used);
    if (rc) return rc;
    rc = fb_crx_next(&k->crx, ROWS / 2, 0, k->rows);
    if (!rc) rc = to_scale(k, NULL, 4096, gr, gb, ROWS / 2);
    return rc ? rc : strips(k, ROWS / 2);
}
