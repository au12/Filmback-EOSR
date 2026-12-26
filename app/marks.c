/*
 * marks.c - which photos to leave out, and which to print lighter or darker.
 *
 * What the contact sheet is for. A mark belongs to the photo and not to its roll, so
 * that it still counts when the roll is printed again on another film.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

#define MARKS 512
#define FILE_IS OUR "/MARKS.DAT"
#define MAGIC 0x4B4D4246u               /* "FBMK" */
#define OUT 16
#define PRINTED 32
#define NOTHING EV_MOST                 /* a mark that says nothing       */

/* the photo << 8, PRINTED, OUT, thirds of a stop + EV_MOST */
static struct { uint32_t magic, count, check, is[MARKS]; } box;
static int loaded;
static volatile int unsaved;
static uint32_t failed;                 /* when saving went wrong the last time; 0: it didn't */

static uint32_t find(uint32_t key)
{
    uint32_t i;
    for (i = 0; i < box.count && box.is[i] >> 8 != key; i++) { }
    return i;
}
static uint32_t mark(uint32_t key) { const uint32_t i = find(key); return i < box.count ? box.is[i] : NOTHING; }

void marks_load(void)
{
    int n;
    if (loaded) return;
    n = file_read(FILE_IS, &box, sizeof box);
    if (n < 0 && !stopping && f_size(FILE_IS) >= 0) n = file_read(FILE_IS, &box, sizeof box);  /* it is there, and wouldn't open */
    if (n < 0 && (stopping || f_size(FILE_IS) >= 0)) { box.count = 0; return; }     /* later, then. Nothing is saved over what isn't known */
    loaded = 1;
    if (n >= 12 && box.magic == MAGIC && box.count <= MARKS && n == (int)(12 + box.count * 4) && crc32(box.is, box.count * 4) == box.check) return;
    if (n >= 0) note("MARKS.DAT is damaged");
    box.count = 0;
}

int mark_ev(uint32_t key)      { return (int)(mark(key) & 15) - EV_MOST; }
int mark_out(uint32_t key)     { return (mark(key) & OUT) != 0; }
int mark_printed(uint32_t key) { return (mark(key) & PRINTED) != 0; }

void mark_set(uint32_t key, int ev, int out, int printed)
{
    const uint32_t i = find(key);
    if (i == box.count) {
        if (box.count == MARKS) { note("too many marks"); return; }
        box.is[i] = key << 8 | NOTHING; box.count++;
    }
    box.is[i] = key << 8 | (printed ? PRINTED : 0) | (out ? OUT : 0) | (uint32_t)(MAX(-EV_MOST, MIN(ev, EV_MOST)) + EV_MOST);
    unsaved = 1; ring();
}

int marks_unsaved(void) { return unsaved && loaded && (!failed || now() - failed > 5000); }

/* Without those that say nothing, and those whose photo has been deleted. */
void marks_save(void)
{
    uint32_t i, k = 0; unsigned was;
    if (!unsaved || !loaded) return;
    was = lock();
    unsaved = 0; k = box.count;
    if (photos) for (i = k = 0; i < box.count; i++) {       /* only then it is known which ones are there */
        const uint32_t key = box.is[i] >> 8; const int at = photo_after(key);
        if ((box.is[i] & 255) != NOTHING && at && (photo[at - 1] & 0xFFFFFF) == key) box.is[k++] = box.is[i];
    }
    box.count = k; box.magic = MAGIC;
    unlock(was);
    box.check = crc32(box.is, k * 4);
    if (file_write(FILE_IS, &box, 12 + k * 4)) { failed = 0; return; }
    unsaved = 1;
    if (stopping) return;
    if (!failed) note("the marks could not be saved");
    failed = now() | 1;
}
