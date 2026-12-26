/*
 * cr3.c - reads the front of a Canon CR3: what took the picture and how, and
 * where the packed pictures lie.
 *
 * The file is made of boxes in boxes, as a film from a phone is. What is
 * wanted lies in the first 64 KB, except for the color balance: that stands in a
 * list of notes for each photo, behind the pictures.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

static uint32_t be16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t be32(const uint8_t *p) { return be16(p) << 16 | be16(p + 2); }
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[1] << 8 | p[0]; }
static uint32_t le32(const uint8_t *p) { return le16(p + 2) << 16 | le16(p); }

/* a stretch of memory that nobody reads beyond */
typedef struct { const uint8_t *p; uint32_t n; } span;

static span part(span s, uint32_t at, uint32_t n) { span r = { s.p, 0 }; if (at <= s.n && n <= s.n - at) { r.p = s.p + at; r.n = n; } return r; }
static span rest(span s, uint32_t at) { return part(s, at, at <= s.n ? s.n - at : 0); }

/* The next box in s: its name and what is inside. Moves s on. 0: no more. */
static int box(span *s, uint32_t *name, span *in)
{
    uint32_t n, head = 8;
    if (s->n < 8) return 0;
    n = be32(s->p); *name = be32(s->p + 4);
    if (n == 1) { if (s->n < 16 || be32(s->p + 8)) return 0; n = be32(s->p + 12); head = 16; }
    if (n < head || n > s->n) return 0;
    *in = part(*s, head, n - head);
    *s = rest(*s, n);
    return 1;
}
#define NAME(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

/* ---- lists of tags, as in every photo's EXIF */

/* A tag's values: how many, and where. */
static span tag(span t, uint32_t id, uint32_t *type, uint32_t *count)
{
    static const uint8_t size[13] = { 0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8 }; span none = { t.p, 0 }; uint32_t at, n, i;
    if (t.n < 8 || t.p[0] != 'I' || t.p[1] != 'I' || le16(t.p + 2) != 42) return none;
    at = le32(t.p + 4);
    if (at > t.n || t.n - at < 2) return none;
    n = le16(t.p + at);
    for (i = 0; i < n && at + 2 + 12 * (i + 1) <= t.n; i++) {
        const uint8_t *e = t.p + at + 2 + 12 * i; uint32_t len;
        if (le16(e) != id) continue;
        *type = le16(e + 2); *count = le32(e + 4);
        if (*type > 12 || *count > t.n) return none;
        len = size[*type] * *count;
        return len <= 4 ? part(t, at + 2 + 12 * i + 8, len) : part(t, le32(e + 8), len);
    }
    return none;
}

static uint32_t number(span t, uint32_t id, uint32_t otherwise)
{
    uint32_t type, n; span v = tag(t, id, &type, &n);
    if (type == 3 && v.n >= 2) return le16(v.p);
    return (type == 4 || type == 9) && v.n >= 4 ? le32(v.p) : otherwise;
}

static void ratio(span t, uint32_t id, uint32_t *a, uint32_t *b)
{
    uint32_t type, n; span v = tag(t, id, &type, &n);
    if ((type == 5 || type == 10) && v.n >= 8) { *a = le32(v.p); *b = le32(v.p + 4); }
}

static void text(span t, uint32_t id, char *to, uint32_t room)
{
    uint32_t type, n, i; span v = tag(t, id, &type, &n);
    if (type != 2) return;
    for (i = 0; i + 1 < room && i < v.n && v.p[i] >= 32 && v.p[i] < 127; i++) to[i] = (char)v.p[i];
    while (i && to[i - 1] == ' ') i--;
    to[i] = 0;
}

/* ---- one of the pictures */

static span find(span s, uint32_t name)
{
    span in, none = { s.p, 0 }; uint32_t n;
    while (box(&s, &n, &in)) if (n == name) return in;
    return none;
}

/* Is there a packed raw in this track? Then where, and how. */
static int track(span t, fb_pack *p)
{
    span stbl = find(find(find(t, NAME('m','d','i','a')), NAME('m','i','n','f')), NAME('s','t','b','l')), craw, cmp, size, place, area; uint32_t n;
    craw = find(rest(find(stbl, NAME('s','t','s','d')), 8), NAME('C','R','A','W'));
    cmp = find(rest(craw, 82), NAME('C','M','P','1'));
    size = find(stbl, NAME('s','t','s','z')); place = find(stbl, NAME('c','o','6','4'));
    if (cmp.n < 32 || size.n < 12 || place.n < 16) return 0;
    if (be16(cmp.p + 4) != 0x100 || cmp.p[25] >> 4 != 4 || cmp.p[26] >> 4) return 0;     /* newer cameras pack differently */
    if (be32(cmp.p + 8) > 16384 || be32(cmp.p + 12) > 16384 || be32(cmp.p + 16) > 16384 || be32(cmp.p + 20) > 16384 || !be32(cmp.p + 16)) return 0;
    memset(p, 0, sizeof *p);
    p->w = (uint16_t)be32(cmp.p + 8); p->h = (uint16_t)be32(cmp.p + 12);
    p->tile_w = (uint16_t)be32(cmp.p + 16); p->tile_h = (uint16_t)be32(cmp.p + 20);
    p->bits = cmp.p[24]; p->cfa = cmp.p[25] & 15; p->levels = cmp.p[26] & 15;
    p->head = be32(cmp.p + 28);
    if (be32(place.p + 8)) return 0;                /* beyond 4 GB */
    p->at = be32(place.p + 12);
    p->len = be32(size.p + 4) ? be32(size.p + 4) : size.n >= 16 ? be32(size.p + 12) : 0;
    /* which part of it is the photo */
    area = find(rest(find(rest(craw, 82), NAME('C','D','I','1')), 4), NAME('I','A','D','1'));
    p->out_w = p->w & ~1; p->out_h = p->h & ~1;
    n = area.n / 2;
    if (n >= 16) {
        const uint8_t *a = area.p + 16; uint32_t l = be16(a), t, r, b;
        /* a full raw has two numbers more in front than a small one */
        l = be16(a); t = be16(a + 2); r = be16(a + 4); b = be16(a + 6);
        if (r > l && b > t && r < p->w && b < p->h) {
            p->left = (uint16_t)l; p->top = (uint16_t)t; p->out_w = (uint16_t)((r - l + 1) & ~1u); p->out_h = (uint16_t)((b - t + 1) & ~1u);
        }
    }
    return p->len > p->head && p->w >= 64 && p->h >= 64;
}

static int fetch(const fb_io *io, uint8_t *buf, uint32_t off, uint32_t len, uint32_t least)
{
    fb_job j;
    memset(&j, 0, sizeof j);
    j.file = FB_FILE_RAW; j.buf = buf; j.off = off; j.len = len;
    io->start(io->ctx, &j); io->finish(io->ctx, &j);
    return j.got >= (int32_t)least ? j.got : -1;
}

/* The notes for this photo: Canon's list with the color balance in it. */
static void notes(span s, fb_raw *r)
{
    while (s.n >= 12) {
        uint32_t n = le32(s.p), kind = le16(s.p + 4), type, count, i, k; span in, t, v;
        if (n < 12 || n > s.n) return;
        in = part(s, 12, n - 12); s = rest(s, n);
        if (kind < 7 || kind > 9) continue;
        for (; in.n >= 8 && le32(in.p) >= 8 && le32(in.p) <= in.n; in = rest(in, le32(in.p))) {
            if (le32(in.p + 4) != 0x927C) continue;
            t = part(in, 8, le32(in.p) - 8);
            v = tag(t, 0x4001, &type, &count);
            if (type != 3 || v.n < 1600) continue;
            /* These lists come in versions. The one of the R and its like, 16 to 19, is known. */
            k = le16(v.p);
            if (k < 16 || k > 19) continue;
#define W(i) (uint16_t)le16(v.p + 2 * (i))
            for (i = 0; i < 4; i++) {
                r->wb[i] = W(71 + i);
                for (k = 0; k < 6; k++) r->wb_set[k][i] = W((k < 5 ? 136 + 5 * k : 166) + i);
            }
            r->black = (uint16_t)((W(329) + W(330) + W(331) + W(332) + 2) / 4);
            r->white = W(797);
#undef W
            if (r->black < 64 || r->black > 4096 || r->white < 8000 || r->white > 16383) r->black = r->white = 0;
        }
    }
}

int fb_raw_open(const fb_work *w, const fb_io *io, fb_raw *r)
{
    enum { FRONT = 65536, MOST = 131072 };
    static const uint8_t canon[16] = { 0x85, 0xC0, 0xB6, 0x87, 0x82, 0x0F, 0x11, 0xE0, 0x81, 0x11, 0xF4, 0xCE, 0x46, 0x2B, 0x6A, 0x48 };
    uint8_t *buf = w->mem; span file, moov, s, in, exif = { buf, 0 }, main = { buf, 0 }, maker = { buf, 0 }; uint32_t name, at = 0, len = 0; int got, i; fb_pack p;

    memset(r, 0, sizeof *r);
    if (w->len < MOST) return FB_E_MEMORY;
    got = fetch(io, buf, 0, FRONT, 32);
    if (got < 0) return FB_E_READ;
    if (be32(buf + 4) != NAME('f','t','y','p') || be32(buf + 8) != NAME('c','r','x',' ')) return FB_E_NOTRAW;
    len = be32(buf);
    if (len > 64 || got < (int)len + 8 || be32(buf + len + 4) != NAME('m','o','o','v')) return FB_E_NOTRAW;
    len += be32(buf + len);
    if (len > MOST) return FB_E_LAYOUT;
    if (len > (uint32_t)got) {
        if (got < FRONT || fetch(io, buf + FRONT, FRONT, (len - FRONT + 511) & ~511u, len - FRONT) < 0) return FB_E_READ;
    }
    file.p = buf; file.n = len;
    moov = rest(file, be32(buf) + 8);
    for (s = moov; box(&s, &name, &in); ) {
        if (name == NAME('u','u','i','d') && in.n > 16 && !memcmp(in.p, canon, 16)) {
            span u = rest(in, 16);
            while (box(&u, &name, &in)) {
                if (name == NAME('C','M','T','1')) main = in;
                if (name == NAME('C','M','T','2')) exif = in;
                if (name == NAME('C','M','T','3')) maker = in;
            }
        } else if (name == NAME('t','r','a','k')) {
            span stbl = find(find(find(in, NAME('m','d','i','a')), NAME('m','i','n','f')), NAME('s','t','b','l'));
            if (track(in, &p)) {
                /* One small raw and one large; with Dual Pixel RAW a second large one, which is not wanted. */
                fb_pack *to = p.w > 2048 ? &r->full : &r->small;
                if (!to->w) *to = p;
            } else if (find(rest(find(stbl, NAME('s','t','s','d')), 8), NAME('C','T','M','D')).n) {
                span size = find(stbl, NAME('s','t','s','z')), place = find(stbl, NAME('c','o','6','4'));
                if (size.n >= 12 && place.n >= 16 && !be32(place.p + 8)) { at = be32(place.p + 12); i = (int)be32(size.p + 4); r->flash = 0; p.len = i ? (uint32_t)i : size.n >= 16 ? be32(size.p + 12) : 0; len = p.len; }
            }
        }
    }
    text(main, 0x10F, r->make, sizeof r->make); text(main, 0x110, r->model, sizeof r->model); text(main, 0x132, r->date, sizeof r->date);
    r->orientation = (uint16_t)number(main, 0x112, 1);
    if (r->orientation < 1 || r->orientation > 8) r->orientation = 1;
    text(exif, 0x9003, r->date, sizeof r->date);
    ratio(exif, 0x829A, &r->exp_n, &r->exp_d); ratio(exif, 0x829D, &r->fnum_n, &r->fnum_d); ratio(exif, 0x920A, &r->focal_n, &r->focal_d);
    { uint32_t a = 0, b = 0; ratio(exif, 0x9204, &a, &b); r->bias_n = (int32_t)a; r->bias_d = (int32_t)b; }
    i = (int)number(exif, 0x8827, 0);
    if (i == 65535) i = (int)number(exif, 0x8832, 65535);
    r->iso = (uint16_t)FB_MIN(i, 65535);
    r->program = (uint16_t)number(exif, 0x8822, 0); r->metering = (uint16_t)number(exif, 0x9207, 0); r->flash = (uint16_t)number(exif, 0x9209, 0);
    (void)maker;
    r->base = FB_BASE;
    if (!r->full.w && !r->small.w) return FB_E_LAYOUT;

    if (at && len > 64 && len <= MOST) {
        uint32_t skip = at & 511; int want = (int)(skip + len);
        if (want <= MOST) {
            got = fetch(io, buf, at - skip, (uint32_t)want, (uint32_t)want);
            if (got >= want) { s.p = buf + skip; s.n = len; notes(s, r); }
        }
    }
    return FB_OK;
}
