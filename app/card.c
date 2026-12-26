/*
 * card.c - whole files.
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
