/*
 * mkpack.c - what would take the camera long, made ready on a computer.
 *
 *     mkpack FILMS OUT.PAK             the tables and the cartridges of all recipes in a folder
 *     mkpack --sample IN.CR3 OUT.NEG   the photo that a card without photos shows
 *
 * The camera can make each of them itself, with the same code and to the same bits; a
 * film takes it more than half a second, and a large cartridge about one. So it only
 * does that for films that you have put on the card yourself.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app/app.h"

#include <stdio.h>
#include <stdlib.h>

typedef struct { FILE *in; } files_;
static void start(void *ctx, fb_job *j) { FILE *f = ((files_ *)ctx)->in; j->got = fseek(f, (long)j->off, SEEK_SET) ? -1 : (int32_t)fread(j->buf, 1, j->len, f); }
static void finish(void *ctx, fb_job *j) { (void)ctx; (void)j; }
static int  tick(void *ctx, int done, int total) { (void)ctx; (void)done; (void)total; return 0; }

static int sample(const char *in, const char *out)
{
    files_ f; fb_io io; fb_work w; fb_raw raw; fb_neg n; fb_seen seen; sample_head h; const int dots = 1620 / SAMPLE_STEP * (1080 / SAMPLE_STEP); uint8_t *b = calloc(1, (size_t)(64 + dots * 4 + FB_LIGHT_W * FB_LIGHT_H)); FILE *o; int rc;
    f.in = fopen(in, "rb"); io.ctx = &f; io.start = start; io.finish = finish; io.tick = tick;
    if (!f.in) { fprintf(stderr, "mkpack: cannot read %s\n", in); return 1; }
    w.len = 14 << 20; w.mem = aligned_alloc(64, w.len);
    memset(&n, 0, sizeof n); n.w = SAMPLE_STEP; n.dots = (fb_dot *)(void *)(b + 64); n.light = b + 64 + dots * 4;
    rc = fb_negative(&w, &io, &raw, &n, 1, &seen);
    if (rc) { fprintf(stderr, "mkpack: %s: %s\n", in, fb_error(rc)); return 1; }
    memset(&h, 0, sizeof h); h.magic = SAMPLE_MAGIC; h.w = n.w; h.h = n.h; h.seen = seen;
    memcpy(b, &h, sizeof h);
    o = fopen(out, "wb");
    if (!o || fwrite(b, 1, (size_t)(64 + dots * 4 + FB_LIGHT_W * FB_LIGHT_H), o) != (size_t)(64 + dots * 4 + FB_LIGHT_W * FB_LIGHT_H) || fclose(o)) { fprintf(stderr, "mkpack: cannot write %s\n", out); return 1; }
    return 0;
}

static char *slurp(const char *path, uint32_t *n)
{
    FILE *f = fopen(path, "rb"); char *b = malloc(65536);
    *n = 0;
    if (!f) return NULL;
    *n = (uint32_t)fread(b, 1, 65535, f); b[*n] = 0; fclose(f);
    return b;
}

static void even(FILE *o) { while (ftell(o) & 511) fputc(0, o); }

int main(int argc, char **argv)
{
    static fb_film f[FILMS]; static fb_tables t; static const int width[2] = { 720, PAGE_W }; pack_head h; FILE *o; int n = 0, i, s, k, line; char path[1024], *text, *q; uint32_t len;
    if (argc == 4 && !strcmp(argv[1], "--sample")) return sample(argv[2], argv[3]);
    if (argc != 3) { fprintf(stderr, "usage: mkpack FILMS OUT.PAK, or mkpack --sample IN.CR3 OUT.NEG\n"); return 2; }
    memset(&h, 0, sizeof h);
    snprintf(path, sizeof path, "%s/ORDER.TXT", argv[1]);
    if (!(text = slurp(path, &len))) { fprintf(stderr, "mkpack: no %s\n", path); return 1; }
    for (q = strtok(text, "\r\n"); q && n < FILMS; q = strtok(NULL, "\r\n")) {
        char *b; uint32_t size; int rc;
        snprintf(path, sizeof path, "%s/%s", argv[1], q);
        b = slurp(path, &size);
        rc = b ? fb_film_parse(b, size, &f[n], &line) : FB_E_READ;
        if (rc) { fprintf(stderr, "mkpack: %s: %s\n", path, fb_error(rc)); return 1; }
        if (f[n].bw) f[n].kind = FB_BW;         /* as films.c has it */
        h.check[n++] = crc32(b, size);
        free(b);
    }
    h.magic = PACK_MAGIC; h.bake = PACK_BAKE; h.count = (uint32_t)n; h.table_size = sizeof(fb_tables);
    if (!(o = fopen(argv[2], "wb"))) { fprintf(stderr, "mkpack: cannot write %s\n", argv[2]); return 1; }
    fwrite(&h, sizeof h, 1, o); even(o);
    h.tables_at = (uint32_t)ftell(o);
    for (i = 0; i < n; i++) { memset(&t, 0, sizeof t); if (fb_film_bake(&f[i], fb_matrix_r, PACK_FULL, &t)) return 1; fwrite(&t, sizeof t, 1, o); }
    for (s = 0; s < 2; s++) for (k = CANS - 1; k >= 0; k--) {
        static uint32_t page_px[PAGE_W * PAGE_H]; can_place c; uint32_t *px; void *room; int high;
        d_page(page_px, width[s], width[s], s ? PAGE_H : 480);
        high = d_dots(can_units[k]);
        can_size(high, &c); px = malloc((size_t)(c.w * c.h) * 4); room = malloc(can_room(high));
        even(o);
        h.cans_at[s][k] = (uint32_t)ftell(o); h.can_size[s][k] = (uint32_t)(c.w * c.h * 4);
        for (i = 0; i < n; i++) { memset(px, 0, (size_t)(c.w * c.h) * 4); if (can_draw(&f[i], high, px, room)) return 1; fwrite(px, 4, (size_t)(c.w * c.h), o); }
        free(px); free(room);
    }
    h.mine = crc32(&h, offsetof(pack_head, mine));
    rewind(o); fwrite(&h, sizeof h, 1, o);
    if (ferror(o) || fclose(o)) { fprintf(stderr, "mkpack: cannot write %s\n", argv[2]); return 1; }
    printf("%d films\n", n);
    return 0;
}
