/*
 * state.c - the settings and the rolls, and keeping them on the card.
 *
 * They are written to two files in turn. Whatever happens in the middle of writing
 * one, the other still holds the state before that.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

#define STATE_MAGIC   0x52534246u       /* "FBSR" */
#define STATE_VERSION 1

state st;

typedef struct { uint32_t magic, version, count, size, check; state s; } saved;
static saved box;
static uint32_t count;                  /* goes up with every save        */
static volatile int unsaved;
static uint32_t failed;                 /* when that went wrong the last time; 0: it didn't */

static const char *name(uint32_t k) { return k & 1 ? OUR "/STATE2.DAT" : OUR "/STATE1.DAT"; }

static int good(const saved *b, int n)
{
    const int head = (int)offsetof(saved, s);
    return n >= head && b->magic == STATE_MAGIC && b->version == STATE_VERSION && b->size <= sizeof b->s && n >= head + (int)b->size && crc32(&b->s, b->size) == b->check;
}

/* Values that a later version, or bad luck, could have left behind. */
static void sane(void)
{
    settings *s = &st.set; int i, k;
    if (s->size > FB_PHONE) s->size = FB_FULL;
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

void state_load(void)
{
    uint32_t k; int found = 0;
    memset(&st, 0, sizeof st);
    st.set.length = 36;
    for (k = 0; k < 2; k++) {
        int n = file_read(name(k), &box, sizeof box);
        if (!good(&box, n)) { if (n >= 0) note("%s is damaged; using the other one", name(k)); continue; }
        if (found && (int32_t)(box.count - count) < 0) continue;
        memset(&st, 0, sizeof st);
        memcpy(&st, &box.s, box.size);
        count = box.count; found = 1;
    }
    sane();
}

void changed(void)       { unsaved = 1; ring(); }
int  state_unsaved(void) { return unsaved && (!failed || now() - failed > 5000); }     /* a card that is full, or broken: not again and again */

int state_save(void)
{
    unsigned was;
    if (!unsaved) return 1;
    was = lock();
    unsaved = 0;
    memcpy(&box.s, &st, sizeof st);
    unlock(was);
    box.magic = STATE_MAGIC; box.version = STATE_VERSION; box.count = ++count; box.size = sizeof st;
    box.check = crc32(&box.s, sizeof st);
    if (file_write(name(count), &box, sizeof box)) { failed = 0; return 1; }
    count--; unsaved = 1;               /* the same file again: the other one is good */
    if (stopping) return 0;
    if (!failed) note("the state could not be saved");
    failed = now() | 1;
    return 0;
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
