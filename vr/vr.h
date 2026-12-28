/*
 * vr.h - a virtual EOS R, for trying the camera's own file without a camera.
 *
 * It runs build/filmback.mo, linked by Magic Lantern's own linker, on a processor that is
 * counted out in time (cpu.c), among tasks of Canon's and of Magic Lantern's that have work of
 * their own (os.c), with their buttons, dialogs, layers and photos (canon.c) and a card (card.c).
 *
 * None of Canon's code is in here, or is needed. What a function does is written down from
 * Magic Lantern's source, and from what its authors and M-Film's saw on a real EOS R. Where
 * nobody knows, the harsher answer is taken. It knows only the functions in tests/proven.txt,
 * and it stops the program at anything that has not been seen to work: a wait in a callback, a
 * task as urgent as nobody has made one, memory asked for in the middle of a burst ...
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef VR_H
#define VR_H

#include "cpu.h"
#include <stdio.h>

#define TASKS 16
#define SEMS  32
#define EVER  (~0ull)
#define MS(n) ((uint64_t)(n) * CPU_MS)

typedef struct vr vr;
typedef void act(vr *v, int a, int b);

enum { NONE, READY, WAITS, PARKED };    /* PARKED: a task of theirs that has nothing to do */
typedef struct {
    int      state, prio, ours;
    char     name[20];
    uint32_t r[16], cpsr, lo, hi;       /* its registers and its stack    */
    uint64_t wake, ran, rested;         /* rested: ran when it waited last */
    char     from[200];                 /* and where that was            */
    int      sem;                       /* waits for that; -1: for none   */
    act      *finish; int fa, fb;       /* done when its wait is over, before it goes on */
    uint64_t work; act *after; int wa, wb;      /* a task that is only acted: it has so much to do, and then this happens */
    struct { uint32_t fn, arg; int what, more; } line[64]; int nline, busy;       /* functions of the module's that are called in this task */
} task;

typedef struct { char name[20]; int is, used; uint32_t at; } sem;

/* ---- the card: its files are kept in memory, so that a copy of all this is a copy of them, too */
typedef struct {
    char     name[64];
    int      in, folder, ours, gone;    /* the folder it is in; made by the program */
    uint8_t  *data; uint32_t size, room; int shared;    /* shared: data is another copy's as well, and is copied before it changes */
    uint32_t stamp;
    int      photo_until;               /* Canon is still writing it      */
} node;
typedef struct { int is, node, writes, by; uint32_t at; } handle;

enum { SEES_LIVE, SEES_DIALOG, SEES_REVIEW, SEES_PLAY, SEES_MENU };

struct vr {
    cpu      c;
    task     t[TASKS];
    int      cur;                       /* the task that runs            */
    uint64_t ran_from;
    sem      s[SEMS];
    uint8_t  *map;                      /* for each byte of the low memory: 1 may be read, 2 written */
    uint32_t objects;                   /* where the next thing of theirs is put */
    uint32_t seed;
    int      trace, stopped, dead;      /* dead: no battery               */
    char     why[300];
    FILE     *log;

    /* what is going to happen */
    struct { uint64_t at; act *fn; int a, b; } soon[256]; int nsoon;

    /* knobs */
    int      tick;                      /* msleep and waits come out in steps of so many ms */
    int      load;                      /* of every 100 ms, so many go to Canon's own tasks */
    int      mode_ms, mode_dead;        /* how long its dialog takes to come and go; it never comes */
    int      card_ms, card_kbs;         /* what a call to the card costs, and how much goes over in a second, in KB */
    int      refuse_memory, slow_free, hang_free, hang_card, stuck_ui, stuck_maker;
    int      fail[16], fails[16];       /* by kind of call: the Nth from now goes wrong, and so many in a row */
    int      long_ms;                   /* say so when fb_make works for so long without a rest */
    int      free_mb, cut_at, cut_how;  /* the battery goes at the Nth use of the card; what is left of open files: 0 nothing, 1 what was written, 2 all of it */
    int      counts_ms, photo_kbs;      /* so long after the shutter a photo gets its number, and how fast Canon writes photos, in KB a second */
    int      exfat;                     /* a folder without files looks as if it weren't there */

    /* the module */
    uint8_t  *image; uint32_t image_n, place, info, cbr, key, second, init, deinit;
    int      ready;                     /* its start is over: 1 fine, -1 it doesn't want to */

    /* the camera */
    int      sees, lit, finder, half, mode, mode_wants, menu, review_s, sleeps, awake_until_s, heap, off, movie;
    uint64_t touched;                   /* the last button                */
    int      holds, passing, pushes, redraws, flashes, reached;     /* reached: buttons that Canon got */
    uint32_t v_layer, v_bmp;            /* where the layers are           */
    uint32_t shown_at; int odd_colors;  /* the picture that comes out of the compositor */
    uint8_t  *seen_bmp;                 /* the 8-bit layer as it was at the last pass */
    uint32_t *seen;                     /* what Filmback has put over the picture: 720 x 480, 0xAARRGGBB */
    uint32_t *scene, *sharp;            /* what is in front of the camera; 1024 x 682 when a sharp page has been written */
    int      day;

    /* photos */
    int      folder, number, writing, room_photos, photos; char letters[5];

    /* memory that it lends */
    int      lent, lent_task, asks, shot_lent; uint32_t lent_at, lent_n; uint64_t lent_from;  /* shot_lent: photos that were taken before it was back */

    /* the card */
    node     *n; int nn, room_n; handle h[16]; struct { int is, at, in; } f[10];
    int      ops, reads, writes; uint64_t bytes_in, bytes_out; int in_op;

    /* measured */
    uint64_t half_at; int back_ms, back_most, picture_ms, dark_most; uint64_t dark_from;
    int      stretch_most;              /* the longest that fb_make has worked without a rest, in ms; 1/10 */
    int      hook_most, second_most;    /* the longest that the button hook and the one of the clock have run, in us */
    int      least_stack[4];            /* fb_ui, fb_make, fb_save, theirs */
};

/* ---- os.c */
int  vr_start(vr *v, const char *sym, const char *image);      /* names, and the program */
void vr_boot(vr *v);                    /* the camera is switched on      */
void vr_run(vr *v, uint64_t until);
void vr_stop(vr *v, const char *why, ...) __attribute__((format(printf, 2, 3)));
void vr_note(vr *v, const char *s, ...) __attribute__((format(printf, 2, 3)));
void vr_soon(vr *v, uint64_t at, act *fn, int a, int b);
void vr_never(vr *v, act *fn);          /* it isn't going to happen after all */
uint32_t vr_random(vr *v);
uint32_t vr_sym(const char *name);
uint32_t vr_object(vr *v, uint32_t n, int may);                 /* memory of theirs that the program may read (1) or write, too (3) */
void vr_may(vr *v, uint32_t a, uint32_t n, int may);
uint32_t vr_string(vr *v, const char *s);
void vr_words(vr *v, uint32_t a, char *s, int n);              /* reads a string of the program's */
int  vr_task(vr *v, const char *name, int prio, int stack, int ours);
int  vr_find(const vr *v, const char *name);
void vr_call(vr *v, int t, uint32_t fn, uint32_t arg, int what, int more);      /* calls it in this task */
extern struct vr_name { uint32_t at, n; char kind, name[48]; } *vr_names; extern int vr_nnames;     /* the program's own: t its code, d its data */
uint32_t vr_own(const char *name);
const char *vr_own_name(uint32_t a, char kind);
const char *vr_where(vr *v, int t);     /* what a task is doing: its function, and those that have called it */
void vr_block(vr *v, uint64_t until, act *finish, int a, int b);
void vr_return(vr *v, uint32_t r0);
int  vr_waits(vr *v, const char *what);         /* 0: this task may not, and it has been stopped */
int  vr_give(vr *v, int s);
int  vr_fails(vr *v, int kind);         /* does this one go wrong?        */
int  vr_stack_left(const vr *v, int t);
static inline uint32_t vr_get(vr *v, const char *name) { return cpu_get(&v->c, vr_sym(name)); }
static inline void vr_set(vr *v, const char *name, uint32_t is) { cpu_put(&v->c, vr_sym(name), is); }
static inline int vr_ms(const vr *v) { return (int)(v->c.t / CPU_MS); }
static inline task *vr_me(vr *v) { return v->cur < 0 ? NULL : &v->t[v->cur]; }
#define A(i) (v->c.r[i])

typedef struct { const char *name; void (*fn)(vr *v); } calls;
extern const calls canon_calls[], card_calls[];

/* ---- canon.c */
void canon_boot(vr *v);
void canon_key(vr *v, int code);
void canon_touch(vr *v, int code, int x, int y);
void canon_half(vr *v, int down);
int  canon_shoot(vr *v, const char *raw, const char *jpg);
void canon_answer(vr *v, int what, int more, uint32_t r0);     /* a hook has returned */
void canon_off(vr *v);
int  canon_picture(vr *v, const char *path);                    /* what the display shows, as PPM */
int  canon_scene(vr *v, const char *path);
int  canon_covered(vr *v);              /* how much of the picture is under something of Filmback's, in 1/1000 */

/* ---- card.c */
int  card_load(vr *v, const char *folder);
int  card_save(vr *v, const char *folder);
int  card_new(vr *v, int in, const char *name, int folder);
int  card_find(vr *v, const char *path);
int  card_put(vr *v, const char *path, const char *from);
void card_cut(vr *v);                   /* the battery is gone            */
int  card_open(const vr *v);            /* files and lists that somebody still has open */
void card_boot(vr *v);
uint8_t *card_room(vr *v, int node, uint32_t n);

#endif
