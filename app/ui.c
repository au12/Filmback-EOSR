/*
 * ui.c - pages, buttons, touch.
 *
 * A page is drawn as a whole, and while it is drawn it says where things are that can be
 * chosen or tapped. So what is seen and what can be done never differ. One of them is
 * filled with the film's color: that is what SET does.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

int ui_at, ui_fill, ui_came_back, ui_tapped;
volatile int ui_shown;
uint32_t ui_since;
int ui_by_itself;
uint32_t ui_color = 0xFABA1A;

typedef struct { int16_t x, y, w, h, id; } place;
static place place_[112];
static int places;

typedef struct { uint8_t k; int16_t x, y; } event;
static volatile event queue[32];
static volatile uint32_t in, out;

static const ui_page *stack[8];
static int was_at[8];                   /* what was filled when another page was opened over it */
static int depth, dirty, closing;
static uint32_t drawn, touched;         /* now() of the last time that a page was drawn, and that somebody did something */
static uint32_t took;                   /* so long the last drawing   */
static int starting, behind, not_first; /* the start picture is up; the page has been drawn behind it; Filmback has been open since switching on */
#define START_MS 700                    /* so long at most                */
#define LENDS_MS 350                    /* the camera usually has memory to lend by then: the first page is drawn once, there, and with its pictures */
#define PATIENCE 180000                 /* nobody has touched anything for so long: it closes, unless it develops */

/* ---------------------------------------- called in Canon's button task: take a note, leave */

void ui_event(int k, int x, int y)
{
    volatile event *e = &queue[in % COUNT(queue)];
    if (in - out >= COUNT(queue)) return;
    e->k = (uint8_t)k; e->x = (int16_t)x; e->y = (int16_t)y;
    in++;
}

/* --------------------------------------------------------- what can be chosen */

void spot(int id, int x, int y, int w, int h)
{
    place *p = &place_[places];
    if (places == COUNT(place_)) return;
    p->id = (int16_t)id; p->x = (int16_t)x; p->y = (int16_t)y; p->w = (int16_t)w; p->h = (int16_t)h;
    places++;
}

static int which(int id) { int i; for (i = 0; i < places; i++) if (place_[i].id == id) return i; return -1; }

void button_in(int id, int x, int y, int w, int h, const char *words, uint32_t rgb)
{
    const int on = (ui_fill ? ui_fill : ui_at) == id; int size = 40;
    spot(id, x, y, w, h);
    d_box(x, y, w, h, 18, on ? ui_color : rgb);
    if (!on && rgb == BOX) d_outline(x, y, w, h, 18, 3, LINE);
    while (size > 32 && d_width(size, words) > w - 20) size -= 2;
    d_center(x + w / 2, y + h / 2 + size * 35 / 100, size, on ? (uint32_t)d_ink(ui_color) : WHITE, words);
}

void button(int id, int x, int y, int w, int h, const char *words) { button_in(id, x, y, w, h, words, BOX); }

void back_arrow(int x, int y, int w, int h)
{
    spot(BACK | ONLY_TOUCH, x, y, w, h);
    d_icon(x + 15, y + h / 2 - 30, 60, I_BACK, 40, ICONS);
}

/* The nearest one that lies that way: straight ahead of it, or less than half a right angle beside. */
static int toward(int dx, int dy)
{
    const int from = which(ui_at); int i, best = -1, least = 1 << 30;
    if (from < 0) return -1;
    for (i = 0; i < places; i++) {
        const place *a = &place_[from], *b = &place_[i]; int along, aside, gap;
        if (i == from || b->id & ONLY_TOUCH) continue;
        along = (b->x * 2 + b->w - a->x * 2 - a->w) * dx + (b->y * 2 + b->h - a->y * 2 - a->h) * dy;
        aside = dx ? ABS(b->y * 2 + b->h - a->y * 2 - a->h) : ABS(b->x * 2 + b->w - a->x * 2 - a->w);
        gap = dx ? MAX(b->y - a->y - a->h, a->y - b->y - b->h) : MAX(b->x - a->x - a->w, a->x - b->x - b->w);
        if (along <= 8 || (gap >= 0 && aside > along)) continue;
        along += MAX(gap, 0) * 6 + aside / 4;
        if (along < least) { least = along; best = i; }
    }
    return best;
}

static void next(int by)
{
    int i = which(ui_at), n = places;
    if (i < 0) i = by > 0 ? places - 1 : 0;
    do i = (i + by + places) % places; while (place_[i].id & ONLY_TOUCH && --n);
    if (n) ui_at = place_[i].id;
}

/* ------------------------------------------------------------- pages */

static void enter(int back)
{
    places = 0; dirty = 1;
    ui_came_back = back; ui_at = back ? was_at[depth - 1] : 0;
    if (stack[depth - 1]->enter) stack[depth - 1]->enter();
    ui_came_back = 0;
}
static void leave(void) { if (depth && stack[depth - 1]->leave) stack[depth - 1]->leave(); }

void ui_go(const ui_page *p)
{
    leave();
    if (depth) was_at[depth - 1] = ui_at;
    if (depth < COUNT(stack)) stack[depth++] = p;
    enter(0);
}
void ui_instead(const ui_page *p) { leave(); stack[depth - 1] = p; enter(0); }
void ui_only(const ui_page *p) { leave(); depth = 0; stack[depth++] = &home; was_at[0] = 0; if (p != &home) stack[depth++] = p; enter(0); }
void ui_back(void) { if (depth > 1) { leave(); depth--; enter(1); } else ui_leave(); }
void ui_back_over(const ui_page *p) { if (depth > 2 && stack[depth - 2] == p) { leave(); depth -= 2; enter(1); } else ui_back(); }
void ui_leave(void) { closing = 1; }
void ui_all(void) { dirty = 1; d_forget(); }

/* The page as it is now. Only what isn't as before is drawn, and copied to the screen. */
static void draw_page(void)
{
    const ui_page *p = stack[depth - 1]; area part[4]; int i, n;
    wants_begin();
    d_note(1); places = 0; ui_fill = 0;
    if (p->draw) p->draw();
    d_note(0);
    n = d_changed(part, COUNT(part));
    for (i = 0; i < n; i++) {
        d_only(&part[i]); places = 0; ui_fill = 0;
        if (p->draw) p->draw();
        d_only(NULL);
        if (!starting) show(part[i].x0, part[i].y0, part[i].x1, part[i].y1);
    }
    wants_end();
    if (starting) behind = 1; else if (n) screen_shown();
}

int ui_shows(const ui_page *p) { return depth && stack[depth - 1] == p && !dirty && !starting && !wants_open() && news == ui_shown; }

/* ------------------------------------------------------------- text */

void text_lines(int x, int y, int size, int step, uint32_t rgb, const char *s)
{
    char t[64]; int n;
    for (; *s; y += step) {
        for (n = 0; *s && *s != '\n'; s++) if (n < COUNT(t) - 1) t[n++] = *s;
        t[n] = 0; if (*s) s++;
        d_text(x, y, size, rgb, t);
    }
}

int text_wrap(int x, int y, int w, int size, int step, uint32_t rgb, const char *s)
{
    char t[120]; int n, fits;
    while (*s) {
        for (n = fits = 0; s[n] && s[n] != '\n' && n < COUNT(t) - 1; n++) {
            t[n] = s[n]; t[n + 1] = 0;
            if (s[n + 1] == ' ' || s[n + 1] == '\n' || !s[n + 1]) { if (d_width(size, t) > w) break; fits = n + 1; }
        }
        if (!fits) fits = MAX(n, s[0] != '\n');
        copy(t, s, fits + 1);
        d_text(x, y, size, rgb, t);
        for (s += fits; *s == ' '; s++) { }
        if (*s == '\n') s++;
        y += step;
    }
    return y;
}

/* ------------------------------------------------------------- one round */

static void key(int k)
{
    const ui_page *p = stack[depth - 1]; int i = -1;
    if (p->key && p->key(k)) return;
    switch (k) {
    case K_BACK: ui_back(); return;
    case K_SET:  if (p->act && which(ui_at) >= 0) p->act(ui_at); return;
    case K_NEXT: if (places) next(1); return;
    case K_PREV: if (places) next(-1); return;
    case K_LEFT: i = toward(-1, 0); break;
    case K_RIGHT: i = toward(1, 0); break;
    case K_UP: i = toward(0, -1); break;
    case K_DOWN: i = toward(0, 1); break;
    }
    if (i >= 0) ui_at = place_[i].id;
}

#define SLACK 14                        /* a finger is not a mouse        */
static int under(int x, int y)
{
    int i, best = -1, least = 1 << 30;
    for (i = places - 1; i >= 0; i--) {
        const place *p = &place_[i]; const int dx = MAX(MAX(p->x - x, x - p->x - p->w), 0), dy = MAX(MAX(p->y - y, y - p->y - p->h), 0);
        if (dx > SLACK || dy > SLACK) continue;
        if (dx + dy < least) { least = dx + dy; best = i; }
    }
    return best < 0 ? -1 : place_[best].id;
}

static void finger(const event *e)
{
    static int down, x0, y0; const ui_page *p = stack[depth - 1]; int id;
    if (e->k == T_DOWN) { down = under(e->x, e->y); x0 = e->x; y0 = e->y; return; }
    if (e->k != T_UP) return;
    if (ABS(e->x - x0) > 90 && ABS(e->x - x0) > 2 * ABS(e->y - y0)) { key(e->x < x0 ? K_NEXT : K_PREV); return; }      /* slides are the dial */
    id = under(e->x, e->y);
    if (id < 0 || id != down) return;
    if (id == (BACK | ONLY_TOUCH)) { key(K_BACK); return; }
    if (!(id & ONLY_TOUCH)) ui_at = id;
    ui_tapped = 1;
    if (p->act) p->act(id);
    ui_tapped = 0;
}

void app_start(void)
{
    state_load();
    films_ready();
}

void ui_open(int why)
{
    in = out = 0; depth = 0; closing = 0; ui_since = touched = now(); drawn = ui_since - 10000; ui_by_itself = why == OPEN_DARKROOM;
    starting = !not_first && !st.set.no_picture && !ui_by_itself; not_first = 1; behind = 0;
    d_forget(); reached_none();
    ui_only(&home);
    if (st.set.at_work && st.set.cut < 2) darkroom_go(st.set.job_roll, st.set.job_one);         /* it goes on with what was cut off */
    else if (why == OPEN_DARKROOM) darkroom_go(0, 0);
    else if (!roll_get(0, &(roll){ 0 }) && !rolls_that_are(ROLL_WAITING) && !rolls_that_are(ROLL_DONE)) shelf_go(SHELF_LOAD, 0, 0);
}

int ui_step(void)
{
    const ui_page *p;
    if (starting) {                     /* until the first page is complete, or somebody presses something */
        const int ms = (int)(now() - ui_since);
        if (out != in || ms >= START_MS || (looks && !dirty && !wants_open() && news == ui_shown)) {
            starting = 0; dirty = 1;
            if (behind) { show(0, 0, page.w, page.h); screen_shown(); }
        }
        else start_draw(ms);
    }
    if (out != in || lab.on || (cam_lends() == 1 && maker_doing() & DO_DEVELOP)) touched = now();
    if (now() - touched > PATIENCE) closing = 1;
    while (out != in && !closing) {
        event e; const volatile event *q = &queue[out % COUNT(queue)];
        e.k = q->k; e.x = q->x; e.y = q->y; out++;
        wants_again();
        if (e.k >= T_DOWN) finger(&e); else key(e.k);
        dirty = 1;
    }
    if (closing) { leave(); return 0; }
    if (looks && ui_shows(&home)) reached(AT_ALL);
    p = stack[depth - 1];
    if (p->round && p->round()) dirty = 1;
    if (closing) { leave(); return 0; }
    /* pictures come one by one: often enough to see that, but most of the time is for making them */
    if (news != ui_shown && (!wants_open() || now() - drawn >= 60 + 3 * took)) dirty = 1;
    /* before there is memory the page has only the screen itself to draw on */
    if (dirty && !(starting && cam_lends() != 1) && !(!cam_lends() && now() - ui_since < LENDS_MS)) {
        const int is = news; const uint32_t began = now();
        dirty = 0;
        draw_page();
        ui_shown = is; took = now() - began; drawn = now();
        spent(ON_PAGE, took); reached(AT_PAGE);
    }
    return 1;
}
