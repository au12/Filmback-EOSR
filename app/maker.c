/*
 * maker.c - makes what the pages show, and does all else that takes a while.
 *
 * One thing after the other, always the one that is needed most: first what the page on the
 * screen has asked for, in that order, and when nothing is left to do, the small photos for
 * the contact sheets. Everything it does can stop within a few hundredths of a second,
 * because the shutter comes first. In between it lets the page be drawn, and the rest of the
 * camera do its work; see rest() in sys.h.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

volatile int stopping, news, maker_result;
uint8_t *work_mem, *room_mem;
uint32_t work_len;

static volatile int asked, doing;       /* DO_...                         */
static uint8_t *pool; static uint32_t pool_len;
static int warmed;                      /* what the first page showed the last time is there, if it can be */

/* ---------------------------------------------- what the page asks for */

#define WANTS 72
static thing want[WANTS]; static uint8_t soon[WANTS];   /* soon: not on the page yet */
static volatile int wants, want_round;  /* so many; goes up with every page */
static volatile int making;             /* 1: something the page asked for */
static int making_soon;                 /* 1: something it may ask for next */
static struct { uint32_t key; int why; } trouble[24];   /* photos without a picture */
static int troubles;
static thing refused[12];               /* what could not be made for another reason, such as no room */
static volatile int refusals;

static void wish(const thing *t, int is_soon)
{
    int i;
    for (i = 0; i < refusals; i++) if (!memcmp(&refused[i], t, sizeof *t)) return;
    for (i = 0; i < wants; i++) if (!memcmp(&want[i], t, sizeof *t)) return;
    if (wants < WANTS) { want[wants] = *t; soon[wants++] = (uint8_t)is_soon; }
}

void wants_begin(void) { wants = 0; want_round++; cache_draw(); }
void wants_end(void)   { if (wants) ring(); }
int  wants_open(void)  { int i; for (i = 0; i < wants && soon[i]; i++) { } return i < wants || (making && !making_soon); }        /* what may come next doesn't count */
void wants_again(void) { refusals = 0; }

int want_trouble(uint32_t key)
{
    int i;
    for (i = 0; i < troubles; i++) if (trouble[i].key == key) return trouble[i].why;
    return 0;
}

static void bad_photo(uint32_t key, int why)
{
    if (want_trouble(key) || why == FB_STOPPED || stopping || (making_soon && why == FB_E_MEMORY)) return;
    if (troubles == COUNT(trouble)) { memmove(trouble, trouble + 1, sizeof trouble - sizeof trouble[0]); troubles--; }
    trouble[troubles].key = key; trouble[troubles].why = why; troubles++;
    if (key != A_SAMPLE) { char n[12]; photo_tag(key, n); note("no picture of %s: %s", n, fb_error(why)); }
}

uint32_t picture_id(void) { static uint32_t n; return ++n; }
static thing can_thing(int f, int which) { thing t; memset(&t, 0, sizeof t); t.is = A_CAN; t.film = (uint8_t)f; t.step = (uint8_t)which; t.w = (uint16_t)page.w; return t; }

const image *want_can(int f, int which)
{
    const thing t = can_thing(f, which); const picture *p;
    if (f < 0 || f >= films) return NULL;
    p = (const picture *)(const void *)cache_find(&t);
    if (p) return &p->im;
    wish(&t, 0);
    return NULL;
}

static thing photo_thing(uint32_t key, int f, int ev, int w, int h)
{
    thing t;
    memset(&t, 0, sizeof t);
    t.is = A_PICTURE; t.film = (uint8_t)f; t.ev = (int8_t)ev; t.w = (uint16_t)d_dots(w); t.h = (uint16_t)d_dots(h); t.key = key;
    return t;
}

const image *small_photo(uint32_t key, int f, int ev, int w, int h)
{
    const thing t = photo_thing(key, f, ev, w, h); const picture *p = (const picture *)(const void *)cache_small(&t);
    return p && key && f >= 0 ? &p->im : NULL;
}

const image *want_photo(uint32_t key, int f, int ev, int w, int h)
{
    const thing t = photo_thing(key, f, ev, w, h); const picture *p;
    if (f < 0 || f >= films || !key) return NULL;
    p = (const picture *)(const void *)cache_find(&t);
    if (p) return &p->im;
    if (want_trouble(key)) return NULL;
    wish(&t, 0);
    p = (const picture *)(const void *)cache_like(&t);
    return p ? &p->im : NULL;
}

/* What the next click will show, made ahead of time if there is room. */
void want_soon(uint32_t key, int f, int ev, int w, int h)
{
    const thing t = photo_thing(key, f, ev, w, h);
    if (f >= 0 && f < films && key && !cache_soon(&t) && !want_trouble(key)) wish(&t, 1);
}

const image *want_part(uint32_t key, int f, int ev, int w, int h, int x, int y)
{
    thing t; const picture *p;
    if (f < 0 || f >= films || !key || want_trouble(key)) return NULL;
    memset(&t, 0, sizeof t);
    t.is = A_PICTURE; t.step = 1; t.film = (uint8_t)f; t.ev = (int8_t)ev; t.w = (uint16_t)d_dots(w); t.h = (uint16_t)d_dots(h); t.x = (int16_t)x; t.y = (int16_t)y; t.key = key;
    p = (const picture *)(const void *)cache_find(&t);
    if (p) return &p->im;
    wish(&t, 0);
    p = (const picture *)(const void *)cache_like(&t);
    return p ? &p->im : NULL;
}

void looks_change(void) { cache_drop(A_PICTURE); news++; }

/* ------------------------------------------------------------- the card */

int maker_tick(void)
{
    static uint32_t rested;
    if (now() - rested >= 25) { rest(2); rested = now(); }
    return stopping;
}

static int making_round; static thing making_what;
/* A photo that nobody wants to see any more isn't unpacked to its end. */
static int still_wanted(void)
{
    int i;
    if (!making || making_round == want_round) return 1;
    for (i = 0; i < wants; i++) if (want[i].key == making_what.key) return 1;
    return wants == 0;
}
static int tick(void *ctx, int done, int total) { (void)ctx; (void)done; (void)total; return maker_tick() || !still_wanted(); }

void files_start(void *ctx, fb_job *j)
{
    files *f = ctx; const int which = j->file == FB_FILE_PRINT, h = which ? f->print : f->raw; const uint32_t t = now();
    j->got = -1; j->busy = 0;
    if (stopping || (which && f->full)) return;         /* what comes after a gap is of no use */
    if (f->at[which] != j->off && !f_seek(h, j->off)) return;
    j->got = j->write ? f_write(h, j->buf, j->len) : f_read(h, j->buf, j->len);
    f->at[which] = j->off + (uint32_t)MAX(j->got, 0);
    if (which && j->got != (int32_t)j->len) f->full = 1;
    f->waited += now() - t; f->moved += (uint32_t)MAX(j->got, 0);
}
void files_finish(void *ctx, fb_job *j) { (void)ctx; (void)j; }

/* ---------------------------------------------------- films, cartridges */

static int from_pack(uint32_t at, void *to, uint32_t n)
{
    static int f; int ok;
    if (!to) { if (f) f_close(f); f = 0; return 1; }        /* it stays open as long as Filmback does */
    if (stopping || !pack.magic || (!f && !(f = f_open(PACK)))) return 0;
    ok = f_seek(f, at) && f_read(f, to, n) == (int)n;
    return ok;
}

/* Things of the same kind lie one after the other in the pack: when several are wanted, one
 * reading brings all of them. each: bytes. */
static void several(int is, int which, uint32_t at, uint32_t each)
{
    uint32_t i, from = FILMS, to = 0; int k; uint8_t need[FILMS] = { 0 };
    for (k = 0; k < wants; k++) if (want[k].film < films && !soon[k] && (is == A_CAN ? want[k].is == A_CAN && want[k].step == which : want[k].is == A_PICTURE)) need[want[k].film] = 1;
    need[making_what.film] = 1;
    for (k = 0; k < films; k++) if (need[k] && film[k].packed >= 0) { from = MIN(from, (uint32_t)film[k].packed); to = MAX(to, (uint32_t)film[k].packed + 1); }
    to = MIN(to, from + work_len / each);
    if (from >= to || !from_pack(at + from * each, work_mem, (to - from) * each)) return;
    for (k = 0; k < films; k++) {
        thing t = can_thing(k, which); uint8_t *p; const uint32_t head = is == A_CAN ? sizeof(picture) : 0;
        if (!need[k] || film[k].packed < 0 || (i = (uint32_t)film[k].packed) < from || i >= to) continue;
        if (is == A_TABLE) { memset(&t, 0, sizeof t); t.is = A_TABLE; t.film = (uint8_t)k; }
        if (cache_find(&t)) continue;
        if (!(p = cache_new(&t, head + each))) return;
        if (is == A_CAN) {
            can_place c; picture *q = (picture *)(void *)p;
            can_size(d_dots(can_units[which]), &c);
            q->im.id = picture_id(); q->im.w = c.w; q->im.h = c.h; q->im.px = (const uint32_t *)(const void *)(p + head);
        }
        memcpy(p + head, work_mem + (i - from) * each, each);
        cache_done(&t, 1);
        if (maker_tick()) return;
    }
}

int film_tables(int i, fb_tables **to)
{
    thing t; uint8_t *p; int rc, k, missing = 0; const uint32_t began = now();
    memset(&t, 0, sizeof t); t.is = A_TABLE; t.film = (uint8_t)i;
    if (!(p = cache_find(&t)) && film[i].packed >= 0) {
        for (k = 0; k < wants; k++) if (want[k].is == A_PICTURE && want[k].film != i) { thing o = t; o.film = want[k].film; missing += !cache_find(&o); }
        if (missing >= 4) { several(A_TABLE, 0, pack.tables_at, pack.table_size); p = cache_find(&t); }
    }
    if (p) { *to = (fb_tables *)(void *)p; return FB_OK; }
    if (!(p = cache_new(&t, sizeof(fb_tables)))) return FB_E_MEMORY;
    if (film[i].packed >= 0 && from_pack(pack.tables_at + (uint32_t)film[i].packed * pack.table_size, p, pack.table_size)) rc = FB_OK;
    else {
        static fb_film f;
        rc = film_read(film[i].file, &f, (char *)room_mem);
        if (!rc) rc = fb_film_bake(&f, fb_matrix_r, FB_FULL_W, (fb_tables *)(void *)p);
    }
    cache_done(&t, !rc);
    if (!rc) spent(ON_FILM, now() - began);
    *to = (fb_tables *)(void *)p;
    return rc;
}

static int make_can(const thing *t)
{
    can_place c; const int high = d_dots(can_units[t->step]), scale = page.w == PAGE_W; uint8_t *p; picture *q; uint32_t size; int rc = FB_OK;
    can_size(high, &c); size = (uint32_t)(c.w * c.h * 4);
    if (film[t->film].packed >= 0 && pack.can_size[scale][t->step] == size && t->step == CAN_SMALL) { several(A_CAN, CAN_SMALL, pack.cans_at[scale][CAN_SMALL], size); if (cache_find(t)) return FB_OK; }
    if (!(p = cache_new(t, (uint32_t)sizeof *q + size))) return FB_E_MEMORY;
    q = (picture *)(void *)p; q->im.id = picture_id(); q->im.w = c.w; q->im.h = c.h; q->im.px = (const uint32_t *)(const void *)(q + 1);
    if (film[t->film].packed < 0 || pack.can_size[scale][t->step] != size || !from_pack(pack.cans_at[scale][t->step] + (uint32_t)film[t->film].packed * size, p + sizeof *q, size)) {
        static fb_film f;
        film_label(&film[t->film], &f);
        rc = can_room(high) <= work_len ? can_draw(&f, high, (uint32_t *)(void *)(p + sizeof *q), work_mem) : FB_E_MEMORY;
    }
    cache_done(t, !rc);
    return rc;
}

/* -------------------------------------------- photos before any film
 *
 * The small copy in each raw has 1620 x 1080 dots and takes a fifth of a second to unpack.
 * For the contact sheets a very small one of each photo is kept on the card, in one file for
 * each page of a roll. */

#define UP 64                           /* bytes in front of the dots     */
typedef struct { fb_neg neg; fb_seen seen; } negative;
_Static_assert(sizeof(negative) <= UP, "UP is too small");

#define PROOF_W 135
#define PROOF_H 90
#define PROOF_STEP 12
#define A_PAGE 36                       /* photos in a file               */
typedef struct { uint32_t key, mark; uint16_t w, h; fb_seen seen; } proof_head;     /* it is kept on the card: no pointers in it */
#define PROOF (512 + PROOF_W * PROOF_H * 4 + 40)
_Static_assert(PROOF % 512 == 0 && sizeof(proof_head) <= 512, "a proof has whole blocks");
uint32_t proofs_new;                    /* the page of the roll that has some that aren't on the card yet; 0: none */
static uint32_t whole[8]; static int wholes;        /* pages that have all of theirs */

static void proofs_file(uint32_t page_is, char *path) { put(path, PATH, OUR "/PROOFS/ROLL%04d.PR%d", (int)(page_is >> 4), (int)(page_is & 15) + 1); }

static thing proofs_thing(uint32_t page_is) { thing t; memset(&t, 0, sizeof t); t.is = A_PROOFS; t.key = page_is; return t; }

void proofs_save(void)
{
    const thing t = proofs_thing(proofs_new); const uint8_t *p = proofs_new ? cache_find(&t) : NULL; char path[PATH];
    proofs_new = 0;
    if (!p || stopping) return;
    proofs_file(t.key, path);
    f_folder(OUR "/PROOFS");
    if (!file_write(path, p, A_PAGE * PROOF) && !stopping) note("%s could not be saved", path);
}

/* The one roll that a photo is on, and its place there. */
static int roll_of(uint32_t key, int *at)
{
    int i, first;
    for (i = 0; i < ROLLS; i++) {
        const roll r = st.r[i];
        if (!r.number || r.again || key <= r.from || (r.is != ROLL_LOADED && key > r.to)) continue;
        if (roll_photos(&r, &first) <= 0) continue;
        *at = photo_after(key) - 1 - first;
        return *at >= 0 ? r.number : 0;
    }
    return 0;
}

/* Where the small one of this photo is, or should be. The page of its roll comes from the card. */
static uint32_t proofs_at;              /* the page that proof_of() was about */
static proof_head *proof_of(uint32_t key)
{
    int at, number = photos ? roll_of(key, &at) : 0; thing t; uint8_t *p; char path[PATH]; int f, ok = 0;
    if (!number || at / A_PAGE > 8) return NULL;
    t = proofs_thing(proofs_at = (uint32_t)number << 4 | (uint32_t)(at / A_PAGE));
    if (!(p = cache_find(&t))) {
        if (proofs_new) proofs_save();
        if (!(p = cache_new(&t, A_PAGE * PROOF))) return NULL;
        proofs_file(t.key, path);
        if ((f = f_open(path)) != 0) { ok = f_read(f, p, A_PAGE * PROOF) == A_PAGE * PROOF; f_close(f); }
        if (!ok) memset(p, 0, A_PAGE * PROOF);
        cache_done(&t, 1);
    }
    return (proof_head *)(void *)(p + (at % A_PAGE) * PROOF);
}

static int proof_good(const proof_head *h, uint32_t key) { return h && h->key == key && h->mark == photo_mark(key) && h->seen.ok; }

/* So many of the small raw's dots each way go into one, for a picture of this size. */
static const uint8_t steps[] = { 12, 6, 4, 2, 1 };
static int step_for(int need) { int i; for (i = 0; i < COUNT(steps) - 1 && 1620 / steps[i] * 21 / 20 < need; i++) { } return i; }

/* Unpacking takes much longer than all else. So whatever the page wants of this photo besides is made in one go; and
 * of the last one a large copy, since that is what is looked at next. 0: nothing more. */
static int also(uint32_t key, int step)
{
    int i, least = step;
    for (i = 0; i < wants; i++) if (want[i].is == A_PICTURE && !want[i].step && want[i].key == key) least = MIN(least, steps[step_for(MAX(want[i].w, want[i].h))]);
    if (photos && (photo[photos - 1] & 0xFFFFFF) == key) least = MIN(least, 2);
    return least < step ? least : 0;
}

/* Reads a raw. to: where the large one goes, or NULL; proof: where a small one goes, or NULL; more: a larger one still.
 * piece: only that of all its dots. */
static int unpack(uint32_t key, int step, const thing *piece, uint8_t *to, proof_head *proof, int more_step, uint8_t *more)
{
    static fb_raw raw; static files f; fb_io io; fb_work w; fb_neg neg[3]; fb_seen seen; char path[PATH]; int n = 0, rc, m = -1; const uint32_t began = now();
    memset(neg, 0, sizeof neg); memset(&f, 0, sizeof f);
    io.ctx = &f; io.start = files_start; io.finish = files_finish; io.tick = tick;
    if (to) {
        neg[n].w = (uint16_t)step; neg[n].dots = (fb_dot *)(void *)(to + UP);
        if (piece) { neg[n].w = piece->w; neg[n].h = piece->h; neg[n].left = (uint16_t)piece->x; neg[n].top = (uint16_t)piece->y; neg[n].all_w = 1620; neg[n].all_h = 1080; }
        if (step <= 4) neg[n].light = to + UP + (piece ? piece->w * piece->h : 1620 / step * (1080 / step)) * 4;
        n++;
    }
    if (more) {
        m = n;
        neg[n].w = (uint16_t)more_step; neg[n].dots = (fb_dot *)(void *)(more + UP);
        if (more_step <= 4) { neg[n].light = more + UP + 1620 / more_step * (1080 / more_step) * 4; if (to) neg[0].light = NULL; }      /* it is made once */
        n++;
    }
    if (proof) { neg[n].w = PROOF_STEP; neg[n].dots = (fb_dot *)(void *)((uint8_t *)proof + 512); n++; }
    photo_path(key, path);
    if (stopping) return FB_STOPPED;
    if (!(f.raw = f_open(path))) return FB_E_READ;
    w.mem = work_mem; w.len = work_len;
    rc = fb_negative(&w, &io, &raw, neg, n, &seen);
    f_close(f.raw);
    if (!rc) { spent(ON_RAW, now() - began); spent(ON_CARD, f.waited); }
    if (rc) return rc;
    if (to) { negative *q = (negative *)(void *)to; q->neg = neg[0]; q->seen = seen; }
    if (more) { negative *q = (negative *)(void *)more; q->neg = neg[m]; q->seen = seen; }
    if (more && to && step <= 4) memcpy(to + UP + 1620 / step * (1080 / step) * 4, more + UP + 1620 / more_step * (1080 / more_step) * 4, FB_LIGHT_W * FB_LIGHT_H);
    if (proof) { proof->w = neg[n - 1].w; proof->h = neg[n - 1].h; proof->seen = seen; proof->mark = photo_mark(key); proof->key = key; }
    return FB_OK;
}

/* The picture that comes with Filmback, for a card without a photo. */
static int sample(uint8_t *to, uint32_t n)
{
    sample_head h; negative *q = (negative *)(void *)to;
    if (file_read(SAMPLE, to, n) != (int)n) return FB_E_READ;
    memcpy(&h, to, sizeof h);
    if (h.magic != SAMPLE_MAGIC || h.w != 1620 / SAMPLE_STEP || h.h != 1080 / SAMPLE_STEP) return FB_E_LAYOUT;
    memset(q, 0, sizeof *q);
    q->neg.w = h.w; q->neg.h = h.h; q->seen = h.seen;
    return FB_OK;
}

static uint32_t negative_size(int step) { return UP + (uint32_t)(1620 / step * (1080 / step) * 4) + (step <= 4 ? FB_LIGHT_W * FB_LIGHT_H : 0); }

/* A photo with at least so many dots. */
static int negative_of(uint32_t key, int step, negative *to)
{
    int is = step, rc; uint8_t *p = cache_negative(key, step, &is); proof_head *h = p || key == A_SAMPLE ? NULL : proof_of(key);
    if (step < PROOF_STEP && proof_good(h, key)) h = NULL;      /* that one is there already */
    if (h) cache_hold((const uint8_t *)h);
    if (!p && !(step >= PROOF_STEP && proof_good(h, key))) {
        thing t, m; uint8_t *more = NULL; memset(&t, 0, sizeof t); m = t; t.is = A_NEGATIVE; t.step = (uint8_t)(is = key == A_SAMPLE ? SAMPLE_STEP : step); t.key = key;
        if (!(step >= PROOF_STEP && h) && !(p = cache_new(&t, negative_size(is)))) return FB_E_MEMORY;
        if (key != A_SAMPLE && (m.step = (uint8_t)also(key, step)) != 0) {
            if (p) cache_hold(p);
            m.is = A_NEGATIVE; m.key = key; more = cache_new(&m, negative_size(m.step));
        }
        rc = key == A_SAMPLE ? sample(p, negative_size(is)) : unpack(key, step, NULL, p, h && !proof_good(h, key) ? h : NULL, m.step, more);
        if (p) cache_done(&t, !rc);
        if (more) cache_done(&m, !rc);
        if (rc) return rc;
        if (h) proofs_new = proofs_at;
    }
    if (p) {
        *to = *(const negative *)(const void *)p;
        to->neg.dots = (fb_dot *)(void *)(p + UP); to->neg.light = is <= 4 ? p + UP + 1620 / is * (1080 / is) * 4 : NULL;
        cache_hold(p);
    } else { memset(to, 0, sizeof *to); to->neg.w = h->w; to->neg.h = h->h; to->seen = h->seen; to->neg.dots = (fb_dot *)(void *)((uint8_t *)h + 512); }
    return FB_OK;
}

void look_opts(fb_opts *o, int ev)
{
    memset(o, 0, sizeof *o);
    o->ev = (int16_t)(ev * 100 / 3); o->wb = st.set.wb; o->auto_ev = st.set.even; o->size = st.set.size;
    o->no_grain = st.set.effects == ONLY_GLOW || st.set.effects == NEITHER;
    o->no_glow = st.set.effects == ONLY_GRAIN || st.set.effects == NEITHER;
}

/* A part of the photo, dot for dot from the small raw. */
static int make_part(const thing *t)
{
    fb_tables *film_; negative n; fb_opts o; fb_pic pic; fb_part part; picture *q; thing piece; uint8_t *p; int rc, w, h, x, y, rx, ry, rw, rh, turned, back_x, back_y, way;
    if (t->key == A_SAMPLE) return FB_E_LAYOUT;
    if ((rc = film_tables(t->film, &film_)) != FB_OK) return rc;
    cache_hold((const uint8_t *)film_);
    if ((rc = negative_of(t->key, PROOF_STEP, &n)) != FB_OK) { bad_photo(t->key, rc); return rc; }     /* how the camera was held */
    way = n.seen.orientation; turned = way == 6 || way == 8; back_x = way == 3 || way == 6; back_y = way == 3 || way == 8;
    w = turned ? 1080 : 1620; h = turned ? 1620 : 1080;
    x = MAX(MIN(t->x * w / 1000 - t->w / 2, w - t->w), 0); y = MAX(MIN(t->y * h / 1000 - t->h / 2, h - t->h), 0);
    rw = MIN(t->w, w); rh = MIN(t->h, h);
    part.x = (int32_t)(((int64_t)x << 16) / w); part.y = (int32_t)(((int64_t)y << 16) / h); part.w = (int32_t)(((int64_t)rw << 16) / w); part.h = (int32_t)(((int64_t)rh << 16) / h);
    /* the same in the raw, as the sensor lies: a little more, in steps of 16 */
    x = back_x ? w - x - rw : x; y = back_y ? h - y - rh : y;
    rx = turned ? y : x; ry = turned ? x : y; w = turned ? rh : rw; h = turned ? rw : rh;
    memset(&piece, 0, sizeof piece); piece.is = A_NEGATIVE; piece.step = 1; piece.key = t->key;
    piece.x = (int16_t)(MAX(rx - 1, 0) & ~15); piece.y = (int16_t)(MAX(ry - 1, 0) & ~15);
    piece.w = (uint16_t)(MIN((rx + w + 17) & ~15, 1620) - piece.x); piece.h = (uint16_t)(MIN((ry + h + 17) & ~15, 1080) - piece.y);
    if (!(p = cache_find(&piece))) {
        if (!(p = cache_new(&piece, UP + (uint32_t)piece.w * piece.h * 4 + FB_LIGHT_W * FB_LIGHT_H))) return FB_E_MEMORY;
        rc = unpack(t->key, 1, &piece, p, NULL, 0, NULL);
        cache_done(&piece, !rc);
        if (rc) { bad_photo(t->key, rc); return rc; }
    }
    cache_hold(p);
    n = *(const negative *)(const void *)p; n.neg.dots = (fb_dot *)(void *)(p + UP); n.neg.light = p + UP + piece.w * piece.h * 4;
    if (!(q = (picture *)(void *)cache_new(t, (uint32_t)(sizeof *q + (size_t)(rw * rh) * 4)))) return FB_E_MEMORY;
    q->im.id = picture_id(); q->im.w = pic.w = pic.pitch = rw; q->im.h = pic.h = rh; q->im.px = pic.at = (uint32_t *)(void *)(q + 1);
    look_opts(&o, t->ev);
    rc = fb_show(film_, &n.neg, &n.seen, &o, &part, &pic, room_mem);
    cache_done(t, !rc);
    return rc;
}

static int make_picture(const thing *t)
{
    const fb_part all = { 0, 0, 65536, 65536 }; fb_tables *film_; negative n; fb_opts o; fb_pic pic; picture *q; uint32_t began; int rc, i, w, h, across, down;
    if ((rc = film_tables(t->film, &film_)) != FB_OK) return rc;
    cache_hold((const uint8_t *)film_);
    /* first the room for the picture; what it is made from has to do with the rest */
    if (!(q = (picture *)(void *)cache_new(t, (uint32_t)(sizeof *q + (size_t)(t->w * t->h) * 4)))) return FB_E_MEMORY;
    i = step_for(MAX(t->w, t->h));
    while ((rc = negative_of(t->key, steps[i], &n)) == FB_E_MEMORY && i > 0) i--;
    if (rc) { cache_done(t, 0); bad_photo(t->key, rc); return rc; }
    i = n.seen.orientation == 6 || n.seen.orientation == 8;
    across = i ? n.neg.h : n.neg.w; down = i ? n.neg.w : n.neg.h;
    w = t->w; h = (w * down + across / 2) / across;
    if (h > t->h) { h = t->h; w = MIN((h * across + down / 2) / down, t->w); }
    if (t->w - w == 1) w = t->w;        /* no dark line beside it */
    if (t->h - h == 1) h = t->h;
    q->im.id = picture_id(); q->im.w = pic.w = pic.pitch = w; q->im.h = pic.h = h; q->im.px = pic.at = (uint32_t *)(void *)(q + 1);
    look_opts(&o, t->ev);
    began = now(); rc = fb_show(film_, &n.neg, &n.seen, &o, &all, &pic, room_mem);
    if (!rc) spent(ON_PICTURE, now() - began);
    cache_trim(t, (uint32_t)(sizeof *q + (size_t)(w * h) * 4));
    cache_done(t, !rc);
    return rc;
}

/* ---------------------------------------------------------- one after the other */

static int make(const thing *t, int is_soon)
{
    int rc; uint32_t began;
    making_what = *t; making_round = want_round; making = 1;
    cache_let_go(); cache_ahead(making_soon = is_soon);
    began = now();
    rc = t->is == A_CAN ? make_can(t) : t->step ? make_part(t) : make_picture(t);
    if (!rc && t->is == A_CAN) spent(ON_CAN, now() - began);
    cache_let_go(); cache_ahead(making_soon = 0);
    making = 0;
    if (!rc) news++;
    return rc;
}

/* A large picture of a photo that has yet to be unpacked: if there is a small one from before, that is laid on its film
 * first. It is soft, but there at once. 1: it is there, or something else was tried. */
static int draft(const thing *t)
{
    thing s = *t; int is, k; const int most = MAX(t->w, t->h);
    if (t->is != A_PICTURE || t->step || most <= 200 || t->key == A_SAMPLE || cache_negative(t->key, steps[step_for(most)], &is) || cache_small(t) || cache_like(t)) return 0;
    if (!proof_good(proof_of(t->key), t->key)) return 0;
    k = most <= 270 ? 2 : 4;
    s.w = (uint16_t)(t->w / k); s.h = (uint16_t)(t->h / k);
    return make(&s, 0) == FB_OK;
}

/* One thing the page has asked for. cans: only a cartridge. */
int maker_serve(int cans)
{
    thing t; int i, rc, found = 0, is_soon = 0; unsigned was = lock();
    for (i = 0; i < wants && !found; i++) if (!cans || want[i].is == A_CAN) {
        t = want[i]; is_soon = soon[i]; found = 1;
        memmove(want + i, want + i + 1, (size_t)(wants - i - 1) * sizeof t); memmove(soon + i, soon + i + 1, (size_t)(wants - i - 1)); wants--;
    }
    unlock(was);
    if (!found) return 0;
    if (!is_soon && t.film < films && !cache_find(&t) && draft(&t)) {
        was = lock();
        if (wants < WANTS) { memmove(want + 1, want, (size_t)wants * sizeof t); memmove(soon + 1, soon, (size_t)wants); want[0] = t; soon[0] = 0; wants++; }
        unlock(was);
        return 1;
    }
    if (t.film < films && !cache_find(&t) && (rc = make(&t, is_soon)) != FB_OK && !stopping) {
        if (rc != FB_STOPPED && !want_trouble(t.key)) {     /* not again and again: only once somebody has done something */
            if (refusals < COUNT(refused)) refused[refusals++] = t;
            if (rc != FB_E_MEMORY || st.set.detail) note("kind %d of film %d, %d x %d: %s", t.is, t.film, t.w, t.h, fb_error(rc));
        }
        news++;                         /* somebody else came first: the page asks again */
    } else if (!wants) news++;
    return 1;
}

/* Nothing else to do: the small photos of the rolls that aren't printed yet. */
static int beforehand(void)
{
    int i, k, first, p;
    if (!photos || cam_battery() < 2) return 0;
    for (i = 0; i < ROLLS; i++) {
        const roll r = st.r[i]; int n;
        if (!r.number || r.again || r.is == ROLL_DONE) continue;
        n = MIN(roll_photos(&r, &first), 9 * A_PAGE);
        for (p = 0; p * A_PAGE < n; p++) {
            const uint32_t id = (uint32_t)r.number << 4 | (uint32_t)p; int done = 0, all = MIN(n - p * A_PAGE, A_PAGE);
            for (k = 0; k < wholes; k++) if (whole[k] == id) done = 1;
            if (done) continue;
            for (k = 0; k < all; k++) {
                const uint32_t key = photo[first + p * A_PAGE + k] & 0xFFFFFF; proof_head *h; int rc;
                if (want_trouble(key)) continue;
                cache_let_go();
                if (!(h = proof_of(key))) return 0;
                if (proof_good(h, key)) continue;
                cache_hold((const uint8_t *)h);
                rc = unpack(key, 0, NULL, NULL, h, 0, NULL);
                if (rc) bad_photo(key, rc); else proofs_new = proofs_at;
                return 1;
            }
            if (proofs_new) proofs_save();
            if (wholes < COUNT(whole)) whole[wholes++] = id; else return 0;
            return 1;
        }
    }
    return 0;
}

int maker_step(void)
{
    if (stopping) return 0;
    if (!warmed && films) { warmed = 1; reached(AT_MEMORY); warm_load(); reached(AT_KEPT); return 1; }
    if (maker_serve(1)) return 1;
    if (!films) asked |= DO_FILMS;
#define NOW(what) ((asked & (what)) ? (doing = (what), asked &= ~(what), 1) : 0)
    if (NOW(DO_LOOK)) { if (state_load()) ui_only(&home); rolls_look((uint32_t *)(void *)pool, (uint32_t *)(void *)room_mem); marks_load(); if (looks) { reached(AT_LIST); warm_check(); } }
    else if (!films && !(doing & DO_FILMS) && NOW(DO_FILMS)) { if (films_look((char *)room_mem)) { cache_drop(0); news++; } }
    else if (NOW(DO_DEVELOP)) develop();
    else if (maker_serve(0)) return 1;
    else if (NOW(DO_FILMS)) { if (films_look((char *)room_mem)) { cache_drop(0); news++; } }
    else if (NOW(DO_REPORT)) { maker_result = report_save() ? FB_OK : FB_E_WRITE; news++; }
    else if (NOW(DO_DELETE)) { prints_delete(lab_roll); news++; }
    else if (state_unsaved()) state_save();
    else if (marks_unsaved() && photos) marks_save();
    else if (from_pack(0, NULL, 0), proofs_new && !wants) proofs_save();
    else if (ui_shows(&home) && warm_save()) { }
    else return beforehand();
    doing = 0;
    return 1;
}

void maker_do(int what)  { const unsigned was = lock(); asked |= what; unlock(was); ring(); }
void maker_undo(int what) { const unsigned was = lock(); asked &= ~what; unlock(was); }
int  maker_doing(void)   { return asked | doing; }

void maker_begin(void *mem, uint32_t size)
{
    const uint32_t lists = (PHOTOS * 6 + 63) & ~63u, work = (fb_need() + 65535) & ~65535u; uint8_t *p = (uint8_t *)(((uintptr_t)mem + 63) & ~(uintptr_t)63);
    size -= (uint32_t)(p - (uint8_t *)mem); size &= ~63u;
    pool = p; pool_len = size; photos = 0; photo = NULL; looks = 0; troubles = refusals = wholes = 0; proofs_new = 0; making = doing = warmed = 0; warm_begin();
    room_mem = p + lists;
    work_len = work; work_mem = p + size - work;
    cache_begin(room_mem + FB_SHOW_ROOM, size - work - lists - FB_SHOW_ROOM);
    fb_tick = maker_tick;
    maker_do(DO_LOOK | DO_FILMS);
    news++;
}

void maker_end(int hurry)
{
    unsigned was;
    if (!hurry) { stopping = 0; if (proofs_new) proofs_save(); if (ui_shows(&home)) warm_save(); stopping = 1; }
    from_pack(0, NULL, 0);
    was = lock();
    wants = 0; photos = 0; photo = NULL; asked = 0;
    unlock(was);
    cache_end();
    pool = work_mem = room_mem = NULL; pool_len = work_len = 0;
}

int  maker_left(void) { return state_unsaved() || marks_unsaved() || lab_untidy(); }
void maker_save(void) { lab_tidy(); if (marks_unsaved()) marks_save(); state_save(); }
