/*
 * os.c - tasks, semaphores and time in the virtual EOS R, and the way from the program into
 * Canon's functions and back.
 *
 * The most urgent task that has something to do runs, and the smaller its number, the more
 * urgent it is. It can lose the processor at any instruction, as on the camera.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "vr.h"

#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define STACKS_AT  0x00400000u
#define STACK_ROOM 0x00010000u
#define OBJECTS_AT 0x00200000u
#define OBJECTS_TO 0x003F0000u
#define BACK       0xFFFFFF10u          /* a function that we called has returned */
#define ENDED      0xFFFFFF20u          /* a task has                     */
#define PAINT      0xEEEEEEEEu

/* ------------------------------------------------------------ small things */

static struct { uint32_t at; char name[48]; void (*fn)(vr *v); } *names; static int nnames;
static int by_name[4096];               /* open hashing; 0: empty         */
static struct { uint32_t at; int i; } by_at[1024];

static unsigned hash(const char *s) { unsigned h = 5381; while (*s) h = h * 33 + (uint8_t)*s++; return h; }

static int name_of(const char *name)
{
    unsigned h = hash(name) & 4095;
    for (; by_name[h]; h = (h + 1) & 4095) if (!strcmp(names[by_name[h] - 1].name, name)) return by_name[h] - 1;
    return -1;
}

uint32_t vr_sym(const char *name)
{
    const int i = name_of(name);
    if (i < 0) { fprintf(stderr, "vr: Magic Lantern has no %s\n", name); exit(2); }
    return names[i].at;
}

void vr_note(vr *v, const char *s, ...)
{
    va_list ap;
    if (!v->log) return;
    fprintf(v->log, "# %9.3f ", (double)v->c.t / (double)CPU_HZ);
    va_start(ap, s); vfprintf(v->log, s, ap); va_end(ap);
    fputc('\n', v->log);
}

void vr_stop(vr *v, const char *why, ...)
{
    va_list ap;
    if (v->stopped) return;
    va_start(ap, why); vsnprintf(v->why, sizeof v->why, why, ap); va_end(ap);
    v->stopped = 1;
    vr_note(v, "STOP: %s (task %s, called from %08x)", v->why, v->cur >= 0 ? v->t[v->cur].name : "none", A(14));
}

uint32_t vr_random(vr *v) { v->seed = v->seed * 1664525u + 1013904223u; return v->seed >> 8; }

void vr_may(vr *v, uint32_t a, uint32_t n, int may) { a &= ~PAST; if (a < LOW_N && n <= LOW_N - a) memset(v->map + a, may, n); }

uint32_t vr_object(vr *v, uint32_t n, int may)
{
    const uint32_t at = v->objects;
    v->objects = (v->objects + n + 47) & ~31u;
    if (v->objects > OBJECTS_TO) { vr_stop(v, "the virtual camera has no more room for objects"); v->objects = OBJECTS_AT; }
    memset(v->c.low + at, 0, n);
    vr_may(v, at, n, may);
    return at;
}

uint32_t vr_string(vr *v, const char *s)
{
    const uint32_t n = (uint32_t)strlen(s) + 1, at = vr_object(v, n, 1);
    memcpy(v->c.low + at, s, n);
    return at;
}

void vr_words(vr *v, uint32_t a, char *s, int n)
{
    int i;
    for (i = 0; i + 1 < n; i++) {
        const uint8_t *p = cpu_reads(&v->c, a + (uint32_t)i, 1);
        if (!p) break;
        if (!(s[i] = (char)*p)) return;
    }
    s[i] = 0;
}

/* somewhere that isn't in the list of quick rooms */
static int may(void *ctx, uint32_t a, int n, int write)
{
    vr *v = ctx; const uint32_t p = a & ~PAST; int i;
    if (p >= LOW_N) return 0;
    for (i = 0; i < n; i++) if (!(v->map[p + (uint32_t)i] & (write ? 2 : 1))) return 0;
    return 1;
}

/* ------------------------------------------------------ what is going to happen */

void vr_soon(vr *v, uint64_t at, act *fn, int a, int b)
{
    if (v->nsoon == 256) { vr_stop(v, "the virtual camera has too much to do"); return; }
    v->soon[v->nsoon].at = at; v->soon[v->nsoon].fn = fn; v->soon[v->nsoon].a = a; v->soon[v->nsoon++].b = b;
}

void vr_never(vr *v, act *fn)
{
    int i, k = 0;
    for (i = 0; i < v->nsoon; i++) if (v->soon[i].fn != fn) v->soon[k++] = v->soon[i];
    v->nsoon = k;
}

static uint64_t happens(vr *v)          /* everything whose time has come. When is the next? */
{
    for (;;) {
        int i, first = -1; act *fn; int a, b;
        for (i = 0; i < v->nsoon; i++) if (first < 0 || v->soon[i].at < v->soon[first].at) first = i;
        if (first < 0) return EVER;
        if (v->soon[first].at > v->c.t) return v->soon[first].at;
        fn = v->soon[first].fn; a = v->soon[first].a; b = v->soon[first].b;
        memmove(v->soon + first, v->soon + first + 1, (size_t)(--v->nsoon - first) * sizeof *v->soon);
        fn(v, a, b);
        if (v->stopped) return v->c.t;
    }
}

/* --------------------------------------------------------------- tasks */

int vr_find(const vr *v, const char *name) { int i; for (i = 0; i < TASKS; i++) if (v->t[i].state != NONE && !strcmp(v->t[i].name, name)) return i; return -1; }

int vr_task(vr *v, const char *name, int prio, int stack, int ours)
{
    int i; task *t; uint32_t a;
    for (i = 0; i < TASKS && v->t[i].state != NONE; i++) { }
    if (i == TASKS) { vr_stop(v, "too many tasks"); return -1; }
    t = &v->t[i];
    memset(t, 0, sizeof *t);
    snprintf(t->name, sizeof t->name, "%s", name);
    t->prio = prio; t->ours = ours; t->state = PARKED; t->wake = EVER; t->sem = -1; t->cpsr = 0x13;
    t->lo = STACKS_AT + (uint32_t)i * STACK_ROOM; t->hi = t->lo + (uint32_t)stack;
    for (a = t->lo; a < t->hi; a += 4) memcpy(v->c.low + a, &(uint32_t){ PAINT }, 4);
    return i;
}

int vr_stack_left(const vr *v, int i)
{
    const task *t = &v->t[i]; uint32_t a, w;
    for (a = t->lo; a < t->hi; a += 4) { memcpy(&w, v->c.low + a, 4); if (w != PAINT) break; }
    return (int)(a - t->lo);
}

static void save(vr *v) { task *t = vr_me(v); if (t) { memcpy(t->r, v->c.r, sizeof t->r); t->cpsr = cpu_cpsr(&v->c); } }
static void load(vr *v, int i)
{
    task *t = &v->t[i];
    memcpy(v->c.r, t->r, sizeof t->r); cpu_set_cpsr(&v->c, t->cpsr);
    v->cur = i;
    v->c.t += 600;                      /* 2 us */
    v->c.room[1].lo = t->lo; v->c.room[1].n = t->hi - t->lo; v->c.room[1].write = 1;
    if (v->lent && i == v->lent_task) { v->c.room[0].lo = v->lent_at; v->c.room[0].n = v->lent_n; v->c.room[2].lo = v->lent_at | PAST; v->c.room[2].n = v->lent_n; }
    else v->c.room[0].n = v->c.room[2].n = 0;
    v->c.room[0].write = v->c.room[2].write = 1;
}

/* A function of the module's, called by one of their tasks */
static void begins(vr *v, int i)
{
    task *t = &v->t[i];
    if (t->busy || !t->nline) return;
    t->busy = 1; t->state = READY; t->ran = 0;
    memset(t->r, 0x5A, sizeof t->r);
    t->r[0] = t->line[0].arg; t->r[13] = t->hi - 0x100; t->r[14] = BACK; t->r[15] = t->line[0].fn & ~1u; t->cpsr = 0x13;     /* their own functions stand on the stack, too */
}

void vr_call(vr *v, int i, uint32_t fn, uint32_t arg, int what, int more)
{
    task *t = &v->t[i];
    if (t->nline == 64) { vr_stop(v, "%s has too much to do: something hangs", t->name); return; }
    t->line[t->nline].fn = fn; t->line[t->nline].arg = arg; t->line[t->nline].what = what; t->line[t->nline++].more = more;
    begins(v, i);
}

static void went_back(vr *v)
{
    task *t = vr_me(v); const int what = t->line[0].what, more = t->line[0].more, i = v->cur; const uint32_t r0 = A(0);
    if (v->c.mode & 0x80) vr_stop(v, "a callback comes back with the interrupts still off");
    memmove(t->line, t->line + 1, (size_t)--t->nline * sizeof *t->line);
    t->busy = 0; t->state = PARKED; v->cur = -1;
    { const int left = vr_stack_left(v, i), us = (int)(t->ran * 1000 / CPU_MS); if (left < v->least_stack[3]) v->least_stack[3] = left; if (what == 1 && us > v->hook_most) v->hook_most = us; if (what == 2 && us > v->second_most) v->second_most = us; }
    canon_answer(v, what, more, r0);
    begins(v, i);
}

static void task_over(vr *v)
{
    task *t = vr_me(v); const int left = vr_stack_left(v, v->cur), k = !strcmp(t->name, "fb_ui") ? 0 : !strcmp(t->name, "fb_make") ? 1 : 2;
    if (left < v->least_stack[k]) v->least_stack[k] = left;
    if (v->lent && v->cur == v->lent_task) vr_stop(v, "%s is over, and still has Canon's memory", t->name);
    if (k && card_open(v)) vr_stop(v, "%s is over, and has left %d files or lists open", t->name, card_open(v));
    if (v->trace) vr_note(v, "%s is over", t->name);
    t->state = NONE; v->cur = -1;
}

/* ---- names of the program's own */
struct vr_name *vr_names; int vr_nnames;
static int names_of(const char *path)
{
    FILE *f = fopen(path, "r"); char line[200];
    if (!f) { fprintf(stderr, "vr: cannot read %s\n", path); return 1; }
    vr_names = calloc(4000, sizeof *vr_names);
    while (vr_nnames < 4000 && fgets(line, sizeof line, f)) { struct vr_name *n = &vr_names[vr_nnames]; if (sscanf(line, "%x %c %47s %u", &n->at, &n->kind, n->name, &n->n) == 4) vr_nnames++; }
    fclose(f);
    return 0;
}
uint32_t vr_own(const char *n) { int i; for (i = 0; i < vr_nnames; i++) if (!strcmp(vr_names[i].name, n)) return vr_names[i].at; return 0; }
const char *vr_own_name(uint32_t a, char kind)
{
    static char s[4][80]; static int k; int i; char *o = s[k = (k + 1) & 3];
    for (i = 0; i < vr_nnames; i++) if (vr_names[i].kind == kind && a - vr_names[i].at < (vr_names[i].n ? vr_names[i].n : 4)) { snprintf(o, sizeof s[0], a == vr_names[i].at ? "%s" : "%s+%x", vr_names[i].name, a - vr_names[i].at); return o; }
    snprintf(o, sizeof s[0], "%08x", a);
    return o;
}

/* A word on the stack that points behind a call is a place to return to. Some of them are left over from before. */
const char *vr_where(vr *v, int i)
{
    static char o[700]; const task *t; const uint32_t *r; uint32_t a; int k; size_t n;
    if (i < 0) return "nowhere";
    t = &v->t[i]; r = i == v->cur ? v->c.r : t->r;
    n = (size_t)snprintf(o, sizeof o, "%s", vr_own_name(r[15], 't'));
    for (a = r[13] & ~3u, k = 0; a < t->hi && k < 14 && n < sizeof o - 100; a += 4) {
        const uint32_t w = cpu_get(&v->c, a); uint32_t in;
        if (w - v->place >= v->image_n || w & 3 || w - v->place < 4) continue;
        in = cpu_get(&v->c, w - 4);
        if ((in & 0x0F000000) != 0x0B000000 && (in & 0x0FFFFFF0) != 0x012FFF30) continue;
        n += (size_t)snprintf(o + n, sizeof o - n, " < %s", vr_own_name(w - 4, 't')); k++;
    }
    return o;
}

/* the task that runs waits now. Its function returns when it goes on */
void vr_block(vr *v, uint64_t until, act *finish, int a, int b)
{
    task *t = vr_me(v);
    v->c.r[15] = v->c.r[14];
    save(v);
    if (t->ours && t->prio < 0x17) {    /* more urgent than the buttons */
        const int tenths = (int)((t->ran + v->c.t - v->ran_from - t->rested) * 10 / CPU_MS);
        if (tenths > v->stretch_most) v->stretch_most = tenths;
        if (v->long_ms && tenths > v->long_ms * 10) { vr_note(v, "%s has worked for %d ms without a rest", t->name, tenths / 10); vr_note(v, "    from %s", t->from); vr_note(v, "    to   %s", vr_where(v, v->cur)); }
        if (v->long_ms) snprintf(t->from, sizeof t->from, "%.199s", vr_where(v, v->cur));
        t->rested = t->ran + v->c.t - v->ran_from;
    }
    t->state = WAITS; t->wake = until; t->finish = finish; t->fa = a; t->fb = b;
    v->cur = -1;
}

void vr_return(vr *v, uint32_t r0) { A(0) = r0; v->c.r[15] = v->c.r[14]; }

int vr_waits(vr *v, const char *what)
{
    const task *t = vr_me(v);
    if (v->c.mode & 0x80) { vr_stop(v, "%s with the interrupts off", what); return 0; }
    if (!t->ours && strcmp(t->name, "module_task") && strcmp(t->name, "PropMgr")) { vr_stop(v, "%s in a callback, in %s", what, t->name); return 0; }
    return 1;
}

int vr_fails(vr *v, int kind)
{
    if (!v->fail[kind] || --v->fail[kind]) return 0;
    if (--v->fails[kind] > 0) v->fail[kind] = 1;
    return 1;
}

int vr_give(vr *v, int i)
{
    int k, best = -1;
    for (k = 0; k < TASKS; k++) if (v->t[k].state == WAITS && v->t[k].sem == i && (best < 0 || v->t[k].prio < v->t[best].prio)) best = k;
    if (best < 0) { v->s[i].is++; return 0; }
    v->t[best].state = READY; v->t[best].sem = -1; v->t[best].wake = EVER; v->t[best].r[0] = 0;
    return 1;
}

static uint64_t later(vr *v, uint32_t ms)
{
    const uint64_t step = MS(v->tick), t = v->c.t + MS(ms);
    return v->tick > 1 ? (t + step - 1) / step * step : t + vr_random(v) % (CPU_MS / 2);
}

/* ------------------------------------------------- what the program calls */

/* a knob: this task doesn't come back from its next wait for a minute */
static int stuck(const vr *v, const task *t) { return (v->stuck_ui && !strcmp(t->name, "fb_ui")) || (v->stuck_maker && !strcmp(t->name, "fb_make")); }

static void k_msleep(vr *v)
{
    const task *t = vr_me(v); int ms = (int)A(0);
    if (!vr_waits(v, "msleep")) return;
    if (ms < 2) { vr_stop(v, "msleep(%d): nobody has slept for less than 2 ms", ms); return; }
    if (stuck(v, t)) ms = 60000;
    vr_block(v, later(v, (uint32_t)ms), NULL, 0, 0);
}
static void k_clock(vr *v) { vr_return(v, (uint32_t)(v->c.t / CPU_MS)); }

static void k_task_create(vr *v)
{
    static const struct { const char *name; uint32_t prio, stack; } made[] = { { "fb_ui", 0x1a, 0x4000 }, { "fb_make", 0x14, 0x4000 }, { "fb_save", 0x1c, 0x4000 } };
    char name[32]; const uint32_t prio = A(1), stack = A(2), fn = A(3); int i; const uint8_t *arg = cpu_reads(&v->c, A(13), 4);
    vr_words(v, A(0), name, sizeof name);
    for (i = 0; i < 3 && strcmp(made[i].name, name); i++) { }
    if (i == 3 || made[i].prio != prio || made[i].stack != stack) { vr_stop(v, "task_create(%s, %x, %x): nobody has made one like that", name, prio, stack); return; }
    if (vr_find(v, name) >= 0) { vr_stop(v, "a second %s", name); return; }
    if (v->c.mode & 0x80) { vr_stop(v, "task_create with the interrupts off"); return; }
    if (vr_fails(v, 0)) { vr_return(v, 0); return; }
    if (!arg || (i = vr_task(v, name, (int)prio, (int)stack, 1)) < 0) return;
    memset(v->t[i].r, 0x5A, sizeof v->t[i].r);
    memcpy(&v->t[i].r[0], arg, 4);
    v->t[i].r[13] = v->t[i].hi - 16; v->t[i].r[14] = ENDED; v->t[i].r[15] = fn & ~1u; v->t[i].state = READY;
    if (v->trace) vr_note(v, "%s begins", name);
    v->c.t += 30 * CPU_MS / 1000;
    vr_return(v, 0x100 + (uint32_t)i);
}

static void k_sem_new(vr *v)
{
    int i; char name[20];
    vr_words(v, A(0), name, sizeof name);
    for (i = 0; i < SEMS && v->s[i].used; i++) { }
    if (i == SEMS || A(1) > 1) { vr_stop(v, "create_named_semaphore(%s, %d)", name, (int)A(1)); return; }
    if (vr_fails(v, 1)) { vr_return(v, 0); return; }
    v->s[i].used = 1; v->s[i].is = (int)A(1); snprintf(v->s[i].name, sizeof v->s[i].name, "%s", name);
    if (!v->s[i].at) v->s[i].at = vr_object(v, 16, 0);
    vr_return(v, v->s[i].at);
}

static int sem_of(vr *v, uint32_t at)
{
    int i;
    for (i = 0; i < SEMS; i++) if (v->s[i].used && v->s[i].at == at) return i;
    vr_stop(v, "%08x is no semaphore", at);
    return -1;
}

static void k_take(vr *v)
{
    const int i = sem_of(v, A(0)); int ms = (int)A(1); task *t = vr_me(v);
    if (i < 0 || !vr_waits(v, "take_semaphore")) return;
    if (ms <= 0) { vr_stop(v, "a wait without an end, for %s", v->s[i].name); return; }
    v->c.t += 300;
    if (stuck(v, t)) { A(0) = 9; vr_block(v, v->c.t + MS(60000), NULL, 0, 0); return; }
    if (v->s[i].is > 0) { v->s[i].is--; vr_return(v, 0); return; }
    A(0) = 9;                           /* when nobody gives it in time */
    vr_block(v, later(v, (uint32_t)ms), NULL, 0, 0);
    t->sem = i;
}

static void k_give(vr *v)
{
    const int i = sem_of(v, A(0));
    if (i < 0) return;
    v->c.t += 300;
    if (v->c.mode & 0x80) { vr_stop(v, "give_semaphore with the interrupts off"); return; }
    vr_give(v, i);
    if (v->s[i].is > 1000) vr_stop(v, "%s has been given a thousand times, and nobody takes it", v->s[i].name);
    vr_return(v, 0);
}

/* ---- memory and numbers. They cost what they would cost */
static void took(vr *v, uint32_t n) { v->c.t += 10 + n / 6; }
static void k_memcpy(vr *v)
{
    const uint32_t to = A(0), from = A(1), n = A(2); const uint8_t *s; uint8_t *d;
    if (n && (!(s = cpu_reads(&v->c, from, n)) || !(d = cpu_writes(&v->c, to, n)))) return;
    if (n && from < to + n && to < from + n) { vr_stop(v, "memcpy of %u bytes over itself", n); return; }
    if (n) memcpy(d, s, n);
    took(v, n); vr_return(v, to);
}
static void k_memmove(vr *v)
{
    const uint32_t to = A(0), from = A(1), n = A(2); const uint8_t *s; uint8_t *d;
    if (n && (!(s = cpu_reads(&v->c, from, n)) || !(d = cpu_writes(&v->c, to, n)))) return;
    if (n) memmove(d, s, n);
    took(v, n); vr_return(v, to);
}
static void k_memset(vr *v)
{
    const uint32_t to = A(0), n = A(2); uint8_t *d;
    if (n && !(d = cpu_writes(&v->c, to, n))) return;
    if (n) memset(d, (int)A(1), n);
    took(v, n); vr_return(v, to);
}
static void k_memcmp(vr *v)
{
    const uint32_t n = A(2); const uint8_t *a, *b;
    if (!n) { vr_return(v, 0); return; }
    if (!(a = cpu_reads(&v->c, A(0), n)) || !(b = cpu_reads(&v->c, A(1), n))) return;
    took(v, 2 * n); vr_return(v, (uint32_t)memcmp(a, b, n));
}
static void k_strlen(vr *v)
{
    uint32_t n = 0; const uint32_t a = A(0);
    for (;; n++) { const uint8_t *p = cpu_reads(&v->c, a + n, 1); if (!p) return; if (!*p) break; }
    took(v, 2 * n); vr_return(v, n);
}

static float f_(uint32_t w) { float f; memcpy(&f, &w, 4); return f; }
static uint32_t w_(float f) { uint32_t w; memcpy(&w, &f, 4); if (isnan(f)) w = 0x7FC00000; return w; }
#define FLOAT(name, cost, what) static void name(vr *v) { v->c.t += cost; vr_return(v, what); }
FLOAT(k_fadd, 40, w_(f_(A(0)) + f_(A(1)))) FLOAT(k_fsub, 40, w_(f_(A(0)) - f_(A(1)))) FLOAT(k_fmul, 35, w_(f_(A(0)) * f_(A(1)))) FLOAT(k_fdiv, 90, w_(f_(A(0)) / f_(A(1))))
FLOAT(k_eq, 20, f_(A(0)) == f_(A(1))) FLOAT(k_lt, 20, f_(A(0)) < f_(A(1))) FLOAT(k_le, 20, f_(A(0)) <= f_(A(1))) FLOAT(k_gt, 20, f_(A(0)) > f_(A(1))) FLOAT(k_ge, 20, f_(A(0)) >= f_(A(1)))
FLOAT(k_i2f, 25, w_((float)(int32_t)A(0))) FLOAT(k_ui2f, 25, w_((float)A(0)))
static void k_f2iz(vr *v) { const float f = f_(A(0)); v->c.t += 20; vr_return(v, f >= 2147483648.f ? 0x7FFFFFFFu : f <= -2147483648.f ? 0x80000000u : (uint32_t)(int32_t)f); }
static void k_f2uiz(vr *v) { const float f = f_(A(0)); v->c.t += 20; vr_return(v, f >= 4294967296.f ? 0xFFFFFFFFu : f <= 0 ? 0 : (uint32_t)f); }

static int by_zero(vr *v, int is) { if (is) vr_stop(v, "a division by zero"); return is; }
static void k_idiv(vr *v)
{
    const int32_t a = (int32_t)A(0), b = (int32_t)A(1);
    if (by_zero(v, !b)) return;
    v->c.t += 45;
    { const int32_t q = (int32_t)((int64_t)a / b); A(1) = (uint32_t)(a - q * (int64_t)b); vr_return(v, (uint32_t)q); }
}
static void k_uidiv(vr *v)
{
    const uint32_t a = A(0), b = A(1);
    if (by_zero(v, !b)) return;
    v->c.t += 45; A(1) = a % b; vr_return(v, a / b);
}
static void k_ldivmod(vr *v)
{
    const int64_t a = (int64_t)((uint64_t)A(1) << 32 | A(0)), b = (int64_t)((uint64_t)A(3) << 32 | A(2));
    if (by_zero(v, !b)) return;
    v->c.t += 180;
    { const int64_t q = b == -1 ? (int64_t)(0 - (uint64_t)a) : a / b, r = b == -1 ? 0 : a % b; A(1) = (uint32_t)((uint64_t)q >> 32); A(2) = (uint32_t)r; A(3) = (uint32_t)((uint64_t)r >> 32); vr_return(v, (uint32_t)q); }
}
static void k_uldivmod(vr *v)
{
    const uint64_t a = (uint64_t)A(1) << 32 | A(0), b = (uint64_t)A(3) << 32 | A(2);
    if (by_zero(v, !b)) return;
    v->c.t += 180;
    { const uint64_t q = a / b, r = a % b; A(1) = (uint32_t)(q >> 32); A(2) = (uint32_t)r; A(3) = (uint32_t)(r >> 32); vr_return(v, (uint32_t)q); }
}

static const calls os_calls[] = {
    { "msleep", k_msleep }, { "get_ms_clock", k_clock }, { "task_create", k_task_create }, { "create_named_semaphore", k_sem_new }, { "take_semaphore", k_take }, { "give_semaphore", k_give },
    { "memcpy", k_memcpy }, { "memmove", k_memmove }, { "memset", k_memset }, { "memcmp", k_memcmp }, { "strlen", k_strlen },
    { "__aeabi_fadd", k_fadd }, { "__aeabi_fsub", k_fsub }, { "__aeabi_fmul", k_fmul }, { "__aeabi_fdiv", k_fdiv }, { "__aeabi_fcmpeq", k_eq }, { "__aeabi_fcmplt", k_lt }, { "__aeabi_fcmple", k_le },
    { "__aeabi_fcmpgt", k_gt }, { "__aeabi_fcmpge", k_ge }, { "__aeabi_i2f", k_i2f }, { "__aeabi_ui2f", k_ui2f }, { "__aeabi_f2iz", k_f2iz }, { "__aeabi_f2uiz", k_f2uiz },
    { "__aeabi_idiv", k_idiv }, { "__aeabi_idivmod", k_idiv }, { "__aeabi_uidiv", k_uidiv }, { "__aeabi_uidivmod", k_uidiv }, { "__aeabi_ldivmod", k_ldivmod }, { "__aeabi_uldivmod", k_uldivmod }, { NULL, NULL } };

/* The program has left its own code */
static void out(vr *v)
{
    const uint32_t to = v->c.r[15]; unsigned h; int i;
    if (to == BACK) { went_back(v); return; }
    if (to == ENDED) { task_over(v); return; }
    for (h = to >> 1 & 1023; by_at[h].at; h = (h + 1) & 1023) if (by_at[h].at == to) {
        i = by_at[h].i;
        if (v->trace > 1) vr_note(v, "%s: %s(%x, %x, %x)", v->t[v->cur].name, names[i].name, A(0), A(1), A(2));
        if (A(13) & 7) { vr_stop(v, "%s is called with an odd stack", names[i].name); return; }
        v->c.t += 5;
        names[i].fn(v);
        if (v->c.fault[0]) vr_stop(v, "%s", v->c.fault);
        return;
    }
    for (i = 0; i < nnames && (names[i].at & ~1u) != to; i++) { }
    vr_stop(v, "it calls %s at %08x, which nobody has called on a real one", i < nnames ? names[i].name : "something", to);
}

/* ------------------------------------------------------------- running */

void vr_run(vr *v, uint64_t until)
{
    while (v->c.t < until && !v->stopped && !v->dead) {
        uint64_t next = happens(v); int i, best = -1; task *t;
        if (v->stopped || v->dead) return;
        if (until < next) next = until;
        for (i = 0; i < TASKS; i++) {
            t = &v->t[i];
            if (t->state != WAITS) continue;
            if (t->wake > v->c.t) { if (t->wake < next) next = t->wake; continue; }
            t->state = READY; t->wake = EVER; t->sem = -1;
            if (t->finish) { act *const fn = t->finish; t->finish = NULL; fn(v, i, t->fa); if (v->stopped || v->dead) return; if (t->state == WAITS && t->wake < next) next = t->wake; }
        }
        if (v->cur >= 0 && v->c.mode & 0x80) best = v->cur;        /* the interrupts are off: nobody else */
        else for (i = 0; i < TASKS; i++) if (v->t[i].state == READY && (best < 0 || v->t[i].prio < v->t[best].prio || (v->t[i].prio == v->t[best].prio && i == v->cur))) best = i;
        if (best < 0) { v->c.t = next > v->c.t ? next : v->c.t; continue; }
        t = &v->t[best];
        if (next <= v->c.t) next = v->c.t + 1;
        if (t->after) {                 /* only acted */
            const uint64_t n = next - v->c.t < t->work ? next - v->c.t : t->work;
            if (v->cur >= 0) { save(v); v->cur = -1; }
            v->c.t += n; t->work -= n; t->ran += n;
            if (!t->work) { act *const fn = t->after; t->after = NULL; t->state = PARKED; fn(v, t->wa, t->wb); }
            continue;
        }
        if (best != v->cur) { save(v); load(v, best); }
        {
            const uint64_t from = v->ran_from = v->c.t; const int why = cpu_run(&v->c, next);
            t->ran += v->c.t - from; v->ran_from = v->c.t;
            if (v->c.r[13] < t->lo + 64 || v->c.r[13] > t->hi) { vr_stop(v, "the stack of %s is full", t->name); return; }
            if (why == CPU_FAULT) vr_stop(v, "%s", v->c.fault);
            else if (why == CPU_OUT) { out(v); if (v->cur == best) { t->ran += v->c.t - v->ran_from; v->ran_from = v->c.t; } }
        }
    }
}

/* ------------------------------------------------------------- the start */

static uint8_t *slurp(const char *path, uint32_t *n)
{
    FILE *f = fopen(path, "rb"); uint8_t *b; long size;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); size = ftell(f); rewind(f);
    b = malloc((size_t)size + 1);
    if (b && fread(b, 1, (size_t)size, f) != (size_t)size) { free(b); b = NULL; }
    fclose(f); if (b) b[size] = 0;
    *n = (uint32_t)size;
    return b;
}

static void learn(const calls *c)
{
    for (; c->name; c++) {
        const int i = name_of(c->name); unsigned h;
        if (i < 0) { fprintf(stderr, "vr: Magic Lantern has no %s\n", c->name); exit(2); }
        names[i].fn = c->fn;
        for (h = names[i].at >> 1 & 1023; by_at[h].at; h = (h + 1) & 1023) { }
        by_at[h].at = names[i].at & ~1u; by_at[h].i = i;
    }
}

int vr_start(vr *v, const char *sym, const char *image)
{
    char line[256], path[512]; FILE *f = fopen(sym, "r"); uint32_t end = 0;
    if (!f) { fprintf(stderr, "vr: cannot read %s\n", sym); return 1; }
    names = calloc(2000, sizeof *names);
    while (fgets(line, sizeof line, f) && nnames < 2000) if (sscanf(line, "%x %47s", &names[nnames].at, names[nnames].name) == 2) {
        unsigned h = hash(names[nnames].name) & 4095;
        while (by_name[h]) h = (h + 1) & 4095;
        by_name[h] = ++nnames;
    }
    fclose(f);
    learn(os_calls); learn(canon_calls); learn(card_calls);
    snprintf(path, sizeof path, "%s.nm", image);
    if (names_of(path)) return 1;
    snprintf(path, sizeof path, "%s.bin", image);
    if (!(v->image = slurp(path, &v->image_n))) { fprintf(stderr, "vr: cannot read %s\n", path); return 1; }
    snprintf(path, sizeof path, "%s.map", image);
    if (!(f = fopen(path, "r"))) return 1;
    while (fgets(line, sizeof line, f)) {
        uint32_t at; char n[64];
        if (sscanf(line, "%x %63s", &at, n) != 2) continue;
        if (!strcmp(n, "place")) v->place = at; else if (!strcmp(n, "end")) end = at; else if (!strcmp(n, "__module_info_filmback")) v->info = at; else if (!strcmp(n, "__module_cbr_filmback")) v->cbr = at;
    }
    fclose(f);
    if (!v->place || end - v->place != v->image_n || !v->info || !v->cbr) { fprintf(stderr, "vr: %s is not what vr/link.c writes\n", path); return 1; }
    v->map = calloc(1, LOW_N); v->seen_bmp = calloc(1, 960 * 540); v->seen = calloc(4, 720 * 480); v->scene = calloc(4, 720 * 480); v->sharp = calloc(4, 1024 * 682);
    return cpu_init(&v->c) || !v->map || !v->seen_bmp || !v->seen || !v->scene || !v->sharp;
}

/* Switched on: memory full of rubbish, and the module where Magic Lantern has put it. What is on the card stays, and so do the knobs. */
void vr_boot(vr *v)
{
    uint32_t a, w; int i;
    for (a = 0; a < LOW_N; a += 4) { w = vr_random(v) * 2654435761u; memcpy(v->c.low + a, &w, 4); }
    memset(v->map, 0, LOW_N);
    memset(v->t, 0, sizeof v->t); memset(v->s, 0, sizeof v->s);
    v->cur = -1; v->nsoon = 0; v->objects = OBJECTS_AT; v->stopped = v->dead = 0; v->why[0] = 0; v->ready = 0;
    v->lent = v->shot_lent = v->holds = v->passing = v->pushes = v->redraws = v->flashes = v->reached = v->writing = v->asks = v->stretch_most = v->hook_most = v->second_most = v->dark_most = v->back_most = 0; v->half_at = v->dark_from = v->c.off_most = 0;
    for (i = 0; i < 4; i++) v->least_stack[i] = 1 << 20;
    cpu_forget(&v->c); v->c.fault[0] = 0; v->c.t = MS(2500);        /* Canon's own start, and Magic Lantern's */
    memcpy(v->c.low + v->place, v->image, v->image_n);
    v->c.code_lo = v->place; v->c.code_hi = v->place + v->image_n;
    memset(v->c.room, 0, sizeof v->c.room);
    v->c.room[3].lo = v->place; v->c.room[3].n = v->image_n; v->c.room[3].write = 1;
    v->c.may = may; v->c.ctx = v;
    card_boot(v);
    canon_boot(v);
}
