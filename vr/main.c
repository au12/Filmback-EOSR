/*
 * main.c - the virtual EOS R's command line.
 *
 *     vr build/vr/filmback [R_180.sym] < what-to-do
 *
 * One command a line. Each is answered with its lines, and then with one that is "." alone.
 *
 *     card FOLDER             what is on the card: a copy of that
 *     save FOLDER             what is on it now
 *     put PATH FILE           one more file on it; rm PATH; ls PATH; size PATH; sum PATH
 *     boot                    it is switched on
 *     run MS
 *     press NAME [TIMES]      trash set menu play info up down left right prev next bar-left bar-right loupe rec light
 *     hold NAME MS            an arrow, for so long
 *     key CODE                any code, in hex
 *     tap X Y, slide X Y X Y  a finger, in 1024 x 682
 *     half 1 | half 0         the shutter button half down
 *     shoot RAW|- [JPG]       a photo; the finger comes and goes by itself, unless it is there
 *     burst N MS RAW          so many, one every MS
 *     off | battery           switched off | taken out
 *     cut N HOW               the battery goes at the Nth use of the card from now. Open files: 0 empty, 1 what was written, 2 whole
 *     fail WHAT N [TIMES]     the Nth from now goes wrong, and so many in a row: task sem open create read write seek remove list mkdir size
 *     knob NAME VALUE         see knobs[]
 *     state                   one line with what a test wants to know
 *     var NAME [WORDS]        a variable of the program's; words NAME: as text
 *     until WHAT ... MS       page NAME | canons | lent | quiet | var NAME VALUE | file PATH | task NAME | no-task NAME
 *     show FILE.ppm           what the display shows; layer FILE.ppm: only what Filmback puts there; sharp FILE.ppm
 *     scene FILE.ppm          what is in front of the camera
 *     moments FROM TO STEP | command ; command ...     from now on, at each of these moments a copy of the camera does that
 *     copies FROM TO STEP | command ; command ...      the same for copies of it as it is now. @ in a command is the moment, or the number
 *     where                   what each of Filmback's tasks is doing
 *     note WORDS              into the log
 *     prof                    where the time has gone
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "vr.h"

#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static vr V;
static const char *page_now(vr *v)
{
    const uint32_t at = vr_own("stack"), depth = cpu_get(&v->c, vr_own("depth"));
    if (cpu_get(&v->c, vr_own("stage")) == 0 || cpu_get(&v->c, vr_own("stage")) == 4) return "none";
    return depth && depth < 9 ? vr_own_name(cpu_get(&v->c, at + 4 * (depth - 1)), 'd') : "none";
}

/* Canon has its picture, its buttons and its memory */
static int canons(vr *v) { return !v->lent && !v->holds && !vr_get(v, "r_refresh_hold") && !vr_get(v, "menu_redraw_blocked") && !v->mode && !v->mode_wants && !canon_covered(v); }

static void state(vr *v)
{
    static const char *const ours[3] = { "fb_ui", "fb_make", "fb_save" }; int i, first = 1;
    for (i = 0; i < 3; i++) { const int t = vr_find(v, ours[i]), left = t < 0 ? 1 << 20 : vr_stack_left(v, t); if (left < v->least_stack[i]) v->least_stack[i] = left; }
    printf("t=%d ready=%d stopped=%d dead=%d page=%s stage=%u canons=%d mode=%x covered=%d lent=%d asks=%d sees=%d menu=%d half=%d holds=%d hold=%u blocked=%u ", vr_ms(v), v->ready, v->stopped, v->dead, v->dead || v->stopped ? "none" : page_now(v),
           cpu_get(&v->c, vr_own("stage")), canons(v), v->mode, canon_covered(v), v->lent, v->asks, v->sees, v->menu, v->half, v->holds, vr_get(v, "r_refresh_hold"), vr_get(v, "menu_redraw_blocked"));
    printf("pushes=%d redraws=%d flashes=%d flash_ms=%d reached=%d writing=%d photos=%d number=%d folder=%d ops=%d reads=%d writes=%d open=%d back=%d back_most=%d shot_lent=%d ", v->pushes, v->redraws, v->flashes, v->dark_most, v->reached, v->writing, v->photos, v->number, v->folder,
           v->ops, v->reads, v->writes, card_open(v), v->back_ms, v->back_most, v->shot_lent);
    printf("stack_ui=%d stack_make=%d stack_save=%d stack_theirs=%d stretch=%d hook_us=%d second_us=%d alone_us=%d alone_at=%s insns=%llu misses=%llu tasks=", v->least_stack[0], v->least_stack[1], v->least_stack[2], v->least_stack[3], v->stretch_most, v->hook_most, v->second_most, (int)(v->c.off_most * 1000 / CPU_MS), vr_own_name(v->c.off_who, 't'), (unsigned long long)v->c.insns, (unsigned long long)v->c.misses);
    for (i = 0; i < TASKS; i++) if (v->t[i].state != NONE && v->t[i].ours) { printf("%s%s", first ? "" : ",", v->t[i].name); first = 0; }
    printf(first ? "none" : ""); printf("\n");
}

static void run_ms(vr *v, double ms) { vr_run(v, v->c.t + (uint64_t)(ms * (double)CPU_MS)); }

static const struct { const char *n; int code, up; } buttons[] = {
    { "trash", 0x0E, 0 }, { "set", 0x04, 0x05 }, { "menu", 0x06, 0 }, { "play", 0x0C, 0 }, { "info", 0x08, 0 }, { "up", 0x31, 0x32 }, { "down", 0x33, 0x34 }, { "left", 0x2F, 0x30 }, { "right", 0x2D, 0x2E },
    { "prev", 0x02, 0 }, { "next", 0x03, 0 }, { "bar-left", 0x51, 0 }, { "bar-right", 0x4F, 0 }, { "loupe", 0x15, 0x16 }, { "rec", 0x20, 0 }, { "light", 0x3D, 0x3E }, { NULL, 0, 0 } };
static int button(const char *n) { int i; for (i = 0; buttons[i].n; i++) if (!strcmp(buttons[i].n, n)) return i; fprintf(stderr, "vr: no button called %s\n", n); exit(2); }

static struct { const char *n; int *at; const char *var; } knobs[] = {
    { "tick", &V.tick, NULL }, { "load", &V.load, NULL }, { "mode_ms", &V.mode_ms, NULL }, { "mode_dead", &V.mode_dead, NULL }, { "card_ms", &V.card_ms, NULL }, { "card_kbs", &V.card_kbs, NULL }, { "refuse_memory", &V.refuse_memory, NULL }, { "counts_ms", &V.counts_ms, NULL }, { "photo_kbs", &V.photo_kbs, NULL },
    { "slow_free", &V.slow_free, NULL }, { "hang_free", &V.hang_free, NULL }, { "hang_card", &V.hang_card, NULL }, { "stuck_ui", &V.stuck_ui, NULL }, { "stuck_maker", &V.stuck_maker, NULL }, { "free_mb", &V.free_mb, NULL }, { "exfat", &V.exfat, NULL },
    { "lit", &V.lit, NULL }, { "finder", &V.finder, NULL }, { "review", &V.review_s, "image_review_time" }, { "sleeps", &V.sleeps, "auto_power_off_time" }, { "heap", &V.heap, NULL }, { "menu", &V.menu, NULL }, { "movie", &V.movie, NULL },
    { "odd_colors", &V.odd_colors, NULL }, { "long", &V.long_ms, NULL }, { "day", &V.day, NULL }, { "number", &V.number, NULL }, { "folder", &V.folder, NULL }, { "trace", &V.trace, NULL }, { "room_photos", &V.room_photos, NULL }, { "seed", (int *)&V.seed, NULL }, { NULL, NULL, NULL } };

static const char *const kinds[] = { "task", "sem", "open", "create", "read", "write", "seek", "remove", "list", "mkdir", "size" };

static int file_there(vr *v, const char *path) { const int f = card_find(v, path); int i; if (f <= 0 || v->n[f].folder || !v->n[f].size) return 0; for (i = 0; i < 16; i++) if (v->h[i].is && v->h[i].node == f) return 0; return 1; }

static int calm;
static int met(vr *v, char **w, int n)
{
    static uint64_t ran; static int ops, pushes; const int m = vr_find(v, "fb_make");
    if (!strcmp(w[0], "page")) return !strcmp(page_now(v), w[1]);
    if (!strcmp(w[0], "canons")) return canons(v);
    if (!strcmp(w[0], "lent")) return v->lent;
    if (!strcmp(w[0], "var") && n > 2) return cpu_get(&v->c, vr_own(w[1])) == (uint32_t)strtol(w[2], NULL, 0);
    if (!strcmp(w[0], "file")) return file_there(v, w[1]);
    if (!strcmp(w[0], "task")) return vr_find(v, w[1]) >= 0;
    if (!strcmp(w[0], "no-task")) return vr_find(v, w[1]) < 0;
    if (!strcmp(w[0], "quiet")) {       /* the maker has hardly worked for a while, and nothing new has been shown */
        const uint64_t now = m >= 0 ? v->t[m].ran : 0;
        if (v->ops != ops || v->pushes != pushes || now - ran > MS(1) / 2 || m < 0) calm = 0; else calm++;
        ran = now; ops = v->ops; pushes = v->pushes;
        return calm > 40;
    }
    fprintf(stderr, "vr: until %s?\n", w[0]); exit(2);
}

static void doing(vr *v, char *line);

/* A copy of the camera at each of these moments, or so many copies of it as it is now; four at a time. In what they do,
 * @ stands for the moment, or the number */
static void copies(vr *v, int moments, double from, double to, double step, const char *what)
{
    enum { MOST = 64 }; static struct { pid_t pid; int fd; double at; } job[MOST]; int first = 0, n = 0, all = getenv("VR_JOBS") ? atoi(getenv("VR_JOBS")) : 4; double at, base = (double)v->c.t / (double)CPU_MS;
    for (at = from; at < to || n; at += step) {
        while (n && (n == all || at >= to)) {
            char b[4096]; ssize_t k; int st; const int i = first;
            printf("@%.2f ", job[i].at);
            while ((k = read(job[i].fd, b, sizeof b)) > 0) fwrite(b, 1, (size_t)k, stdout);
            close(job[i].fd); waitpid(job[i].pid, &st, 0);
            if (!WIFEXITED(st) || WEXITSTATUS(st)) printf("the copy ended badly: %x\n", st);
            first = (first + 1) % MOST; n--;
        }
        if (at >= to) break;
        if (moments) run_ms(v, base + at - (double)v->c.t / (double)CPU_MS);
        {
            int p[2]; const int i = (first + n) % MOST; if (pipe(p)) exit(2);
            fflush(stdout);
            job[i].at = at; job[i].fd = p[0];
            if (!(job[i].pid = fork())) {
                char *c, *rest, todo[4096]; size_t k = 0;
                for (; *what && k < sizeof todo - 32; what++) if (*what == '@') k += (size_t)sprintf(todo + k, "%g", at); else todo[k++] = *what;
                todo[k] = 0; rest = todo;
                close(p[0]); dup2(p[1], 1); close(p[1]);
                while ((c = strsep(&rest, ";"))) { while (*c == ' ') c++; doing(v, c); }
                fflush(stdout); _exit(0);
            }
            close(p[1]); n++;
        }
    }
}

static int by_time(const void *a, const void *b) { const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b; return x > y ? -1 : x < y; }

static void doing(vr *v, char *line)
{
    char *w[12], *copy, *p; int n = 0; static char whole[4096];
    snprintf(whole, sizeof whole, "%s", line); copy = strdup(line);
    for (p = strtok(copy, " \t"); p && n < 12; p = strtok(NULL, " \t")) w[n++] = p;
    if (!n || w[0][0] == '#') { free(copy); return; }
#define IS(s, k) (!strcmp(w[0], s) && n > k)
    if (IS("card", 1)) { if (card_load(v, w[1])) printf("cannot read %s\n", w[1]); }
    else if (IS("save", 1)) card_save(v, w[1]);
    else if (IS("put", 2)) { const int f = card_put(v, w[1], w[2]); if (f < 0) printf("cannot put %s\n", w[1]); else v->n[f].ours = strstr(w[1], "FILMBACK") != NULL; }
    else if (IS("rm", 1)) { const int f = card_find(v, w[1]); if (f > 0) { v->n[f].gone = 1; v->n[f].size = 0; } }
    else if (IS("ls", 1)) { const int f = card_find(v, w[1]); int i; if (f >= 0) for (i = 1; i < v->nn; i++) if (!v->n[i].gone && v->n[i].in == f) printf("%s%s %u\n", v->n[i].name, v->n[i].folder ? "/" : "", v->n[i].size); }
    else if (IS("sum", 1)) { const int f = card_find(v, w[1]); uint64_t h = 14695981039346656037ull; uint32_t i; if (f > 0) { for (i = 0; i < v->n[f].size; i++) h = (h ^ v->n[f].data[i]) * 1099511628211ull; printf("%016llx %u\n", (unsigned long long)h, v->n[f].size); } else printf("none\n"); }
    else if (IS("boot", 0)) vr_boot(v);
    else if (IS("run", 1)) run_ms(v, atof(w[1]));
    else if (IS("press", 1)) { const int b = button(w[1]); int k = n > 2 ? atoi(w[2]) : 1; while (k-- > 0) { canon_key(v, buttons[b].code); run_ms(v, 40); if (buttons[b].up) canon_key(v, buttons[b].up); run_ms(v, 40); } }
    else if (IS("hold", 2)) { const int b = button(w[1]); canon_key(v, buttons[b].code); run_ms(v, atof(w[2])); if (buttons[b].up) canon_key(v, buttons[b].up); run_ms(v, 40); }
    else if (IS("key", 1)) { canon_key(v, (int)strtol(w[1], NULL, 16)); run_ms(v, 1); }
    else if (IS("tap", 2)) { const int x = atoi(w[1]) * 45 / 64, y = atoi(w[2]) * 240 / 341; canon_touch(v, 0xA4, x, y); run_ms(v, 40); canon_touch(v, 0xA5, x, y); run_ms(v, 40); }
    else if (IS("slide", 4)) {
        const int x = atoi(w[1]) * 45 / 64, y = atoi(w[2]) * 240 / 341, x1 = atoi(w[3]) * 45 / 64, y1 = atoi(w[4]) * 240 / 341; int i;
        canon_touch(v, 0xA4, x, y); for (i = 1; i < 6; i++) { run_ms(v, 20); canon_touch(v, 0xA6, x + (x1 - x) * i / 6, y + (y1 - y) * i / 6); } run_ms(v, 20); canon_touch(v, 0xA5, x1, y1); run_ms(v, 40);
    }
    else if (IS("half", 1)) canon_half(v, atoi(w[1]));
    else if (IS("shoot", 1)) { const int was = v->half; if (!was) canon_half(v, 1); if (canon_shoot(v, strcmp(w[1], "-") ? w[1] : NULL, n > 2 ? w[2] : NULL)) printf("cannot shoot %s\n", w[1]); run_ms(v, 200); if (!was) canon_half(v, 0); }
    else if (IS("burst", 3)) { int k = atoi(w[1]); canon_half(v, 1); while (k-- > 0) { canon_shoot(v, w[3], NULL); run_ms(v, atof(w[2])); } canon_half(v, 0); }
    else if (IS("off", 0)) { canon_off(v); run_ms(v, 1600); }
    else if (IS("battery", 0)) { v->cut_how = n > 1 ? atoi(w[1]) : 0; card_cut(v); }
    else if (IS("cut", 2)) { v->cut_at = atoi(w[1]) ? v->ops + atoi(w[1]) : 0; v->cut_how = atoi(w[2]); }
    else if (IS("fail", 2)) { int k; for (k = 0; k < 11 && strcmp(kinds[k], w[1]); k++) { } if (k < 11) { v->fail[k] = atoi(w[2]); v->fails[k] = n > 3 ? atoi(w[3]) : 1; } else printf("fail what?\n"); }
    else if (IS("knob", 2)) {
        int k; for (k = 0; knobs[k].n && strcmp(knobs[k].n, w[1]); k++) { }
        if (!knobs[k].n) { fprintf(stderr, "vr: no knob called %s\n", w[1]); exit(2); }
        *knobs[k].at = (int)strtol(w[2], NULL, 0);
        if (v->ready && knobs[k].var) vr_set(v, knobs[k].var, (uint32_t)*knobs[k].at);
        if (v->ready && !strcmp(w[1], "finder")) cpu_put(&v->c, cpu_get(&v->c, 0x9ED0) + 12, v->finder ? 0x10 : 1);
        if (!strcmp(w[1], "trace")) v->log = stdout;
        if (!strcmp(w[1], "sleeps")) v->touched = v->c.t;
    }
    else if (IS("battery-bars", 1)) vr_set(v, "battery_level_bars", (uint32_t)atoi(w[1]));
    else if (IS("state", 0)) state(v);
    else if (IS("var", 1)) { const uint32_t at = vr_own(w[1]); int k, m = n > 2 ? atoi(w[2]) : 1; if (!at) printf("no %s", w[1]); for (k = 0; at && k < m; k++) printf("%s%u", k ? " " : "", cpu_get(&v->c, at + 4 * (uint32_t)k)); printf("\n"); }
    else if (IS("where", 0)) {           /* what each of our tasks is doing */
        int i;
        for (i = 0; i < TASKS; i++) if (v->t[i].state != NONE && v->t[i].ours) {
            const task *t = &v->t[i];
            printf("%s%s:", t->name, i == v->cur ? " runs" : t->state == READY ? " is ready" : t->sem >= 0 ? " waits for" : " sleeps"); if (t->sem >= 0) printf(" %s", v->s[t->sem].name);
            printf(" %s\n", vr_where(v, i));
        }
    }
    else if (IS("note", 0)) vr_note(v, "%s", whole + 5);
    else if (IS("words", 1)) { const uint32_t at = vr_own(w[1]); if (at) printf("%.200s\n", (const char *)cpu_at(&v->c, at, 200)); }
    else if (IS("until", 2)) {
        const double ms = atof(w[n - 1]); const uint64_t from = v->c.t; int ok;
        calm = 0;                       /* what was pressed just now counts */
        while (!(ok = met(v, w + 1, n - 1)) && !v->stopped && !v->dead && v->c.t - from < (uint64_t)(ms * (double)CPU_MS)) run_ms(v, !strcmp(w[1], "quiet") ? 5 : 1);
        printf("%s %d\n", ok ? "yes" : "no", (int)((v->c.t - from) / CPU_MS));
    }
    else if (IS("show", 1)) canon_picture(v, w[1]);
    else if (IS("scene", 1)) { if (canon_scene(v, w[1])) printf("cannot read %s\n", w[1]); }
    else if (IS("moments", 3) || IS("copies", 3)) { char *bar = strchr(whole, '|'); if (bar) copies(v, w[0][0] == 'm', atof(w[1]), atof(w[2]), atof(w[3]), bar + 1); }
    else if (IS("prof", 0)) {
        static struct { uint64_t t; int i; } top[4000]; uint64_t all = 0; int i; uint32_t a;
        if (!v->c.prof) { v->c.prof = calloc((v->image_n + 3) >> 2, 8); }
        else {
            for (i = 0; i < vr_nnames; i++) { top[i].t = 0; top[i].i = i; if (vr_names[i].kind == 't') for (a = vr_names[i].at; a < vr_names[i].at + vr_names[i].n; a += 4) top[i].t += v->c.prof[(a - v->place) >> 2]; all += top[i].t; }
            qsort(top, (size_t)vr_nnames, sizeof *top, by_time);
            for (i = 0; i < 40 && top[i].t; i++) printf("%8.1f ms %5.1f%% %s\n", (double)top[i].t / (double)CPU_MS, 100.0 * (double)top[i].t / (double)all, vr_names[top[i].i].name);
            memset(v->c.prof, 0, ((v->image_n + 3) >> 2) * 8);
        }
    }
    else { fprintf(stderr, "vr: unknown command: %s\n", whole); exit(2); }
    free(copy);
}

int main(int argc, char **argv)
{
    static char line[4096]; vr *v = &V;
    if (argc < 2) { fprintf(stderr, "vr build/vr/filmback [R_180.sym] < what-to-do\n"); return 2; }
    v->tick = 1; v->load = 60; v->mode_ms = 40; v->card_ms = 12; v->card_kbs = 90000; v->counts_ms = 90; v->photo_kbs = 90000; v->free_mb = 24000; v->lit = 1; v->review_s = 2; v->heap = 900; v->room_photos = 40; v->seed = 12345; v->day = 26 << 9 | 12 << 5 | 26;
    v->folder = 100; snprintf(v->letters, sizeof v->letters, "IMG_");
    if (vr_start(v, argc > 2 ? argv[2] : SYM, argv[1])) return 2;
    signal(SIGPIPE, SIG_DFL);
    while (fgets(line, sizeof line, stdin)) {
        static int told;
        line[strcspn(line, "\r\n")] = 0;
        doing(v, line);
        if (v->stopped && !told) {
            told = 1;
            printf("STOPPED at %d ms in %s: %s\n  at %s\n", vr_ms(v), v->cur >= 0 ? v->t[v->cur].name : "no task", v->why, vr_where(v, v->cur));
        }
        if (!v->stopped) told = 0;
        printf(".\n"); fflush(stdout);
    }
    return 0;
}
