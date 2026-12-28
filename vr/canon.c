/*
 * canon.c - Canon's and Magic Lantern's side of the virtual EOS R: buttons, dialogs, the
 * display and its layers, photos, and the memory that they are kept in.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "vr.h"

#include <stdlib.h>
#include <string.h>

#define LAYER_AT 0x00800000u            /* Magic Lantern's layer: 960 x 540 words */
#define BMP_AT   0x00A80000u            /* and the one with a byte for each dot */
#define OUT_A    0x41100100u            /* the compositor changes between two pictures */
#define OUT_B    0x41300100u
#define OUT_N    (682u * 3072)
#define CONTEXT  0x00BCE810u
#define MARV_IS  0x5652414Du
#define ML_DIALOG 0x68

enum { KEY = 1, SECOND, START, END };
enum { TRASH = 0x0E, PLAY = 0x0C, MENU = 0x06 };

static uint32_t event_at, card_at, folder_at, prefix_at, displays_at, suite_at; static int event_n;

/* ------------------------------------------------------------- display */

static uint32_t shade(int i) { const int g = i == 1 ? 255 : i == 2 ? 0 : i >= 38 && i <= 79 ? (i - 38) * 255 / 41 : 128; return i ? 0xFF000000u | (uint32_t)(g * 0x10101) : 0; }

static void see(vr *v)                  /* what the layer has is on the display now */
{
    int y;
    for (y = 0; y < 480; y++) memcpy(v->seen + y * 720, v->c.low + LAYER_AT + ((30 + (uint32_t)y) * 960 + 120) * 4, 720 * 4);
    memset(v->sharp, 0, 4 * 1024 * 682);
}

int canon_covered(vr *v)
{
    int i, n = 0;
    for (i = 0; i < 720 * 480; i++) n += v->seen[i] >> 24 >= 128;
    return (n * 1000 + 720 * 480 - 1) / (720 * 480);
}

/* Canon's dialog under our page: does anybody see it? */
static void peep(vr *v)
{
    const int bare = v->lit && v->mode == ML_DIALOG && !v->menu && canon_covered(v) < 1000;
    if (bare && !v->dark_from) { v->dark_from = v->c.t; v->flashes++; if (v->trace) vr_note(v, "Canon's dialog can be seen"); }
    if (!bare && v->dark_from) { const int ms = (int)((v->c.t - v->dark_from) / CPU_MS); if (ms > v->dark_most) v->dark_most = ms; v->dark_from = 0; }
}

static void describe(vr *v, uint32_t a, uint32_t w, uint32_t h)
{
    const uint32_t is[7] = { MARV_IS, a, 0, 0x11060200, w, h, 0 };
    memcpy(v->c.low + CONTEXT + 0x10, is, sizeof is); memcpy(cpu_at(&v->c, a + OUT_N, 28), is, sizeof is);
}

static void compose(vr *v)              /* the picture that comes out: two dots in six bytes. The nearest dot is enough here */
{
    uint8_t *const out = cpu_at(&v->c, v->shown_at, OUT_N); int x, y;
    for (y = 0; y < 682; y++) for (x = 0; x < 1024; x += 2) {
        const uint32_t c = v->seen[y * 240 / 341 * 720 + x * 45 / 64]; const int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255; uint8_t *o = out + y * 3072 + x * 3;
        int l = (2126 * r + 7152 * g + 722 * b + 5000) / 10000, U = 128 + (b - l) * 5000 / 9278, V = 128 + (r - l) * 5000 / 7874;
        if (v->odd_colors) l = 16 + l * 219 / 255;
        o[0] = (uint8_t)(U > 255 ? 255 : U); o[1] = o[3] = (uint8_t)l; o[2] = (uint8_t)(V > 255 ? 255 : V); o[4] = o[5] = (uint8_t)(c >> 24);
    }
}

static void pushed(vr *v, int i, int a) { (void)i; (void)a; see(v); compose(v); v->pushes++; peep(v); if (v->trace) vr_note(v, "Filmback has shown something: %d of 1000 dots", canon_covered(v)); }

static void c_ximr(vr *v)
{
    task *t = vr_me(v); int i;
    if (A(0) != CONTEXT) { vr_stop(v, "XimrExe with %08x", A(0)); return; }
    if (!vr_waits(v, "XimrExe")) return;
    if (t->prio < 0x1a) { vr_stop(v, "XimrExe from %s: nobody has called it from a task as urgent as that", t->name); return; }
    for (i = 0; i < SEMS && strcmp(v->s[i].name, "winsys"); i++) { }
    if (v->s[i].is) { vr_stop(v, "XimrExe without the display's semaphore"); return; }
    if (!vr_get(v, "r_refresh_hold")) { vr_stop(v, "XimrExe while Magic Lantern may do the same"); return; }
    v->c.t += CPU_MS / 2;
    vr_block(v, v->c.t + MS(3), pushed, 0, 0);
}

static void c_clear(vr *v)              /* Magic Lantern converts everything the next time */
{
    memset(v->c.low + LAYER_AT, 0, 960 * 540 * 4);
    v->c.t += 960 * 540 * 4; v->passing |= 2; vr_return(v, 0);
}

/* Magic Lantern's redraw task. A pass needs some time and forgets at its end that it was asked, so what was drawn
 * meanwhile is lost if nobody asks again. It converts only what has changed since the last one, unless it was told. */
static void pass_over(vr *v, int a, int b)
{
    uint32_t *o = (uint32_t *)(void *)(v->c.low + LAYER_AT); const uint8_t *s = v->c.low + BMP_AT; int i;
    (void)a;
    for (i = 0; i < 960 * 540; i++) if (b || s[i] != v->seen_bmp[i]) { o[i] = shade(s[i]); v->seen_bmp[i] = s[i]; }
    vr_set(v, "ml_refresh_display_needed", 0);
    v->passing &= ~1; v->redraws++;
    see(v); compose(v); peep(v);
}
static void redraw(vr *v, int a, int b)
{
    (void)a; (void)b;
    if (!(v->passing & 1) && vr_get(v, "ml_refresh_display_needed") && v->lit && !vr_get(v, "r_refresh_hold") && !v->holds && !vr_get(v, "ml_shutdown_requested")) {
        const int i = vr_find(v, "redraw_task"), all = v->passing & 2;
        v->passing = 1;
        v->t[i].work = MS(all ? 100 : 9); v->t[i].after = pass_over; v->t[i].wa = 0; v->t[i].wb = all; v->t[i].state = READY;
    }
    vr_soon(v, v->c.t + MS(20), redraw, 0, 0);
}

/* another of its menus has drawn something: Canon changes the picture, and does it anew */
static void canon_draws(vr *v) { v->shown_at = v->shown_at == OUT_A ? OUT_B : OUT_A; describe(v, v->shown_at, v->finder ? 1280 : 1024, v->finder ? 720 : 682); compose(v); }

static void c_draw_begin(vr *v)
{
    if (!vr_waits(v, "r_menu_draw_begin")) return;
    v->holds = 1;
    if (v->passing & 1) vr_block(v, v->c.t + MS(10), NULL, 0, 0); else vr_return(v, 0);
}
static void c_draw_end(vr *v) { v->holds = 0; vr_set(v, "ml_refresh_display_needed", 1); vr_return(v, 0); }
static void c_bmp(vr *v) { vr_return(v, BMP_AT + 30 * 960 + 120); }
static void c_is_on(vr *v) { vr_return(v, (uint32_t)v->lit); }
static void c_idle(vr *v) { vr_return(v, v->lit && v->sees == SEES_LIVE && !v->mode); }

/* -------------------------------------------------- dialogs and buttons */

static void sees(vr *v, int what)
{
    v->sees = what;
    vr_set(v, "lv", what != SEES_PLAY && what != SEES_MENU);
    canon_draws(v);
    peep(v);
}

static void mode_is(vr *v, int mode, int b)
{
    (void)b;
    if (v->mode_dead && mode == ML_DIALOG) return;
    if (v->half && mode) return;        /* not with a finger on the shutter */
    v->mode = mode; cpu_put(&v->c, 0x8700, (uint32_t)mode);
    if (v->trace) vr_note(v, "Canon's dialog %x", mode);
    sees(v, mode ? SEES_DIALOG : SEES_LIVE);
}

static void c_mode(vr *v)
{
    const int mode = (int)A(0);
    if (!vr_waits(v, "SetGUIRequestMode")) return;
    if (mode && mode != ML_DIALOG) { vr_stop(v, "SetGUIRequestMode(%x): nobody has asked for that one", mode); return; }
    if (mode != v->mode || mode != v->mode_wants) { v->mode_wants = mode; vr_soon(v, v->c.t + MS(v->mode_ms + (int)(vr_random(v) % 8)), mode_is, mode, 0); }
    v->c.t += 5000;
    vr_return(v, 0);
}
static void c_no_timer(vr *v) { if (v->mode != ML_DIALOG) vr_stop(v, "CancelDateTimer without its dialog"); vr_return(v, 0); }

static void review_over(vr *v, int a, int b) { (void)a; (void)b; if (v->sees == SEES_REVIEW) sees(v, SEES_LIVE); }

/* a button that Filmback has let through */
static void gets(vr *v, int code)
{
    v->reached++;
    if (v->trace) vr_note(v, "Canon gets %02x", code);
    if (v->mode == ML_DIALOG && code != MENU && ((code >= 2 && code <= 8) || (code >= 0x2D && code <= 0x36) || (code >= 0x4F && code <= 0x56) || (code >= 0xA4 && code <= 0xA6) || code == PLAY || code == TRASH)) {
        vr_stop(v, "button %02x goes to Canon's dialog, which is still open: it may change a setting", code);
        return;
    }
    switch (code) {
    case 0x7D: case 0x20:               /* the shutter: whatever is open closes */
        v->menu = 0;
        if (v->sees == SEES_REVIEW || v->sees == SEES_PLAY || v->sees == SEES_MENU) sees(v, SEES_LIVE);
        else if (v->mode) { v->mode_wants = 0; vr_soon(v, v->c.t + MS(v->mode_ms), mode_is, 0, 0); }
        break;
    case PLAY: if (!v->mode) sees(v, v->sees == SEES_PLAY ? SEES_LIVE : SEES_PLAY); break;
    case MENU: if (v->menu) v->menu = 0; else if (v->mode) { v->mode_wants = 0; vr_soon(v, v->c.t + MS(v->mode_ms), mode_is, 0, 0); } else if (!v->mode) sees(v, v->sees == SEES_LIVE || v->sees == SEES_REVIEW ? SEES_MENU : SEES_LIVE); break;
    case TRASH: if (v->sees == SEES_LIVE) v->menu = !v->menu; break;           /* Magic Lantern's */
    default: if (v->sees == SEES_REVIEW && code < 0x7F) sees(v, SEES_LIVE); break;
    }
}

static uint32_t event(vr *v, int code)
{
    const uint32_t at = event_at + (uint32_t)(event_n++ & 63) * 64; const uint32_t is[4] = { 0, (uint32_t)code, 0, 1 };
    memcpy(v->c.low + at, is, sizeof is);
    return at;
}

void canon_key(vr *v, int code)
{
    const int i = vr_find(v, "GuiMainTask");
    if (v->sleeps) v->touched = v->c.t;
    if (v->ready > 0) vr_call(v, i, v->key, event(v, code), KEY, code); else gets(v, code);
}

void canon_touch(vr *v, int code, int x, int y)     /* in 720 x 480 */
{
    const uint32_t at = event(v, code), finger[2] = { 0, at + 40 }; int16_t xy[2] = { (int16_t)x, (int16_t)y };
    { const uint32_t obj = at + 24; memcpy(v->c.low + at + 8, &obj, 4); memcpy(v->c.low + obj, finger, 8); memcpy(v->c.low + at + 40 + 16, xy, 4); }
    if (v->sleeps) v->touched = v->c.t;
    if (v->ready > 0) vr_call(v, vr_find(v, "GuiMainTask"), v->key, at, KEY, code); else gets(v, code);
}

void canon_half(vr *v, int down)        /* in the order that a real one's log shows */
{
    static const int on[4] = { 0x85, 0x85, 0x81, 0x7D }, off[2] = { 0x82, 0x7E }; int i;
    v->half = down;
    if (down) { v->half_at = v->c.t; v->back_ms = v->picture_ms = -1; for (i = 0; i < 4; i++) canon_key(v, on[i]); }
    else for (i = 0; i < 2; i++) canon_key(v, off[i]);
}

/* Everything that belongs to Canon again after the shutter: how long did it take? */
static void given(vr *v)
{
    const int ms = (int)((v->c.t - v->half_at) / CPU_MS);
    if (!v->half_at || !v->half) return;
    if (v->back_ms < 0 && !v->lent) { v->back_ms = ms; if (ms > v->back_most) v->back_most = ms; }
}

void canon_answer(vr *v, int what, int more, uint32_t r0)
{
    if (what == KEY) { if (r0) gets(v, more); }
    else if (what == START) {
        v->ready = r0 ? -1 : 1;
        vr_note(v, r0 ? "the module doesn't want to start" : "the module has started");
    } else if (what == END) vr_note(v, "the module has ended");
}

/* ------------------------------------------- Magic Lantern's clock, Canon's own work */

static void second(vr *v, int a, int b)
{
    const int i = vr_find(v, "clock_task");
    (void)a; (void)b;
    if (v->ready > 0 && !v->t[i].nline && !v->off) vr_call(v, i, v->second, 0, SECOND, 0);
    if (v->sleeps && !v->off && v->c.t - v->touched > MS(v->sleeps * 1000)) { vr_note(v, "the camera switches itself off"); canon_off(v); }
    vr_soon(v, v->c.t + MS(1000), second, 0, 0);
}

static void nothing(vr *v, int a, int b) { (void)v; (void)a; (void)b; }
static void live(vr *v, int a, int b)   /* its live view takes the processor from everybody who is less urgent than 0x16 */
{
    const int i = vr_find(v, "EvfTask"), much = v->sees == SEES_LIVE || v->sees == SEES_DIALOG ? v->load : v->load / 4;
    (void)a; (void)b;
    if (much && v->t[i].state == PARKED) { v->t[i].work = MS(33) * (uint64_t)much / 100; v->t[i].after = nothing; v->t[i].state = READY; }
    vr_soon(v, v->c.t + MS(33), live, 0, 0);
}

static void gone(vr *v, int a, int b) { (void)a; (void)b; v->cut_how = 0; card_cut(v); vr_note(v, "off"); }
void canon_off(vr *v)
{
    if (v->off) return;
    v->off = 1;
    vr_set(v, "ml_shutdown_requested", 1);
    canon_key(v, 0x8E);
    if (v->ready > 0) vr_call(v, vr_find(v, "PropMgr"), v->deinit, 0, END, 0);
    vr_soon(v, v->c.t + MS(1500), gone, 0, 0);
}

/* --------------------------------------------------------------- photos */

typedef struct { int raw, jpg, folder, number; uint32_t size[2]; } shot;
static shot shots[256]; static int nshots;
static uint64_t writes_until;

static void counted(vr *v, int i, int b)
{
    (void)b;
    v->folder = shots[i].folder; v->number = shots[i].number;
    cpu_put(&v->c, card_at + 16, (uint32_t)v->number); cpu_put(&v->c, card_at + 20, (uint32_t)v->folder);
    { char s[64]; snprintf(s, sizeof s, "B:/DCIM/%03dEOS_R", v->folder); memcpy(v->c.low + folder_at, s, strlen(s) + 1); }
}
static void begun(vr *v, int i, int b)
{
    (void)b;
    if (shots[i].raw >= 0) { v->n[shots[i].raw].size = 0; v->n[shots[i].raw].gone = 0; v->n[shots[i].raw].photo_until = 1; }
    if (shots[i].jpg >= 0) { v->n[shots[i].jpg].size = 0; v->n[shots[i].jpg].gone = 0; v->n[shots[i].jpg].photo_until = 1; }
}
static void written(vr *v, int i, int b)
{
    (void)b;
    if (shots[i].raw >= 0) { v->n[shots[i].raw].size = shots[i].size[0]; v->n[shots[i].raw].photo_until = 0; }
    if (shots[i].jpg >= 0) { v->n[shots[i].jpg].size = shots[i].size[1]; v->n[shots[i].jpg].photo_until = 0; }
    v->writing--;
    vr_set(v, "burst_count", (uint32_t)(v->room_photos - v->writing));
}
static void open_shutter(vr *v, int i, int b)
{
    (void)i; (void)b;
    if (v->lent) {                      /* somebody pressed it all the way down at once: then Canon has a little less memory for this photo */
        const int ms = (int)((v->c.t - v->half_at) / CPU_MS);
        v->shot_lent++;
        if (ms > 100) vr_stop(v, "a photo is taken while Filmback has the memory for it, %d ms after the shutter was touched", ms);
    }
    v->writing++; v->photos++;
    vr_set(v, "burst_count", (uint32_t)(v->room_photos - v->writing));
}
static void shows(vr *v, int i, int b) { (void)i; (void)b; if (v->sees == SEES_LIVE && v->review_s) { sees(v, SEES_REVIEW); vr_never(v, review_over); if (v->review_s < 255) vr_soon(v, v->c.t + MS(v->review_s * 1000), review_over, 0, 0); } }

/* One photo. raw, jpg: files on this computer, or empty. The finger is on the shutter already */
int canon_shoot(vr *v, const char *raw, const char *jpg)
{
    char name[128]; shot *s = &shots[nshots % 256]; const int i = nshots++ % 256; uint64_t from, n;
    static int folder, number;          /* the next one: the camera counts before the file is there */
    if (!v->photos && !v->writing) { folder = v->folder; number = v->number; }
    if (number < v->number && folder == v->folder) number = v->number;
    if (folder < v->folder) { folder = v->folder; number = v->number; }
    if (++number > 9999) { number = 1; folder++; }
    s->folder = folder; s->number = number; s->raw = s->jpg = -1;
    snprintf(name, sizeof name, "B:/DCIM/%03dEOS_R/%s%04d.CR3", folder, v->letters, number);
    if (raw && *raw) { if ((s->raw = card_put(v, name, raw)) < 0) return 1; s->size[0] = v->n[s->raw].size; v->n[s->raw].gone = 1; }
    snprintf(name + strlen(name) - 3, 4, "JPG");
    if (jpg && *jpg) { if ((s->jpg = card_put(v, name, jpg)) < 0) return 1; s->size[1] = v->n[s->jpg].size; v->n[s->jpg].gone = 1; }
    from = v->c.t + MS(60);
    vr_soon(v, from, open_shutter, i, 0);
    vr_soon(v, from + MS(v->counts_ms), counted, i, 0);
    if (writes_until < from + MS(v->counts_ms + 160)) writes_until = from + MS(v->counts_ms + 160);
    vr_soon(v, writes_until, begun, i, 0);
    n = (s->raw >= 0 ? s->size[0] : 0) + (s->jpg >= 0 ? s->size[1] : 0);
    writes_until += MS(120) + n * CPU_HZ / ((uint64_t)v->photo_kbs * 1000);
    vr_soon(v, writes_until, written, i, 0);
    vr_soon(v, from + MS(300), shows, i, 0);
    return 0;
}

/* ------------------------------------------ the memory that photos are kept in */

static void lent_now(vr *v, int i, int size)
{
    task *t = &v->t[i]; uint32_t a;
    if (v->refuse_memory || v->lent) { if (v->refuse_memory > 0) v->refuse_memory--; t->r[0] = 0; return; }
    v->lent = 1; v->lent_task = i; v->lent_from = v->c.t;
    v->lent_at = HIGH_AT + (vr_random(v) % 64) * 64; v->lent_n = (uint32_t)size;
    for (a = v->lent_at & ~3u; a < v->lent_at + v->lent_n; a += 4096) { const uint32_t w = vr_random(v) * 2654435761u; memcpy(cpu_at(&v->c, a, 4), &w, 4); }     /* photos were there */
    t->r[0] = suite_at;
}
static void c_lend(vr *v)
{
    const uint32_t size = A(0); const task *t = vr_me(v);
    if (!vr_waits(v, "shoot_malloc_suite_contig")) return;
    if (strcmp(t->name, "fb_make")) { vr_stop(v, "%s asks for memory", t->name); return; }
    if (size != (16 << 20) + 8192) { vr_stop(v, "%u bytes are asked for", size); return; }
    if (v->half) { vr_stop(v, "memory is asked for with a finger on the shutter"); return; }
    if (v->writing) { vr_stop(v, "memory is asked for while Canon writes %d photos", v->writing); return; }
    v->asks++;
    vr_block(v, v->hang_free == 2 ? EVER : v->c.t + MS(24), lent_now, (int)size, 0);
}
static void back_now(vr *v, int i, int a)
{
    (void)i; (void)a;
    memset(cpu_at(&v->c, v->lent_at, v->lent_n), 0xDD, v->lent_n); cpu_behind(&v->c, v->lent_at, v->lent_n);
    v->lent = 0;
    given(v);
    if (v->trace) vr_note(v, "Canon has its memory back");
}
static void c_give_back(vr *v)
{
    int n;
    if (!vr_waits(v, "shoot_free_suite")) return;
    if (!v->lent || A(0) != suite_at || v->cur != v->lent_task) { vr_stop(v, "memory is given back that wasn't lent"); return; }
    if ((n = cpu_dirty(&v->c, v->lent_at, v->lent_n))) { vr_stop(v, "%d lines are still in the cache when the memory goes back: they would land on Canon's next photo", n); return; }
    v->c.room[0].n = v->c.room[2].n = 0;
    vr_block(v, v->hang_free == 1 ? EVER : v->c.t + MS(v->slow_free ? v->slow_free : 3), back_now, 0, 0);
}
static void c_first(vr *v) { if (A(0) != suite_at || !v->lent) vr_stop(v, "GetFirstChunkFromSuite of something else"); vr_return(v, suite_at + 16); }
static void c_where(vr *v) { if (A(0) != suite_at + 16) vr_stop(v, "GetMemoryAddressOfMemoryChunk of something else"); vr_return(v, v->lent_at | PAST); }
static void c_how_much(vr *v) { vr_return(v, v->lent_n); }

/* --------------------------------------------------------- the camera */

static void c_menu_shown(vr *v) { vr_return(v, (uint32_t)v->menu); }
static void c_menu_open(vr *v) { if (!vr_waits(v, "gui_open_menu")) return; v->menu = 1; vr_return(v, 0); }
static void c_half(vr *v) { vr_return(v, (uint32_t)v->half); }
static void c_card(vr *v) { vr_return(v, card_at); }
static void c_room(vr *v) { if (A(0) != card_at) vr_stop(v, "get_free_space_32k of something else"); vr_return(v, (uint32_t)v->free_mb * 32); }
static void c_dcim(vr *v) { vr_return(v, folder_at); }
static void c_prefix(vr *v) { vr_return(v, prefix_at); }
static void c_heap_too(vr *v) { v->c.t += 3000; vr_return(v, 1400 * 1024); }
static void c_heap(vr *v) { v->c.t += 3000; vr_return(v, (uint32_t)v->heap * 1024); }
static void c_date(vr *v)
{
    const uint32_t s = (uint32_t)(v->c.t / CPU_HZ) + 10 * 3600; const uint32_t is[10] = { s % 60, s / 60 % 60, s / 3600 % 24, (uint32_t)(v->day & 31), (uint32_t)((v->day >> 5 & 15) - 1), (uint32_t)((v->day >> 9) + 100), 0, 0, 0, 0 };
    uint8_t *p;
    if (!vr_waits(v, "LoadCalendarFromRTC") || !(p = cpu_writes(&v->c, A(0), 40))) return;
    memcpy(p, is, 40);
    vr_block(v, v->c.t + MS(1), NULL, 0, 0);
}

const calls canon_calls[] = {
    { "XimrExe", c_ximr }, { "rgba_buffer_clear", c_clear }, { "r_menu_draw_begin", c_draw_begin }, { "r_menu_draw_end", c_draw_end }, { "bmp_vram", c_bmp }, { "display_is_on", c_is_on }, { "display_idle", c_idle },
    { "SetGUIRequestMode", c_mode }, { "CancelDateTimer", c_no_timer }, { "gui_menu_shown", c_menu_shown }, { "gui_open_menu", c_menu_open }, { "get_halfshutter_pressed", c_half },
    { "shoot_malloc_suite_contig", c_lend }, { "shoot_free_suite", c_give_back }, { "GetFirstChunkFromSuite", c_first }, { "GetMemoryAddressOfMemoryChunk", c_where }, { "GetSizeOfMemoryChunk", c_how_much },
    { "get_shooting_card", c_card }, { "get_free_space_32k", c_room }, { "get_dcim_dir", c_dcim }, { "get_file_prefix", c_prefix }, { "GetFreeMemForMalloc", c_heap }, { "GetFreeMemForAllocateMemory", c_heap_too }, { "LoadCalendarFromRTC", c_date }, { NULL, NULL } };

/* ------------------------------------------------------------ the start */

static void variable(vr *v, const char *name, uint32_t is, int may) { const uint32_t a = vr_sym(name); vr_may(v, a, 4, may); memcpy(v->c.low + a, &is, 4); }
static void words(vr *v, const char *name, const char *is) { const uint32_t a = vr_sym(name), n = (uint32_t)strlen(is) + 1; vr_may(v, a, n, 1); memcpy(v->c.low + a, is, n); }

void canon_boot(vr *v)
{
    uint32_t a; int i;
    static const struct { const char *name; int prio, stack; } theirs[] = { { "GuiMainTask", 0x17, 0x2000 }, { "clock_task", 0x19, 0x2000 }, { "module_task", 0x1e, 0x4000 }, { "PropMgr", 0x15, 0x2000 }, { "redraw_task", 0x1e, 0x1000 }, { "EvfTask", 0x16, 0x1000 } };
    /* objects of theirs that the program looks at */
    event_at = vr_object(v, 64 * 64, 1); card_at = vr_object(v, 32, 1); folder_at = vr_object(v, 64, 1); prefix_at = vr_string(v, v->letters); suite_at = vr_object(v, 32, 0);
    displays_at = vr_object(v, 32, 1);
    { char s[64]; snprintf(s, sizeof s, "B:/DCIM/%03dEOS_R", v->folder); memcpy(v->c.low + folder_at, s, strlen(s) + 1); }
    cpu_put(&v->c, card_at + 16, (uint32_t)v->number); cpu_put(&v->c, card_at + 20, (uint32_t)v->folder);
    cpu_put(&v->c, displays_at + 12, v->finder ? 0x10 : 1);
    vr_may(v, 0x8700, 4, 1); vr_may(v, 0x9ED0, 4, 1); cpu_put(&v->c, 0x8700, 0); cpu_put(&v->c, 0x9ED0, displays_at);
    /* the layers */
    vr_may(v, LAYER_AT, 960 * 540 * 4, 3); memset(v->c.low + LAYER_AT, 0, 960 * 540 * 4);
    vr_may(v, BMP_AT, 960 * 540, 3); memset(v->c.low + BMP_AT, 0, 960 * 540); memset(v->seen_bmp, 0, 960 * 540); memset(v->seen, 0, 720 * 480 * 4);
    v->c.room[4].lo = LAYER_AT | PAST; v->c.room[4].n = 960 * 540 * 4; v->c.room[4].write = 1;
    vr_may(v, CONTEXT + 0x10, 28, 1); vr_may(v, OUT_A, OUT_N + 28, 3); vr_may(v, OUT_B, OUT_N + 28, 3);
    v->shown_at = OUT_A; describe(v, OUT_B, 1024, 682); describe(v, OUT_A, 1024, 682);
    a = vr_object(v, 28, 1);
    { const uint32_t is[7] = { MARV_IS, LAYER_AT | PAST, 0, 0x5040100, 960, 540, 0 }; memcpy(v->c.low + a, is, sizeof is); }
    variable(v, "rgb_vram_info", a, 1);
    /* the semaphore of the display is Canon's */
    for (i = 0; i < SEMS && v->s[i].used; i++) { }
    v->s[i].used = 1; v->s[i].is = 1; snprintf(v->s[i].name, sizeof v->s[i].name, "winsys"); v->s[i].at = vr_object(v, 16, 0);
    variable(v, "winsys_sem", v->s[i].at, 1);
    variable(v, "r_refresh_hold", 0, 3); variable(v, "menu_redraw_blocked", 0, 3); variable(v, "ml_refresh_display_needed", 0, 3); variable(v, "ml_shutdown_requested", 0, 1);
    variable(v, "lv", 1, 1); variable(v, "lv_movie_select", v->movie ? 2 : 1, 1); variable(v, "burst_count", (uint32_t)v->room_photos, 1); variable(v, "auto_power_off_time", (uint32_t)v->sleeps, 1);
    variable(v, "battery_level_bars", 3, 1); variable(v, "image_review_time", (uint32_t)v->review_s, 1);
    words(v, "camera_model", "Canon EOS R"); words(v, "firmware_version", "1.8.0"); words(v, "build_version", "riz v5.130");
    /* the tasks that call the module, and those that take time from it */
    for (i = 0; i < 6; i++) vr_task(v, theirs[i].name, theirs[i].prio, theirs[i].stack, 0);
    { uint32_t w[7], c = v->cbr; memcpy(w, v->c.low + v->info, sizeof w); v->init = w[3]; v->deinit = w[4]; v->key = v->second = 0;
      for (;; c += 20) { memcpy(w, v->c.low + c, 20); if (!w[0]) break; if (w[2] == 8) v->key = w[3]; if (w[2] == 5) v->second = w[3]; } }
    v->mode = v->mode_wants = v->menu = v->half = v->off = v->photos = 0; v->sees = SEES_LIVE; v->touched = v->c.t; nshots = 0; writes_until = 0; v->back_ms = v->picture_ms = -1;
    vr_call(v, 2, v->init, 0, START, 0);
    vr_soon(v, v->c.t + MS(1000), second, 0, 0); vr_soon(v, v->c.t + MS(7), redraw, 0, 0); vr_soon(v, v->c.t + MS(3), live, 0, 0);
}

/* ------------------------------------------------------------- pictures */

int canon_scene(vr *v, const char *path)
{
    FILE *f = fopen(path, "rb"); int w, h, i; uint8_t p[3];
    if (!f) return 1;
    if (fscanf(f, "P6 %d %d 255", &w, &h) != 2 || w != 720 || h != 480) { fclose(f); return 1; }
    fgetc(f);
    for (i = 0; i < 720 * 480 && fread(p, 1, 3, f) == 3; i++) v->scene[i] = (uint32_t)(p[0] << 16 | p[1] << 8 | p[2]);
    fclose(f);
    return 0;
}

int canon_picture(vr *v, const char *path)
{
    FILE *f = fopen(path, "wb"); int i;
    if (!f) return 1;
    fprintf(f, "P6\n720 480\n255\n");
    for (i = 0; i < 720 * 480; i++) {
        const uint32_t under = !v->lit ? 0 : v->sees == SEES_LIVE ? v->scene[i] : v->sees == SEES_DIALOG ? 0x803030 : v->sees == SEES_REVIEW ? 0x305030 : v->sees == SEES_PLAY ? 0x303060 : 0x606020, s = v->lit ? v->seen[i] : 0, a = s >> 24; int k; uint8_t p[3];
        for (k = 0; k < 3; k++) { const int sh = 16 - 8 * k; p[k] = (uint8_t)(((s >> sh & 255) * a + (under >> sh & 255) * (255 - a) + 127) / 255); }
        fwrite(p, 1, 3, f);
    }
    fclose(f);
    return 0;
}
