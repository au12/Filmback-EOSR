/*
 * files.c - the card, through Magic Lantern.
 *
 * What is read from the card goes straight to memory, and what is written comes straight
 * from there: the processor's cache knows nothing of it. So whatever is in the cache of that
 * piece of memory goes out first, and after reading once more.
 *
 * And here is the last gate. Whatever the rest of Filmback asks for, nothing is ever written,
 * replaced or deleted but files in FILMBACK and prints, which end in .JPG. A raw never does.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "ml.h"

uint32_t lent_at, lent_to;
static struct fio_file *entry;          /* what the camera says about a file in a list; only Magic Lantern knows how long that is */
static int has_folder;                  /* there is a FILMBACK on the card. Without it nothing is written there: nobody has ever made a folder at the top of a card */

#define STEP 4096
static uint8_t step_[STEP + 64];        /* for what doesn't lie on a round address */

static int writes_to, later[4];         /* the file that is being written; files that are only read, to be closed when there is time */

void files_begin(void) { entry = alloc_fio_file(); has_folder = is_dir(OUR); }

/* Canon's list of a folder can fail for a moment (M-Film's author saw it), and is_dir() makes one. Then a file that is always there tells. */
static int is_ours(void) { if (!has_folder) has_folder = is_dir(OUR) || f_size(PACK) > 0; return has_folder; }

/* This is how M-Film does it on a real EOS R. */
void clean(const void *p, uint32_t n)
{
    uint32_t a = (uint32_t)CACHED(p) & ~31u; const uint32_t end = (uint32_t)CACHED(p) + n;
    for (; a < end; a += 32) asm volatile("mcr p15, 0, %0, c7, c14, 1" : : "r"(a) : "memory");
    asm volatile(".word 0xf57ff04f" : : : "memory");        /* dsb: until all of it has arrived */
}

static int begins(const char *s, const char *with) { while (*with) if (*s++ != *with++) return 0; return 1; }
static int allowed(const char *path)
{
    if (begins(path, OUR "/")) return is_ours();
    return begins(path, PHOTOS_IN "/") && len(path) > 4 && !compare(path + len(path) - 4, ".JPG");
}

int f_open(const char *path) { return (int)FIO_OpenFile(path, O_RDONLY | O_SYNC); }

int f_create(const char *path)
{
    if (!allowed(path)) { note("not allowed: %s", path); return 0; }
    return writes_to = (int)FIO_CreateFile(path);
}

int f_read(int f, void *to, uint32_t n)
{
    uint8_t *o = to, *const step = (uint8_t *)(((uint32_t)step_ + 63) & ~63u); uint32_t done = 0; int got;
    if ((uint32_t)to >= lent_at && (uint32_t)to + n <= lent_to && !((uint32_t)to & 15)) {      /* most of all: raws */
        clean(to, n);
        got = FIO_ReadFile((FILE *)f, PAST_CACHE(to), n);
        clean(to, n);
        return MAX(got, 0);
    }
    while (done < n) {
        const uint32_t part = MIN(n - done, STEP);
        clean(step, STEP);
        got = FIO_ReadFile((FILE *)f, PAST_CACHE(step), part);
        clean(step, STEP);
        if (got <= 0) break;
        memcpy(o + done, step, (size_t)got);
        done += (uint32_t)got;
        if ((uint32_t)got < part) break;
    }
    return (int)done;
}

int f_write(int f, const void *p, uint32_t n)
{
    int put_;
    clean(p, n);
    put_ = FIO_WriteFile((FILE *)f, PAST_CACHE(p), n);
    return MAX(put_, 0);
}

int  f_seek(int f, uint32_t at) { return FIO_SeekSkipFile((FILE *)f, at, SEEK_SET) == (int64_t)at; }

/* The shutter was touched: what has only been read can wait until Canon has its memory. */
void f_close(int f)
{
    int i;
    if (f == writes_to) writes_to = 0;
    else if (stopping && lent_at) for (i = 0; i < COUNT(later); i++) if (!later[i]) { later[i] = f; return; }
    FIO_CloseFile((FILE *)f);
}
void files_end(void) { int i; for (i = 0; i < COUNT(later); i++) if (later[i]) { FIO_CloseFile((FILE *)later[i]); later[i] = 0; } }

int  f_size(const char *path) { uint32_t n = 0; return FIO_GetFileSize(path, &n) ? -1 : (int)n; }
void f_remove(const char *path) { if (allowed(path)) FIO_RemoveFile(path); else note("not allowed: %s", path); }

int f_list(const char *folder, f_each *fn, void *ctx)
{
    static struct file_info is; char path[PATH]; struct fio_dirent *d; int n = 0;
    if (!entry) return 0;
    put(path, sizeof path, "%s/", folder);
    d = FIO_FindFirstEx(path, entry);
    if ((uint32_t)d & 1) return 0;                          /* an odd one is what went wrong */
    do {
        f_entry e;
        is = convert_fio_file_info(entry);
        if (is.name[0] == '.') continue;
        e.name = is.name; e.size = is.size; e.stamp = (uint32_t)(is.timestamp ^ is.timestamp >> 32); e.folder = (is.mode & ATTR_DIRECTORY) != 0;
        if (!fn(ctx, &e)) break;
    } while (++n < 20000 && FIO_FindNextEx(d, entry) == 0);
    FIO_FindClose(d);
    return 1;
}

/* Canon makes a folder a second time if it is asked to, with the same name, and is_dir() says
 * no about an empty one on an exFAT card: M-Film's author had a card with eleven folders called
 * ML. So it is looked for in the list of what is around it, and that list has to be there. */
typedef struct { const char *name; int found; } sought;
static int is_it(void *ctx, const f_entry *e) { sought *s = ctx; s->found |= e->folder && !compare(e->name, s->name); return !s->found; }

void f_folder(const char *path)
{
    char in[PATH]; sought s; int i;
    if (!begins(path, PHOTOS_IN "/ROLL") && !(begins(path, OUR "/") && is_ours())) return;
    copy(in, path, sizeof in);
    for (i = len(in); i > 0 && in[i] != '/'; i--) { }
    in[i] = 0; s.name = path + i + 1; s.found = 0;
    if (f_list(in, is_it, &s) && !s.found) FIO_CreateDirectory(path);
}
