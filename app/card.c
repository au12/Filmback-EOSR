/*
 * card.c - whole files, and what must never be lost.
 *
 * When everything has to be given back, nothing new is begun: a file that is read then
 * can't be read, and one that is written stays as it was. Whoever asks looks at `stopping`
 * before saying that something is wrong.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

int file_read(const char *path, void *to, uint32_t room)
{
    int f = stopping ? 0 : f_open(path), n;
    if (!f) return -1;
    n = f_read(f, to, room);
    f_close(f);
    return n;
}

int file_write(const char *path, const void *p, uint32_t n)
{
    int f = stopping ? 0 : f_create(path), ok;
    if (!f) return 0;
    ok = f_write(f, p, n) == (int)n;
    f_close(f);
    return ok && f_size(path) == (int)n;
}

/* ------------------------------------------------------- what is kept twice */

static const char *keep_file(const keeper *k, uint32_t n) { static char path[PATH]; put(path, sizeof path, "%s%d.DAT", k->name, n & 1 ? 2 : 1); return path; }

/* 1: it is good, 0: there is none, or it is damaged, -1: it is there, and doesn't open. That can be over in a moment */
static int keep_read(const keeper *k, uint32_t n, keep_head *box, uint32_t room)
{
    const char *path = keep_file(k, n); int i, got;
    for (i = 0; (got = file_read(path, box, room)) < 0; i++) {
        if (stopping) return -1;
        if (f_size(path) < 0) return 0;
        if (i == 2) return -1;
        rest(50);
    }
    if (got >= (int)sizeof *box && box->magic == k->magic && box->version == k->version && box->size <= (uint32_t)got - sizeof *box && crc32(box + 1, box->size) == box->check) return 1;
    note("%s is damaged", path);
    return 0;
}

int keep_load(keeper *k, keep_head *box, uint32_t room)
{
    int good[2]; uint32_t count[2] = { 0, 0 }, n;
    for (n = 0; n < 2; n++) if ((good[n] = keep_read(k, n, box, room)) == 1) count[n] = box->count;
    n = good[1] == 1 && (good[0] != 1 || (int32_t)(count[1] - count[0]) > 0);       /* the newer one */
    if (good[n] != 1) {
        if ((good[0] < 0 || good[1] < 0) && (stopping || !k->tried++)) return -1;   /* it is tried once more at the next opening */
        k->known = 1;
        return 0;
    }
    if (!n && keep_read(k, n, box, room) != 1) return -1;
    k->count = count[n]; k->known = 1;
    return (int)box->size;
}

/* A card that is full, or broken: not again and again. */
int keep_due(const keeper *k) { return k->unsaved && k->known && (!k->failed || now() - k->failed > 5000); }

int keep_save(keeper *k, keep_head *box, uint32_t size)
{
    box->magic = k->magic; box->version = k->version; box->count = k->count + 1; box->size = size; box->check = crc32(box + 1, size);
    if (file_write(keep_file(k, k->count + 1), box, (uint32_t)sizeof *box + size)) { k->count++; k->failed = 0; return 1; }
    k->unsaved = 1;                     /* the same file again: the other one is good */
    if (stopping) return 0;
    if (!k->failed) note("%s could not be saved", keep_file(k, k->count + 1));
    k->failed = now() | 1;
    return 0;
}
