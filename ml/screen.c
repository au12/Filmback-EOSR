/*
 * screen.c - the display, on Magic Lantern's layer; and, if somebody wants to try it, all the
 * dots that the EOS R has.
 *
 * A page is drawn in memory first and then copied to the layer, 720 x 480 dots. XimrExe is
 * Canon's: it puts the layers together and shows them. Doom does the same on a real EOS R,
 * and so does Magic Lantern's menu, from a task as urgent as fb_ui. So that is the one that
 * calls it here: the maker, which is more urgent, asks it to and waits.
 *
 * Sharp pages: what comes out of XimrExe has 1024 x 682 dots. When a page has been at rest
 * for a moment it is written there once more, dot for dot. Nobody has ever done that on a
 * real one, so it is off, and it asks the camera three things first: is this picture as large
 * as we think, does it lie where we think, and do eight known colors look in there as they
 * should. If one of the answers is no, the pages stay as they are.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "ml.h"

#define WIDE 720                        /* the part of the layer that can be seen */
#define HIGH 480
#define PITCH 960
#define FIRST (30 * PITCH + 120)

extern void fb_copy_arm(void *to, const void *from, uint32_t n);        /* engine/arm/copy.S: 32 bytes at a time */

static uint32_t *drawn_on;              /* where pages are drawn; NULL: on the layer itself */
static int pushes, push_ms, push_most, missed, shown_ms;
static int fine_;                       /* pages have 1024 x 682 dots     */

static uint32_t *layer(void) { return (uint32_t *)(void *)rgb_vram_info->bitmap_data + FIRST; }

void screen_push(void)
{
    const int t = (int)now(); int ms;
    if (!display_is_on() || !winsys_sem || given_back) return;
    if (take_semaphore(winsys_sem, 200)) { missed++; return; }
    XimrExe((void *)0xBCE810);
    give_semaphore(winsys_sem);
    ms = (int)now() - t; pushes++; push_ms += ms; push_most = MAX(push_most, ms);
}

static void push(void) { if (drawn_on) ask_push(); else screen_push(); }     /* drawn in memory: by the maker */

/* ------------------------------------------------------------- sharp pages
 *
 * 0xBCE820 describes the picture that comes out, and so do the bytes right behind it. A row
 * has 3072 bytes, 6 for two dots: blue, light, red, light, and twice how much there is of it.
 * Canon changes between two of these pictures, so its address is looked at again before
 * each band of rows. */

#define ROW 3072
#define ALL_OF_IT (PAGE_H * ROW)
#define BAND 32

static uint32_t sharp_at, corner[4];    /* where our sharp page is, and what its corners look like; 0: there is none */
static int learned;                     /* 0: not asked yet since switching on, 1: yes, -1: no */
static uint32_t answer[8][2];
static uint8_t solid = 0xFF;
static int sharps, sharp_ms;

static uint32_t sharp_where(void)
{
    const volatile struct MARV *o = (const volatile struct MARV *)0xBCE820, *behind; const uint32_t a = (uint32_t)o->bitmap_data;
    if (in_finder() || o->signature != 0x5652414D || o->flags != 0x11060200 || o->opacity_data) return 0;
    if (a >> 28 != 4 || a & 255) return 0;
    behind = (const volatile struct MARV *)(a + ALL_OF_IT);
    return behind->signature == 0x5652414D && (uint32_t)behind->bitmap_data == a && behind->flags == 0x11060200 && behind->width == PAGE_W && behind->height == PAGE_H ? a : 0;
}

static void parts_of(uint32_t c, int *y, int *u, int *v)
{
    const int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    *y = (54 * r + 183 * g + 19 * b + 128) >> 8;
    *u = 128 + ((-29 * r - 99 * g + 128 * b + 128) >> 8);
    *v = 128 + ((128 * r - 116 * g - 12 * b + 128) >> 8);
}

static void sharp_learn(void)
{
    static const uint32_t color[8] = { 0xFF000000, 0xFFFFFFFF, 0xFFFF0000, 0xFF00FF00, 0xFF0000FF, 0xFF808080, 0xFFE76D00, 0xFF101010 };
    uint32_t *l = layer(), a; int i, x, y, wrong = 0;
    learned = -1;
    for (i = 0; i < 8; i++) for (y = 200; y < 248; y++) for (x = 0; x < 72; x++) l[y * PITCH + 10 + i * 90 + x] = color[i];
    push();
    if (!(a = sharp_where())) return;
    for (i = 0; i < 8; i++) {
        const volatile uint32_t *o = (const volatile uint32_t *)(a + (uint32_t)((224 * 341 / 240) * ROW + ((46 + i * 90) * 64 / 45 & ~3) * 3));
        const uint32_t w = answer[i][0] = o[0], w1 = answer[i][1] = o[1]; int yy, u, v, k;
        parts_of(color[i], &yy, &u, &v);
        { const int off[4] = { (int)(w & 255) - u, (int)(w >> 8 & 255) - yy, (int)(w >> 16 & 255) - v, (int)(w >> 24) - yy }; for (k = 0; k < 4; k++) wrong += ABS(off[k]) > 3; }
        if (!i) solid = (uint8_t)w1; else wrong += (uint8_t)w1 != solid;
    }
    if (!wrong) learned = 1;
}

static uint32_t corner_is(uint32_t a, int k) { return MEMORY(a + (uint32_t)((k & 2 ? PAGE_H - 1 : 0) * ROW + (k & 1 ? ROW - 12 : 0))); }

static void sharp_page(void)
{
    static uint32_t line[ROW / 4 + 16]; uint8_t *const row = (uint8_t *)(((uint32_t)line + 31) & ~31u); const uint32_t a = sharp_where(); const int t = (int)now(); int from, i, k;
    sharp_at = 0;
    if (!a || !drawn_on) return;
    for (from = 0; from < PAGE_H; from += BAND) {
        int same;
        if (!display_is_on() || get_halfshutter_pressed() || take_semaphore(winsys_sem, 200)) return;
        same = !d_enough && sharp_where() == a;
        if (same) for (i = from; i < from + BAND && i < PAGE_H; i++) {
            const uint32_t *p = drawn_on + i * PAGE_W; uint8_t *o = row;
            for (k = 0; k < PAGE_W; k += 2, p += 2, o += 6) {
                const int r0 = p[0] >> 16 & 255, g0 = p[0] >> 8 & 255, b0 = p[0] & 255, r1 = p[1] >> 16 & 255, g1 = p[1] >> 8 & 255, b1 = p[1] & 255, r = r0 + r1, g = g0 + g1, b = b0 + b1;
                o[0] = (uint8_t)(128 + ((-29 * r - 99 * g + 128 * b + 256) >> 9)); o[1] = (uint8_t)((54 * r0 + 183 * g0 + 19 * b0 + 128) >> 8);
                o[2] = (uint8_t)(128 + ((128 * r - 116 * g - 12 * b + 256) >> 9)); o[3] = (uint8_t)((54 * r1 + 183 * g1 + 19 * b1 + 128) >> 8);
                o[4] = o[5] = solid;
            }
            fb_copy_arm((void *)(a + (uint32_t)(i * ROW)), row, ROW);
        }
        give_semaphore(winsys_sem);
        if (!same) return;
    }
    for (k = 0; k < 4; k++) corner[k] = corner_is(a, k);
    sharp_at = a; sharps++; sharp_ms = (int)now() - t;
}

static int sharp_still(void)            /* is ours still there? */
{
    int k;
    if (!sharp_at || sharp_where() != sharp_at) return 0;
    for (k = 0; k < 4; k++) if (corner_is(sharp_at, k) != corner[k]) return 0;
    return 1;
}

/* --------------------------------------------------------------- the page */

uint32_t *screen(int *pitch, int *w, int *h) { *pitch = PITCH; *w = WIDE; *h = HIGH; return layer(); }
void screen_shown(void) { if (!d_enough) { sharp_at = 0; shown_ms = (int)now(); push(); } }

uint32_t screen_needs(void) { return fine_ ? PAGE_W * PAGE_H * 4 : WIDE * HIGH * 4; }

void screen_canvas(uint32_t *px)
{
    drawn_on = px;
    if (!px) d_page(layer(), PITCH, WIDE, HIGH);
    else if (fine_) d_page(px, PAGE_W, PAGE_W, PAGE_H);
    else d_page(px, WIDE, WIDE, HIGH);
}

/* Copying takes a while, too. 0: nobody is going to see it. */
static int go_on(int y) { if (!(y & 63) && d_rest) d_rest(); return !d_enough; }

/* 1024 x 682 dots onto 720 x 480: every dot is made of the ones that it lies over. Steps in 1/256ths. */
static void smaller(int from, int to)
{
    static uint32_t line[WIDE + 16]; uint32_t *const row = (uint32_t *)(((uint32_t)line + 31) & ~31u); int x, y;
    for (y = from; y < to && go_on(y); y++) {
        const int at = y * PAGE_H * 256 / HIGH, fy = at & 255; const uint32_t *a = drawn_on + (at >> 8) * PAGE_W, *b = at >> 8 < PAGE_H - 1 ? a + PAGE_W : a; int ax = 0;
        for (x = 0; x < WIDE; x++, ax += PAGE_W * 256 / WIDE) {
            const int i = ax >> 8, j = i < PAGE_W - 1 ? i + 1 : i; const uint32_t fx = (uint32_t)(ax & 255), gx = 256 - fx;
            const uint32_t t0 = ((a[i] & 0xFF00FF) * gx + (a[j] & 0xFF00FF) * fx) >> 8 & 0xFF00FF, t1 = ((a[i] >> 8 & 0xFF) * gx + (a[j] >> 8 & 0xFF) * fx) >> 8;
            const uint32_t u0 = ((b[i] & 0xFF00FF) * gx + (b[j] & 0xFF00FF) * fx) >> 8 & 0xFF00FF, u1 = ((b[i] >> 8 & 0xFF) * gx + (b[j] >> 8 & 0xFF) * fx) >> 8;
            row[x] = 0xFF000000u | ((t0 * (uint32_t)(256 - fy) + u0 * (uint32_t)fy) >> 8 & 0xFF00FF) | ((t1 * (uint32_t)(256 - fy) + u1 * (uint32_t)fy) & 0xFF00);
        }
        fb_copy_arm(layer() + y * PITCH, row, WIDE * 4);
    }
}

void show(int x0, int y0, int x1, int y1)
{
    int y;
    if (d_enough || !drawn_on) return;
    if (page.w == PAGE_W) { smaller(MAX(y0 * HIGH / PAGE_H - 1, 0), MIN((y1 * HIGH + PAGE_H - 1) / PAGE_H + 1, HIGH)); return; }
    x0 &= ~7; x1 = (x1 + 7) & ~7;       /* 32 bytes at a time */
    for (y = y0; y < y1 && go_on(y); y++) fb_copy_arm(layer() + y * PITCH + x0, drawn_on + y * WIDE + x0, (uint32_t)(x1 - x0) * 4);
}

void screen_begin(void)
{
    int x, y;
    fine_ = st.set.sharp && learned >= 0; sharp_at = 0; shown_ms = (int)now();
    screen_canvas(NULL);
    for (y = 0; y < HIGH; y++) { uint32_t *o = layer() + y * PITCH; for (x = 0; x < WIDE; x++) o[x] = 0xFF000000u; }     /* the press has been heard */
    push();
}

void screen_again(void) { ui_all(); sharp_at = 0; }

void screen_round(void)
{
    if (!drawn_on || !fine_ || (int)now() - shown_ms < 100 || !display_is_on()) return;
    if (!learned) {
        sharp_learn();
        if (learned < 0) { fine_ = 0; screen_canvas(drawn_on); ui_all(); } else { show(0, 0, page.w, page.h); screen_shown(); }
        return;
    }
    if (sharp_still()) return;
    if (sharp_at) push();               /* Canon has drawn something in between */
    sharp_page();
}

/* The layer is see-through again, and Magic Lantern may draw. The maker may still be at work, but
 * it is more urgent than fb_ui: when this runs it waits for something, and looks at d_enough next. */
void screen_end(void)
{
    rgba_buffer_clear();
    screen_push();
    sharp_at = 0;
    r_refresh_hold = 0;
    menu_redraw_blocked = 0;
    r_menu_draw_end();
    ml_refresh_display_needed = 1;
}

void screen_about(void)
{
    int i;
    say("  layer at %x, %d x %d; shown %d times, %d ms each, %d at most, %d times not", (unsigned)rgb_vram_info->bitmap_data, (int)rgb_vram_info->width, (int)rgb_vram_info->height, pushes, pushes ? push_ms / pushes : 0, push_most, missed);
    if (!st.set.sharp) return;
    say("  sharp pages: %s, %d so far, the last in %d ms", learned > 0 ? "yes" : learned ? "no" : "not asked yet", sharps, sharp_ms);
    for (i = 0; i < 8; i += 2) say("    %x %x  %x %x", (unsigned)answer[i][0], (unsigned)answer[i][1], (unsigned)answer[i + 1][0], (unsigned)answer[i + 1][1]);
}
