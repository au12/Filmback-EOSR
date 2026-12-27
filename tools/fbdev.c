/*
 * fbdev.c - Filmback's film engine on a computer: the same code that runs
 * in the camera, on files.
 *
 *     fbdev FILM.FLM IN.CR3 OUT.JPG [--phone|--half|--third] [--ev 0.3] [--auto] [--quality 92]
 *           [--wb camera|film] [--no-grain] [--no-glow] [--seed N]
 *           [--stamp 1|2|3] [--note TEXT] [--by TEXT] [--no-thumb] [--memory MB]
 *     fbdev FILM.FLM IN.CR3 OUT.PPM --show W H [--part X Y W H]
 *                                                  the photo as the camera's screen has it
 *     fbdev --info IN.CR3 ...
 *     fbdev --raw IN.CR3 OUT.BIN [--small]         only unpacks: 16 bits a sample
 *     fbdev --check FILM.FLM ...
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../engine/fb_int.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

typedef struct { FILE *in, *out; int calls; } files;

static void start(void *ctx, fb_job *j)
{
    files *f = ctx; FILE *h = j->file == FB_FILE_RAW ? f->in : f->out;
    f->calls++;
    if (!h || fseek(h, (long)j->off, SEEK_SET)) { j->got = -1; return; }
    j->got = (int32_t)(j->write ? fwrite(j->buf, 1, j->len, h) : fread(j->buf, 1, j->len, h));
}
static void finish(void *ctx, fb_job *j) { (void)ctx; (void)j; }
static int  tick(void *ctx, int done, int total) { (void)ctx; (void)done; (void)total; return 0; }

static char *slurp(const char *p, uint32_t *n)
{
    FILE *f = fopen(p, "rb"); char *b; long k;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); k = ftell(f); rewind(f);
    b = malloc((size_t)k + 1);
    *n = (uint32_t)fread(b, 1, (size_t)k, f); fclose(f);
    return b;
}

static int load(const char *path, fb_film *film)
{
    uint32_t n; int line, rc; char *t = slurp(path, &n);
    if (!t) { fprintf(stderr, "fbdev: cannot read %s\n", path); return 1; }
    rc = fb_film_parse(t, n, film, &line); free(t);
    if (rc) { fprintf(stderr, "fbdev: %s: %s", path, fb_error(rc)); if (line) fprintf(stderr, " on line %d", line); fputc('\n', stderr); }
    return rc;
}

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }

static int info(const fb_work *w, const fb_io *io, const char *path)
{
    fb_raw q; const fb_pack *p; int i, rc = fb_raw_open(w, io, &q);
    printf("%s: %s", path, fb_error(rc));
    if (!rc) {
        printf(", %s, %s, ISO %d, turned %d, black %d, white %d, balance %d %d %d %d\n", q.model, q.date, q.iso, q.orientation, q.black, q.white, q.wb[0], q.wb[1], q.wb[2], q.wb[3]);
        for (i = 0, p = &q.full; i < 2; i++, p = &q.small)
            printf("  %s: %s, %dx%d in tiles of %dx%d, the photo %dx%d from %d,%d, %u bytes at %u\n", i ? "small" : "full", p->levels ? "C-RAW" : "RAW", p->w, p->h, p->tile_w, p->tile_h, p->out_w, p->out_h, p->left, p->top, p->len, p->at);
    } else puts("");
    return rc;
}

static int unpack(const fb_work *w, const fb_io *io, FILE *out, int small)
{
    static fb_crx c; fb_raw q; int rc = fb_raw_open(w, io, &q), y, t, i, x; const fb_pack *p = small ? &q.small : &q.full; uint16_t *row;
    if (!rc) rc = fb_crx_open(&c, io, p, 2, w->mem, w->len);
    if (rc) return rc;
    row = malloc((size_t)p->w * 4);
    for (y = 0; y < p->h / 2; y++) {
        fb_crx_next(&c, 1, 0, 1);
        for (t = 0; t < c.tiles; t++) for (i = 0; i < 4; i++) {
            const uint16_t *l = fb_crx_line(&c, t, i, y); uint16_t *o = row + (i >> 1) * p->w + c.tile[t].x + (i & 1);
            for (x = 0; x < c.tile[t].w; x++) o[2 * x] = l[x];
        }
        fwrite(row, 4, p->w, out);
    }
    free(row);
    return fb_crx_close(&c);
}

int main(int argc, char **argv)
{
    static fb_tables tab __attribute__((aligned(32))); static fb_film film; fb_work w; fb_opts o; fb_result r; files f = { 0, 0, 0 };
    fb_io io; int i, rc, show_w = 0, show_h = 0; double t0, t1; fb_part part = { 0, 0, 65536, 65536 }; const int16_t *matrix; size_t memory = 14; fb_raw q;
    memset(&io, 0, sizeof io);
    io.ctx = &f; io.start = start; io.finish = finish; io.tick = tick;
    memset(&o, 0, sizeof o); o.quality = 92; o.software = "Filmback";
    for (i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--memory")) memory = (size_t)atoi(argv[i + 1]);
    w.len = memory ? (uint32_t)(memory << 20) : fb_need();
    w.mem = aligned_alloc(64, ((size_t)w.len + 63) & ~(size_t)63);
    memset(w.mem, 0xA7, w.len);                         /* as on the camera: it holds rubbish */

    if (argc >= 3 && !strcmp(argv[1], "--check")) {
        for (rc = 0, i = 2; i < argc; i++) {
            if (load(argv[i], &film) || fb_film_bake(&film, fb_matrix_r, FB_FULL_W, &tab)) { rc = 1; continue; }
            printf("%-20s %s\n", film.name, film.desc);
        }
        return rc;
    }
    if (argc >= 3 && !strcmp(argv[1], "--info")) {
        for (rc = 0, i = 2; i < argc; i++) if ((f.in = fopen(argv[i], "rb")) != NULL) { rc |= info(&w, &io, argv[i]); fclose(f.in); }
        return rc;
    }
    if (argc >= 4 && !strcmp(argv[1], "--raw")) {
        FILE *out = fopen(argv[3], "wb"); f.in = fopen(argv[2], "rb");
        if (!f.in || !out) return 1;
        rc = unpack(&w, &io, out, argc > 4 && !strcmp(argv[4], "--small"));
        fclose(out); printf("%s: %s\n", argv[2], fb_error(rc));
        return rc;
    }
    if (argc < 4) { fprintf(stderr, "usage: fbdev FILM IN.CR3 OUT.JPG [options]\n"); return 2; }
    for (i = 4; i < argc; i++) {
        const char *n = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(argv[i], "--ev")) o.ev = (int16_t)(atof(n) * 100 + (atof(n) < 0 ? -0.5 : 0.5)), i++;
        else if (!strcmp(argv[i], "--quality")) o.quality = (uint8_t)atoi(n), i++;
        else if (!strcmp(argv[i], "--seed")) o.seed = (uint32_t)atoi(n), i++;
        else if (!strcmp(argv[i], "--wb")) o.wb = n[0] == 'f', i++;
        else if (!strcmp(argv[i], "--phone")) o.size = FB_PHONE;
        else if (!strcmp(argv[i], "--half")) o.size = FB_HALF;
        else if (!strcmp(argv[i], "--third")) o.size = FB_THIRD;
        else if (!strcmp(argv[i], "--auto")) o.auto_ev = 1;
        else if (!strcmp(argv[i], "--no-grain")) o.no_grain = 1;
        else if (!strcmp(argv[i], "--no-glow")) o.no_glow = 1;
        else if (!strcmp(argv[i], "--stamp")) o.stamp = (uint8_t)atoi(n), i++;
        else if (!strcmp(argv[i], "--show") && i + 2 < argc) show_w = atoi(n), show_h = atoi(argv[i + 2]), i += 2;
        else if (!strcmp(argv[i], "--part") && i + 4 < argc) { part.x = atoi(n); part.y = atoi(argv[i + 2]); part.w = atoi(argv[i + 3]); part.h = atoi(argv[i + 4]); i += 4; }
        else if (!strcmp(argv[i], "--no-thumb")) o.no_thumb = 1;
        else if (!strcmp(argv[i], "--note")) o.note = n, i++;
        else if (!strcmp(argv[i], "--by")) o.software = n, i++;
        else if (!strcmp(argv[i], "--memory")) i++;
        else { fprintf(stderr, "fbdev: unknown option %s\n", argv[i]); return 2; }
    }
    if (load(argv[1], &film)) return 1;
    f.in = fopen(argv[2], "rb"); f.out = fopen(argv[3], "wb+");
    if (!f.in || !f.out) { fprintf(stderr, "fbdev: cannot open the files\n"); return 1; }
    rc = fb_raw_open(&w, &io, &q);
    matrix = rc ? NULL : fb_matrix_for(q.model);
    if (!rc && !matrix) { fprintf(stderr, "fbdev: %s is not known, so it gets the EOS R's colors\n", q.model); matrix = fb_matrix_r; }
    if (!rc) rc = fb_film_bake(&film, matrix, fb_print_w(o.size), &tab);
    if (rc) { fprintf(stderr, "fbdev: %s: %s\n", argv[2], fb_error(rc)); remove(argv[3]); return 1; }
    f.calls = 0; t0 = now();
    if (show_w) {
        fb_neg neg = { 0 }; fb_seen seen; fb_pic pic; void *room = malloc(FB_SHOW_ROOM);
        neg.w = q.small.out_w; neg.h = q.small.out_h;
        while (neg.w / 2 >= FB_MAX(show_w, show_h) && !(neg.w & 3) && !(neg.h & 3)) { neg.w /= 2; neg.h /= 2; }
        neg.dots = malloc((size_t)neg.w * neg.h * 4); neg.light = malloc(FB_LIGHT_W * FB_LIGHT_H);
        rc = fb_negative(&w, &io, &q, &neg, 1, &seen);
        t1 = now();
        pic.w = pic.pitch = show_w; pic.h = show_h; pic.at = malloc((size_t)show_w * (size_t)show_h * 4);
        if (!rc) {
            fb_show(&tab, &neg, &seen, &o, &part, &pic, room);
            fprintf(f.out, "P6\n%d %d\n255\n", show_w, show_h);
            for (i = 0; i < show_w * show_h; i++) { const uint32_t v = pic.at[i]; const uint8_t rgb[3] = { (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v }; fwrite(rgb, 1, 3, f.out); }
        }
        printf("%s: %s, %s, from %dx%d, meter %+.2f, %.0f + %.0f ms, %d card calls\n", argv[3], fb_error(rc), film.name, neg.w, neg.h, seen.meter / 100.0, (t1 - t0) * 1000, (now() - t1) * 1000, f.calls);
        free(neg.dots); free(neg.light); free(pic.at); free(room);
    } else {
        rc = fb_develop(&w, &io, &tab, &o, &r);
        printf("%s: %s, stage %d, %s, %.2f MB, black %d, white %d, noise %.1f, ev %+.2f, check %08X, %.2f s, %d card calls\n", argv[3], fb_error(rc), r.stage, film.name,
               r.bytes / 1e6, r.black, r.white, r.noise / 16.0, r.ev / 100.0, r.check, now() - t0, f.calls);
    }
    fclose(f.out); fclose(f.in); free(w.mem);
    if (rc) remove(argv[3]);
    return rc;
}
