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
#define OUT 16
#define PRINTED 32
#define NOTHING EV_MOST                 /* a mark that says nothing       */

/* the photo << 8, PRINTED, OUT, thirds of a stop + EV_MOST */
static struct { keep_head head; uint32_t is[MARKS]; } box;
static keeper keeps = { OUR "/MARKS", 0x4B4D4246 /* FBMK */, 1, 0, 0, 0, 0, 0 };
static uint32_t count;

static uint32_t find(uint32_t key)
{
    uint32_t i;
    for (i = 0; i < count && box.is[i] >> 8 != key; i++) { }
    return i;
}
static uint32_t mark(uint32_t key) { const uint32_t i = find(key); return i < count ? box.is[i] : NOTHING; }

void marks_load(void)
{
    int n;
    if (keeps.known) return;
    n = keep_load(&keeps, &box.head, sizeof box);
    count = MAX(n, 0) / 4;
}

int mark_ev(uint32_t key)      { return (int)(mark(key) & 15) - EV_MOST; }
int mark_out(uint32_t key)     { return (mark(key) & OUT) != 0; }
int mark_printed(uint32_t key) { return (mark(key) & PRINTED) != 0; }

void mark_set(uint32_t key, int ev, int out, int printed)
{
    const uint32_t i = find(key);
    if (i == count) {
        if (count == MARKS) { note("too many marks"); return; }
        box.is[i] = key << 8 | NOTHING; count++;
    }
    box.is[i] = key << 8 | (printed ? PRINTED : 0) | (out ? OUT : 0) | (uint32_t)(MAX(-EV_MOST, MIN(ev, EV_MOST)) + EV_MOST);
    keeps.unsaved = 1; ring();
}

int marks_unsaved(void) { return keep_due(&keeps); }

/* Without those that say nothing, and those whose photo has been deleted. */
void marks_save(void)
{
    uint32_t i, k = 0; unsigned was;
    if (!keeps.unsaved || !keeps.known) return;
    was = lock();
    keeps.unsaved = 0; k = count;
    if (photos) for (i = k = 0; i < count; i++) {           /* only then it is known which ones are there */
        const uint32_t key = box.is[i] >> 8; const int at = photo_after(key);
        if ((box.is[i] & 255) != NOTHING && at && (photo[at - 1] & 0xFFFFFF) == key) box.is[k++] = box.is[i];
    }
    count = k;
    unlock(was);
    keep_save(&keeps, &box.head, k * 4);
}
