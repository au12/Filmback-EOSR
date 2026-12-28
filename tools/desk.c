/*
 * desk.c - Filmback on a computer: all of the app, with a folder for the card.
 *
 *     desk CARD WIDTH OUT_FOLDER WORD ...
 *
 * WIDTH is 720 or 1024. The words are what somebody does with it, one after the other:
 *
 *     open close          Trash
 *     prev next left right up down set back info play zoom
 *     tap:X:Y             a finger, in units of the page
 *     slide:X:Y:TO_X:TO_Y
 *     wait                until nothing is left to do
 *     fine                stops with an error if a photo could not be shown
 *     work:N              only so many steps of the maker
 *     same                stops with an error if the screen isn't what it would be with all of the page drawn anew
 *     shot:NAME           the screen, as OUT_FOLDER/NAME.ppm
 *     photo:FILE          the camera takes this one: a copy goes to the card
 *     day:YYYY-MM-DD  battery:N  sleeps:SECONDS  room:MB
 *     memory:late|none|there      whether the camera has lent it
 *     start:MS            the start picture, so long after it began
 *     pass:MS             time goes by
 *
 * It is for writing pages and for taking their pictures. Everything about time and about
 * two tasks at once is left to the virtual camera in vr/, which runs the real program.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app/app.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *card; static char *pool_; static uint32_t clock_ = 5000, px[PAGE_W * PAGE_H], seen_px[PAGE_W * PAGE_H];
static int is_open, in_maker, lends = 1, has_pool, battery = 4, sleeps, room_mb = 24000, today = 26 << 9 | 12 << 5 | 26, folder_ = 100, number_, shows;
#define POOL (14 << 20)

static const char *real(const char *p) { static char b[4][1200]; static int k; k = (k + 1) & 3; snprintf(b[k], sizeof b[k], "%s/%s", card, strncmp(p, CARD, 3) ? p : p + 3); return b[k]; }

/* ---- sys.h */
uint32_t now(void) { return clock_; }
static void turn(void) { static int deep; if (in_maker && !deep) { deep = 1; ui_step(); deep = 0; } }
void rest(int ms) { clock_ += (uint32_t)ms; turn(); }
unsigned lock(void) { return 0; }
void unlock(unsigned was) { (void)was; }
void ring(void) { }

static FILE *open_[8];
static int a_file(const char *path, const char *how) { int i; FILE *f = fopen(real(path), how); clock_ += 17; if (!f) return 0; for (i = 1; i < 8; i++) if (!open_[i]) { open_[i] = f; return i; } fprintf(stderr, "desk: too many files open\n"); abort(); }
int f_open(const char *p) { struct stat s; if (stat(real(p), &s) || S_ISDIR(s.st_mode)) { clock_ += 17; return 0; } return a_file(p, "rb"); }
int f_create(const char *p) { return a_file(p, "wb+"); }
int f_read(int f, void *to, uint32_t n) { clock_ += 17 + n / 90000; return (int)fread(to, 1, n, open_[f]); }
int f_write(int f, const void *p, uint32_t n) { clock_ += 17 + n / 90000; return (int)fwrite(p, 1, n, open_[f]); }
int f_seek(int f, uint32_t at) { return !fseek(open_[f], (long)at, SEEK_SET); }
void f_close(int f) { fclose(open_[f]); open_[f] = NULL; clock_ += 5; }
int f_size(const char *p) { struct stat s; clock_ += 5; return stat(real(p), &s) ? -1 : (int)s.st_size; }
void f_remove(const char *p) { clock_ += 17; remove(real(p)); }
void f_folder(const char *p) { clock_ += 17; mkdir(real(p), 0777); }
int f_list(const char *folder, f_each *fn, void *ctx)
{
    DIR *d = opendir(real(folder)); struct dirent *e;
    if (!d) return 0;
    while ((e = readdir(d)) != NULL) {
        f_entry x; struct stat s; char p[1500];
        if (e->d_name[0] == '.' && (!e->d_name[1] || e->d_name[1] == '.')) continue;
        snprintf(p, sizeof p, "%s/%s", real(folder), e->d_name);
        if (stat(p, &s)) continue;
        x.name = e->d_name; x.size = (uint32_t)s.st_size; x.stamp = (uint32_t)s.st_mtime; x.folder = S_ISDIR(s.st_mode);
        if (!fn(ctx, &x)) break;
    }
    closedir(d);
    return 1;
}

int cam_folder(void) { return folder_; }
int cam_number(void) { return number_; }
int cam_room(void) { return room_mb; }
int cam_battery(void) { return battery; }
int cam_sleeps(void) { return sleeps; }
int cam_memory(void) { return 1200; }
int cam_today(void) { return today; }
void cam_names(char *folder, char *letters) { put(folder, 9, "%dEOS_R", folder_); copy(letters, "IMG_", 5); }
int cam_lends(void) { return lends; }
uint32_t *screen(int *pitch, int *w, int *h) { *pitch = page.pitch; *w = page.w; *h = page.h; return seen_px; }
void cam_about(void) { say("  on a computer"); }
void cam_menu(void) { }
void screen_shown(void) { }
void show(int x0, int y0, int x1, int y1) { shows++; for (; y0 < y1; y0++) memcpy(seen_px + y0 * page.pitch + x0, page.px + y0 * page.pitch + x0, (size_t)(x1 - x0) * 4); }

/* ---- */
static void lend(void) { memset(pool_, 0xA7, POOL); maker_begin(pool_, POOL); has_pool = 1; }
static void shut(int hurry)
{
    stopping = 1; if (has_pool) maker_end(hurry);
    has_pool = 0; memset(pool_, 0x5A, POOL); stopping = 0; is_open = 0; memset(seen_px, 0, sizeof seen_px);
    if (!hurry) maker_save();
}
static void round_(void) { if (is_open && !ui_step()) shut(0); }
static int work(void) { int k; if (!is_open || !has_pool) return 0; in_maker = 1; k = maker_step(); in_maker = 0; clock_ += 3; return k; }
static void until_quiet(void) { int i; for (i = 0; i < 200000 && is_open; i++) { round_(); if (is_open && !work() && !wants_open() && news == ui_shown) break; } }

static void count_photos(const char *file)
{
    /* DCIM/100EOS_R/IMG_0001.CR3: the camera counts on from there */
    const char *s = strstr(file, "DCIM/"); int a, b;
    if (s && sscanf(s + 5, "%3d", &a) == 1 && sscanf(s + 5 + 9 + 4, "%4d", &b) == 1) { folder_ = a; number_ = b; }
}

static int find_newest(void *ctx, const f_entry *e)
{
    const int n = len(e->name) == 12 ? atoi(e->name + 4) : 0;
    (void)ctx;
    if (!e->folder && !compare(e->name + len(e->name) - 4, ".CR3") && n > number_) number_ = n;
    return 1;
}

int main(int argc, char **argv)
{
    static const char *const word[] = { "", "prev", "next", "left", "right", "up", "down", "set", "back", "info", "play", "zoom" }; int i, k, w; char *raw;
    if (argc < 4) { fprintf(stderr, "usage: desk CARD WIDTH OUT_FOLDER WORD ..., see the top of tools/desk.c\n"); return 2; }
    card = argv[1]; w = atoi(argv[2]);
    d_page(px, w, w, w == PAGE_W ? PAGE_H : 480);
    raw = malloc(POOL + 64); pool_ = (char *)(((uintptr_t)raw + 63) & ~(uintptr_t)63);
    f_list(CARD "DCIM/100EOS_R", find_newest, NULL);
    app_start(); rolls_start();
    for (i = 4; i < argc; i++) {
        const char *s = argv[i]; int x, y, x2, y2, y_, m, d;
        for (k = 1; k < COUNT(word) && strcmp(s, word[k]); k++) { }
        if (k < COUNT(word)) { ui_event(k, 0, 0); round_(); }
        else if (!strcmp(s, "open")) { if (!is_open) { if (lends > 0) lend(); is_open = 1; ui_open(OPEN_HOME); round_(); } }
        else if (!strcmp(s, "close")) { if (is_open) shut(0); }
        else if (!strcmp(s, "shutter")) { if (is_open) shut(1); }
        else if (!strcmp(s, "wait")) until_quiet();
        else if (!strcmp(s, "fine")) {
            int q; uint32_t key = A_SAMPLE;
            for (q = -1; q < photos; q++) { if (q >= 0) key = photo[q] & 0xFFFFFF; if (want_trouble(key)) { fprintf(stderr, "desk: photo %u at word %d: %s\n", (unsigned)key, i, fb_error(want_trouble(key))); return 1; } }
        }
        else if (!strcmp(s, "same")) {
            static uint32_t is[PAGE_W * PAGE_H]; int q;
            if (!is_open) continue;
            round_(); if (!is_open || news != ui_shown || wants_open()) continue;         /* pictures have yet to come: until then others stand in for them */
            memcpy(is, seen_px, sizeof is); ui_all(); round_();
            for (q = 0; q < page.w * page.h && is[q] == page.px[q]; q++) { }
            if (q < page.w * page.h) { fprintf(stderr, "desk: at word %d the page isn't what it should be: %d, %d of %d\n", i, q % page.w, q / page.w, page.w); return 1; }
        }
        else if (sscanf(s, "work:%d", &x) == 1) { while (x-- > 0) { round_(); work(); } round_(); }
        else if (sscanf(s, "tap:%d:%d", &x, &y) == 2) { ui_event(T_DOWN, x, y); ui_event(T_UP, x, y); round_(); }
        else if (sscanf(s, "slide:%d:%d:%d:%d", &x, &y, &x2, &y2) == 4) { ui_event(T_DOWN, x, y); ui_event(T_UP, x2, y2); round_(); }
        else if (sscanf(s, "day:%d-%d-%d", &y_, &m, &d) == 3) today = (y_ - 2000) << 9 | m << 5 | d;
        else if (sscanf(s, "battery:%d", &x) == 1) battery = x;
        else if (sscanf(s, "sleeps:%d", &x) == 1) sleeps = x;
        else if (sscanf(s, "room:%d", &x) == 1) room_mb = x;
        else if (sscanf(s, "pass:%d", &x) == 1) { clock_ += (uint32_t)x; round_(); }
        else if (sscanf(s, "start:%d", &x) == 1) start_draw(x);
        else if (!strncmp(s, "memory:", 7)) { lends = s[7] == 'l' ? 0 : s[7] == 'n' ? -1 : 1; if (is_open && lends > 0 && !has_pool) lend(); }
        else if (!strncmp(s, "photo:", 6)) {
            char to[1500], cmd[4000];
            if (is_open) shut(1);
            snprintf(to, sizeof to, "%s/DCIM/%dEOS_R/IMG_%04d.%s", card, folder_, number_ + 1, strstr(s, ".JPG") ? "JPG" : "CR3");
            snprintf(cmd, sizeof cmd, "mkdir -p '%s/DCIM/%dEOS_R' && cp --reflink=auto '%s' '%s'", card, folder_, s + 6, to);
            if (system(cmd)) return 1;
            count_photos(to); taken++;
        }
        else if (!strncmp(s, "shot:", 5)) {
            char p[1500]; FILE *f; int q;
            round_();
            snprintf(p, sizeof p, "%s/%s.ppm", argv[3], s + 5);
            if (!(f = fopen(p, "wb"))) { fprintf(stderr, "desk: cannot write %s\n", p); return 1; }
            fprintf(f, "P6\n%d %d\n255\n", page.w, page.h);
            for (q = 0; q < page.w * page.h; q++) { const uint32_t v = seen_px[q]; const uint8_t c[3] = { (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v }; fwrite(c, 1, 3, f); }
            fclose(f);
        }
        else { fprintf(stderr, "desk: what is %s?\n", s); return 2; }
    }
    if (is_open) shut(0);
    free(raw);
    return 0;
}
