/*
 * help.c - the keys, a report for finding faults, and two switches for trying things out.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

enum { REPORT = 1, DETAIL, SHARP };
static int asked;                       /* a report has been asked for since the page opened */

static void enter(void) { asked = 0; if (!ui_at) ui_at = REPORT; }

static void draw(void)
{
    static const char *const keys[][2] = {
        { "Trash", "opens and closes Filmback, everywhere" }, { "SET", "does what the filled button says" }, { "Dial, arrows", "choose" },
        { "INFO", "shows more" }, { "PLAY", "shows the photo" }, { "MENU", "goes back" }, { "Shutter", "takes a photo, always" } };
    char t[64]; roll r; int i;
    d_clear();
    ui_color = roll_get(0, &r) ? roll_color(&r) : 0xFABA1A;
    head_line("Help", "Filmback " VERSION);
    for (i = 0; i < COUNT(keys); i++) { d_text(97, 142 + i * 48, 40, WHITE, keys[i][0]); d_text(330, 142 + i * 48, 40, QUIET, keys[i][1]); }
    /* a line about the button that is chosen */
    if (ui_at == DETAIL) copy(t, "For a report that has to say more.", sizeof t);
    else if (ui_at == SHARP) copy(t, "Never tried on a camera. It counts from the next opening.", sizeof t);
    else if (!asked) copy(t, "A report holds no names and no serial number.", sizeof t);
    else if (maker_doing() & DO_REPORT) copy(t, "Writing ...", sizeof t);
    else copy(t, maker_result == FB_OK ? "It is FILMBACK/REPORT.TXT on the card." : "The card didn" APOSTROPHE "t take it.", sizeof t);
    d_text(97, 512, 32, WHITE, t);
    button(REPORT, 34, 548, 306, 100, "Write a report");
    button(DETAIL, 359, 548, 306, 100, st.set.detail ? "Detailed log: on" : "Detailed log: off");
    button(SHARP, 684, 548, 306, 100, st.set.sharp ? "Sharp pages: on" : "Sharp pages: off");
}

static void act(int id)
{
    if (id == REPORT) { asked = 1; maker_do(DO_REPORT); }
    if (id == DETAIL) { st.set.detail = !st.set.detail; changed(); }
    if (id == SHARP) { st.set.sharp = !st.set.sharp; changed(); }
}

const ui_page help = { enter, draw, act, NULL, NULL, NULL };
