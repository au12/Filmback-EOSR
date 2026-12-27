/*
 * setup.c - the settings, all at once. SET goes to the next value, and it counts at once.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

typedef struct { const char *name, *help, *value[4]; uint8_t at; } setting;
#define AT(what) (uint8_t)offsetof(settings, what)
enum { SIZE = 1, WB, EVEN, EFFECTS, DATE, BESIDE, FULL, COUNTER, PICTURE, ML_MENU, HELP_ };
static const setting is[] = {
    { "Print size", "The smaller, the quicker.", { "Full 6720x4480", "Phone 1620x1080", "Half 3360x2240", "Third 2240x1493" }, AT(size) },
    { "White balance", "The film" APOSTROPHE "s: lamps turn orange.", { "The camera" APOSTROPHE "s", "The film" APOSTROPHE "s" }, AT(wb) },
    { "Even out brightness", "Lifts dark photos, calms bright ones.", { "Off", "On" }, AT(even) },
    { "Grain and glow", "Only some films glow.", { "Both", "Grain", "Glow", "None" }, AT(effects) },
    { "Date on the print", "Burned into the corner.", { "Off", "Orange " APOSTROPHE "26 12 24", "Amber 12 24 " APOSTROPHE "26", "Red dots 26.12.24" }, AT(date) },
    { "Prints go", "Beside the raws, Canon can send them to a phone.", { "In a folder for each roll", "Beside the raws" }, AT(beside) },
    { "When a roll is full", "Once you put the camera down. Any button stops it.", { "Develop it", "Say so", "Nothing" }, AT(full) },
    { "Frame counter", "For two seconds after a photo.", { "On", "Off" }, AT(no_count) },
    { "Start picture", "At the first opening after switching on.", { "On", "Off" }, AT(no_picture) },
    { "Magic Lantern" APOSTROPHE "s menu", "Filmback runs on it. Rarely needed.", { "Open" }, 0 },
    { "Help and report", "How it works, and fault reports.", { "Open" }, 0 },
};
#define N COUNT(is)

static uint8_t *value(int i) { return (uint8_t *)&st.set + is[i].at; }
static int values(int i) { int n = 0; while (n < 4 && is[i].value[n]) n++; return n; }

static void enter(void) { if (!ui_at) ui_at = 1; }

static void draw(void)
{
    roll r; int i, k;
    d_clear();
    ui_color = roll_get(0, &r) ? roll_color(&r) : 0xFABA1A;
    head_line("Settings", "Saved as you change them");
    for (i = 0; i < N; i++) {
        const int x = i < 6 ? 34 : 516, y = 92 + i % 6 * 98, on = ui_at == i + 1, v = values(i) > 1 ? *value(i) : 0; const uint32_t ink = (uint32_t)d_ink(ui_color);
        spot(i + 1, x, y, 474, 90);
        if (on) d_box(x, y, 474, 90, 14, ui_color);
        d_text(x + 18, y + 35, 32, on ? ink : QUIET, is[i].name);
        d_text(x + 18, y + 76, 40, on ? ink : WHITE, is[i].value[v]);
        if (on && values(i) > 1) for (k = 0; k < values(i); k++) {      /* so many there are, and this is the one */
            const int at = x + 454 - 14 - (values(i) - 1 - k) * 24;
            if (k == v) d_box(at, y + 56, 14, 14, 7, ink); else d_outline(at, y + 56, 14, 14, 7, 2, ink);
        } else if (on) {                                                /* another page */
            const int a = d_dots(x + 436) * 16, b = d_dots(x + 450) * 16, c = d_dots(y + 45) * 16, h = d_dots(16) * 16;
            path_new(); path_stroke(a, c - h, b, c, d_dots(5) * 16); path_stroke(b, c, a, c + h, d_dots(5) * 16); path_fill(ink);
        }
    }
    /* the twelfth place says what the chosen one does */
    text_wrap(534, 92 + 5 * 98 + 35, 440, 32, 38, WHITE, is[ui_at - 1].help);
}

static void act(int id)
{
    const int i = id - 1;
    if (i < 0 || i >= N) return;
    if (id == ML_MENU) { cam_menu(); ui_leave(); return; }
    if (id == HELP_) { ui_go(&help); return; }
    *value(i) = (uint8_t)((*value(i) + 1) % values(i));
    changed();
    if (id == WB || id == EVEN || id == EFFECTS) looks_change();
}

const ui_page setup = { enter, draw, act, NULL, NULL, NULL };
