/*
 * report.c - the log, and the one-file report for finding faults.
 *
 * The log lives in memory. It goes to the card, to LOG1.TXT and LOG2.TXT in turn, only
 * at moments that matter. Each file begins with the number of the save, so that the newer
 * one can be told. What was in it when the camera was switched on, the end of the time
 * before, goes to LOGOLD.TXT before it is written over: if something went wrong, it is in
 * there.
 *
 * The report begins with what is wrong, in plain words. Nothing in it says whose camera
 * it is: no serial number, no name, and photos only by the number of their folder and
 * their own, because the letters in front of it can be somebody's initials.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

#define LOG_SIZE 8192
#define HEAD 16                         /* "save 123" and spaces          */
#define OLD OUR "/LOGOLD.TXT"

static char file[HEAD + LOG_SIZE];
#define text (file + HEAD)
static volatile int used, unsaved;
static int number, times;               /* of the last save; saves since switching on */

/* One line, with the time since switching on in front. */
void note(const char *f, ...)
{
    const uint32_t t = now(); char line[200]; int n; va_list ap; unsigned was;
    n = put(line, 16, "%4d.%02d  ", (int)(t / 1000), (int)(t % 1000 / 10));
    va_start(ap, f);
    n += put_list(line + n, (int)sizeof line - n - 2, f, ap);
    va_end(ap);
    line[n++] = '\r'; line[n++] = '\n';
    was = lock();
    if (used + n > LOG_SIZE) {          /* the older half goes */
        int from = used / 2;
        while (from < used && text[from - 1] != '\n') from++;
        memmove(text, text + from, (size_t)(used - from));
        used -= from;
    }
    memcpy(text + used, line, (size_t)n);
    used += n; unsaved = 1;
    unlock(was);
}

static const char *log_file(int n) { return n & 1 ? OUR "/LOG1.TXT" : OUR "/LOG2.TXT"; }

/* The number that a log on the card begins with. -1: there is none. */
static int log_number(int k)
{
    char b[HEAD]; int i, n = 0;
    if (file_read(log_file(k), b, HEAD) != HEAD || memcmp(b, "save ", 5)) return -1;
    for (i = 5; i < HEAD && b[i] >= '0' && b[i] <= '9'; i++) n = n * 10 + b[i] - '0';
    return n;
}

/* room_mem is free whenever the maker calls this: it does one thing at a time. */
void log_save(void)
{
    int k, n;
    if (!unsaved || stopping || (times == 1 && !room_mem)) return;
    unsaved = 0;
    if (!times) for (k = 1; k <= 2; k++) if ((n = log_number(k)) > number && (n & 1) == (k & 1)) number = n;     /* go on counting where the last time ended */
    if (times == 1 && (n = file_read(log_file(number + 1), room_mem, LOG_SIZE + HEAD)) > 0) file_write(OLD, room_mem, (uint32_t)n);
    number = number < 99999999 ? number + 1 : 1; times++;
    put(file, HEAD, "save %d              ", number);
    file[HEAD - 2] = '\r'; file[HEAD - 1] = '\n';
    if (!file_write(log_file(number), file, (uint32_t)(HEAD + used))) unsaved = 1;
}

/* ----------------------------------------------------------- the times */

static struct { uint32_t n, all, most; } times_[SPENT];
static uint32_t moment[MOMENTS];

void spent(int on, uint32_t ms) { times_[on].n++; times_[on].all += ms; times_[on].most = MAX(times_[on].most, ms); }
void reached(int what) { if (!moment[what]) moment[what] = MAX(now() - ui_since, 1u); }
void reached_none(void) { memset(moment, 0, sizeof moment); }

/* ----------------------------------------------------------- the report */

static char *page_; static int at, room;

void say(const char *f, ...)
{
    va_list ap;
    if (at > room - 220) return;
    va_start(ap, f);
    at += put_list(page_ + at, 200, f, ap);
    va_end(ap);
    page_[at++] = '\r'; page_[at++] = '\n';
}

static void look_here(const char *f, ...) __attribute__((format(printf, 1, 2)));
static int found;
static void look_here(const char *f, ...)
{
    char t[180]; va_list ap;
    va_start(ap, f);
    put_list(t, sizeof t, f, ap);
    va_end(ap);
    say("  LOOK HERE: %s", t);
    found++;
}

static void summary(void)
{
    int i, waiting, frames; roll r; char name[12];
    const int sleeps = cam_sleeps(), memory = cam_memory(), battery = cam_battery(), space = cam_room();
    found = 0;
    if (!films) look_here("no films in FILMBACK/FILMS. Copy the FILMBACK folder to the card again");
    else if (!pack.magic) look_here("FILMBACK/FILMS.PAK is missing or from another version: every film has to be made ready in the camera");
    if (jpeg_only) look_here("the last %d photos have no raw. The camera is set to JPEG", jpeg_only);
    if (memory && memory < 470) look_here("the camera has only %d KB of memory left for itself. A burst that fills its buffer can end in Err 70. Other modules of Magic Lantern take some of it, if there are any", memory);
    if (!battery) look_here("the battery is empty");
    if (space >= 0 && space < 100) look_here("the card has only %d MB left", space);
    if (lab.result > FB_STOPPED) look_here("the last developing ended with: %s", fb_error(lab.result));
    if (st.set.cut) look_here("the camera went off while developing, %d times in a row%s", st.set.cut, sleeps ? ". It is set to switch itself off" : "");
    for (i = 0; i < ROLLS; i++) if (st.r[i].number && st.r[i].failed) look_here("roll %d: %d frames could not be developed", st.r[i].number, st.r[i].failed);
    for (i = 0; i < ROLLS; i++) if (st.r[i].number && st.r[i].is != ROLL_DONE && films && film_find(st.r[i].file) < 0) look_here("roll %d: its film %s is not on the card", st.r[i].number, st.r[i].file);
    if (st.set.fault) { photo_tag(st.set.fault_key, name); say("  the last photo with a fault: %s, %s", name, fb_error(st.set.fault)); }
    if (!found) say("  nothing looks wrong");
    say("  %d raws on the card, %d films, %d of them made ready", photos, films, (int)pack.count);
    if (roll_get(0, &r)) say("  loaded: roll %d, %s, %d of %d frames", r.number, r.file, frames_of(&r), r.length);
    frames = lab_waiting(&waiting);
    say("  waiting: %d frames on %d rolls", frames, waiting);
    say("  a print takes %d.%d s at full size, %d.%d s at half size, %d.%d s for the phone; the longest time in one go: %d min", st.set.ms[0] / 10, st.set.ms[0] % 10, st.set.ms_half / 10, st.set.ms_half % 10, st.set.ms[1] / 10, st.set.ms[1] % 10, st.set.stayed);
    say("  last developing: %d prints, %d not", lab.prints, lab.failed);
}

static void speed(void)
{
    static const char *const on[SPENT] = { "a small raw unpacked, card included", "of that, waiting for the card", "a photo laid on its film", "a film made ready", "a cartridge", "a page drawn" };
    int i;
    say("  this opening, in ms: first page %d, memory %d, kept pictures %d, folders read %d, first page complete %d", (int)moment[AT_PAGE], (int)moment[AT_MEMORY], (int)moment[AT_KEPT], (int)moment[AT_LIST], (int)moment[AT_ALL]);
    for (i = 0; i < SPENT; i++) if (times_[i].n) say("  %s: %d times, %d ms each, %d at most", on[i], (int)times_[i].n, (int)(times_[i].all / times_[i].n), (int)times_[i].most);
}

int report_save(void)
{
    static const char *const is[] = { "", "loaded", "waiting", "developed" };
    const settings *s = &st.set; int i, n; unsigned was;
    while (times < 2 && !stopping) { unsaved = 1; log_save(); }    /* the time before is in LOGOLD.TXT now */
    page_ = (char *)room_mem; at = 0; room = 65536;
    say("Filmback %s for the EOS R", VERSION);
    say("%s", "");
    say("SUMMARY");
    summary();
    say("%s", "");
    say("SPEED");
    speed();
    say("%s", "");
    say("ROLLS");
    for (i = 0; i < ROLLS; i++) {
        const roll r = st.r[i];
        if (r.number) say("  %d %s, %s, length %d, %d frames, %d prints, %d failed, %d s%s", r.number, r.file, is[r.is & 3], r.length, r.frames, r.prints, r.failed, (int)r.seconds, r.again ? ", again" : "");
    }
    say("%s", "");
    say("SETTINGS");
    say("  size %d, wb %d, even %d, effects %d, date %d, beside %d, full %d, no_count %d, no_picture %d, sharp %d, at_work %d, cut %d, detail %d", s->size, s->wb, s->even, s->effects, s->date, s->beside, s->full, s->no_count, s->no_picture, s->sharp, s->at_work, s->cut, s->detail);
    say("%s", "");
    say("CAMERA");
    say("  battery %d, switches off after %d s, %d KB for itself, %d MB free on the card", cam_battery(), cam_sleeps(), cam_memory(), cam_room());
    say("  pages %d x %d, %d KB for pictures, %d KB to develop in", page.w, page.h, (int)(cache_room() >> 10), (int)(work_len >> 10));
    cam_about();
    say("%s", "");
    say("LOG");
    was = lock();
    n = used; memcpy(page_ + at, text, (size_t)n);
    unlock(was);
    at += n;
    say("%s", "");
    say("THE TIME BEFORE");
    n = file_read(OLD, page_ + at, LOG_SIZE + HEAD);
    if (n > 0) at += n; else say("  nothing");
    unsaved = 1; log_save();
    return file_write(OUR "/REPORT.TXT", page_, (uint32_t)at);
}
