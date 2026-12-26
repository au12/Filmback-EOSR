/*
 * notice.c - what Filmback shows while it is closed: the number after a photo, and a word
 * when a roll is full.
 *
 * It is drawn into Magic Lantern's own layer, which Magic Lantern then shows, from its clock,
 * once a second: no task of ours, no memory, no card. Never in a burst, never with a finger
 * on the shutter, and it goes away at the first button, whichever that is.
 *
 * The layer has one byte for each dot: 0 is see-through, 1 white, 2 black, 38 to 79 the grays
 * in between.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "ml.h"

#define X 16                            /* where it stands, in 720 x 480 dots: above Canon's row of numbers */
#define LOW 422                         /* its lower edge                 */
#define W 336
#define H 84
#define PITCH 960
enum { COUNTS = 1, SAYS_JPEG, PLATE };

volatile int notice_up;
static volatile int busy, away, again;  /* it is being drawn; a button came while it was; Magic Lantern is to look at its layer so many times more */
static int due, named, up_ms, up_for;   /* a photo has been taken; the film's name has been shown; since when, and for how long */
static int left, not_now = 1;           /* seconds on the plate; it has been sent away, until the next photo */
static int photo_ms, by_itself;         /* since the last photo; the camera takes them without anybody's hand, at intervals perhaps */

/* Magic Lantern forgets that it has been asked if it is just at work. So it is asked again at the next two seconds. */
static void shown(void) { ml_refresh_display_needed = 1; again = 2; }

static void wipe(void)
{
    uint8_t *v = bmp_vram(); int y;
    if (v) for (y = LOW - H; y < LOW; y++) memset(v + y * PITCH + X, 0, W);
    notice_up = 0;
    shown();
}

void notice_off(void) { if (notice_up) wipe(); }

void notice_key(int code)
{
    if (code >= 0xA5) return;           /* a finger that moves or leaves */
    if (notice_up == PLATE) not_now = 1;
    away = 1;
    if (notice_up && !busy) wipe();
}

/* ------------------------------------------------------------- drawing */

static uint8_t *corner; static int shade;   /* 0: black. Otherwise a gray, 1 to 256 */

static void row(void *ctx, int y, int x, int n, const uint8_t *cover)
{
    uint8_t *o = corner + y * PITCH + x; int i;
    (void)ctx;
    for (i = 0; i < n; i++) {
        if (!shade) { if (cover[i] > 127) o[i] = COLOR_BLACK; }
        else if (cover[i] > 5) o[i] = (uint8_t)MAX(o[i], 38 + (cover[i] * shade * 41 >> 16));
    }
}

static void box(int w, int h) { path_new(); path_box(0, 0, w * 16, h * 16, 9 * 16); shade = 0; path_rows(W, H, row, NULL); }

static void one_letter(void *ctx) { path_rows(W, H, row, ctx); path_new(); }

/* size: in dots; a capital is 0.7 of it. Returns where it ends. */
static int words(int x, int y, int size, int bright, const char *s)
{
    const int k = size * 65536 * 16 / 1000; const slant m = { k, 0, 0, -k };
    shade = bright;
    path_new();
    return x + (path_text(SEMI, &m, x * 16, y * 16, s, one_letter, NULL) * size + 500) / 1000;
}

static int begin(int w, int h)
{
    uint8_t *v = bmp_vram();
    if (!v) return 0;
    away = 0; busy = 1;
    corner = v + (LOW - h) * PITCH + X;
    box(w, h);
    return 1;
}

static void done(int what, int ms)
{
    notice_up = what; up_ms = (int)now(); up_for = ms;
    shown();
    busy = 0;
    if (away) wipe();                   /* a button came while it was drawn */
}

static void count(void)
{
    char n[12], all[12], name[FB_NAME_MAX]; int of = 0, w, x = 12; const int is = frame_now(&of); roll r;
    if (!is) return;
    name[0] = 0;
    if (!named && roll_get(0, &r)) copy(name, r.name, sizeof name);     /* the first time after switching on it also says which film that is */
    put(n, sizeof n, "%d", is); put(all, sizeof all, "/%d", of);
    w = (text_far(SEMI, n) * 38 + (of ? text_far(SEMI, all) * 26 : 0)) / 1000 + 24;
    if (name[0] && (text_far(SEMI, name) * 26) / 1000 + 14 + w <= W) w += text_far(SEMI, name) * 26 / 1000 + 14; else name[0] = 0;
    if (!begin(w, 45)) return;
    if (name[0]) x = words(x, 32, 26, 200, name) + 14;
    x = words(x, 36, 38, 256, n);
    if (of) words(x + 1, 36, 26, 200, all);
    named = 1;
    done(COUNTS, 2000);
}

static void says_jpeg(void)
{
    if (!begin(W, 45)) return;
    words(12, 32, 28, 256, "JPEG. Set Image quality to RAW.");
    done(SAYS_JPEG, 4000);
}

static void plate(int seconds)
{
    char t[40];
    if (!begin(W - 16, 80)) return;
    words(12, 34, 30, 256, seconds ? "Roll full. Develops in" : "Roll full.");
    if (seconds) { put(t, sizeof t, "%d s.", seconds); words(12 + text_far(SEMI, "Roll full. Develops in ") * 30 / 1000, 34, 30, 256, t); }
    words(12, 66, 24, 200, seconds ? "Not now? Press any button." : "Trash opens Filmback.");
    done(PLATE, seconds ? 30000 : 5000);
}

/* -------------------------------------------------------- once a second */

void notice_second(int photos_)
{
    static int jpeg_said; const int t = (int)now(); int still;
    if (again) { again--; ml_refresh_display_needed = 1; }
    if (photos_) { due = 1; not_now = 0; left = 0; by_itself = photo_ms && touched_ms - photo_ms < 0; photo_ms = t; }
    else if (touched_ms - photo_ms > 0) by_itself = 0;
    if (notice_up && (stage != CLOSED || !photo_view() || photos_ || (notice_up == PLATE && in_finder()))) { wipe(); left = 0; return; }
    if (notice_up && notice_up != PLATE && t - up_ms >= up_for) { wipe(); return; }
    if (stage != CLOSED || !photo_view() || photos_) return;

    if (due && written(2000)) {
        due = 0;
        if (jpeg_only) jpeg_said = 0; else if (!st.set.no_count) { count(); return; }
    }
    if (jpeg_only && !jpeg_said && since_photo() < 60000 && !notice_up && written(3000)) { jpeg_said = 1; says_jpeg(); return; }
    if (!jpeg_only) jpeg_said = 0;

    /* the camera has been left alone for twenty seconds */
    if (notice_up == COUNTS || notice_up == SAYS_JPEG || not_now || by_itself || in_finder()) return;
    still = MIN(since_photo(), t - touched_ms);
    if (!notice_up) {
        const int ready = still >= 20000 && written(3000) ? lab_ready() : 0;
        if (!ready) return;
        if (ready == 1) { not_now = 1; plate(0); return; }
        left = 20;
    } else {
        if (!left) { if (t - up_ms >= up_for) wipe(); return; }
        left--;
    }
    if (!left) { wipe(); not_now = 1; open_up(OPEN_DARKROOM); return; }
    if (left % 5 == 0) plate(left);
}
