/*
 * rolls.c - which photos are on which roll.
 *
 * Nothing of Filmback's runs while you shoot. A roll only remembers after which photo
 * it was loaded; its frames are the raws that come after that one on the card, up to
 * the roll's length. Whatever comes after a full roll is on the next one, which has
 * the same film. All of that is worked out here, from the card.
 *
 * A photo is a number: that of its folder x 10000, and its own. So photos are in the
 * order they were taken in. The four letters in front of the number are the ones that
 * the camera's owner has chosen, or _MG_ and the like; they can change at any time, so
 * the list has them in its upper 8 bits.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

uint32_t *photo;
int photos, jpeg_only;
volatile int looks, taken;

#define KEY(folder, number) ((uint32_t)(folder) * 10000u + (uint32_t)(number))
#define FOLDER(key) ((int)((key) / 10000u))
#define NUMBER(key) ((int)((key) % 10000u))
#define BARE(v) ((v) & 0xFFFFFF)

#define FOLDERS 40
static struct { int16_t number; char name[9]; } folder[FOLDERS];
static int folders;
static char prefix[16][5];              /* what stands before the numbers */
static int prefixes;

typedef struct { uint32_t *list, *jpeg, since; uint16_t *mark; int n, jpegs, where, lost; } look;
#define JPEGS 1000

static int digits(const char *s, int n)
{
    int v = 0;
    while (n--) { if (*s < '0' || *s > '9') return -1; v = v * 10 + *s++ - '0'; }
    return v;
}

static int each_folder(void *ctx, const f_entry *f)
{
    int n;
    (void)ctx;
    /* Prints of a roll that nobody remembers: FILMBACK was deleted and copied to the card anew. A new roll
     * never goes into the same folder, or its prints and theirs would get mixed up. */
    if (f->folder && len(f->name) == 8 && !memcmp(f->name, "ROLL", 4) && (n = digits(f->name + 4, 4)) >= st.next_number && n < 9999) { st.next_number = (uint16_t)(n + 1); changed(); }
    if (!f->folder || len(f->name) != 8 || (n = digits(f->name, 3)) < 100 || folders == FOLDERS) return 1;
    folder[folders].number = (int16_t)n;
    copy(folder[folders].name, f->name, 9);
    folders++;
    return 1;
}

static int which_prefix(const char *s)
{
    char p[5]; int i;
    copy(p, s, 5);
    for (i = 0; i < prefixes; i++) if (same(prefix[i], p)) return i;
    if (prefixes == COUNT(prefix)) return -1;
    copy(prefix[prefixes], p, 5);
    return prefixes++;
}

static int each_file(void *ctx, const f_entry *f)
{
    look *l = ctx; const char *s = f->name; int n, p; uint32_t key;
    if (f->folder || len(s) != 12 || (n = digits(s + 4, 4)) < 1) return 1;
    key = KEY(l->where, n);
    if (!compare(s + 8, ".CR3")) {
        if ((p = which_prefix(s)) < 0 || l->n == PHOTOS) { l->lost++; return 1; }
        l->mark[l->n] = (uint16_t)(f->size ^ f->size >> 16 ^ f->stamp ^ f->stamp >> 16);
        l->list[l->n++] = key | (uint32_t)p << 24;
    } else if (!compare(s + 8, ".JPG") && key > l->since && l->jpegs < JPEGS) l->jpeg[l->jpegs++] = key;
    return !maker_tick();
}

static void in_order(uint32_t *a, uint16_t *b, int n)
{
    int gap, i, k;
    for (gap = 1; gap < n / 3; gap = gap * 3 + 1) { }
    for (; gap > 0; gap /= 3)
        for (i = gap; i < n; i++) {
            const uint32_t x = a[i]; const uint16_t y = b[i];
            for (k = i; k >= gap && BARE(a[k - gap]) > BARE(x); k -= gap) { a[k] = a[k - gap]; b[k] = b[k - gap]; }
            a[k] = x; b[k] = y;
        }
}

static uint16_t *marks_are;
uint32_t photo_mark(uint32_t key) { const int at = photo_after(key); return at && BARE(photo[at - 1]) == key ? marks_are[at - 1] : 0; }

int photo_after(uint32_t key)
{
    int a = 0, b = photos;
    while (a < b) { const int m = (a + b) / 2; if (BARE(photo[m]) > key) b = m; else a = m + 1; }
    return a;
}

static uint32_t by_camera(void) { return KEY(cam_folder(), cam_number()); }

uint32_t photo_newest(void)
{
    const uint32_t a = by_camera(), b = photos ? BARE(photo[photos - 1]) : 0;
    return MAX(a, b);
}

/* What the camera counted while Filmback wasn't there to look. It counts for all cards, so
 * this can be too many; the next look at the card puts it right. */
void rolls_start(void)
{
    int n = cam_number() - NUMBER(st.set.last);
    if (n < 0) n += 9999;               /* 9999 is followed by 1 */
    taken = st.set.last && n <= 200 ? n : 0;
}

static void looked_at(uint32_t last) { if (st.set.last != last) { st.set.last = last; changed(); } }

int frame_now(int *of)
{
    roll r; int n;
    if (!roll_get(0, &r)) return 0;
    n = r.frames + taken; *of = r.length;
    return r.length && n > r.length ? (n - 1) % r.length + 1 : n;       /* after a full roll comes one with the same film */
}

int roll_photos(const roll *r, int *first)
{
    int n;
    *first = photo_after(r->from);
    n = (r->is == ROLL_LOADED ? photos : photo_after(r->to)) - *first;
    return r->length ? MIN(n, r->length) : n;
}

int frames_of(const roll *r)
{
    const int n = r->frames + (r->is == ROLL_LOADED ? taken : 0);
    return r->length ? MIN(n, r->length) : n;
}

/* Full rolls make way for the next. Nobody else runs meanwhile: somebody could just load a film. */
static void settle(void)
{
    const unsigned was = lock(); roll r;
    while (roll_get(0, &r)) {
        const int at = photo_after(r.from), n = photos - at; roll next;
        if (!r.length || n < r.length || rolls_that_are(ROLL_WAITING) >= ROLLS - 2) {
            if (r.frames != n) { r.frames = (uint16_t)n; roll_put(&r); }
            break;
        }
        r.frames = r.length; r.to = BARE(photo[at + r.length - 1]); r.is = ROLL_WAITING; r.day = (uint16_t)cam_today();
        next = r;
        next.is = ROLL_LOADED; next.from = r.to; next.to = next.done = 0; next.ev = 0; next.again = 0;
        next.frames = next.prints = next.failed = 0; next.seconds = 0;
        if (r.done >= r.to) r.is = ROLL_DONE;       /* every one of them was printed before it was full */
        roll_put(&r);
        if (!roll_add(&next)) break;
        note("roll %d is full; roll %d goes on after %d-%04d", r.number, next.number, FOLDER(r.to), NUMBER(r.to));
    }
    unlock(was);
}

void rolls_look(uint32_t *list, uint32_t *room)
{
    const int before = taken; const uint32_t t = now(), last = by_camera(); int i; look l; roll r; unsigned was;
    memset(&l, 0, sizeof l);
    l.list = list; l.mark = marks_are = (uint16_t *)(void *)(list + PHOTOS); l.jpeg = room; l.since = roll_get(0, &r) ? r.from : ~0u;
    folders = prefixes = 0;
    f_list(PHOTOS_IN, each_folder, NULL);
    for (i = 0; i < folders && !stopping; i++) {
        char path[24];
        put(path, sizeof path, PHOTOS_IN "/%s", folder[i].name);
        l.where = folder[i].number;
        f_list(path, each_file, &l);
    }
    if (stopping) return;               /* half a look is worse than none */
    in_order(list, l.mark, l.n);
    was = lock();
    photo = list; photos = l.n; taken = MAX(taken - before, 0);
    unlock(was);
    /* JPEGs after the last raw: the camera isn't saving raws any more */
    for (i = jpeg_only = 0; i < l.jpegs; i++) jpeg_only += !photos || l.jpeg[i] > BARE(photo[photos - 1]);
    if (photos) copy(st.set.prefix, prefix[photo[photos - 1] >> 24], 5);
    st.looked = (uint16_t)photos;
    looked_at(last);
    settle();
    looks++; news++;
    if (looks == 1 || st.set.detail) note("%d raws in %d folders, %d ms; %d taken since the last look", photos, folders, (int)(now() - t), before);
    if (l.lost) note("%d raws were too many", l.lost);
}

/* ------------------------------------------------------------- where files are */

static const char *folder_name(int n)
{
    static char made_up[9]; char letters[5]; int i;
    for (i = 0; i < folders; i++) if (folder[i].number == n) return folder[i].name;
    cam_names(made_up, letters);        /* the card hasn't been read yet */
    if (digits(made_up, 3) != n) put(made_up, sizeof made_up, "%dEOS_R", n);
    return made_up;
}

void photo_name(uint32_t key, char *out)
{
    const int at = photo_after(key); const char *p = st.set.prefix[0] ? st.set.prefix : "IMG_";
    if (at && BARE(photo[at - 1]) == key) p = prefix[photo[at - 1] >> 24];
    put(out, 9, "%s%04d", p, NUMBER(key));
}

void photo_tag(uint32_t key, char *out) { put(out, 12, "%d-%04d", FOLDER(key), NUMBER(key)); }

void photo_path(uint32_t key, char *out)
{
    char n[9];
    photo_name(key, n);
    put(out, PATH, PHOTOS_IN "/%s/%s.CR3", folder_name(FOLDER(key)), n);
}

void newest_look(void)
{
    const uint32_t key = by_camera(); char is[9], letters[5], path[PATH]; int i, raw = 0, jpeg = 0;
    cam_names(is, letters);
    for (i = 0; i < 2 && letters[0] && !raw && !jpeg; i++) {
        if (i) letters[0] = '_';        /* that is what it is in Adobe RGB */
        put(path, sizeof path, PHOTOS_IN "/%s/%s%04d.CR3", folder_name(FOLDER(key)), letters, NUMBER(key));
        raw = f_size(path) > 0;
        copy(path + len(path) - 4, ".JPG", 5);
        jpeg = !raw && f_size(path) > 0;
    }
    if (raw) jpeg_only = 0; else if (jpeg) jpeg_only = MAX(jpeg_only, 1);
}

/* A roll's own folder. Its name is not one the camera takes for its own, so the
 * numbering of your photos stays as it is; and it is in DCIM, where programs that
 * import photos look.
 *
 * In there a print has a name of its own, so that it can lie in one folder with the
 * camera's JPEG: IMG_0042 becomes FB_0042, on a second film FB2_0042, and so on. Eight
 * letters at most, as on every Filmback. Beside its raw it keeps the raw's name, or
 * Canon's app would not send it. */
void print_path(const roll *r, uint32_t key, int beside, char *out)
{
    static const char nth[] = "23456789ACDEGHJKLMNPQRSTUVWXYZ";
    const int at = photo_after(r->from), older = beside ? 0 : MIN(roll_older(r, key), (int)sizeof nth - 1); char n[9];
    photo_name(key, n);
    if (beside) { put(out, PATH, PHOTOS_IN "/%s/%s.JPG", folder_name(FOLDER(key)), n); return; }
    /* a roll that runs on into another folder could have a number twice */
    if (at < photos && FOLDER(BARE(photo[at])) != FOLDER(key)) put(n, sizeof n, "%d%c%04d", FOLDER(key), 'F' + MIN(older, 20), NUMBER(key));
    else if (older) put(n, sizeof n, "FB%c_%04d", nth[older - 1], NUMBER(key));
    else put(n, sizeof n, "FB_%04d", NUMBER(key));
    put(out, PATH, PHOTOS_IN "/ROLL%04d/%s.JPG", r->number, n);
}

/* ------------------------------------------------------------- film goes in and out */

static void film_in(roll *r, const char *file)
{
    const int f = film_find(file);
    copy(r->file, file, FILE_NAME);
    if (f < 0) { copy(r->name, file, FB_NAME_MAX); return; }
    copy(r->name, film[f].name, FB_NAME_MAX);
    memcpy(r->accent, film[f].accent, 3); r->kind = film[f].kind;
}

void roll_end(void)
{
    roll r;
    if (!roll_get(0, &r) || !frames_of(&r)) return;
    r.is = ROLL_WAITING; r.frames = (uint16_t)frames_of(&r); r.to = photo_newest(); r.day = (uint16_t)cam_today();
    if (r.done >= r.to) r.is = ROLL_DONE;
    roll_put(&r);
}

int roll_load(const char *file, int length)
{
    roll r;
    st.set.length = (uint8_t)length;
    if (roll_get(0, &r) && !frames_of(&r)) {        /* nothing on it yet: another film for the same roll */
        film_in(&r, file); r.length = (uint8_t)length; r.from = photo_newest(); r.day = (uint16_t)cam_today();
        roll_put(&r);
        looked_at(by_camera());
        return r.number;
    }
    roll_end();
    memset(&r, 0, sizeof r);
    r.is = ROLL_LOADED; r.length = (uint8_t)length; r.from = photo_newest(); r.day = (uint16_t)cam_today();
    film_in(&r, file);
    if (!roll_add(&r)) { note("too many rolls wait"); return 0; }
    taken = 0; looked_at(by_camera());
    note("roll %d: %s, %d frames, after %d-%04d", r.number, r.file, r.length, FOLDER(r.from), NUMBER(r.from));
    return r.number;
}

int roll_again(const roll *old, const char *file)
{
    roll r = *old;
    r.is = ROLL_WAITING; r.again = 1; r.ev = 0; r.prints = r.failed = 0; r.done = 0; r.seconds = 0; r.day = (uint16_t)cam_today();
    film_in(&r, file);
    return roll_add(&r) ? r.number : 0;
}

void roll_film(const roll *old, const char *file)
{
    roll r = *old;
    if (r.is == ROLL_DONE) return;
    film_in(&r, file);
    roll_put(&r);
}
