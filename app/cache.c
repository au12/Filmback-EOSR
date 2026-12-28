/*
 * cache.c - what has been made for the pages: pictures, cartridges, film tables, and
 * photos before any film, in the memory that Canon lends.
 *
 * The page asks for a thing and gets it, or nothing; then the maker makes it. What
 * hasn't been asked for the longest makes way for something new, but never what the page
 * on the screen needs.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

#define ENTRIES 160
typedef struct { thing is; uint32_t size, used; uint8_t *at; uint8_t ready; } entry;
static entry *e;                        /* by where they lie              */
static volatile int entries;
static uint8_t *base; static uint32_t total, draws;
static const uint8_t *held[4]; static int holds;        /* what the maker works with stays */
static int ahead;                       /* 1: what is being made isn't on the page yet */

void cache_begin(void *mem, uint32_t size)
{
    const uint32_t list = (ENTRIES * sizeof(entry) + 63) & ~63u;
    e = mem; entries = 0; holds = 0;
    base = (uint8_t *)mem + list; total = size - list;
}

void cache_end(void)
{
    const unsigned was = lock();
    entries = 0; e = NULL; base = NULL; total = 0; holds = 0;
    unlock(was);
}

void cache_draw(void) { draws++; }

static int place(const thing *t)
{
    int i;
    for (i = 0; i < entries; i++) if (!memcmp(&e[i].is, t, sizeof *t)) return i;
    return -1;
}

uint8_t *cache_find(const thing *t)
{
    const unsigned was = lock(); const int i = place(t); uint8_t *p = NULL;
    if (i >= 0) { e[i].used = draws; if (e[i].ready) p = e[i].at; }
    unlock(was);
    return p;
}

/* Is it there already? It may be wanted soon: it stays longer than other things, but the page
 * comes first. */
int cache_soon(const thing *t)
{
    const unsigned was = lock(); const int i = place(t), is = i >= 0 && e[i].ready;
    if (i >= 0 && e[i].used != draws) e[i].used = draws - 1;
    unlock(was);
    return is;
}

/* The same photo as large, on another film or in another light: better than a dark frame until the right one is there.
 * It stays with the one it took the last time. */
uint8_t *cache_like(const thing *t)
{
    static const uint8_t *last; const unsigned was = lock(); int i, best = -1;
    for (i = 0; i < entries; i++) if (e[i].ready && e[i].is.is == t->is && e[i].is.key == t->key && e[i].is.step == t->step && e[i].is.w == t->w && e[i].is.h == t->h && (best < 0 || (e[best].at != last && (e[i].at == last || e[i].used > e[best].used)))) best = i;
    if (best >= 0) last = e[best].at;
    unlock(was);
    return best < 0 ? NULL : e[best].at;
}

/* The same photo on the same film: the largest of those that are smaller. */
uint8_t *cache_small(const thing *t)
{
    const unsigned was = lock(); int i, best = -1;
    for (i = 0; i < entries; i++) if (e[i].ready && e[i].is.is == t->is && e[i].is.key == t->key && e[i].is.film == t->film && e[i].is.ev == t->ev && !e[i].is.step && e[i].is.w < t->w && (best < 0 || e[i].is.w > e[best].is.w)) best = i;
    unlock(was);
    return best < 0 ? NULL : e[best].at;
}

/* That photo before any film, with at least as many dots. The one with the fewest of those. */
uint8_t *cache_negative(uint32_t key, int step, int *is)
{
    const unsigned was = lock(); int i, best = -1;
    for (i = 0; i < entries; i++) if (e[i].ready && e[i].is.is == A_NEGATIVE && e[i].is.key == key && !e[i].is.w && e[i].is.step <= step && (best < 0 || e[i].is.step > e[best].is.step)) best = i;
    if (best >= 0) { e[best].used = draws; *is = e[best].is.step; }
    unlock(was);
    return best < 0 ? NULL : e[best].at;
}

static void out(int i) { memmove(e + i, e + i + 1, (size_t)(entries - i - 1) * sizeof *e); entries--; }

void cache_forget(const thing *t)
{
    const unsigned was = lock(); const int i = place(t);
    if (i >= 0) out(i);
    unlock(was);
}

void cache_drop(int is)
{
    const unsigned was = lock(); int i;
    for (i = entries - 1; i >= 0; i--) if (!is || e[i].is.is == is) out(i);
    unlock(was);
}

/* All that the page on the screen shows. Nothing may be made or thrown away meanwhile. */
void cache_page(void (*fn)(void *ctx, const thing *t, const uint8_t *p, uint32_t size), void *ctx)
{
    int i;
    for (i = 0; i < entries; i++) if (e[i].ready && e[i].used == draws) fn(ctx, &e[i].is, e[i].at, e[i].size);
}

/* Every picture of that photo, and what they are made from. */
void cache_drop_photo(uint32_t key)
{
    const unsigned was = lock(); int i;
    for (i = entries - 1; i >= 0; i--) if (e[i].is.key == key && (e[i].is.is == A_PICTURE || e[i].is.is == A_NEGATIVE)) out(i);
    unlock(was);
}

void cache_hold(const uint8_t *p) { if (holds < COUNT(held)) held[holds++] = p; }
void cache_let_go(void)           { holds = 0; }
void cache_ahead(int is)          { ahead = is; }

/* hard: also what this page has been made from, though never what it shows */
static int may_go(int i, int hard)
{
    int k;
    if (!e[i].ready || (e[i].is.is == A_PROOFS && e[i].is.key == proofs_new)) return 0;
    if (ahead && e[i].used == draws - 1 && e[i].is.is == A_PICTURE) return 0;     /* one of those doesn't push out another */
    if (e[i].used == draws && !(hard && (e[i].is.is == A_NEGATIVE || e[i].is.is == A_PROOFS || e[i].is.is == A_TABLE))) return 0;
    for (k = 0; k < holds; k++) if (held[k] >= e[i].at && held[k] < e[i].at + e[i].size) return 0;
    return 1;
}

/* What pictures are made from goes to the upper end, everything else to the lower one: so a
 * large piece doesn't leave the rest in two halves. */
uint8_t *cache_new(const thing *t, uint32_t size)
{
    uint8_t *p = NULL; unsigned was; const int high = t->is == A_NEGATIVE;
    size = (size + 63) & ~63u;
    cache_forget(t);
    while (!p && base) {
        int i, k, best = -1; uint32_t gap, least = ~0u; const uint8_t *end = base;
        was = lock();
        for (i = 0; i <= entries; i++) {        /* the smallest gap that is large enough, or the highest */
            gap = (uint32_t)((i < entries ? e[i].at : base + total) - end);
            if (gap >= size && (high || gap < least)) { least = gap; best = i; p = base + (end - base) + (high ? gap - size : 0); }
            if (i < entries) end = e[i].at + e[i].size;
        }
        if (p && entries < ENTRIES) {
            memmove(e + best + 1, e + best, (size_t)(entries - best) * sizeof *e);
            e[best].is = *t; e[best].at = p; e[best].size = size; e[best].used = draws; e[best].ready = 0;
            entries++;
            unlock(was);
            return p;
        }
        for (p = NULL, best = -1, k = 0; k < 2 && best < 0; k++) for (i = 0; i < entries; i++) if (may_go(i, k) && (best < 0 || e[i].used < e[best].used)) best = i;
        if (best >= 0) out(best);
        unlock(was);
        if (best < 0) return NULL;
    }
    return NULL;
}

/* It has become smaller than it might have. */
void cache_trim(const thing *t, uint32_t size)
{
    const unsigned was = lock(); const int i = place(t);
    size = (size + 63) & ~63u;
    if (i >= 0 && size < e[i].size) e[i].size = size;
    unlock(was);
}

void cache_done(const thing *t, int ok)
{
    const unsigned was = lock(); const int i = place(t);
    if (i >= 0) { if (ok) e[i].ready = 1; else out(i); }
    unlock(was);
}

/* The upper end of the memory, for developing: only the first keep bytes stay ours. */
uint8_t *cache_shrink(uint32_t keep, uint32_t *rest)
{
    uint8_t *p;
    cache_drop(0);
    keep = MIN(keep, total); p = base + keep; *rest = total - keep; total = keep;
    return p;
}
void cache_grow(uint32_t by) { total += by; }

uint32_t cache_room(void) { return total; }
