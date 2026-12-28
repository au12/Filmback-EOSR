/*
 * lab.c - develops rolls.
 *
 * A raw is only ever read. After each print the roll's progress is saved, so a dead
 * battery costs one frame's work. A photo that is taken in between comes first: then the
 * print that is being made is given up, and made again when Filmback goes on.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

lab_view lab;
int lab_roll;
uint32_t lab_one;

static uint8_t *bench; static uint32_t bench_len;       /* the engine's memory while developing */
static fb_result result;
static char half[PATH];                 /* a print that was cut off by a photo */

/* ----------------------------------------------------------- how much there is */

int lab_is_done(const roll *r, uint32_t key) { return (key <= r->done && !mark_out(key)) || mark_printed(key); }

/* Frames of a roll without a print. */
int lab_left(const roll *r)
{
    int i, n, first, left = 0;
    if (!photos) return MAX(frames_of(r) - r->prints - r->failed, 0);
    n = roll_photos(r, &first);
    for (i = 0; i < n; i++) { const uint32_t key = photo[first + i] & 0xFFFFFF; left += key > r->done && !mark_out(key) && !mark_printed(key); }
    return left;
}

int lab_waiting(int *rolls)
{
    int i, n = 0, k = 0;
    for (i = 0; i < ROLLS; i++) { const roll r = st.r[i]; if (r.number && r.is == ROLL_WAITING) { const int left = lab_left(&r); n += left; k += left > 0; } }
    if (rolls) *rolls = k;
    return n;
}

/* Where it is kept how long a print of this size takes. */
uint16_t *lab_took(int size) { return size < 2 ? &st.set.ms[size] : &st.set.ms_half; }

/* Seconds for so many frames: as it was the last time, or as it has been worked out. */
int lab_guess(int frames)
{
    static const uint16_t about[3] = { 280, 48, 200 }; const uint16_t took = *lab_took(st.set.size); const int tenths = took ? took : about[st.set.size];
    return (frames * tenths + 9) / 10;
}

int lab_minutes(void)
{
    const int left = lab.total - lab.done, s = lab_guess(left) - (lab.rows ? lab_guess(1) * lab.row / lab.rows : 0);
    return (MAX(s, 1) + 59) / 60;
}

/* ----------------------------------------------------------- one frame */

static int tick(void *ctx, int done, int total)
{
    (void)ctx;
    lab.row = done; lab.rows = total;   /* the darkroom looks at that, and draws the rows that are new. All of the page would take a third as long as the print itself */
    return maker_tick() || lab.stop;
}

int  lab_untidy(void) { return half[0] != 0; }
void lab_tidy(void)   { if (half[0]) { f_remove(half); half[0] = 0; } }

/* Is there no such file, for sure? Opening one can fail for a moment. So the list of its folder
 * has to show others, or the raw beside it, and not this one. */
typedef struct { char name[13]; int raw, it, others; } sought;
static int look_for(void *ctx, const f_entry *e)
{
    sought *s = ctx; const int n = len(s->name) - 3;
    s->others = 1;
    if (e->folder || len(e->name) != n + 3 || memcmp(e->name, s->name, (size_t)n)) return 1;
    if (!compare(e->name, s->name)) s->it = 1; else if (!compare(e->name + n, "CR3")) s->raw = 1;
    return !s->it;
}
static int is_missing(const char *path, int beside)
{
    char in[PATH]; sought s; int i;
    copy(in, path, sizeof in);
    for (i = len(in); i > 0 && in[i] != '/'; i--) { }
    in[i] = 0; copy(s.name, path + i + 1, sizeof s.name); s.raw = s.it = s.others = 0;
    f_list(in, look_for, &s);
    return (beside ? s.raw : s.others) && !s.it;
}

/* It can't be read. Is that the raw's fault? If the card doesn't answer, the roll has to wait, or
 * all that is left of it would be given up. */
static int is_damaged(const char *raw)
{
    const int n = f_size(raw); int f, there;
    if (n < 0) return is_missing(raw, 0);
    if (!n) return 1;
    if (!(f = f_open(raw))) return 0;
    there = f_seek(f, (uint32_t)n - 1) && f_read(f, room_mem, 1) == 1;      /* its last byte: then it is too short */
    f_close(f);
    return there;
}

/* Did Filmback make this file? The camera's own JPEG is never replaced. */
static int ours(const char *path)
{
    char *b = (char *)room_mem; int i, n = file_read(path, b, 1024);
    if (n < 0) return is_missing(path, 1);
    if (n < 1024) return f_size(path) < 1024;               /* a beginning of ours, cut off: Canon's are never that short */
    for (i = 0; i < 1016; i++) if (!memcmp(b + i, "Filmback", 8)) return 1;
    return 0;
}

static void make_folder(const roll *r)
{
    char path[PATH];
    put(path, sizeof path, PHOTOS_IN "/ROLL%04d", r->number);
    f_folder(path);
}

/* A photo just taken may still be on its way to the card: wait until it has stopped growing. */
static void settled(const char *path)
{
    int size = f_size(path), before = -2, i;
    for (i = 0; i < 40 && (size != before || size < 300000) && !stopping && !lab.stop; i++) { rest(300); before = size; size = f_size(path); }
}

static int frame(const roll *r, uint32_t key, int number, const fb_tables *t)
{
    char raw[PATH], print[PATH], words[64], by[24]; static files f; fb_opts o; fb_io io; fb_work w; int rc = FB_STOPPED, i, beside = st.set.beside;
    photo_path(key, raw);
    print_path(r, key, beside, print);
    if ((beside && !ours(print)) || (beside && r->again)) { beside = 0; make_folder(r); print_path(r, key, 0, print); }
    if (key == (photo[photos - 1] & 0xFFFFFF)) settled(raw);

    look_opts(&o, r->ev + mark_ev(key));
    o.quality = 92; o.stamp = st.set.date; o.seed = key;
    put(by, sizeof by, "Filmback %s", VERSION);
    put(words, sizeof words, "Roll %d, frame %d, %s", r->number, number, r->name);
    o.software = by; o.note = words;
    io.ctx = &f; io.start = files_start; io.finish = files_finish; io.tick = tick;
    w.mem = bench; w.len = bench_len;
    lab_tidy();

    for (i = 0; i < 2 && !stopping && !lab.stop; i++) {     /* a read that fails gets a second chance */
        memset(&f, 0, sizeof f);
        lab.row = 0; news++;
        rc = !(f.raw = f_open(raw)) ? FB_E_READ : !(f.print = f_create(print)) ? FB_E_WRITE : fb_develop(&w, &io, t, &o, &result);
        if (f.raw) f_close(f.raw);
        if (f.print) f_close(f.print);
        if ((rc == FB_OK || rc == FB_E_DAMAGED) && !stopping && f_size(print) != (int)result.bytes) { note("frame %d: %d bytes on the card, %d written", number, f_size(print), (int)result.bytes); rc = FB_E_WRITE; }
        if (rc != FB_E_READ) break;
        rest(300);
    }
    if (rc == FB_E_READ && !stopping && is_damaged(raw)) { note("its raw is too short, or gone"); rc = FB_E_LAYOUT; }
    if (rc && rc != FB_E_DAMAGED && stopping) rc = FB_STOPPED;
    if (rc && rc != FB_E_DAMAGED && f.print) {
        copy(half, print, PATH);
        if (!stopping) lab_tidy();      /* otherwise it has to wait: the card belongs to the photo now */
    }
    if (st.set.detail) note("card %d ms, %d KB; check %x", (int)f.waited, (int)(f.moved >> 10), (int)result.check);
    return rc;
}

/* -------------------------------------------------------- whole rolls */

/* The oldest roll that waits, or the one that was asked for. */
static int next_roll(roll *r)
{
    int i;
    if (lab_roll) return roll_get(lab_roll, r) && (lab_one ? !lab.done : lab_left(r) > 0);
    for (i = ROLLS - 1; i >= 0; i--) if (st.r[i].number && st.r[i].is == ROLL_WAITING) return roll_get(st.r[i].number, r);
    return 0;
}

/* What the darkroom shows of this frame, before the long work begins: the page says what it wants. */
static void show_first(void)
{
    const uint32_t t = now(); const int mine = ++news;
    while (now() - t < 3000 && !stopping && !lab.stop) if (!maker_serve(0)) { if (ui_shown - mine >= 0) break; rest(10); }
}

/* What has changed of a roll. The page may have changed other things of it in the meantime. */
static void book(int number, int prints, int failed, uint32_t done, int is, uint32_t seconds)
{
    const unsigned was = lock(); roll r;
    if (roll_get(number, &r)) {
        r.prints = (uint16_t)(r.prints + prints); r.failed = (uint16_t)(r.failed + failed); r.seconds += seconds;
        if (done) r.done = done;
        if (is && r.is != ROLL_LOADED) r.is = (uint8_t)is;
        r.day = (uint16_t)cam_today();
        roll_put(&r);
    }
    unlock(was);
}

static int one_roll(roll *r)
{
    fb_tables *t; int i, rc, n, first; const int film_is = film_find(r->file), dots = fb_print_w(st.set.size); const uint32_t began = now();
    n = roll_photos(r, &first);
    lab.roll = r->number; lab.frames = n; lab.film = film_is;
    memcpy(lab.accent, r->accent, 3); lab.kind = r->kind; copy(lab.name, r->name, sizeof lab.name);
    if (film_is < 0) { note("roll %d: its film %s isn't on the card", r->number, r->file); return FB_E_RECIPE; }
    if ((rc = film_tables(film_is, &t)) != FB_OK) return rc;
    if (!st.set.beside || r->again) make_folder(r);

    for (i = 0; i < n; i++) {
        const uint32_t key = photo[first + i] & 0xFFFFFF; uint32_t took;
        if (lab_one ? key != lab_one : key <= r->done) continue;
        if (!lab_one && (mark_out(key) || mark_printed(key))) { book(r->number, 0, 0, key, 0, 0); continue; }
        lab.key = key; lab.frame = i + 1; lab.ev = r->ev + mark_ev(key); lab.row = 0;
        took = now();
        show_first();
        if ((rc = film_tables(film_is, &t)) != FB_OK) return rc;            /* it may have had to make way */
        if (t->dots != dots) {              /* grain is made for prints of one size */
            static fb_film f;
            if ((rc = film_read(r->file, &f, (char *)room_mem)) != FB_OK) return rc;
            if ((rc = fb_film_grain(&f, dots, t, room_mem)) != FB_OK) return rc;
        }
        cache_hold((const uint8_t *)t);
        rc = frame(r, key, lab.frame, t);
        cache_let_go();
        took = now() - took;
        if (rc == FB_STOPPED || rc == FB_E_WRITE || rc == FB_E_READ || rc == FB_E_MEMORY) return rc;
        if (rc) {
            char name[12]; photo_tag(key, name);
            note("%s: %s", name, fb_error(rc));
            st.set.fault = (uint8_t)rc; st.set.fault_key = key; lab.failed++; lab.bad = key; lab.bad_frame = lab.frame;
        }
        if (!rc || rc == FB_E_DAMAGED) {
            uint16_t *ms = lab_took(st.set.size);
            lab.prints++; *ms = (uint16_t)(*ms ? (*ms * 3 + took / 100) / 4 : took / 100);
        }
        if (lab_one) mark_set(key, mark_ev(key), 0, 1);
        book(r->number, !rc || rc == FB_E_DAMAGED, rc && rc != FB_E_DAMAGED, lab_one ? 0 : key, 0, took / 1000);
        lab.done++; news++;
        state_save();
        if (marks_unsaved()) marks_save();
        st.set.stayed = (uint8_t)MAX(st.set.stayed, MIN((now() - lab.since) / 60000, 255));
        { char name[12]; photo_tag(key, name); note("%s roll %d: %d ms, %d KB", name, r->number, (int)took, (int)(result.bytes >> 10)); }
        log_save();                         /* the camera may be off before the next one */
        if (lab_one) return FB_OK;
    }
    if (lab_one) { lab.done = 1; lab.total = 0; return FB_OK; }     /* it isn't on the card any more. The roll waits as before */
    book(r->number, 0, 0, 0, ROLL_DONE, (now() - began) / 1000);
    state_save();
    return FB_OK;
}

void develop(void)
{
    roll r; int rc = FB_OK; uint8_t *was = work_mem; uint32_t len_was = work_len, more; const uint32_t keep = page.w == PAGE_W ? 4700u << 10 : 3500u << 10;
    lab.prints = lab.failed = lab.done = 0; lab.result = -1; lab.bad = 0; lab.since = now();
    if (!looks || taken) rolls_look(photo ? photo : (uint32_t *)(void *)(room_mem - ((PHOTOS * 6 + 63) & ~63)), (uint32_t *)(void *)room_mem);
    marks_load();
    if (proofs_new) proofs_save();
    st.set.at_work = 1; st.set.job_roll = (uint16_t)lab_roll; st.set.job_one = lab_one;
    if (lab_one) lab.total = 1;
    else if (lab_roll) lab.total = roll_get(lab_roll, &r) ? lab_left(&r) : 0;
    else lab.total = lab_waiting(NULL);
    changed(); state_save();
    note("developing %d frames", lab.total);
    lab.on = 1; news++;
    work_mem = bench = cache_shrink(keep, &more); work_len = bench_len = len_was + more;
    while (rc == FB_OK && next_roll(&r)) rc = one_roll(&r);
    work_mem = was; work_len = len_was; cache_grow(more);
    lab.result = stopping ? FB_STOPPED : rc; lab.on = 0; news++;
    st.set.cut = 0; changed();              /* the camera is still alive */
    if (stopping) st.set.at_work = 2;       /* a photo comes first: this goes on later */
    else { st.set.at_work = 0; state_save(); }      /* done, or somebody has pressed Stop, or it can't go on */
    note("developing ended: %s; %d prints, %d not", fb_error(lab.result), lab.prints, lab.failed);
    if (!stopping) log_save();
    news++;
}

/* While Filmback is closed: is there a roll to talk about, and may it be developed without anybody's help? */
int lab_ready(void)
{
    roll r; int i, n = 0;
    if (st.set.full == FULL_NOTHING) return 0;
    if (roll_get(0, &r) && r.length && r.frames + taken >= r.length) n = r.length;
    if (st.set.at_work) for (i = 0; i < ROLLS; i++) if (st.r[i].number && st.r[i].is == ROLL_WAITING) n += MAX(st.r[i].frames - st.r[i].prints - st.r[i].failed, 0);
    if (!n) return 0;
    if (st.set.full == FULL_SAYS || st.set.cut >= 2 || !cam_battery()) return 1;
    return cam_sleeps() && cam_sleeps() < lab_guess(n) + 60 ? 1 : 2;        /* it would fall asleep over it */
}

/* --------------------------------------------------- deleting prints
 * Only files that Filmback made: the .JPG files in DCIM/ROLLnnnn. A raw never ends in
 * .JPG and never lies in there. */

typedef struct { char name[60][13]; int n; } some;
static int gather(void *ctx, const f_entry *f)
{
    some *s = ctx; const int k = len(f->name);
    if (f->folder || k < 5 || k > 12 || compare(f->name + k - 4, ".JPG")) return 1;
    copy(s->name[s->n++], f->name, 13);
    return s->n < COUNT(s->name);
}

void prints_delete(int number)
{
    some *s = (some *)(void *)room_mem; char path[PATH], last[13] = ""; int i, first, n; roll r;
    maker_result = FB_OK;
    if (!roll_get(number, &r) || r.is != ROLL_DONE) return;
    for (;;) {
        put(path, sizeof path, PHOTOS_IN "/ROLL%04d", number);
        s->n = 0;
        if (!f_list(path, gather, s) || !s->n || stopping) break;
        if (same(last, s->name[0])) { note("%s/%s stays", path, last); break; }
        copy(last, s->name[0], 13);
        for (i = 0; i < s->n && !maker_tick(); i++) { put(path, sizeof path, PHOTOS_IN "/ROLL%04d/%s", number, s->name[i]); f_remove(path); }
    }
    if (stopping || !roll_get(number, &r)) return;
    n = roll_photos(&r, &first);
    if (!r.again) for (i = 0; i < n; i++) { const uint32_t key = photo[first + i] & 0xFFFFFF; if (mark_printed(key)) mark_set(key, mark_ev(key), mark_out(key), 0); }
    r.prints = r.failed = 0; r.done = 0;    /* it stays among the prints, and can be developed again there */
    roll_put(&r);
    note("the prints of roll %d are deleted", number);
}
