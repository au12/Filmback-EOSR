/*
 * card.c - the virtual EOS R's card. Its files are kept in memory, so that a hundred copies of
 * the camera can each go on in their own way from the same moment.
 *
 * It behaves as a real one was seen to: what is read goes to memory behind the cache's back,
 * a list ends with an odd number if something is wrong, an empty folder on an exFAT card looks
 * as if it weren't there, a folder that is made twice is there twice, a file that was open when
 * the battery went is empty. And it stops whoever writes to a file that isn't Filmback's.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "vr.h"

#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

enum { F_OPEN = 2, F_CREATE, F_READ, F_WRITE, F_SEEK, F_REMOVE, F_LIST, F_MKDIR, F_SIZE };
#define LIST_AT 0x00050000u             /* what a list is known by: an even number */
#define CLUSTER 32768u

/* ------------------------------------------------------------- the files */

int card_new(vr *v, int in, const char *name, int folder)
{
    int i;
    for (i = 1; i < v->nn && !(v->n[i].gone && !v->n[i].photo_until && !v->n[i].size && !v->n[i].data); i++) { }      /* the place of one that was removed */
    if (i == v->nn) {
        if (v->nn == v->room_n) { v->room_n = v->room_n * 2 + 256; v->n = realloc(v->n, (size_t)v->room_n * sizeof *v->n); }
        v->nn++;
    }
    memset(&v->n[i], 0, sizeof *v->n);
    snprintf(v->n[i].name, sizeof v->n[i].name, "%s", name);
    v->n[i].in = in; v->n[i].folder = folder; v->n[i].stamp = 0x5B000000u + (uint32_t)(v->c.t / CPU_HZ / 2) + ((uint32_t)v->day << 16);
    return i;
}

static int inside(const vr *v, int in, const char *name, int n)
{
    int i;
    for (i = 1; i < v->nn; i++) if (v->n[i].in == in && !v->n[i].gone && (int)strlen(v->n[i].name) == n && !strncasecmp(v->n[i].name, name, (size_t)n)) return i;
    return -1;
}

/* 0: the card itself. -1: not there, and then *in is the folder that it would be in (or -1), *last its name */
static int walk(vr *v, const char *path, int *in, const char **last)
{
    int at = 0;
    if (in) *in = -1;
    if (strncmp(path, "B:/", 3)) { vr_stop(v, "a path that isn't the card's: %s", path); return -1; }
    for (path += 3; *path;) {
        const char *end = strchr(path, '/'); const int n = end ? (int)(end - path) : (int)strlen(path); int to;
        if (!n) { path++; continue; }
        to = inside(v, at, path, n);
        if (to < 0) { if ((!end || !end[1]) && in) { *in = at; *last = path; } return -1; }
        at = to; path += n;
        if (*path == '/') path++;
    }
    return at;
}
int card_find(vr *v, const char *path) { return walk(v, path, NULL, NULL); }

uint8_t *card_room(vr *v, int i, uint32_t n)
{
    node *f = &v->n[i];
    if (n > f->room || f->shared) {
        const uint32_t room = n > f->room ? n + n / 2 + 4096 : f->room; uint8_t *d = malloc(room);
        if (f->size) memcpy(d, f->data, f->size < room ? f->size : room);
        if (!f->shared) free(f->data);
        f->data = d; f->room = room; f->shared = 0;
    }
    return f->data;
}

static void empty(node *f) { if (!f->shared) free(f->data); f->data = NULL; f->size = f->room = 0; f->shared = 0; }
static void removed(vr *v, int i) { empty(&v->n[i]); v->n[i].gone = 1; v->n[i].photo_until = 0; }

static int load(vr *v, const char *path, int in)
{
    DIR *d = opendir(path); struct dirent *e; char p[1200]; struct stat st;
    if (!d) return 1;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        snprintf(p, sizeof p, "%s/%s", path, e->d_name);
        if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) { const int i = card_new(v, in, e->d_name, 1); v->n[i].ours = !strcasecmp(e->d_name, "FILMBACK") || !strncasecmp(e->d_name, "ROLL", 4) || v->n[in].ours; load(v, p, i); }
        else {
            const int i = card_new(v, in, e->d_name, 0); FILE *f = fopen(p, "rb");
            card_room(v, i, (uint32_t)st.st_size);
            v->n[i].size = f ? (uint32_t)fread(v->n[i].data, 1, (size_t)st.st_size, f) : 0;
            v->n[i].stamp = (uint32_t)st.st_size * 2654435761u >> 4; v->n[i].ours = v->n[in].ours;
            if (f) fclose(f);
        }
    }
    closedir(d);
    return 0;
}

int card_load(vr *v, const char *folder)
{
    int i;
    for (i = 0; i < v->nn; i++) if (!v->n[i].shared) free(v->n[i].data);
    v->nn = 0;
    if (!v->n) { v->room_n = 256; v->n = calloc((size_t)v->room_n, sizeof *v->n); }
    v->nn = 1; memset(&v->n[0], 0, sizeof *v->n); snprintf(v->n[0].name, 8, "B:"); v->n[0].folder = 1; v->n[0].in = -1;
    return load(v, folder, 0);
}

static void path_of(const vr *v, int i, char *s, size_t n) { if (i <= 0) { s[0] = 0; return; } path_of(v, v->n[i].in, s, n); snprintf(s + strlen(s), n - strlen(s), "/%s", v->n[i].name); }

int card_save(vr *v, const char *folder)
{
    int i; char s[1200], p[2400];
    mkdir(folder, 0777);
    for (i = 1; i < v->nn; i++) {
        FILE *f;
        if (v->n[i].gone || !v->n[i].folder) continue;
        path_of(v, i, s, sizeof s); snprintf(p, sizeof p, "%s", folder);
        { char *q = s + 1; for (;;) { char *e = strchr(q, '/'); if (e) *e = 0; snprintf(p + strlen(p), sizeof p - strlen(p), "/%s", q); mkdir(p, 0777); if (!e) break; q = e + 1; } }
        (void)f;
    }
    for (i = 1; i < v->nn; i++) {
        FILE *f;
        if (v->n[i].gone || v->n[i].folder) continue;
        path_of(v, i, s, sizeof s); snprintf(p, sizeof p, "%s%s", folder, s);
        if (!(f = fopen(p, "wb"))) return 1;
        fwrite(v->n[i].data, 1, v->n[i].size, f); fclose(f);
    }
    return 0;
}

/* a photo of the camera's. The same file on this computer is kept once */
int card_put(vr *v, const char *path, const char *from)
{
    static struct { char name[300]; uint8_t *d; uint32_t n; } known[64]; static int nknown;
    int k, i, in; const char *last; char part[64]; char dir[256];
    for (k = 0; k < nknown && strcmp(known[k].name, from); k++) { }
    if (k == nknown) {
        FILE *f = fopen(from, "rb"); long n;
        if (!f || nknown == 64) return -1;
        fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
        known[k].d = malloc((size_t)n); known[k].n = (uint32_t)fread(known[k].d, 1, (size_t)n, f); fclose(f);
        snprintf(known[k].name, sizeof known[k].name, "%s", from); nknown++;
    }
    /* its folders */
    snprintf(dir, sizeof dir, "%s", path);
    { char *q = dir + 3; for (;;) { char *e = strchr(q, '/'); if (!e) break; *e = 0; if (walk(v, dir, &in, &last) < 0 && in >= 0) card_new(v, in, last, 1); *e = '/'; q = e + 1; } }
    if ((i = walk(v, path, &in, &last)) >= 0) removed(v, i);
    if (in < 0) { walk(v, path, &in, &last); if (in < 0) return -1; }
    snprintf(part, sizeof part, "%s", last);
    i = card_new(v, in, part, 0);
    v->n[i].data = known[k].d; v->n[i].size = v->n[i].room = known[k].n; v->n[i].shared = 1;
    return i;
}

int card_open(const vr *v) { int i, n = 0; for (i = 0; i < 16; i++) n += v->h[i].is; for (i = 0; i < 10; i++) n += v->f[i].is; return n; }

void card_cut(vr *v)
{
    int i;
    for (i = 0; i < 16; i++) if (v->h[i].is) {
        node *f = &v->n[v->h[i].node];
        if (v->h[i].writes && v->cut_how == 0) f->size = 0;
        else if (v->h[i].writes && v->cut_how == 1) f->size = f->size / CLUSTER * CLUSTER;
        v->h[i].is = 0;
    }
    for (i = 1; i < v->nn; i++) if (v->n[i].photo_until) v->n[i].photo_until = 0;       /* a photo that wasn't written to its end */
    for (i = 0; i < 10; i++) v->f[i].is = 0;
    v->dead = 1;
}

/* ------------------------------------------------------------- one use of it */

static struct { int kind, h, n; uint32_t p; int64_t at; char path[160]; } todo[TASKS];

static int goes_wrong(vr *v, int kind) { return v->fail[kind] && !--v->fail[kind]; }

/* May this task use the card, now? Then it waits as long as that takes, and does it at the end */
static int use(vr *v, const char *what, int kind, uint32_t bytes, act *then)
{
    const task *t = vr_me(v); const int i = v->cur, since = (int)((v->c.t - v->half_at) / CPU_MS);
    if (!vr_waits(v, what)) return 0;
    if (!strcmp(t->name, "fb_ui")) { vr_stop(v, "%s in fb_ui: only the maker uses the card", what); return 0; }
    if (v->half && v->half_at && since > 200) { vr_stop(v, "%s %d ms after the shutter was touched", what, since); return 0; }
    if (v->writing && since > 200) { vr_stop(v, "%s while Canon writes %d photos", what, v->writing); return 0; }
    v->ops++;
    if (v->cut_at && v->ops >= v->cut_at) { vr_note(v, "the battery goes, at %s", what); card_cut(v); return 0; }
    todo[i].kind = kind;
    vr_block(v, v->hang_card ? EVER : v->c.t + MS(v->card_ms) + (uint64_t)bytes * CPU_HZ / 1000 / (uint64_t)v->card_kbs + vr_random(v) % CPU_MS, then, kind, 0);
    return 1;
}

static handle *by_number(vr *v, uint32_t f) { if (f - 1 < 16 && v->h[f - 1].is) return &v->h[f - 1]; vr_stop(v, "a file that isn't open: %x", f); return NULL; }

static uint32_t opened(vr *v, int node, int writes)
{
    int i;
    for (i = 0; i < 16 && v->h[i].is; i++) { }
    if (i == 16) { vr_stop(v, "too many open files"); return 0; }
    v->h[i].is = 1; v->h[i].node = node; v->h[i].writes = writes; v->h[i].at = 0;
    return (uint32_t)i + 1;
}

static void open_now(vr *v, int i, int a)
{
    const int f = card_find(v, todo[i].path);
    (void)a;
    v->t[i].r[0] = f <= 0 || v->n[f].folder || v->n[f].photo_until || goes_wrong(v, F_OPEN) ? 0 : opened(v, f, 0);
    if (v->trace) vr_note(v, "open %s: %u", todo[i].path, v->t[i].r[0]);
}
static void d_open(vr *v)
{
    vr_words(v, A(0), todo[v->cur].path, 160);
    if (A(1) & 3) { vr_stop(v, "FIO_OpenFile(%s) for writing", todo[v->cur].path); return; }
    use(v, "FIO_OpenFile", F_OPEN, 0, open_now);
}

static int is_83(const char *s)
{
    const char *dot = strchr(s, '.'); const size_t n = dot ? (size_t)(dot - s) : strlen(s); size_t i;
    if (!n || n > 8 || (dot && (strlen(dot + 1) > 3 || strchr(dot + 1, '.')))) return 0;
    for (i = 0; s[i]; i++) if (!strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-~.", s[i])) return 0;
    return 1;
}

static void create_now(vr *v, int i, int a)
{
    int in, f; const char *last; char name[64];
    f = walk(v, todo[i].path, &in, &last);
    (void)a;
    if (goes_wrong(v, F_CREATE) || (f < 0 && in < 0)) { v->t[i].r[0] = 0; return; }
    if (f >= 0) {
        if (!v->n[f].ours || v->n[f].folder) { vr_stop(v, "FIO_CreateFile over %s, which isn't Filmback's", todo[i].path); return; }
        in = v->n[f].in; snprintf(name, sizeof name, "%s", v->n[f].name); removed(v, f);
        v->ops++;                       /* Magic Lantern removes it first: the battery may go just then */
        if (v->cut_at && v->ops >= v->cut_at) { vr_note(v, "the battery goes, between removing %s and making it", todo[i].path); card_cut(v); return; }
    } else snprintf(name, sizeof name, "%s", last);
    if (!is_83(name)) { vr_stop(v, "a file called %s: only short names have been tried", name); return; }
    if (!v->n[in].ours) { vr_stop(v, "a new file outside of Filmback's folders: %s", todo[i].path); return; }
    if (strstr(name, ".CR3")) { vr_stop(v, "a new raw: %s", todo[i].path); return; }
    f = card_new(v, in, name, 0); v->n[f].ours = 1;
    v->t[i].r[0] = opened(v, f, 1);
    if (v->trace) vr_note(v, "create %s: %u", todo[i].path, v->t[i].r[0]);
}
static void d_create(vr *v) { vr_words(v, A(0), todo[v->cur].path, 160); use(v, "FIO_CreateFile", F_CREATE, 0, create_now); }

static uint8_t *beside_cache(vr *v, const char *what, uint32_t a, uint32_t n)
{
    uint8_t *p = cpu_at(&v->c, a, n); uint32_t k;
    if (!(a & PAST) || !p) { vr_stop(v, "%s with memory at %08x: only memory past the cache has been tried", what, a); return NULL; }
    if (v->c.may) for (k = 0; k < n; k += k + 64 < n ? 64 : 1) {
        const uint32_t q = (a & ~PAST) + k; int r, ok = v->c.may(v->c.ctx, q, 1, 1);
        for (r = 0; r < 6 && !ok; r++) ok = q - v->c.room[r].lo < v->c.room[r].n || (q | PAST) - v->c.room[r].lo < v->c.room[r].n;
        if (!ok) { vr_stop(v, "%s with memory that isn't the program's: %08x", what, a + k); return NULL; }
    }
    return p;
}

static void read_now(vr *v, int i, int a)
{
    handle *h = &v->h[todo[i].h]; const node *f = &v->n[h->node]; uint32_t n = (uint32_t)todo[i].n; uint8_t *p = cpu_at(&v->c, todo[i].p, n);
    (void)a;
    if (goes_wrong(v, F_READ)) { v->t[i].r[0] = 0xFFFFFFFFu; return; }
    if (h->at >= f->size) n = 0; else if (n > f->size - h->at) n = f->size - h->at;
    if (n) { memcpy(p, f->data + h->at, n); cpu_behind(&v->c, todo[i].p, n); }
    h->at += n; v->reads++; v->bytes_in += n;
    v->t[i].r[0] = n;
}
static void d_read(vr *v)
{
    handle *h = by_number(v, A(0)); const uint32_t p = A(1), n = A(2);
    if (!h || !beside_cache(v, "FIO_ReadFile", p, n)) return;
    if (cpu_held(&v->c, p, n)) { vr_stop(v, "FIO_ReadFile into memory that is in the cache, too: %08x", p); return; }
    todo[v->cur].h = (int)(h - v->h); todo[v->cur].p = p; todo[v->cur].n = (int)n;
    use(v, "FIO_ReadFile", F_READ, n, read_now);
}

static void write_now(vr *v, int i, int a)
{
    handle *h = &v->h[todo[i].h]; node *f = &v->n[h->node]; const uint32_t n = (uint32_t)todo[i].n, more = h->at + n > f->size ? h->at + n - f->size : 0;
    (void)a;
    if (goes_wrong(v, F_WRITE) || (more && (int)(more >> 20) >= v->free_mb && (more >> 20 || v->free_mb <= 0))) { v->t[i].r[0] = 0xFFFFFFFFu; return; }
    card_room(v, h->node, h->at + n);
    memcpy(f->data + h->at, cpu_at(&v->c, todo[i].p, n), n);
    { const uint32_t was = f->size >> 20; h->at += n; if (h->at > f->size) f->size = h->at; v->free_mb -= (int)((f->size >> 20) - was); }
    v->writes++; v->bytes_out += n;
    v->t[i].r[0] = n;
}
static void d_write(vr *v)
{
    handle *h = by_number(v, A(0)); const uint32_t p = A(1), n = A(2);
    if (!h || !beside_cache(v, "FIO_WriteFile", p, n)) return;
    if (!h->writes) { vr_stop(v, "FIO_WriteFile to a file that was opened for reading"); return; }
    if (cpu_dirty(&v->c, p, n)) { vr_stop(v, "FIO_WriteFile of what is only in the cache yet: %08x", p); return; }
    todo[v->cur].h = (int)(h - v->h); todo[v->cur].p = p; todo[v->cur].n = (int)n;
    use(v, "FIO_WriteFile", F_WRITE, n, write_now);
}

static void d_seek(vr *v)
{
    handle *h = by_number(v, A(0)); const int64_t at = (int64_t)((uint64_t)A(3) << 32 | A(2)); const uint8_t *from = cpu_reads(&v->c, A(13), 4);
    if (!h || !from || !vr_waits(v, "FIO_SeekSkipFile")) return;
    if (from[0]) { vr_stop(v, "FIO_SeekSkipFile from somewhere else than the beginning"); return; }
    if (at < 0 || at > v->n[h->node].size) { vr_stop(v, "FIO_SeekSkipFile past the end of a file"); return; }
    if (goes_wrong(v, F_SEEK)) { A(1) = 0xFFFFFFFFu; vr_return(v, 0xFFFFFFFFu); return; }
    h->at = (uint32_t)at; A(1) = 0; v->c.t += 20000;
    vr_return(v, (uint32_t)at);
}

static void close_now(vr *v, int i, int a) { v->h[todo[i].h].is = 0; (void)a; v->t[i].r[0] = 0; }
static void d_close(vr *v)
{
    handle *h = by_number(v, A(0));
    if (!h) return;
    todo[v->cur].h = (int)(h - v->h);
    use(v, "FIO_CloseFile", 0, 0, close_now);
}

static void size_now(vr *v, int i, int a)
{
    const int f = card_find(v, todo[i].path); int ok = f > 0 && !v->n[f].folder;
    (void)a;
    if (goes_wrong(v, F_SIZE)) ok = 0;
    if (ok) { memcpy(cpu_at(&v->c, todo[i].p, 4), &v->n[f].size, 4); }
    v->t[i].r[0] = ok ? 0 : 1;
}
static void d_size(vr *v)
{
    vr_words(v, A(0), todo[v->cur].path, 160); todo[v->cur].p = A(1);
    if (!cpu_writes(&v->c, A(1), 4)) return;
    use(v, "FIO_GetFileSize", F_SIZE, 0, size_now);
}

static void remove_now(vr *v, int i, int a)
{
    const int f = card_find(v, todo[i].path); int k;
    (void)a;
    v->t[i].r[0] = 1;
    if (f <= 0 || goes_wrong(v, F_REMOVE)) return;
    if (!v->n[f].ours || v->n[f].folder) { vr_stop(v, "FIO_RemoveFile(%s), which isn't Filmback's", todo[i].path); return; }
    for (k = 0; k < 16; k++) if (v->h[k].is && v->h[k].node == f) { vr_stop(v, "FIO_RemoveFile(%s), which is open", todo[i].path); return; }
    v->free_mb += (int)(v->n[f].size >> 20);
    removed(v, f);
    v->t[i].r[0] = 0;
    if (v->trace) vr_note(v, "remove %s", todo[i].path);
}
static void d_remove(vr *v) { vr_words(v, A(0), todo[v->cur].path, 160); use(v, "FIO_RemoveFile", F_REMOVE, 0, remove_now); }

static void mkdir_now(vr *v, int i, int a)
{
    int in, f; const char *last; char name[64];
    (void)a;
    f = walk(v, todo[i].path, &in, &last);
    if (f >= 0) { vr_stop(v, "FIO_CreateDirectory(%s), which is there: a real one makes it twice", todo[i].path); return; }
    v->t[i].r[0] = 1;
    if (in < 0 || goes_wrong(v, F_MKDIR)) return;
    if (!in) { vr_stop(v, "a new folder at the top of the card: %s", todo[i].path); return; }
    snprintf(name, sizeof name, "%s", last); name[strcspn(name, "/")] = 0;
    if (!is_83(name)) { vr_stop(v, "a folder called %s: only short names have been tried", name); return; }
    if (!v->n[in].ours && strncmp(name, "ROLL", 4)) { vr_stop(v, "a new folder outside of Filmback's: %s", todo[i].path); return; }
    f = card_new(v, in, name, 1); v->n[f].ours = 1;
    v->t[i].r[0] = 0;
    if (v->trace) vr_note(v, "folder %s", todo[i].path);
}
static void d_mkdir(vr *v) { vr_words(v, A(0), todo[v->cur].path, 160); use(v, "FIO_CreateDirectory", F_MKDIR, 0, mkdir_now); }

/* ---- lists. An entry of the camera's: mode, size, times, name */
static int entry(vr *v, int k, uint32_t to)
{
    uint8_t e[0x28 + 0x80]; const int in = v->f[k].in; int i = v->f[k].at; const char *name; uint32_t w;
    memset(e, 0, sizeof e);
    if (i < 0) { name = i == -2 ? "." : ".."; e[0] = 0x10; v->f[k].at = i == -2 ? -1 : 1; }
    else {
        for (; i < v->nn && (v->n[i].gone || v->n[i].in != in); i++) { }
        if (i >= v->nn) return 0;
        name = v->n[i].name; e[0] = v->n[i].folder ? 0x10 : 0x20; w = v->n[i].size; memcpy(e + 8, &w, 4); w = v->n[i].stamp; memcpy(e + 16, &w, 4); memcpy(e + 20, &w, 4);
        v->f[k].at = i + 1;
    }
    snprintf((char *)e + 24, 0x80, "%s", name);
    memcpy(cpu_at(&v->c, to, sizeof e), e, sizeof e);
    return 1;
}

static void first_now(vr *v, int i, int a)
{
    const int f = card_find(v, todo[i].path); int k;
    (void)a;
    v->t[i].r[0] = 0x101;
    if (f < 0 || !v->n[f].folder || goes_wrong(v, F_LIST)) return;
    for (k = 0; k < 10 && v->f[k].is; k++) { }
    if (k == 10) { vr_stop(v, "too many lists are left open"); return; }
    v->f[k].is = 1; v->f[k].in = f; v->f[k].at = v->exfat || !f ? 1 : -2;
    if (!entry(v, k, todo[i].p)) { v->f[k].is = 0; return; }
    v->t[i].r[0] = LIST_AT + (uint32_t)k * 0x104;
}
static void d_first(vr *v)
{
    vr_words(v, A(0), todo[v->cur].path, 160); todo[v->cur].p = A(1);
    if (!cpu_writes(&v->c, A(1), 0x28 + 0x80)) return;
    use(v, "FIO_FindFirstEx", F_LIST, 0, first_now);
}
static int list_of(vr *v, uint32_t a) { const uint32_t k = (a - LIST_AT) / 0x104; if (a >= LIST_AT && k < 10 && a == LIST_AT + k * 0x104 && v->f[k].is) return (int)k; vr_stop(v, "a list that isn't open: %x", a); return -1; }
static void d_next(vr *v)
{
    const int k = list_of(v, A(0));
    if (k < 0 || !vr_waits(v, "FIO_FindNextEx") || !cpu_writes(&v->c, A(1), 0x28 + 0x80)) return;
    v->c.t += CPU_MS / 8;
    vr_return(v, entry(v, k, A(1)) ? 0 : 0xFFFFFFFFu);
}
static void d_end(vr *v) { const int k = list_of(v, A(0)); if (k < 0 || !vr_waits(v, "FIO_FindClose")) return; v->f[k].is = 0; v->c.t += 5000; vr_return(v, 0); }

static void is_dir_now(vr *v, int i, int a)
{
    const int f = card_find(v, todo[i].path); int k, some = !v->exfat;
    (void)a;
    for (k = 1; k < v->nn && !some; k++) some = !v->n[k].gone && v->n[k].in == f;
    v->t[i].r[0] = f >= 0 && v->n[f].folder && some && !goes_wrong(v, F_LIST);
}
static void d_is_dir(vr *v) { vr_words(v, A(0), todo[v->cur].path, 160); use(v, "is_dir", F_LIST, 0, is_dir_now); }

static uint32_t entry_at;
static void d_entry(vr *v) { if (!vr_waits(v, "alloc_fio_file")) return; if (!entry_at) entry_at = vr_object(v, 0x28 + 0x80, 3); vr_return(v, entry_at); }
static void d_convert(vr *v)                /* the answer goes where the first argument says */
{
    const uint32_t to = A(0), from = A(1); const uint8_t *e = cpu_reads(&v->c, from, 0x28 + 0x80); uint8_t *o = cpu_writes(&v->c, to, 0x90);
    if (!e || !o) return;
    if (from != entry_at) { vr_stop(v, "convert_fio_file_info of something else"); return; }
    memset(o, 0, 0x90); memcpy(o, e, 2); memcpy(o + 4, e + 8, 4); memcpy(o + 8, e + 16, 8); memcpy(o + 16, e + 24, 0x80);
    v->c.t += 200; vr_return(v, to);
}

void card_boot(vr *v)
{
    int i;
    for (i = 0; i < 16; i++) v->h[i].is = 0;
    for (i = 0; i < 10; i++) v->f[i].is = 0;
    entry_at = 0; v->ops = v->reads = v->writes = 0; v->bytes_in = v->bytes_out = 0;
}

const calls card_calls[] = {
    { "FIO_OpenFile", d_open }, { "FIO_CreateFile", d_create }, { "FIO_ReadFile", d_read }, { "FIO_WriteFile", d_write }, { "FIO_SeekSkipFile", d_seek }, { "FIO_CloseFile", d_close },
    { "FIO_GetFileSize", d_size }, { "FIO_RemoveFile", d_remove }, { "FIO_CreateDirectory", d_mkdir }, { "FIO_FindFirstEx", d_first }, { "FIO_FindNextEx", d_next }, { "FIO_FindClose", d_end },
    { "is_dir", d_is_dir }, { "alloc_fio_file", d_entry }, { "convert_fio_file_info", d_convert }, { NULL, NULL } };
