/*
 * warm.c - what the first page showed the last time, kept on the card.
 *
 * All that has been made is gone when Canon gets its memory back. But the first page mostly shows
 * the same things again: the cartridge, and photos of which only one or two are new. So its pictures
 * are kept in HOME.DAT, as they were made. They are there before the first page is drawn, while
 * the card's folders and the new raws have yet to be read.
 *
 * Nothing depends on this file. If it is missing, damaged or from another version, if a film or a
 * setting has been changed, or if another raw has got the number of an old one, the picture is
 * made anew.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

#define KEPT OUR "/HOME.DAT"
#define MAGIC 0x4D484246u               /* "FBHM" */
#define MOST 12
typedef struct { thing is; uint32_t size, mark, film[2]; char file[32]; } one;         /* film: its recipe's size and time */
_Static_assert(sizeof(one) == 64, "it has whole lines");
typedef struct {
    uint32_t magic, count, all, how, key[3], end;   /* key: the roll's newest photos; end: stands behind it as well, so that half a file is known as that */
    one      is[MOST];
    uint32_t check, none[7];
} head;
_Static_assert(sizeof(head) % 64 == 0, "what follows has to lie on round addresses");

static uint32_t recent[3], saved_is;    /* what the file on the card holds, as a number */
static struct { uint32_t key, mark; } to_check[MOST];
static int checks;

/* Whatever else a picture depends on: the settings, the page, and who made it. */
static uint32_t how(void)
{
    const uint32_t is[4] = { (uint32_t)(st.set.wb | st.set.even << 8 | st.set.effects << 16), (uint32_t)page.w, pack.mine, crc32(VERSION, sizeof VERSION - 1) };
    return crc32(is, sizeof is);
}

uint32_t warm_key(int i) { i -= taken; return i >= 0 && i < COUNT(recent) ? recent[i] : 0; }

void warm_begin(void) { memset(recent, 0, sizeof recent); saved_is = 0; checks = 0; }

/* The first thing that the maker does. */
void warm_load(void)
{
    head h; int f, i, k, n = 0; uint32_t at = 0;
    if (stopping || !films || !(f = f_open(KEPT))) return;
    if (f_read(f, work_mem, sizeof h) == (int)sizeof h) {
        memcpy(&h, work_mem, sizeof h);
        if (h.magic == MAGIC && h.count <= MOST && h.how == how() && h.check == crc32(&h, offsetof(head, check)) && h.all <= work_len - 64) n = f_read(f, work_mem, h.all + 64) == (int)h.all + 64;
    }
    f_close(f);
    if (!n || *(uint32_t *)(void *)(work_mem + h.all) != h.end) return;
    for (i = 0; i < (int)h.count; at += h.is[i++].size) {
        thing t = h.is[i].is; picture *q;
        h.is[i].file[FILE_NAME - 1] = 0;
        k = film_find(h.is[i].file);
        if (k < 0 || film[k].size != h.is[i].film[0] || film[k].stamp != h.is[i].film[1] || h.is[i].size > h.all - at) continue;
        t.film = (uint8_t)k;
        if (cache_find(&t) || !(q = (picture *)(void *)cache_new(&t, h.is[i].size))) continue;
        memcpy(q, work_mem + at, h.is[i].size);
        q->im.px = (const uint32_t *)(const void *)(q + 1); q->im.id = picture_id();
        if (q->im.w < 1 || q->im.h < 1 || sizeof *q + (uint32_t)q->im.w * (uint32_t)q->im.h * 4 > h.is[i].size) { cache_done(&t, 0); continue; }
        cache_done(&t, 1);
        if (t.is == A_PICTURE) { to_check[checks].key = t.key; to_check[checks++].mark = h.is[i].mark; }
    }
    memcpy(recent, h.key, sizeof recent); saved_is = h.end;
    news++;
}

/* The card's folders have been read: are these still the same raws? */
void warm_check(void)
{
    int i;
    for (i = 0; i < checks; i++) if (photo_mark(to_check[i].key) != to_check[i].mark) cache_drop_photo(to_check[i].key);
    checks = 0;
}

typedef struct { head *h; const uint8_t *at[MOST]; } list;
static void each(void *ctx, const thing *t, const uint8_t *p, uint32_t size)
{
    list *l = ctx; one *o = &l->h->is[l->h->count];
    if (l->h->count == MOST || !(t->is == A_CAN || (t->is == A_PICTURE && !t->step && t->key != A_SAMPLE && t->w <= d_dots(316))) || t->film >= films) return;
    if (l->h->all + size + 64 > work_len - sizeof(head)) return;
    o->is = *t; o->is.film = 0; o->size = size; o->mark = t->is == A_PICTURE ? photo_mark(t->key) : 0;
    o->film[0] = film[t->film].size; o->film[1] = film[t->film].stamp; copy(o->file, film[t->film].file, FILE_NAME);
    l->at[l->h->count++] = p; l->h->all += size;
}

/* Called when the first page is on the screen with everything, and nothing else is left to do. 1: there was something to write */
int warm_save(void)
{
    list l; roll r; int i, first; uint8_t *to = work_mem + sizeof(head); uint32_t is = 0;
    if (stopping || !looks || !roll_get(0, &r) || film_find(r.file) < 0) return 0;
    l.h = (head *)(void *)work_mem;
    memset(l.h, 0, sizeof(head));
    cache_page(each, &l);
    if (!l.h->count) return 0;
    i = roll_photos(&r, &first);
    { int k; for (k = 0; k < COUNT(recent); k++) recent[k] = k < i ? photo[first + i - 1 - k] & 0xFFFFFF : 0; }
    l.h->magic = MAGIC; l.h->how = how(); memcpy(l.h->key, recent, sizeof recent);
    for (i = 0; i < (int)l.h->count; i++) is += crc32(&l.h->is[i], sizeof(one));        /* in whatever order they lie */
    is = l.h->end = is ^ crc32(l.h->key, sizeof recent) ^ l.h->how;
    if (is == saved_is) return 0;
    l.h->check = crc32(l.h, offsetof(head, check));
    for (i = 0; i < (int)l.h->count; i++) { memcpy(to, l.at[i], l.h->is[i].size); to += l.h->is[i].size; }
    memset(to, 0, 64); *(uint32_t *)(void *)to = is;
    if (file_write(KEPT, work_mem, sizeof(head) + l.h->all + 64) || !stopping) saved_is = is;       /* a card that doesn't take it isn't asked again and again */
    return 1;
}
