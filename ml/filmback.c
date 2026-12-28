/*
 * filmback.c - the module: opening, closing, buttons, touch, the two tasks.
 *
 * Closed, Filmback is a note taken in Canon's button task and a look once a second, no more:
 * no task, no memory. Trash opens it. Then there are two tasks. fb_ui opens the page, watches
 * over it and closes it. fb_make borrows the memory that Canon keeps for photos, for as long
 * as nobody takes one, and does all the work there: it draws the page, makes its pictures and
 * develops.
 *
 * On a real EOS R the camera's own tasks take two thirds of the processor from a task as
 * urgent as Magic Lantern's (M-Film's author measured that). So fb_make is as urgent as the
 * task that M-Film develops in, 0x14, and like that one it rests for 2 ms every 40 ms. The
 * page is drawn by it as well, between two pieces of work. Only before there is memory, and
 * if there never is any, fb_ui does that itself.
 *
 * The shutter always wins. Canon gets every press of it at once, whatever Filmback does. Then
 * fb_make gives the memory back, and fb_ui the picture and the buttons, and neither waits for
 * the other. If one of them should ever hang, the button task notices, and gives picture and
 * buttons back without it.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "ml.h"

volatile int stage = CLOSED, touched_ms, given_back;
static struct semaphore *page_is;       /* whoever has it draws the page  */
/* One task waits for another. However often a bell is rung before somebody listens, that counts once. */
typedef struct { struct semaphore *is; volatile int rung; } bell;
static bell ui_wakes, maker_wakes, maker_gone, is_shown;

static volatile int want_close, by_shutter, grace_from, opened_ms;
static volatile int beat, ui_beat, made_ms;     /* somebody has looked at the page last; fb_ui is alive; the maker is */
static volatile int trash_ms, played;   /* Trash was pressed while Canon shows the last photo; PLAY has been pressed since that */
static volatile int held, held_ms;      /* an arrow is held down          */
static volatile int touch_is_ours, menu_after, to_show;        /* to_show: the maker has drawn a page */
static struct { int times, by_shutter_, last, most, no_dialog, dark, canon, hung; } closing;    /* for the report */

static void wake(bell *b) { if (b->is && !b->rung) { b->rung = 1; give_semaphore(b->is); } }
static int  hears(bell *b, int ms) { const int in_time = take_semaphore(b->is, ms) == 0; b->rung = 0; return in_time; }
static void deaf(bell *b) { while (hears(b, 1)) { } }          /* what was rung before doesn't count */
void ring(void) { const unsigned was = lock(); sei(was); if (was) owed = 1; else wake(&maker_wakes); }
static void leave(int shutter) { if (shutter) by_shutter = 1; want_close = stopping = d_enough = 1; wake(&maker_wakes); wake(&ui_wakes); }

/* ------------------------------------------------------------- the page */

/* An arrow that is held down goes on by itself. */
static void repeat(int t)
{
    static int last;
    const int k = held;
    if (!k || t - held_ms < 400 || t - held_ms > 8000 || t - last < 120) return;
    last = t;
    ui_event(k, 0, 0);
}

void ask_push(void)
{
    deaf(&is_shown);                    /* one that came late */
    to_show = 1;
    wake(&ui_wakes);
    if (!want_close) hears(&is_shown, 100);
}

/* A page takes the maker a tenth of a second. That is long for the buttons, which are less urgent, and
 * Canon's own work comes before them: so it looks for a finger on the shutter by itself. */
static void breathe(void)
{
    static int last; const int t = (int)now();
    if (t - last < 20 || (stage != OPEN && stage != OPENING)) return;
    if (get_halfshutter_pressed()) { leave(1); return; }
    msleep(2);
    last = made_ms = (int)now();
}

/* One look at it: has somebody pressed something, is there something new to show? Whoever
 * does this has page_is. 0: it closes. */
static int look(void)
{
    const int t = (int)now();
    beat = t;
    if (want_close) return 0;
    if (get_halfshutter_pressed()) { leave(1); return 0; }
    if (!display_is_on() || stage == CLOSED) return 1;
    repeat(t);
    if (!ui_step()) { leave(0); return 0; }
    screen_round();
    return 1;
}

/* --------------------------------------------------- the maker, and Canon's memory
 *
 * 16 MB in one piece: riz's tests took just as much, several times over, on a real EOS R. It
 * is asked for by this task only, and only when every photo is on the card. If Canon refuses,
 * it is asked once more, two seconds later. Giving back can take as long as it likes: that is
 * why nobody waits for it for long, and why nothing is asked for again if it never ends. */

#define LEND (16 * 1024 * 1024)
enum { MAKE = 1, ERRAND };
static volatile int running, lent, asks, asked_ms, late;
static volatile int look_at_newest;     /* is the last photo a raw?       */
static int errand_ms = -100000;

void rest(int ms)
{
    static int long_;
    if (running != MAKE) { msleep(ms); return; }
    if ((int)now() - long_ > 300) { long_ = (int)now(); ms = MAX(ms, 10); }     /* M-Film's stops for a moment every 300 ms, too */
    for (; ms > 0 && !stopping; ms -= 30) { made_ms = (int)now(); if (lent && !look()) return; msleep(MIN(ms, 30)); }
}

static void make(void)
{
    struct memSuite *s; struct memChunk *c; uint8_t *m; uint32_t size;
    if (stopping || get_halfshutter_pressed()) { asks--; return; }
    if (!(s = shoot_malloc_suite_contig(LEND + 8192))) { note("Canon has no memory to lend"); return; }
    c = GetFirstChunkFromSuite(s);
    m = CACHED(GetMemoryAddressOfMemoryChunk(c)); size = (uint32_t)GetSizeOfMemoryChunk(c);
    if (size < LEND + 4096) { note("Canon lends only %d KB", (int)(size >> 10)); shoot_free_suite(s); return; }
    if (take_semaphore(page_is, 1000)) { note("the page hangs"); shoot_free_suite(s); return; }     /* it is being drawn: to its end */
    m = (uint8_t *)(((uint32_t)m + 4095) & ~4095u);
    lent_at = (uint32_t)m; lent_to = lent_at + LEND; made_ms = (int)now();
    size = (screen_needs() + 4095) & ~4095u;
    maker_begin(m + size, LEND - size);
    screen_canvas((uint32_t *)(void *)m);
    ui_all();
    lent = 1; d_rest = breathe;
    while (!stopping) {
        made_ms = (int)now();
        if (!look()) break;
        if (!maker_step()) hears(&maker_wakes, 30);
    }
    stopping = 1; d_rest = NULL;
    maker_end(by_shutter || ml_shutdown_requested);
    screen_canvas(NULL);
    lent = 0; lent_at = lent_to = 0;
    clean(m, LEND);                     /* or what is still in the cache would land on Canon's next photo */
    shoot_free_suite(s);
    give_semaphore(page_is);
}

/* Short, and only while Filmback is closed and the camera has nothing to do. */
static void errand(void)
{
    if (look_at_newest) { look_at_newest = 0; newest_look(); }
    if (maker_left() && written(3000)) maker_save();
    if (st.set.detail && written(3000)) log_save();
}

static void maker_task(void *what)
{
    if ((int)what == ERRAND) errand();
    else {
        make();
        wake(&maker_gone);
        files_end();
        if ((!by_shutter || ml_shutdown_requested) && !get_halfshutter_pressed()) { stopping = 0; maker_save(); }
    }
    running = 0;
}

static int run(int what)
{
    if (running) return 0;
    stopping = 0; running = what;
    if (what == MAKE ? task_create("fb_make", 0x14, 0x4000, maker_task, (void *)what) : task_create("fb_save", 0x1c, 0x4000, maker_task, (void *)what)) return 1;
    running = 0;
    return 0;
}

static void maker_start(void)
{
    if (running || asks >= 2 || (asks && (int)now() - asked_ms < 2000) || !written(3000)) return;
    deaf(&maker_wakes); deaf(&maker_gone);
    asks++; asked_ms = (int)now();
    run(MAKE);
}

int cam_lends(void)
{
    if (lent) return 1;
    if (running) return (int)now() - opened_ms > 3000 && !asks ? -1 : 0;      /* still the one from before: it hangs */
    return asks >= 2 ? -1 : 0;
}

/* ------------------------------------------------------ opening and closing */

static void dialog_off(void)
{
    const int t = (int)now();
    SetGUIRequestMode(0);
    while (CANON_SHOWS == ML_DIALOG && (int)now() - t < 300) msleep(10);
}

static void ui_task(void *why)
{
    const int began = (int)now(); int asked, other = 0, dark = 0, looked = began, t;
    notice_off();                       /* or it would come back when we close */
    camera_look();
    menu_redraw_blocked = 1;
    r_menu_draw_begin();
    r_refresh_hold = 1;
    screen_begin();
    ui_open((int)why);
    look();
    SetGUIRequestMode(ML_DIALOG);       /* the buttons have to go somewhere: Canon has a dialog open under our page */
    asked = (int)now();
    while (!want_close && !ml_shutdown_requested && !given_back) {
        ui_beat = t = (int)now();
        if (to_show) { to_show = 0; screen_push(); wake(&is_shown); }
        if (stage == OPENING) {
            if (CANON_SHOWS == ML_DIALOG) { CancelDateTimer(); stage = OPEN; asked = t; }
            else if (t - asked >= 500) { closing.no_dialog++; break; }
        } else {
            if (t - asked > 2000) { SetGUIRequestMode(ML_DIALOG); asked = t; }
            if (CANON_SHOWS == ML_DIALOG) other = 0;
            else { if (!other) other = t; if (t - other > 1500) { closing.canon++; break; } }       /* an empty battery, the card's door ... */
        }
        if (!display_is_on()) { if (!dark) dark = t; if (t - dark > 5000) { closing.dark++; break; } }
        else if (dark) { dark = 0; screen_again(); }       /* the picture was in the finder */
        if (t - looked > 60000) { looked = t; camera_look(); }
        maker_start();
        if (lent) { if (t - made_ms > 10000) { closing.hung++; break; } beat = t; hears(&ui_wakes, 30); }
        else if (take_semaphore(page_is, 30) == 0) { look(); give_semaphore(page_is); hears(&ui_wakes, 30); }
    }
    t = (int)now();
    stage = LEAVING; want_close = stopping = d_enough = 1; to_show = 0;
    wake(&is_shown); wake(&maker_wakes);      /* the maker is more urgent: whenever it can go on, the memory goes back first */
    if (given_back) { rgba_buffer_clear(); ml_refresh_display_needed = 1; dialog_off(); }   /* we hung, and the button task has done it */
    else if (by_shutter) { screen_end(); dialog_off(); }
    else { dialog_off(); screen_end(); }    /* or Canon's dialog would be seen for a moment */
    if (running == MAKE && !hears(&maker_gone, by_shutter ? 60 : 200)) late++;
    grace_from = (int)now();
    closing.times++; closing.by_shutter_ += by_shutter; closing.last = grace_from - t; closing.most = MAX(closing.most, closing.last);
    held = d_enough = 0; stage = GRACE;
    if (menu_after) { menu_after = 0; gui_open_menu(); }
}

void cam_menu(void) { menu_after = 1; }

int open_up(int why)
{
    if (stage != CLOSED) return 0;
    want_close = by_shutter = given_back = menu_after = held = trash_ms = asks = d_enough = 0;
    beat = ui_beat = opened_ms = made_ms = (int)now();
    stage = OPENING;
    if (task_create("fb_ui", 0x1a, 0x4000, ui_task, (void *)why)) return 1;
    stage = CLOSED;
    return 0;
}

/* ---------------------------------------------------------- buttons and touch
 *
 * This runs in Canon's own button task: take a note, and leave. 1: Canon gets it, too. */

static const struct { uint8_t code, is, again; } keys[] = {
    { 0x02, K_PREV, 0 }, { 0x03, K_NEXT, 0 }, { 0x04, K_SET, 0 }, { 0x06, K_BACK, 0 }, { 0x08, K_INFO, 0 }, { 0x0C, K_PLAY, 0 }, { 0x15, K_CLOSE_UP, 0 },
    { 0x2D, K_RIGHT, 1 }, { 0x2F, K_LEFT, 1 }, { 0x31, K_UP, 1 }, { 0x33, K_DOWN, 1 },
    { 0x4F, K_NEXT, 0 }, { 0x51, K_PREV, 0 }, { 0x55, K_NEXT, 0 }, { 0x56, K_PREV, 0 },         /* the touch bar */
};
enum { MENU = 0x06, TRASH = 0x0E, PLAY = 0x0C, LIGHT = 0x3D, BEFORE_ANY = 0x85, FINGER_DOWN = 0xA4, FINGER_UP = 0xA5, FINGER_MOVES = 0xA6 };

/* Photos, movies, AF, the power switch, the card's door: these close Filmback, and Canon always gets them. */
static int comes_first(int k) { return (k >= 0x20 && k <= 0x22) || k == 0x7D || k == 0x7E || k == 0x81 || k == 0x82 || k == 0x8E || k == 0x90 || k == 0x92 || k == 0x93 || k == 0x95; }

/* What Filmback keeps for itself while it is open. Any other code is Canon's: it knows what that is, and we don't. */
static int ours(int k) { return (k >= 0x02 && k <= 0x08) || k == PLAY || k == TRASH || k == 0x15 || k == 0x16 || k == 0x1A || k == 0x1B || (k >= 0x2D && k <= 0x36) || (k >= 0x4F && k <= 0x56); }

/* One of our tasks hangs, and the picture is Canon's again. Its dialog may still be open, and a dial would change what
 * that is about: until MENU or the shutter has closed it, the rest stays here. */
static int hung(void) { return given_back && CANON_SHOWS == ML_DIALOG; }

static void somebody(void) { wake(lent ? &maker_wakes : &ui_wakes); }     /* has pressed something */

static int points_to_memory(uint32_t p) { return !(p & 3) && ((p >= 0x1000 && p < 0x40000000) || (p >= 0x40001000 && p < 0x7F000000)); }

static int touch(const struct event *e, int k)
{
    const uint32_t *o = (const uint32_t *)e->obj; int x, y;
    if (k == FINGER_DOWN) touch_is_ours = stage != CLOSED && (!given_back || hung());      /* it belongs to whoever had it when the finger came down */
    if (!touch_is_ours) return 1;
    if (stage == OPEN && points_to_memory((uint32_t)o) && points_to_memory(o[1])) {
        const int16_t *at = (const int16_t *)(o[1] + 0x10);     /* in 720 x 480 */
        x = at[0] * 64 / 45; y = at[1] * 341 / 240;
        if (k != FINGER_MOVES) { ui_event(k == FINGER_DOWN ? T_DOWN : T_UP, x, y); somebody(); }
    }
    if (k == FINGER_UP) touch_is_ours = 0;
    return 0;
}

static unsigned int key_hook(unsigned int ctx)
{
    const struct event *e = (const struct event *)ctx; const int t = (int)now(); int k, i;
    if (!e) return 1;
    k = e->param;
    if (stage == GRACE && t - grace_from >= 1000) stage = CLOSED;
    if (k >= FINGER_DOWN && k <= FINGER_MOVES) { touched_ms = t; notice_key(k); return (unsigned)touch(e, k); }
    if (comes_first(k)) {
        touched_ms = shutter_ms = t; played = trash_ms = 0;
        notice_key(k);
        if (stage == OPEN || stage == OPENING) leave(1);
        return 1;
    }
    if (k == BEFORE_ANY) { if (get_halfshutter_pressed()) touched_ms = t; return 1; }      /* it comes with every button, and all the time while the shutter is down */
    if (!ours(k) && k != LIGHT) return 1;
    touched_ms = t;
    notice_key(k);
    if (k == LIGHT) return 1;           /* the lamp of the little display on top */
    if (stage == CLOSED) {
        if (k == PLAY) played = 1;
        if (k != TRASH) return 1;
        if (photo_view()) return !open_up(OPEN_HOME);
        /* Canon shows the photo that was just taken, for some seconds. Trash is for Filmback even then: it opens
         * as soon as that is over. Whoever wants to erase the photo presses PLAY first. */
        if (t - shutter_ms < 10000 && !played && image_review_time && image_review_time <= 8 && lv_movie_select != 2 && !gui_menu_shown()) { trash_ms = t; return 0; }
        return 1;
    }
    if (stage == GRACE) return 1;
    if (!given_back && (t - beat > 6000 || t - ui_beat > 6000)) {       /* Canon gets its picture and its buttons back */
        given_back = 1; leave(0); closing.hung++;
        r_refresh_hold = 0; menu_redraw_blocked = 0; rgba_buffer_clear(); r_menu_draw_end();
    }
    if (given_back) return !hung() || k == MENU;
    if (k == TRASH) { leave(0); return 0; }
    held = 0;
    for (i = 0; i < COUNT(keys); i++) if (keys[i].code == k) {
        if (keys[i].again) { held = keys[i].is; held_ms = t; }
        ui_event(keys[i].is, 0, 0);
        somebody();
    }
    return 0;
}

/* ------------------------------------------------------------- once a second
 *
 * In Magic Lantern's clock task. It never waits, and never goes to the card. */

static unsigned int second_hook(unsigned int ctx)
{
    static int first = 1; const int t = (int)now(); int photos_;
    (void)ctx;
    if (stage == GRACE && t - grace_from >= 1000) stage = CLOSED;
    photos_ = camera_second();
    if (first) { first = 0; rolls_start(); }
    if (photos_) {
        int of;
        static int checked;
        taken += photos_;
        if (!checked || jpeg_only || frame_now(&of) == 1) look_at_newest = checked = 1;
    }
    notice_second(photos_);
    if (stage != CLOSED) return 0;
    if (!running) camera_heap();
    if (trash_ms && photo_view()) { open_up(OPEN_HOME); return 0; }
    if (trash_ms && t - trash_ms > 5000) trash_ms = 0;
    if (!running && (look_at_newest || maker_left()) && t - errand_ms > (look_at_newest ? 1000 : 20000) && written(3000)) { errand_ms = t; run(ERRAND); }
    return 0;
}

/* ------------------------------------------------------------- the module */

void module_about(void)
{
    say("  closed %d times, %d of them by the shutter; it took %d ms, %d at most", closing.times, closing.by_shutter_, closing.last, closing.most);
    say("  left by itself: %d without Canon's dialog, %d with another of Canon's, %d dark, %d hung; the maker was late %d times", closing.no_dialog, closing.canon, closing.dark, closing.hung, late);
    say("  Canon's memory: at %x, asked for %d times since the page opened", (unsigned)lent_at, asks);
}

static unsigned int start(void)
{
    if (!camera_known()) return 1;
    files_begin();
    app_start();
    ui_wakes.is = create_named_semaphore("fb_ui", 0);
    maker_wakes.is = create_named_semaphore("fb_make", 0);
    maker_gone.is = create_named_semaphore("fb_gone", 0);
    is_shown.is = create_named_semaphore("fb_shown", 0);
    page_is = create_named_semaphore("fb_page", 1);
    return !ui_wakes.is || !maker_wakes.is || !maker_gone.is || !is_shown.is || !page_is;
}

/* When the camera is switched off, in Canon's own task: so this has an end. */
static unsigned int end(void)
{
    int i;
    leave(0);
    for (i = 0; i < 50 && (running || stage == OPENING || stage == OPEN || stage == LEAVING); i++) msleep(10);
    return 0;
}

MODULE_INFO_START()
    MODULE_INIT(start)
    MODULE_DEINIT(end)
MODULE_INFO_END()

MODULE_CBRS_START()
    MODULE_CBR(CBR_KEYPRESS_RAW, key_hook, 0)
    MODULE_CBR(CBR_SECONDS_CLOCK, second_hook, 0)
MODULE_CBRS_END()
