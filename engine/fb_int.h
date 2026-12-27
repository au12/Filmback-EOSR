/*
 * fb_int.h - shared by the files of the engine, and by nothing else.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FB_INT_H
#define FB_INT_H

#include "filmback.h"
#include <string.h>

#define FB_CLAMP(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define FB_MIN(a, b) ((a) < (b) ? (a) : (b))
#define FB_MAX(a, b) ((a) > (b) ? (a) : (b))

/* What runs for every piece of a picture lies side by side in memory, one
 * part for rendering and one for coding, so that each fits into the
 * processor's cache without its functions pushing each other out. The linker
 * scripts know these names. */
#ifdef __arm__
#define FB_RENDER __attribute__((noinline, section(".text.fb_render")))
#define FB_PRINT  __attribute__((noinline, section(".text.fb_print")))
#else
#define FB_RENDER
#define FB_PRINT
#endif

/* The working scale: 0..2047, close to logarithmic. 205 steps are one stop
 * of light; near black it straightens out so that noise stays small.
 *     E(L) = 64 + 205 * log2(1 + 128 L)       L = 1: green clips        */
#define FB_E_ZERO 64
#define FB_E_STOP 205
#define FB_E_KNEE 128

/* ---- the packed picture (crx.c) ---- */

#define FB_CRX_TILES 4                  /* side by side; the EOS R has two */

/* What the assembly needs of a stream. It knows this order. */
typedef struct {
    const uint8_t *p, *lim;             /*   0 : the next two bytes, and where this piece ends */
    uint32_t acc;                       /*   8 : bits waiting, from the top */
    int32_t  have;                      /*  12 : how many more than 16    */
    int32_t  k;                         /*  16 : bits that a code ends with */
} fb_bits;

/* One color of one tile, or one band of it. */
typedef struct {
    fb_bits   b;
    int32_t   s;                        /* how long the last flat stretch was */
    uint8_t  *buf;                      /* a piece of the file            */
    uint32_t  room, start, next, end;   /* its size; and where in the file */
    int       over;                     /* pieces made up past the end    */
    uint16_t *lines;                    /* this line and those above, with a sample more in front of each */
    int       pitch, turns, at;         /* from one to the next; how many; which comes next */
    int       w, y;
    int       round;                    /* half a step, where the last bits were rounded off; 0: they weren't */
    uint8_t   moves;                    /* the steps change from line to line */
    int       q, qk;
    uint8_t  *ks;                       /* bands of fine detail           */
    int32_t  *wide;
} fb_stream;

/* One color of a C-RAW on its way back from the wavelet. */
typedef struct { int w, h, y; int32_t *low, *even, *between, *fine[2]; } fb_level;
typedef struct { fb_stream *s; fb_level level[3]; uint8_t first, last; } fb_wave;

typedef struct {
    const fb_io   *io;
    const fb_pack *pack;
    int        tiles, zero, failed, bad;
    struct { uint16_t x, w; } tile[FB_CRX_TILES];       /* where it starts, in samples; how many of each color it has a line */
    fb_stream *s;
    fb_wave   *wave;
    uint16_t  *line[FB_CRX_TILES * 4];  /* each color of each tile: its lines take turns here */
    int        pitch, keep, y;          /* samples from one to the next; how many there are; how many were unpacked */
} fb_crx;

int  fb_crx_open(fb_crx *c, const fb_io *io, const fb_pack *p, int keep, uint8_t *mem, uint32_t len);
int  fb_crx_next(fb_crx *c, int n, int done, int total);        /* unpacks the next n lines of every color; the rest is for tick() */
int  fb_crx_close(fb_crx *c);           /* did it come out even? */
/* Line y of a color of a tile, one of the last c->keep. Colors: 0 and 1 are the two of
 * the raw's even rows, 2 and 3 those of the odd ones, from the left. In the file red comes
 * first and blue last wherever they lie; cfa is where red does. */
static inline const uint16_t *fb_crx_line(const fb_crx *c, int tile, int color, int y) { return c->line[tile * 4 + (color ^ c->pack->cfa)] + (y % c->keep) * c->pitch; }
static inline const uint16_t *fb_crx_from(const fb_crx *c, int tile, int color, int at) { return c->line[tile * 4 + (color ^ c->pack->cfa)] + at; }     /* the same, where at = y % c->keep * c->pitch: dividing is slow */

/* the loop that matters, in C and in ARM assembly */
int fb_crx_run_c(fb_bits *s, const uint16_t *up, uint16_t *to, int n);
int fb_crx_run_arm(fb_bits *s, const uint16_t *up, uint16_t *to, int n);

/* ---- a sample's way to the working scale (bake.c) ---- */

#define FB_CHAN_N 11776
#define FB_CHAN(t, v) (t)[(v) < 4096 ? (v) : 3584 + ((v) >> 3)]
void fb_channel_table(uint16_t *t, int black, int white, uint32_t gain_q12, uint32_t lim_q12);
int  fb_e_of(uint32_t lin_q16);
int  fb_stops(uint32_t x);

/* ---- rendering (tile.c) ---- */

#define FB_STRIDE 64                    /* samples a row in the block that is being worked on */
#define FB_MAX_W  6752                  /* the widest print */

/* Everything the tile code needs, in one place so that one register can
 * reach it. arm/tile.S knows the order: keep the two in step. */
typedef struct {
    const fb_node  *node;               /*   0 */
    const int16_t  *tone;               /*   4 */
    const uint32_t *axis_d;             /*   8 */
    const uint32_t *axis_g;             /*  12 */
    int32_t   dir_thr;                  /*  16 : how sure a direction must be, x65536 */
    uint32_t  clip_two;                 /*  20 : green nearly clipped above: level << 17 */
    uint32_t *gline;                    /*  24 : green rows kept from above, 16 words a tile */
    uint32_t *cline;                    /*  28 : and color rows          */
    int16_t  *y;                        /*  32 : out: brightness x8, 16 x 8 */
    int16_t  *c;                        /*  36 : out: Cb x8, 8 x 4, and Cr on its right */
    uint32_t  green[10 * 9];            /*  40 : 18 across, 10 down, in pairs */
    uint32_t  chroma[6 * 10];           /* 400 : (R-G) << 16 | (B-G)      */
    uint32_t  left[2][22];              /* 640 : columns kept from the left, for each half */
} fb_tile;

/* half: 0 for the upper 8 rows of a 16 x 16 piece of the print, 1 for the
 * lower. raw and y must be on 32-byte boundaries for the assembly, c on 16. */
void fb_tile_green_c(fb_tile *t, const uint16_t *raw, int half);
void fb_tile_render_c(fb_tile *t, const uint32_t *upper, const uint32_t *lower, const uint32_t *tint);
void fb_tile_green_arm(fb_tile *t, const uint16_t *raw, int half);
void fb_tile_render_arm(fb_tile *t, const uint32_t *upper, const uint32_t *lower, const uint32_t *tint);

/* ---- smaller prints from the full raw (less.c) ---- */
/* The part of the raw that a piece of such a print is made of: 16 x by samples across and down,
 * and FB_LESS_MORE. It begins FB_LESS_FROM(by) samples to the right of the piece and below it. */
#define FB_LESS_MOST 3
#define FB_LESS_MORE 8
#define FB_LESS_FROM(by) (2 * (by) - 2)
void fb_tile_less(fb_tile *t, const uint16_t *raw, int half, int by);

/* ---- hot pixels and specks of color (clean.c) ---- */

typedef struct {
    uint32_t over2[2];                  /* for fb_spot_look()             */
    uint16_t over[3];                   /* how far a hot pixel stands out: red, green, blue */
    uint16_t bright;                    /* above this none can            */
    uint16_t pull[32];                  /* for fb_tile_calm(), at each 64th of the scale; 0: leave it */
    uint16_t hold[32];                  /* for fb_tile_steady()           */
} fb_clean;

void     fb_clean_for(fb_clean *c, const fb_raw *r, const int16_t *tone, int range, uint32_t dark, uint32_t gain, uint32_t gr, uint32_t gb, int less);     /* less: how many times less noise the colors have by then, x2 */
void     fb_spots(uint16_t *at, const fb_clean *c);
uint32_t fb_spot_look_c(const uint16_t *at, int pairs, const uint32_t over[2]);
uint32_t fb_spot_look_arm(const uint16_t *at, int pairs, const uint32_t over[2]);
void     fb_calm(fb_tile *t, int half, const fb_clean *c, const uint32_t *a, const uint32_t *b);     /* a, b: see fb_tile_steady_c(), or NULL */
void     fb_tile_calm_c(fb_tile *t, int half, uint32_t pull);
void     fb_tile_calm_arm(fb_tile *t, int half, uint32_t pull);

/* The colors of the small raw, for photos of a high ISO: 405 x 270 of them. First red,
 * green, blue on the working scale. Then two to a word: red - green and blue - green,
 * each with FB_HUE_NONE for none. */
#define FB_HUE_W 405
#define FB_HUE_H 270
#define FB_HUE_ROOM (FB_HUE_W * FB_HUE_H * 6u + 4096)
#define FB_HUE_NONE 2048
#define FB_STEADY 9.0f                  /* how much noise there has to be, in 255ths on the print */
void     fb_hue_make(uint16_t *hue, uint32_t gain);     /* from the first to the second, where they lie */
void     fb_hue_cross(uint32_t *cross, int n, int from, int step, int w);
void     fb_hue_line(const uint32_t *hue, uint32_t *out, const uint32_t *cross, int n, int y, int h);
void     fb_tile_steady_c(fb_tile *t, int half, const uint32_t *a, const uint32_t *b, uint32_t hold);
void     fb_tile_steady_arm(fb_tile *t, int half, const uint32_t *a, const uint32_t *b, uint32_t hold);

/* ---- grain (grain.c) ---- */

/* How strong GRAIN 1 is in the middle grays, in 255ths of the brightness of
 * the print. At this GRAIN 27 is what scans of CineStill 800T have. */
#define FB_GRAIN_AMP 0.2f
#define FB_GRAIN_TINT 24

int  fb_grain_make(const fb_film *f, float slope, int dots, fb_tables *t, void *room);
void fb_grain_row(uint32_t down, uint32_t seed, int cols, uint16_t *one, uint16_t *two, uint16_t *tint);
int  fb_grain_dot(const fb_tables *t, const uint16_t *one, const uint16_t *two, int x, int y);

/* ---- the glow round lights (glow.c) ---- */

#define FB_GLOW_W FB_LIGHT_W
#define FB_GLOW_H FB_LIGHT_H
#define FB_GLOW_ROOM (228u * 1024)
#define FB_GLOW_STEP 12                 /* a glow of n is n * STEP - NONE on the working scale */
#define FB_GLOW_NONE 1024
#define FB_GLOW_AMP (1.0f / 6000.0f)    /* how much of the light HALATION 1 brings back */

uint8_t fb_glow_cell(uint32_t light, int full);
int  fb_glow_make(const fb_tables *t, uint8_t *map, uint32_t gain, void *room);
void fb_glow_cross(uint32_t *cross, int n, int from, int step, int w);
int  fb_glow_line(const uint8_t *map, int16_t *out, const uint32_t *cross, int n, int y, int h);
void fb_glow_tile(fb_tile *t, int half, const fb_tables *f, const int16_t *a, const int16_t *b);
void fb_tile_glow_c(fb_tile *t, const int32_t f[4][3], const int32_t rb[2], const int32_t *add);
void fb_tile_glow_arm(fb_tile *t, const int32_t f[4][3], const int32_t rb[2], const int32_t *add);

/* ---- what the small raw says (light.c) ---- */

/* The brightness and the balance of a photo, and where its lights are. */
typedef struct {
    uint32_t hist[64];                  /* how much of the photo is how bright; for fb_meter() */
    uint32_t gr, gb;                    /* balance for the map, 1/4096ths: 4096 for green */
    uint8_t *map;                       /* FB_GLOW_W x FB_GLOW_H, or NULL */
    fb_neg  *neg; int n;                /* small copies, each a whole number of times smaller */
    uint16_t *hue;                      /* for fb_hue_make(), or NULL     */
    uint16_t black, white;
} fb_light;
int  fb_light_read(fb_light *l, const fb_io *io, const fb_raw *r, uint8_t *mem, uint32_t len);
int  fb_meter(const uint32_t hist[64], int base);       /* 1/100 stop */
void fb_brighter(uint16_t *t, uint32_t gain);   /* 2048 levels of the working scale: where each goes with so much more light */

/* An EOS R sees to it that a photo's middle lies well below what its sensor can
 * take, and Canon's own JPEG makes up for it. So does a print. Measured against the
 * JPEG in an EOS R's raw that had none of Canon's extras on: 0.7 stop. */
#define FB_BASE 70
uint32_t fb_all_light(int ev, int base);        /* 1/100 stop to 1/4096ths */
void fb_balance(const fb_raw *r, int film, uint32_t *gr, uint32_t *gb);     /* film: 0 as shot, or FB_WB_... */
void fb_levels(const fb_raw *r, uint16_t *black, uint16_t *white);
uint32_t fb_limit(uint32_t gr, uint32_t gb);    /* light above this is white, whatever its color was */

/* all the dots of the small raw, before the film (develop.c) */
int  fb_dots(const fb_work *w, const fb_io *io, const fb_raw *r, fb_neg *neg);

/* ---- the date in the corner (stamp.c) ---- */

#define FB_STAMP_W 168                  /* cells, about 4 dots of the print each */
#define FB_STAMP_H 40
typedef struct {
    int      x, y, w, h, cell, step;    /* where on the print, in dots    */
    int16_t  e[3][256];                 /* its light on the working scale, for red, green, blue */
    uint8_t  m[FB_STAMP_W * FB_STAMP_H];
} fb_stamp;
int  fb_stamp_make(fb_stamp *s, int style, const char *date, int pw, int ph, void *room);  /* room: 16 KB to work in */
int  fb_stamp_at(const fb_stamp *s, int x, int y);
int  fb_stamp_add(int was, int e, const int32_t *add);
void fb_stamp_row(const fb_stamp *s, uint16_t *row, int x, int y, int n, const int32_t *add);

/* ---- the JPEG (jpeg.c) ---- */

/* The variable-length codes. code: [zeros before it << 4 | size of the
 * value], the code with room for the value's bits below it, << 5, + the
 * number of bits altogether. small: the same for values from -8 to 7, with
 * the value's bits already in place, [value + 8 << 4 | zeros before it] so
 * that the common ones are neighbors. */
typedef struct { uint32_t code[256], small[256]; } fb_codes;

typedef struct {
    uint8_t *p;                         /* next byte                      */
    uint32_t acc;                       /* bits waiting, from the top     */
    int32_t  room;                      /* free bits in acc, 1..32        */
} fb_out;

/* A block on its way through the coder, and what its kind needs. The
 * assembly in arm/jpeg.S knows this order. */
typedef struct {
    int16_t  coef[64];                  /*   0 : zigzag order, where mask says so */
    uint32_t recip[32];                 /* 128 : 1/step, [row pair][column] */
    int16_t  tmp[64];                   /* 256 */
    uint32_t mask[2];                   /* 384 : which values are not zero */
    uint8_t  zpos[64];                  /* 392 : place in the file        */
    uint8_t  q[64];                     /*       step, natural order      */
} fb_block;

/* in: 8 x 8 values x8, 16 apart, on a 16-byte boundary. quiet: look first
 * whether the finer half has anything in it (worth it for color). */
void fb_dct_c(const int16_t *in, fb_block *b, int quiet);
void fb_huff_c(fb_out *o, const fb_block *b, int *dc, const fb_codes *dcc, const fb_codes *acc);
void fb_dct_arm(const int16_t *in, fb_block *b, int quiet);
void fb_huff_arm(fb_out *o, const fb_block *b, int *dc, const fb_codes *dcc, const fb_codes *acc);
void fb_emit(fb_out *o, uint32_t bits, int n);

void fb_quant_init(fb_block *b, const uint8_t base[64], int quality, int sharp, int fine);
void fb_codes_init(fb_codes *dc, fb_codes *ac, int chroma);
uint32_t fb_jpeg_tables(uint8_t *p, const fb_block *ql, const fb_block *qc, int w, int h, int every);
extern const uint8_t fb_zigzag[64], fb_q_luma[64], fb_q_chroma[64];

/* ---- the rest ---- */

float fb_log2f(float x);
float fb_exp2f(float x);
float fb_powf(float x, float e);
float fb_sqrtf(float x);

/* n bytes, a multiple of 32, both on 32-byte boundaries; to below from */
void fb_copy_c(void *to, const void *from, uint32_t n);
void fb_copy_arm(void *to, const void *from, uint32_t n);

/* which versions to use */
#if defined(__arm__) && !defined(FB_NO_ASM)
#define fb_crx_run fb_crx_run_arm
#define fb_tile_green  fb_tile_green_arm
#define fb_tile_render fb_tile_render_arm
#define fb_dct     fb_dct_arm
#define fb_huffman fb_huff_arm
#define fb_copy    fb_copy_arm
#define fb_spot_look fb_spot_look_arm
#define fb_tile_calm fb_tile_calm_arm
#define fb_tile_steady fb_tile_steady_arm
#define fb_tile_glow fb_tile_glow_arm
#else
#define fb_crx_run fb_crx_run_c
#define fb_tile_green  fb_tile_green_c
#define fb_tile_render fb_tile_render_c
#define fb_dct     fb_dct_c
#define fb_huffman fb_huff_c
#define fb_copy    fb_copy_c
#define fb_spot_look fb_spot_look_c
#define fb_tile_calm fb_tile_calm_c
#define fb_tile_steady fb_tile_steady_c
#define fb_tile_glow fb_tile_glow_c
#endif

#endif
