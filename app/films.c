/*
 * films.c - the film recipes in FILMBACK/FILMS.
 *
 * Any .FLM or .FS file in there is a film. ORDER.TXT, if it is there, says which come
 * first, one file name a line; the others follow by name.
 *
 * What was read is kept in FILMS.IDX, with the size and time of each file. So the next
 * time only the folder is looked at, and a recipe is only read again when it is another.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

#define FOLDER OUR "/FILMS"
#define INDEX  OUR "/FILMS.IDX"
#define INDEX_MAGIC 0x49464246u         /* "FBFI" */
#define INDEX_VERSION 1

film_card film[FILMS];
int films;
pack_head pack;

typedef struct { uint32_t magic, version, count, check, order[2], pack[2]; film_card f[FILMS]; } saved;
static uint32_t order_is[2], pack_is[2];        /* the size and time of ORDER.TXT and FILMS.PAK */

int film_read(const char *file, fb_film *f, char *room)
{
    char path[56]; int n, line = 0, rc;
    put(path, sizeof path, FOLDER "/%s", file);
    n = file_read(path, room, 4096);
    if (n < 0) return FB_E_READ;
    rc = fb_film_parse(room, (uint32_t)n, f, &line);
    if (rc) note("%s: %s, line %d", file, fb_error(rc), line);
    return rc;
}

void film_label(const film_card *c, fb_film *f)
{
    memset(f, 0, sizeof *f);
    memcpy(f->name, c->name, sizeof f->name); memcpy(f->maker, c->maker, sizeof f->maker); memcpy(f->words, c->words, sizeof f->words);
    memcpy(f->accent, c->accent, 3); memcpy(f->accent2, c->accent2, 3); memcpy(f->accent3, c->accent3, 3);
    f->label = c->label; f->kind = c->kind; f->iso = c->iso;
}

/* A dark one gets lighter, so that a button of it is seen on black. */
uint32_t film_color(const uint8_t *a)
{
    int c[3] = { a[0], a[1], a[2] }, i, k;
    for (k = 0; k < 40 && c[0] * 77 + c[1] * 150 + c[2] * 29 < 72 * 256; k++) for (i = 0; i < 3; i++) c[i] += (255 - c[i]) / 12 + 1;
    return (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | (uint32_t)c[2];
}

int film_find(const char *file)
{
    int i;
    for (i = 0; i < films; i++) if (!compare(film[i].file, file)) return i;
    return -1;
}

/* The kinds that the film page is divided into. The recipe says which, but for four films: infrared and
 * no film at all go with what looks like nothing else, and CineStill's daylight film is cinema film, as the other one is. */
int film_group(int i)
{
    static const uint8_t of[] = { GROUP_NEGATIVE, GROUP_SLIDE, GROUP_BW, GROUP_CINE, GROUP_OTHER };
    if (film[i].label == CAN_HIE || film[i].label == CAN_AEROCHROME || !compare(film[i].file, "PLAIN.FLM")) return GROUP_OTHER;
    if (film[i].label == CAN_CINE400) return GROUP_CINE;
    return film[i].kind < COUNT(of) ? of[film[i].kind] : GROUP_OTHER;
}

static void pack_open(void)
{
    pack_head h;
    if (file_read(PACK, &h, sizeof h) != (int)sizeof h || h.magic != PACK_MAGIC || h.bake != PACK_BAKE || h.table_size != sizeof(fb_tables) || h.count > FILMS || h.mine != crc32(&h, offsetof(pack_head, mine))) memset(&h, 0, sizeof h);
    if (!stopping) pack = h;
}

/* At the start: the list as it was the last time, so that the first page has its film. */
void films_ready(void)
{
    static uint32_t head[8]; int f = f_open(INDEX), n;          /* only its head is needed besides the films themselves */
    if (!f) return;
    n = f_read(f, head, sizeof head);
    if (n == (int)sizeof head && head[0] == INDEX_MAGIC && head[1] == INDEX_VERSION && head[2] <= FILMS && f_read(f, film, head[2] * sizeof *film) == (int)(head[2] * sizeof *film) && crc32(film, head[2] * sizeof *film) == head[3]) {
        films = (int)head[2]; order_is[0] = head[4]; order_is[1] = head[5]; pack_is[0] = head[6]; pack_is[1] = head[7];
    } else memset(film, 0, sizeof film);
    f_close(f);
    if (films) pack_open();
}

typedef struct { film_card *f; int n; uint32_t order[2]; } list;

static int each(void *ctx, const f_entry *e)
{
    list *l = ctx; const int n = len(e->name); int i;
    if (e->folder) return 1;
    if (!compare(e->name, "ORDER.TXT")) { l->order[0] = e->size; l->order[1] = e->stamp; return 1; }
    /* A Mac leaves ._NAME.FLM beside every file it copies. The camera may see that as _NAME~1.FLM. */
    if (n < 5 || n >= FILE_NAME || e->name[0] == '.' || e->name[0] == '_' || l->n == FILMS) return 1;
    if (compare(e->name + n - 4, ".FLM") && compare(e->name + n - 3, ".FS")) return 1;
    for (i = 0; i < l->n; i++) if (!compare(l->f[i].file, e->name)) return 1;
    memset(&l->f[l->n], 0, sizeof *l->f);
    copy(l->f[l->n].file, e->name, FILE_NAME);
    l->f[l->n].size = e->size; l->f[l->n].stamp = e->stamp;
    l->n++;
    return 1;
}

static int each_pack(void *ctx, const f_entry *e)
{
    uint32_t *is = ctx;
    if (!e->folder && !compare(e->name, "FILMS.PAK")) { is[0] = e->size; is[1] = e->stamp; return 0; }
    return 1;
}

static void swap(film_card *a, film_card *b) { film_card t = *a; *a = *b; *b = t; }

int films_look(char *room)
{
    /* room: the list of this time, then the text of one file */
    list l; int i, k, n, placed = 0, news_ = 0; uint32_t is[2] = { 0, 0 }; char *text = room + FILMS * sizeof(film_card); static fb_film f; unsigned was; saved *s;
    l.f = (film_card *)(void *)room; l.n = 0; l.order[0] = l.order[1] = 0;
    if (!f_list(FOLDER, each, &l)) l.n = 0;
    if (stopping) return 0;
    f_list(OUR, each_pack, is);
    if (stopping) return 0;
    if (is[0] != pack_is[0] || is[1] != pack_is[1] || (is[0] && !pack.magic)) { pack_open(); news_ = 1; }
    if (l.n != films || l.order[0] != order_is[0] || l.order[1] != order_is[1]) news_ = 1;
    for (i = 0; i < l.n && !news_; i++) { k = film_find(l.f[i].file); news_ = k < 0 || film[k].size != l.f[i].size || film[k].stamp != l.f[i].stamp; }
    if (!news_) return 0;

    /* by name ... */
    for (i = 1; i < l.n; i++) for (k = i; k > 0 && compare(l.f[k - 1].file, l.f[k].file) > 0; k--) swap(&l.f[k], &l.f[k - 1]);
    /* ... but first the ones in ORDER.TXT */
    n = l.order[0] ? file_read(FOLDER "/ORDER.TXT", text, 4096) : 0;
    for (i = 0; i < n; ) {
        char want[FILE_NAME]; int m = 0;
        for (; i < n && text[i] != '\n'; i++) if ((text[i] > ' ' || (m && text[i] == ' ')) && m < FILE_NAME - 1) want[m++] = text[i];
        while (m && want[m - 1] == ' ') m--;
        i++; want[m] = 0;
        for (k = placed; m && k < l.n; k++) if (!compare(l.f[k].file, want)) {
            for (; k > placed; k--) swap(&l.f[k], &l.f[k - 1]);
            placed++;
            break;
        }
    }
    for (i = 0; i < l.n; ) {                    /* read the ones that are new */
        film_card *c = &l.f[i]; const int old = film_find(c->file); int rc = FB_OK; char path[56]; uint32_t check;
        if (maker_tick()) return 0;
        if (old >= 0 && film[old].size == c->size && film[old].stamp == c->stamp && is[0] == pack_is[0] && is[1] == pack_is[1]) { *c = film[old]; i++; continue; }
        put(path, sizeof path, FOLDER "/%s", c->file);
        n = file_read(path, text, 4096);
        k = 0; rc = n < 0 ? FB_E_READ : fb_film_parse(text, (uint32_t)n, &f, &k);
        if (rc) {
            note("%s left out: %s, line %d", c->file, fb_error(rc), k);
            for (k = i; k < l.n - 1; k++) l.f[k] = l.f[k + 1];
            l.n--;
            continue;
        }
        copy(c->name, f.name, FB_NAME_MAX); copy(c->desc, f.desc, FB_DESC_MAX); copy(c->maker, f.maker, FB_NAME_MAX); copy(c->words, f.words, FB_WORDS_MAX);
        memcpy(c->accent, f.accent, 3); memcpy(c->accent2, f.accent2, 3); memcpy(c->accent3, f.accent3, 3);
        c->label = f.label; c->kind = f.bw ? FB_BW : f.kind; c->iso = f.iso; c->glow = f.hal_amount > 0;
        check = crc32(text, (uint32_t)n); c->packed = -1;
        for (k = 0; pack.magic && k < (int)pack.count; k++) if (pack.check[k] == check) c->packed = (int8_t)k;
        i++;
    }
    if (stopping) return 0;                     /* what couldn't be read any more is missing */
    was = lock();
    memcpy(film, l.f, (size_t)l.n * sizeof *film);
    films = l.n;
    unlock(was);
    order_is[0] = l.order[0]; order_is[1] = l.order[1]; pack_is[0] = is[0]; pack_is[1] = is[1];
    s = (saved *)(void *)room;
    s->magic = INDEX_MAGIC; s->version = INDEX_VERSION; s->count = (uint32_t)films; s->check = crc32(film, (uint32_t)films * sizeof *film);
    s->order[0] = order_is[0]; s->order[1] = order_is[1]; s->pack[0] = pack_is[0]; s->pack[1] = pack_is[1];
    memcpy(s->f, film, (size_t)films * sizeof *film);
    file_write(INDEX, s, (uint32_t)(offsetof(saved, f) + (size_t)films * sizeof *film));
    note("%d films", films);
    return 1;
}
