/*
 * filmback.h - the film engine: one Canon raw file in, one finished film
 * print (a full-size JPEG) out.
 *
 * Nothing in this folder knows which camera it runs on. The camera, the
 * computer program, the Film Lab and the tests all use this same interface:
 *
 *     fb_film_parse()    read a film recipe
 *     fb_film_bake()     turn it into tables (once per film)
 *     fb_raw_open()      what is in a raw file
 *     fb_develop()       develop one frame
 *     fb_negative()      a small copy of a raw, before any film
 *     fb_show()          and how that looks on a film, for the screen
 *
 * The engine never opens a file or asks for memory. The caller passes both
 * in, through fb_io and fb_work.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FILMBACK_H
#define FILMBACK_H

#include <stdint.h>
#include <stddef.h>

/* -------------------------------------------------------------- results */

enum {
    FB_OK = 0,
    FB_STOPPED,          /* the caller asked it to stop                   */
    FB_E_READ,           /* the raw file could not be read                */
    FB_E_WRITE,          /* the print could not be written                */
    FB_E_NOTRAW,         /* not a Canon CR3                               */
    FB_E_LAYOUT,         /* a CR3, but not a layout this handles          */
    FB_E_DAMAGED,        /* the picture data doesn't add up               */
    FB_E_RECIPE,         /* the film recipe can't be used                 */
    FB_E_MEMORY
};
const char *fb_error(int code);

/* Baking a film and showing a photo take a while, too, but have no fb_io. They
 * call this now and then, if there is one. 1: stop. */
extern int (*fb_tick)(void);

/* ---------------------------------------------------------- film recipe */

#define FB_CURVE_MAX 20
#define FB_NAME_MAX  20
#define FB_DESC_MAX  56

typedef struct { uint8_t n, x[FB_CURVE_MAX], y[FB_CURVE_MAX]; } fb_curve;

enum { FB_WB_CAMERA, FB_WB_DAYLIGHT, FB_WB_SHADE, FB_WB_CLOUDY,
       FB_WB_TUNGSTEN, FB_WB_FLUORESCENT, FB_WB_FLASH };

/* how the film is made: for the words and the cartridge on the screen */
enum { FB_NEGATIVE, FB_SLIDE, FB_BW, FB_CINE };
#define FB_LABELS 26                    /* designs of a cartridge's label */
#define FB_WORDS_MAX 16

typedef struct {
    char     name[FB_NAME_MAX], desc[FB_DESC_MAX], maker[FB_NAME_MAX];
    uint16_t iso;                   /* 0: it has none                     */
    uint8_t  kind;                  /* FB_NEGATIVE ...                    */
    uint8_t  label, accent2[3], accent3[3];     /* its cartridge: design, second and third color */
    char     words[FB_WORDS_MAX];   /* the large ones on it, if not its name */
    uint8_t  wb;                    /* FB_WB_...                          */
    uint8_t  accent[3];             /* the film's color on screen, RGB   */
    int16_t  exposure;              /* 1/100 stop                         */
    int16_t  contrast;              /* of the base print, 100 = normal    */
    fb_curve curve[4];              /* master, red, green, blue           */
    int16_t  layers[3][3];          /* percent of red, green and blue light that each layer sees */
    int16_t  mix[3][3];             /* the same on the print              */
    int16_t  sat;                   /* 100 = unchanged                    */
    int16_t  fade[2];               /* percent of color lost in black, in white */
    int16_t  hue_sat[6], hue_rot[6], hue_lum[6];   /* R Y G C B M          */
    int16_t  split_sh[3], split_hi[3];
    int16_t  hal_amount, hal_thresh, hal_radius, hal_tint[3];
    int16_t  grain, grain_size;     /* 0..100                             */
    int16_t  sharp;                 /* 0..100                             */
    int16_t  bw_mix[3];             /* percent of R, G, B in the gray     */
    uint8_t  bw;                    /* 1: black and white through bw_mix  */
} fb_film;

/* Reads recipe text: Filmback's own .FLM files and Soup Engine's .fs
 * files. Unknown keys are skipped. Returns FB_OK, or FB_E_RECIPE with the
 * line number in *bad_line. */
int fb_film_parse(const char *text, uint32_t len, fb_film *f, int *bad_line);

/* --------------------------------------------------------------- tables */

#define FB_NODES     17                 /* color table, nodes per axis   */
#define FB_E_MAX     2047               /* top of the working scale       */
#define FB_TONE_LO   1792               /* room below and above it in     */
#define FB_TONE_N    6016               /*   the tone table               */
#define FB_AXIS_N    1024
#define FB_GRAIN_W   256                /* a piece of the film's grain,   */
#define FB_GRAIN_H   128                /*   in dots                      */
#define FB_GRAIN_ROOM 65536             /* what making one takes          */
#define FB_LIT_LOW   1440               /* light on top of light: how far down it counts, */
#define FB_LIT_N     580                /*   and how many steps of 8 there are */

typedef struct {
    uint32_t cc;                        /* Cr<<16 + Cb, both x8           */
    int32_t  s;                         /* brightness shift + FB_TONE_LO  */
} fb_node;

/* Everything the inner loops need to know about a film. Keep it on a
 * 32-byte boundary. */
typedef struct {
    uint32_t axis_d[FB_AXIS_N];         /* color difference / 4 -> node, below zero in the upper half */
    uint32_t axis_g[1024];              /* green level -> node            */
    uint32_t grain[FB_GRAIN_W / 16][(FB_GRAIN_H + 8) * 4];    /* a byte a dot, 64 = none; see grain.c */
    uint32_t tint[(FB_GRAIN_H + 4) * 16];             /* the grain of the colors: red - green, blue - green */
    fb_node  node[FB_NODES * FB_NODES * FB_NODES];    /* [G][B-G][R-G]    */
    int16_t  tone[FB_TONE_N];           /* print brightness x8, -1024=0   */
    int32_t  lit[FB_LIT_N];             /* what light on light adds; see glow.c */
    uint8_t  has_glow, has_grain, bw;
    uint8_t  wb;                        /* the light the film is made for */
    int16_t  sharp;
    int16_t  hal_tint[3], hal_gain;     /* the glow's color and strength, on the working scale */
    int16_t  hal_from, hal_radius;      /* the light it starts at x256, and its size in 1/16ths of a cell */
    uint16_t dots;                      /* how wide the prints are that the grain is made for */
    char     name[FB_NAME_MAX];
} fb_tables;

/* cam_xyz: the camera's color matrix as Adobe publishes it, x10000. dots: how
 * wide the prints will be. Grain lies in the film, so on a print with more
 * dots a speck covers more of them. */
int  fb_film_bake(const fb_film *f, const int16_t cam_xyz[9], int dots, fb_tables *t);
/* Tables that are ready but for prints of another width: only the grain is new.
 * room: FB_GRAIN_ROOM bytes to work in. */
int  fb_film_grain(const fb_film *f, int dots, fb_tables *t, void *room);

/* What the film makes of one color of a plain print, 0..255 each. For the
 * film maker's page and the tools; the camera doesn't need it. */
void fb_film_look(const fb_film *f, const float *rgb, int n, float *out);

/* --------------------------------------------------------- reading a raw */

/* One of the packed pictures in a raw. A CR3 has two of the same photo: all of
 * it, and a small one for looking at. */
typedef struct {
    uint32_t at, len;                   /* where it lies in the file      */
    uint32_t head;                      /* bytes of lists in front of its data */
    uint16_t w, h, tile_w, tile_h;      /* in samples                     */
    uint16_t left, top, out_w, out_h;   /* the part of it that is the photo */
    uint8_t  bits, cfa, levels;         /* levels: 0 RAW, otherwise C-RAW */
} fb_pack;

typedef struct {
    char     make[24], model[32], date[20];
    fb_pack  full, small;
    uint16_t wb[4];                     /* as shot, RGGB                  */
    uint16_t wb_set[6][4];              /* the camera's presets, FB_WB_DAYLIGHT first; 0: unknown */
    uint16_t black, white;              /* as the camera says; 0: it doesn't */
    int16_t  base;                      /* how much more light a print gets than the raw has, 1/100 stop */
    uint16_t orientation, iso;
    uint32_t exp_n, exp_d, fnum_n, fnum_d, focal_n, focal_d;
    int32_t  bias_n, bias_d;
    uint16_t program, metering, flash;
} fb_raw;

/* ---------------------------------------------------------------- files */

enum { FB_FILE_RAW, FB_FILE_PRINT };

typedef struct fb_job {
    uint8_t  file, write;
    volatile uint8_t busy;
    void    *buf;
    uint32_t off, len;
    int32_t  got;                       /* bytes moved, -1 on failure     */
} fb_job;

typedef struct {
    void *ctx;
    /* Begin a transfer, and wait for it. start() may do all the work at
     * once; or hand it on, so the card and the processor work together.
     * After finish() the engine reads the memory like any other. */
    void (*start)(void *ctx, fb_job *j);
    void (*finish)(void *ctx, fb_job *j);
    /* Called every few thousandths of a second. It may take its time, for
     * as long as somebody takes a photo. done of total rows are printed; 0 of 0:
     * it only looks at the light so far. Return non-zero to stop. */
    int  (*tick)(void *ctx, int done, int total);
} fb_io;

/* --------------------------------------------------------------- memory */

/* One piece of memory, on a 64-byte boundary. fb_need() is the least there has
 * to be. With more, the engine reads and writes larger pieces at a time, which
 * is quicker on a camera: there every call to the card takes its time. */
typedef struct {
    uint8_t *mem;
    uint32_t len;
} fb_work;
uint32_t fb_need(void);

/* ------------------------------------------------------- what is in it? */

/* Reads the front of a raw: about 100 KB of it. */
int fb_raw_open(const fb_work *w, const fb_io *io, fb_raw *r);

/* -------------------------------------------------------------- develop */

enum { FB_FULL, FB_PHONE, FB_HALF, FB_THIRD };      /* print every dot; a small one from the small raw; or each dot from 2 x 2 or 3 x 3 of the full one */
enum { FB_FULL_W = 6720, FB_PHONE_W = 1620, FB_HALF_W = 3360, FB_THIRD_W = 2240 };  /* a whole frame's width then. A film's grain is made for it, and a cropped photo has the same grain, as on film */
int fb_print_w(int size);               /* the one that belongs to FB_FULL ... */

typedef struct {
    int16_t  ev;                        /* 1/100 stop on top of the film's own */
    uint8_t  size;                      /* FB_FULL ...                    */
    uint8_t  quality;                   /* 50..98                         */
    uint8_t  wb;                        /* 0 as the camera measured, 1 as the film is made for */
    uint8_t  auto_ev;                   /* 1: set each print's brightness */
    uint8_t  no_grain, no_glow;
    uint8_t  stamp;                     /* the date in the corner: 0 none, 1..3 which kind */
    uint8_t  no_thumb;                  /* 1: write the file from top to bottom and never go back */
    uint32_t seed;                      /* grain                          */
    const char *software;               /* for the print's EXIF           */
    const char *note;                   /* "ROLL 3 FRAME 12 PORTRA"       */
} fb_opts;

typedef struct {
    fb_raw   raw;
    uint32_t bytes;                     /* size of the print              */
    uint16_t black, white, noise;       /* noise: of the covered edge, 1/16ths of a step */
    int16_t  ev;                        /* what auto_ev chose, 1/100 stop */
    uint32_t check;                     /* of the raw samples, for tests  */
    int      stage;                     /* how far it got, for reports    */
} fb_result;

int fb_develop(const fb_work *w, const fb_io *io, const fb_tables *t,
               const fb_opts *o, fb_result *r);

/* ------------------------------------------------ photos on the screen */

/* A photo before the film: for each dot how much light there was, on the
 * working scale. Green in the upper 12 bits, then how far red and blue lie
 * from it, 10 bits each, in steps of 4 and with 512 for none at all. Every film
 * can be laid over it in an instant. */
typedef uint32_t fb_dot;

#define FB_LIGHT_W 384                  /* a map of the light, for the glow */
#define FB_LIGHT_H 256

typedef struct {
    fb_dot  *dots;                      /* w x h, as the sensor lies in the camera */
    uint8_t *light;                     /* FB_LIGHT_W x FB_LIGHT_H bytes, or NULL: without glow */
    uint16_t w, h;
    uint16_t left, top, all_w, all_h;   /* if it is only a piece of all the dots of the small raw: where it begins,
                                           in steps of 16, and how large that is. all_w 0: it isn't */
} fb_neg;

/* What is known of the photo besides. */
typedef struct {
    uint16_t gain[6][2];                /* red and blue on top of the camera's own balance, for each of its presets, 1/4096ths; 0: unknown */
    int16_t  meter, base;               /* what auto_ev chooses, and what every print of this camera gets, 1/100 stop */
    uint8_t  orientation, ok;
} fb_seen;

/* Makes n of them from one reading of the small raw, which has 1620 x 1080
 * dots. w and h say how large: all of it, half, a quarter, a sixth, ... With h 0,
 * w is what to divide it by, and both are filled in. */
int fb_negative(const fb_work *w, const fb_io *io, fb_raw *r, fb_neg *neg, int n, fb_seen *s);

/* A place for a picture on the screen. */
typedef struct {
    uint32_t *at;                       /* 0xFFRRGGBB                     */
    int       pitch, w, h;              /* dots a row; and the size       */
} fb_pic;

/* The piece of a negative to show, turned as the camera was held, in 1/65536ths of
 * its width and height. All of it: 0, 0, 65536, 65536. */
typedef struct { int32_t x, y, w, h; } fb_part;

/* Lays the film over it. room: memory to work in, FB_SHOW_ROOM bytes. */
#define FB_SHOW_ROOM (384u * 1024)
int fb_show(const fb_tables *t, const fb_neg *n, const fb_seen *s, const fb_opts *o, const fb_part *part, const fb_pic *p, void *room);

/* ------------------------------------------------------------- cameras */

extern const int16_t fb_matrix_r[9];
const int16_t *fb_matrix_for(const char *model);        /* NULL: not known */

#endif
