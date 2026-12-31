/*
 * state.c - the settings and the rolls, and keeping them on the card.
 *
 * They are written to two files in turn. Whatever happens in the middle of writing
 * one, the other still holds the state before that.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

state st;

static struct { keep_head head; state s; } box;
static keeper keeps = { OUR "/STATE", 0x52534246 /* FBSR */, 1, 0, 0, 0, 0, 0 };

/* Values that a later version, or bad luck, could have left behind. */
static void sane(void)
{
    settings *s = &st.set; int i, k;
    if (s->size > FB_HALF) s->size = FB_FULL;
    if (s->wb > 1) s->wb = 0;
    if (s->even > 1) s->even = 0;
    if (s->effects > NEITHER) s->effects = BOTH;
    if (s->date > 3) s->date = 0;
    if (s->full > FULL_NOTHING) s->full = FULL_DEVELOPS;
    s->prefix[4] = 0;
    for (i = k = 0; i < ROLLS; i++) {
        roll *r = &st.r[i];
        r->file[FILE_NAME - 1] = 0; r->name[FB_NAME_MAX - 1] = 0;
        if (!r->number || r->number > 9999 || r->is < ROLL_LOADED || r->is > ROLL_DONE) continue;
        if (r->ev < -EV_MOST || r->ev > EV_MOST) r->ev = 0;
        if (k != i) st.r[k] = *r;
        k++;
    }
    for (; k < ROLLS; k++) memset(&st.r[k], 0, sizeof st.r[k]);
    if (!st.next_number || st.next_number > 9999) st.next_number = 1;
}

/* 1: it is known now. That can wait until Filmback is opened, if the card doesn't answer at the start. */
int state_load(void)
{
    int n;
    if (keeps.known) return 0;
    n = keep_load(&keeps, &box.head, sizeof box);
    memset(&st, 0, sizeof st);
    st.set.length = 36;
    if (n > 0) memcpy(&st, &box.s, MIN((uint32_t)n, sizeof st));
    sane();
    if (st.set.at_work == 1) { st.set.cut++; changed(); }       /* the battery was empty, or worse */
    return keeps.known;
}

void changed(void)       { keeps.unsaved = 1; ring(); }
int  state_unsaved(void) { return keep_due(&keeps); }

int state_save(void)
{
    unsigned was;
    if (!keeps.unsaved || !keeps.known) return !keeps.unsaved;
    was = lock();
    keeps.unsaved = 0;
    memcpy(&box.s, &st, sizeof st);
    unlock(was);
    return keep_save(&keeps, &box.head, sizeof st);
}

/* ------------------------------------------------------------- the rolls
 * Both tasks use the list, and it moves: a roll is known by its number, and
 * handed out as a copy. */

int roll_get(int number, roll *out)
{
    int i, found = 0; unsigned was = lock();
    for (i = 0; i < ROLLS && !found; i++)
        if (st.r[i].number && (number ? st.r[i].number == number : st.r[i].is == ROLL_LOADED)) { *out = st.r[i]; found = 1; }
    unlock(was);
    return found;
}

void roll_put(const roll *r)
{
    int i; unsigned was = lock();
    for (i = 0; i < ROLLS; i++) if (st.r[i].number == r->number) { st.r[i] = *r; break; }
    unlock(was);
    changed();
}

/* How many older rolls have this photo as well: it is printed on another film then. */
int roll_older(const roll *r, uint32_t key)
{
    int i, n = 0, mine = 0; const unsigned was = lock();
    for (i = 0; i < ROLLS; i++) {       /* newest first */
        if (!st.r[i].number) continue;
        if (st.r[i].number == r->number) mine = 1;
        else if (mine && key > st.r[i].from && (st.r[i].is == ROLL_LOADED || key <= st.r[i].to)) n++;
    }
    unlock(was);
    return n;
}

/* Is there a place for another one? Only finished rolls may be forgotten. */
static int place(void)
{
    int i;
    for (i = 0; i < ROLLS; i++) if (!st.r[i].number) return i;
    for (i = ROLLS - 1; i >= 0; i--) if (st.r[i].is == ROLL_DONE) return i;
    return -1;
}

int roll_add(roll *r)
{
    int i, k; unsigned was = lock();
    k = place();
    if (k >= 0) {
        r->number = st.next_number++;
        if (st.next_number > 9999) st.next_number = 1;
        for (i = k; i > 0; i--) st.r[i] = st.r[i - 1];
        st.r[0] = *r;
    }
    unlock(was);
    if (k >= 0) changed();
    return k >= 0;
}

int rolls_that_are(int is)
{
    int i, n = 0;
    for (i = 0; i < ROLLS; i++) n += st.r[i].number && st.r[i].is == is;
    return n;
}
