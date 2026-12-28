/*
 * camera.c - time, what the camera is doing, and whether it has written every photo.
 *
 * The last one matters most. Nothing here goes to the card, and nothing asks for memory,
 * before Canon has written every photo and has had a while of peace. On a real EOS R a log
 * that was written two seconds after a burst made the camera hang.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "ml.h"

volatile int shutter_ms;
static int file_is = -1, file_ms;       /* the last photo's number, and since when */
static int free_is, free_ms;            /* photos that fit into Canon's memory, and since when */
static int free_most;                   /* the same while there is nothing in it. 0: not known yet */
static int exposing;                    /* there was less room right after somebody had touched the shutter: a long exposure? */
static int busy;                        /* photos have been taken that may not be on the card yet */
static int day, heap, heap_least, heap_open;           /* KB that Canon has left for itself: while Filmback is closed, the least of that, and with the page open */

uint32_t now(void) { return (uint32_t)get_ms_clock(); }
/* No semaphore is given while the interrupts are off: nobody knows whether Canon's system likes that. */
volatile int owed;
unsigned lock(void) { return cli(); }
void unlock(unsigned was) { sei(was); if (owed && !was) { owed = 0; ring(); } }

/* Magic Lantern knows where Canon's functions are, and that is different in every camera and
 * every firmware: one address is as good as a name. This is the EOS R with firmware 1.8.0. */
int camera_known(void) { return (uint32_t)XimrExe == 0xE00DA8C1u; }

void camera_look(void)
{
    struct tm t;
    LoadCalendarFromRTC(&t);
    day = MAX(t.tm_year - 100, 0) << 9 | (t.tm_mon + 1) << 5 | t.tm_mday;
    heap_open = GetFreeMemForMalloc() / 1024;
}

/* Once a second while Filmback is closed. That is how it is when photos are taken: an open page has memory of its own. */
void camera_heap(void)
{
    heap = GetFreeMemForMalloc() / 1024;
    if (!heap_least || heap < heap_least) heap_least = heap;
}

static int peace(void) { return exposing ? 35000 : 10000; }

int camera_second(void)
{
    const int n = get_shooting_card()->file_number, t = (int)now(); int more = 0;
    if (burst_count != free_is) {
        if (burst_count < free_is && (t - shutter_ms < 3000 || get_halfshutter_pressed())) exposing = 1;
        if (burst_count >= free_most) exposing = 0;
        free_is = burst_count; free_ms = t;
    }
    if (n != file_is) {
        /* another card has its own numbers: that is no burst. 9999 is followed by 1 */
        if (file_is >= 0) { more = (n - file_is + 9999) % 9999; if (more >= 50) more = 0; file_ms = t; busy = 1; exposing = 0; }
        else file_ms = t - 60000;
        file_is = n;
    } else if (busy) busy = !written(2000);
    /* A photo takes its room before it has its number. So less room than before counts as nothing new
     * only once nobody has touched the shutter for a while, or it would soon seem to be written. */
    if (!busy && (burst_count > free_most || (t - shutter_ms >= peace() && t - file_ms >= peace() && !get_halfshutter_pressed()))) free_most = burst_count;
    return more;
}

/* No new number for that long, no finger on the shutter for that long, and as much of Canon's
 * memory free as before the first photo. Another image quality changes how much that is: then
 * it is enough that nothing has moved for ten seconds, or for longer than the longest exposure
 * if one may have begun. And should that number never come to rest: no card takes five minutes for
 * what fits into the memory. */
int written(int ms)
{
    const int t = (int)now();
    if (file_is < 0 || get_shooting_card()->file_number != file_is || burst_count != free_is) return 0;     /* newer than the last look */
    if (t - file_ms < ms || t - shutter_ms < ms || get_halfshutter_pressed()) return 0;
    return (free_most && burst_count >= free_most) || (t - file_ms >= peace() && t - free_ms >= peace()) || (t - file_ms >= 300000 && t - shutter_ms >= 300000);
}

int since_photo(void) { return (int)now() - file_ms; }

/* The word at 0x9ED0 leads to what Canon knows of its displays; the bit says that the finder has the picture. */
int in_finder(void) { const uint32_t d = MEMORY(0x9ED0); return d && MEMORY(d + 0xC) & 0x10; }
int photo_view(void) { return lv && lv_movie_select != 2 && !gui_menu_shown() && display_idle() && !get_halfshutter_pressed(); }

int cam_folder(void)  { return get_shooting_card()->folder_number; }
int cam_number(void)  { return get_shooting_card()->file_number; }
int cam_room(void)    { return get_free_space_32k(get_shooting_card()) / 32; }
int cam_battery(void) { return battery_level_bars; }
int cam_sleeps(void)  { return auto_power_off_time; }
int cam_memory(void)  { return heap ? heap : heap_open; }
int cam_today(void)   { return day; }

void cam_names(char *folder, char *letters)
{
    const char *is = get_dcim_dir(); const int n = len(is);     /* B:/DCIM/100EOS_R */
    copy(folder, n > 8 ? is + n - 8 : "", 9);
    copy(letters, get_file_prefix(), 5);
}

void cam_about(void)
{
    say("  %s, firmware %s, Magic Lantern %s", camera_model, firmware_version, build_version);
    say("  Canon has %d KB free for itself, %d at least so far, %d when the page opened; in its other memory %d KB", heap, heap_least, heap_open, GetFreeMemForAllocateMemory() / 1024);
    say("  last number %d, %d photos fit into Canon's memory, %d when it is empty; image review %d s", file_is, burst_count, free_most, image_review_time);
    module_about();
    screen_about();
}
