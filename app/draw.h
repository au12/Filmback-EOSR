/*
 * draw.h - letters, boxes, lines, film and pictures, on a page in memory.
 *
 * Everything is placed in units: a page is 1024 across and 682 down, however many
 * dots it has. The EOS R's display has 1024 x 682 for a program, or 720 x 480 the
 * way Magic Lantern usually draws; the same page looks the same on both.
 *
 * Nothing here knows about the camera. The tools draw their pictures with it, and
 * so can the Film Lab.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FB_DRAW_H
#define FB_DRAW_H

#include <stdint.h>
#include <string.h>

#define PAGE_W 1024
#define PAGE_H 682

/* ---- the page */
typedef struct { uint32_t *px; int pitch, w, h; } canvas;       /* 0xFFRRGGBB; pitch: dots from row to row */
extern canvas page;
void d_page(uint32_t *px, int pitch, int w, int h);     /* what comes next goes there */
int  d_dots(int units);                                 /* so many dots         */
extern volatile int d_enough;           /* 1: nobody is going to see this page any more. Whatever draws comes back at once */
extern void (*d_rest)(void);            /* called every few milliseconds while something is drawn; or NULL */
int  d_go_on(int dots);                 /* so many more have been drawn. 0: nobody is going to see them */

/* ---- only what has changed. A page is gone through once to note what is where, with d_note(1) before and d_note(0)
 * after it. Then d_changed() says which parts of it aren't as before, and it is drawn for each of these, after d_only() */
typedef struct { int x0, y0, x1, y1; } area;                   /* in dots; without x1, y1 */
void d_note(int on);
int  d_changed(area *to, int most);                    /* how many               */
void d_only(const area *r);                            /* what lies outside stays as it is; NULL: all may be drawn on */
void d_forget(void);                                    /* everything is new the next time */
void d_spoil(int from, int to);                         /* and here only these rows of dots */

/* ---- the colors that are always the same */
#define WHITE  0xF7F4EE                 /* letters */
#define QUIET  0xC4BFB6                 /* those that say less */
#define ICONS  0xD3CFC7
#define LINE   0x8A857D                 /* round gray buttons, "/36" */
#define UNLIT  0x57534D
#define BOX    0x242220
#define PAPER  0xF4F0E8                 /* a print's white edge */
#define INK    0x0B0A09
int d_ink(uint32_t rgb);                /* black or white: letters on this color */

/* ---- shapes: closed lines, filled. In 1/16ths of a dot, at most 2047 dots from the corner */
void path_new(void);
void path_to(int x, int y);             /* begins a closed line           */
void path_line(int x, int y);
void path_curve(int cx, int cy, int x, int y);      /* cx, cy: where it is pulled to */
void path_box(int x, int y, int w, int h, int r);   /* r: how round its corners are */
void path_stroke(int x0, int y0, int x1, int y1, int thick);    /* a line with round ends; they may lie over each other */
typedef void path_row(void *ctx, int y, int x, int n, const uint8_t *cover);    /* n dots from x on, covered 0..255 */
void path_rows(int w, int h, path_row *fn, void *ctx);          /* what lies within w x h dots */
void path_fill(uint32_t rgb);           /* on the page                    */

/* ---- letters */
typedef struct { const uint32_t *line; const uint16_t *at, *far, *pair_at; const uint8_t *pair; } face;
extern const face faces[2];
enum { SEMI, BOLD };
#define MINUS "\1"
#define APOSTROPHE "\2"
/* Their closed lines, for path_rows(). across and up: where a thousandth of their size points to,
 * in 1/65536ths of 1/16 dot. x, y: where the first one stands. Returns how far they go, in thousandths. */
typedef struct { int ax, ay, ux, uy; } slant;
int  path_text(int which, const slant *m, int x, int y, const char *s, void (*each)(void *ctx), void *ctx);     /* each: called after every letter, if there is one */
int  text_far(int which, const char *s);                /* in thousandths of their size */
/* y: the line that the letters stand on. size: a capital is 0.7 of it. Returns where they end. */
int  d_text(int x, int y, int size, uint32_t rgb, const char *s);
int  d_right(int x, int y, int size, uint32_t rgb, const char *s);      /* ends at x; returns where it begins */
void d_center(int x, int y, int size, uint32_t rgb, const char *s);
int  d_width(int size, const char *s);

/* ---- boxes and icons */
void d_clear(void);
void d_fill(int x, int y, int w, int h, uint32_t rgb);
void d_box(int x, int y, int w, int h, int r, uint32_t rgb);
void d_outline(int x, int y, int w, int h, int r, int thick, uint32_t rgb);     /* inside of the box */
enum { I_DEVELOP, I_FILM, I_SETTINGS, I_CAMERA, I_BACK, I_CROSS, I_MORE, I_CHECK, ICON_N };
void d_icon(int x, int y, int size, int icon, int thick, uint32_t rgb);         /* thick: tenths of a 48th of its size */

/* ---- pictures: already as many dots as they get on the page */
typedef struct { const uint32_t *px; int w, h; uint32_t id; } image;           /* id: another one for each picture, wherever it lies */
void d_image(int x, int y, const image *p);
void d_image_in(int x, int y, int w, int h, const image *p);        /* in the middle of a box, and nothing outside of it */
void d_image_over(int x, int y, const image *p, int dim);   /* with see-through places, 0xAARRGGBB, colors times A already. dim: 0..256 */
void d_veil(int x, int y, int w, int h, uint32_t rgb, int much);    /* a color over what is there, 0..256 */

/* ---- the darkroom */
void d_red(int x, int y, int w, int h, int line, int soft, int much);       /* in red light from line on downward; -1: all of it */
void d_red_rows(int x, int y, int w, int h, int line, int soft, int much, int from, int to);        /* only rows of dots from .. to */
void d_image_rows(int x, int y, int w, int h, const image *p, int from, int to);    /* as d_image_in(), only these rows */
void d_image_wide(int x, int y, int w, int h, const image *p, int from, int to);    /* the same, enlarged to fill the box: soft */
void d_glow(int cx, int cy, uint32_t a, uint32_t b, uint32_t c);            /* the whole page, brightest at one place */

/* ---- film: how large things on it are follows from its height, 35 mm */
enum { K_NEGATIVE, K_SLIDE, K_BW, K_CINE, K_PLAIN };        /* as in a recipe */
void d_film(int x, int y, int w, int h, int kind, int slot, int holes);     /* slot: units that it lies in the dark of the cartridge; holes: where the first is */
void d_film_words(int x, int y, int h, const char *film, int number);       /* the print on the edges of one frame, whose picture begins at x */
#define MM(h, tenths) (((h) * (tenths) + 175) / 350)

#endif
