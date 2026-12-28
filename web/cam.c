/*
 * cam.c - an EOS R for the Film Lab's page: Filmback itself, with a card in memory.
 *
 * All of app/ is in here as it is on the camera: the pages, the buttons, touch, the rolls,
 * the darkroom. This file does what ml/ does on a real one, as far as a page needs it. The
 * page hands in raws when somebody presses the shutter, and shows what cam_picture() has.
 *
 * Time goes as it does on the camera. While it develops, a thousandth of a second here counts
 * for many, since a computer is so much quicker, and then it waits; if the browser can't let
 * it wait, it is done early.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app/app.h"

#define PAGE __attribute__((visibility("default")))
void *lab_room(uint32_t n);
__attribute__((import_module("page"), import_name("now")))   double page_now(void);
__attribute__((import_module("page"), import_name("rest")))  void page_rest(int ms);      /* others may have a turn */

#define POOL (14u << 20)
#define DOTS (PAGE_W * PAGE_H)
static uint8_t *pool_; static uint32_t *px, *seen; static uint8_t *out;
static int is_open, in_maker, fresh, folder_ = 100, number_, today = 26 << 9 | 12 << 5 | 26;

/* ------------------------------------------------------------- time */

#define QUICKER 14                      /* than the camera, while it develops */
static double clock_, before;
uint32_t now(void)
{
    const double t = page_now(), d = t - before;
    before = t; clock_ += d > 0 ? in_maker && lab.on ? d * QUICKER : d : 0;
    return (uint32_t)clock_;
}
/* The page is drawn, and what the camera would still need for this is waited for. */
void rest(int ms)
{
    static int deep; static double real, was;
    (void)now();
    if (!in_maker || deep) { clock_ += ms; return; }
    deep = 1;
    ui_step();
    if (lab.on) {
        double lag = (clock_ - was) - (page_now() - real);
        if (lag > 60) lag = 60;
        page_rest(lag > 1 ? (int)lag : 0);
        before = real = page_now(); was = clock_;
    }
    deep = 0;
}
unsigned lock(void) { return 0; }
void unlock(unsigned was) { (void)was; }
void ring(void) { }

/* --------------------------------------------------------- the card */

#define BLOCK 65536u
#define FILES_ 400
typedef struct block { struct block *next; uint8_t b[BLOCK]; } block;
static struct { char path[PATH]; uint32_t size, stamp; int folder; block *first; } file[FILES_];
static int files_; static block *spare_; static uint32_t stamps = 1000;
static struct { int f; uint32_t at; } open_[8];

static block *block_new(void) { block *b = spare_; if (b) spare_ = b->next; else b = lab_room(sizeof *b); if (b) b->next = NULL; return b; }
static int find(const char *p) { int i; for (i = 0; i < files_; i++) if (file[i].path[0] && !compare(file[i].path, p)) return i; return -1; }
static void empty(int i) { block *b = file[i].first, *n; for (; b; b = n) { n = b->next; b->next = spare_; spare_ = b; } file[i].first = NULL; file[i].size = 0; }
static int make(const char *p, int folder)
{
    int i = find(p);
    if (i < 0) { for (i = 0; i < files_ && file[i].path[0]; i++) { } if (i == FILES_) return -1; if (i == files_) files_++; memset(&file[i], 0, sizeof file[i]); copy(file[i].path, p, PATH); }
    empty(i); file[i].folder = folder; file[i].stamp = stamps++;
    return i;
}
static int handle(int i) { int k; for (k = 1; k < 8; k++) if (!open_[k].f) { open_[k].f = i + 1; open_[k].at = 0; return k; } return 0; }
int f_open(const char *p) { const int i = find(p); return i < 0 || file[i].folder ? 0 : handle(i); }
int f_create(const char *p) { const int i = make(p, 0); return i < 0 ? 0 : handle(i); }
void f_close(int f) { open_[f].f = 0; }
int f_seek(int f, uint32_t at) { open_[f].at = at; return 1; }
int f_size(const char *p) { const int i = find(p); return i < 0 ? -1 : (int)file[i].size; }
void f_remove(const char *p) { const int i = find(p); if (i >= 0) { empty(i); file[i].path[0] = 0; } }
void f_folder(const char *p) { if (find(p) < 0) make(p, 1); }

static uint8_t *place(int i, uint32_t at)       /* makes room up to there */
{
    block **b = &file[i].first; uint32_t k;
    for (k = 0; ; k++, b = &(*b)->next) { if (!*b && !(*b = block_new())) return NULL; if (k == at / BLOCK) return (*b)->b + at % BLOCK; }
}
int f_read(int f, void *to, uint32_t n)
{
    const int i = open_[f].f - 1; uint8_t *o = to; uint32_t at = open_[f].at, left; const uint32_t end = file[i].size; block *b;
    if (at >= end) return 0;
    n = left = MIN(n, end - at);
    for (b = file[i].first; at >= BLOCK; at -= BLOCK) b = b->next;
    for (; left; b = b->next, at = 0) { const uint32_t k = MIN(left, BLOCK - at); memcpy(o, b->b + at, k); o += k; left -= k; }
    open_[f].at += n;
    return (int)n;
}
int f_write(int f, const void *p, uint32_t n)
{
    const int i = open_[f].f - 1; const uint8_t *q = p; uint32_t left = n;
    while (left) { const uint32_t at = open_[f].at, k = MIN(left, BLOCK - at % BLOCK); uint8_t *o = place(i, at); if (!o) return -1; memcpy(o, q, k); q += k; left -= k; open_[f].at += k; }
    file[i].size = MAX(file[i].size, open_[f].at);
    return (int)n;
}
int f_list(const char *folder, f_each *fn, void *ctx)
{
    const int n = len(folder); int i, k;
    if (find(folder) < 0) return 0;
    for (i = 0; i < files_; i++) {
        f_entry e; char head[PATH];
        copy(head, file[i].path, MIN(n + 1, PATH));
        if (!file[i].path[0] || compare(head, folder) || file[i].path[n] != '/') continue;
        for (k = n + 1; file[i].path[k] && file[i].path[k] != '/'; k++) { }
        if (file[i].path[k]) continue;
        e.name = file[i].path + n + 1; e.size = file[i].size; e.stamp = file[i].stamp; e.folder = file[i].folder;
        if (!fn(ctx, &e)) break;
    }
    return 1;
}

/* ------------------------------------------------------- the camera */

int cam_folder(void) { return folder_; }
int cam_number(void) { return number_; }
int cam_room(void) { return 28000; }
int cam_battery(void) { return 4; }
int cam_sleeps(void) { return 0; }
int cam_memory(void) { return 1200; }
int cam_today(void) { return today; }
void cam_names(char *folder, char *letters) { put(folder, 9, "%dEOS_R", folder_); copy(letters, "IMG_", 5); }
int cam_lends(void) { return 1; }
void cam_about(void) { say("  the Film Lab"); }
void cam_menu(void) { }
uint32_t *screen(int *pitch, int *w, int *h) { *pitch = page.pitch; *w = page.w; *h = page.h; return seen; }
void screen_shown(void) { fresh = 1; }
void show(int x0, int y0, int x1, int y1) { for (; y0 < y1; y0++) memcpy(seen + y0 * page.pitch + x0, page.px + y0 * page.pitch + x0, (size_t)(x1 - x0) * 4); }

/* -------------------------------------------------- what the page calls */

PAGE int cam_file(const char *path, const uint8_t *p, uint32_t n)
{
    const int f = f_create(path); int ok;
    if (!f) return 0;
    ok = f_write(f, p, n) == (int)n;
    f_close(f);
    return ok;
}

/* The camera is switched on. The films are on its card already. */
PAGE void cam_on(int day)
{
    pool_ = lab_room(POOL); px = lab_room(DOTS * 4); seen = lab_room(DOTS * 4); out = lab_room(DOTS * 4);
    today = day; before = page_now(); clock_ = 5000;
    d_page(px, PAGE_W, PAGE_W, PAGE_H);
    f_folder(OUR); f_folder(OUR "/FILMS"); f_folder(CARD "DCIM"); f_folder(CARD "DCIM/100EOS_R");
    app_start(); rolls_start();
}

static void shut(int hurry)
{
    stopping = 1; maker_end(hurry); stopping = d_enough = 0; is_open = 0;
    maker_save();
}

PAGE void cam_open(int why) { if (!is_open) { maker_begin(pool_, POOL); is_open = 1; ui_open(why); } }
PAGE void cam_close(void) { if (is_open) shut(0); }
PAGE int  cam_is_open(void) { return is_open; }
PAGE void cam_key(int k, int x, int y) { if (is_open) ui_event(k, x, y); }

/* Somebody presses the shutter: whatever it is at, it comes to an end. */
PAGE void cam_hurry(void) { if (is_open) stopping = d_enough = 1; }

/* One round. 1: call again at once, 0: there is nothing to do */
PAGE int cam_round(void)
{
    int k;
    if (!is_open) return 0;
    (void)now();
    if (!ui_step()) { shut(0); return 0; }
    in_maker = 1; k = maker_step(); in_maker = 0;
    return k || wants_open() || news != ui_shown;
}

/* What is on the display if that has changed, as red, green, blue, 255. */
PAGE const uint8_t *cam_picture(void)
{
    int i; uint32_t *o = (uint32_t *)(void *)out;
    if (!fresh) return NULL;
    fresh = 0;
    for (i = 0; i < DOTS; i++) { const uint32_t v = seen[i]; o[i] = 0xFF000000u | (v & 0xFF00) | (v >> 16 & 255) | (v & 255) << 16; }
    return out;
}

/* The shutter: this raw is on the card now. */
PAGE void cam_shoot(const uint8_t *raw, uint32_t n)
{
    char path[PATH];
    if (is_open) shut(1);
    if (++number_ > 9999) number_ = 1;
    put(path, sizeof path, CARD "DCIM/100EOS_R/IMG_%04d.CR3", number_);
    if (cam_file(path, raw, n)) { taken++; newest_look(); }
}
static int of_;
PAGE int cam_frame(void) { of_ = 0; return frame_now(&of_); }       /* what the display says after a photo */
PAGE int cam_frames(void) { return of_; }
PAGE const char *cam_film(void) { static roll r; return roll_get(0, &r) ? r.name : ""; }
PAGE int cam_ready(void) { return lab_ready(); }                    /* the plate for a full roll */
PAGE int cam_develops(void) { return lab.on; }
PAGE void cam_new_films(void) { if (is_open) maker_do(DO_FILMS); }

/* The prints on the card, for taking them home: the n-th one's path, or nothing. */
PAGE const char *cam_print(int n)
{
    int i;
    for (i = 0; i < files_; i++) if (len(file[i].path) > 4 && !compare(file[i].path + len(file[i].path) - 4, ".JPG") && !n--) return file[i].path;
    return "";
}
PAGE uint32_t cam_size(const char *path) { const int n = f_size(path); return n < 0 ? 0 : (uint32_t)n; }
PAGE int cam_read(const char *path, uint8_t *to, uint32_t n) { return file_read(path, to, n); }
