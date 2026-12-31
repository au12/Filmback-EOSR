/*
 * app.h - what the parts of Filmback offer each other.
 *
 *     sys.h       what the camera does for it
 *     lib.c       text and numbers
 *     card.c      whole files
 *     state.c     settings and rolls, kept on the card
 *     marks.c     what the contact sheet says about a photo
 *     rolls.c     which raws belong to which roll
 *     films.c     the film recipes on the card
 *     cache.c     pictures, cartridges and film tables in the memory Canon lends
 *     warm.c      the first page's pictures, for the next time
 *     maker.c     makes them, in the order the page wants them, and all else that takes a while
 *     lab.c       develops
 *     draw.c      letters, boxes, film, pictures
 *     can.c       film cartridges
 *     ui.c        pages, buttons, touch
 *     pages/      one file for each page, and start.c, the picture before the first one
 *     report.c    the log, and the report for finding faults
 *
 * There are two sides to it. The page draws and answers buttons, and never waits for the
 * card. The maker does everything slow, and lets the page go first whenever it rests. They
 * never run at the same time, so what one of them does the other one finds done. Neither is
 * there while Filmback is closed.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FB_APP_H
#define FB_APP_H

#include "sys.h"
#include "draw.h"
#include "can.h"

#include <stdarg.h>
#include <stddef.h>
#include <string.h>

#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define ABS(a) ((a) < 0 ? -(a) : (a))

#ifndef VERSION
#define VERSION "0"
#endif
#define OUR    CARD "FILMBACK"
#define PHOTOS_IN CARD "DCIM"

/* ---- lib.c */
int   put(char *out, int room, const char *f, ...) __attribute__((format(printf, 3, 4)));   /* %s %d %u %x %c, widths, zeros */
int   put_list(char *out, int room, const char *f, va_list ap);
int   len(const char *s);
int   same(const char *a, const char *b);
int   compare(const char *a, const char *b);        /* by the alphabet, whatever the case: <0, 0, >0 */
void  copy(char *to, const char *s, int room);
uint32_t crc32(const void *p, uint32_t n);
/* ---- card.c */
int   file_read(const char *path, void *to, uint32_t room);         /* bytes read, -1: no such file, or trouble */
int   file_write(const char *path, const void *p, uint32_t n);      /* 1: it is on the card */
/* What must never be lost is kept in two files, NAME1.DAT and NAME2.DAT, that are written in turn. Whatever happens in
 * the middle of writing one, the other still holds what was before that. */
typedef struct { uint32_t magic, version, count, size, check; } keep_head;          /* comes before it, in memory as well */
typedef struct { const char *name; uint32_t magic, version, count, failed; volatile int unsaved; int known, tried; } keeper;
int   keep_load(keeper *k, keep_head *box, uint32_t room);          /* how many bytes were kept. 0: nothing yet, -1: they can't be read now. Then nothing is saved */
int   keep_save(keeper *k, keep_head *box, uint32_t size);          /* 1: it is on the card */
int   keep_due(const keeper *k);                                    /* there is something to save, and it is worth trying */

/* ---- state.c */
#define FILE_NAME 25                    /* of a film: up to 24 letters    */
enum { ROLL_LOADED = 1, ROLL_WAITING, ROLL_DONE };
typedef struct {
    uint16_t number;                    /* 0: this slot is empty          */
    uint8_t  is, length;                /* ROLL_...; frames, 0: no limit  */
    int8_t   ev;                        /* all of it lighter or darker, in thirds of a stop */
    uint8_t  again;                     /* 1: photos of an older roll, printed on another film */
    uint8_t  accent[3], kind;           /* of its film, so that nothing has to be read to show it */
    char     file[FILE_NAME];           /* of the film's recipe           */
    char     name[FB_NAME_MAX];         /* and what the film is called    */
    uint16_t frames, prints, failed;
    uint16_t day;                       /* when it was loaded, filled or printed; see cam_today() */
    uint32_t from, to;                  /* photos after from, up to and with to; see rolls.c */
    uint32_t done;                      /* developed up to here           */
    uint32_t seconds;                   /* it took                        */
} roll;
#define ROLLS 48

enum { FULL_DEVELOPS, FULL_SAYS, FULL_NOTHING };
enum { BOTH, ONLY_GRAIN, ONLY_GLOW, NEITHER };
typedef struct {
    uint8_t size;                       /* of a print: FB_FULL ...        */
    uint8_t wb;                         /* 0 the camera's, 1 the film's   */
    uint8_t even;                       /* 1: even out the brightness     */
    uint8_t effects;                    /* grain and glow: BOTH ...       */
    uint8_t date;                       /* in the corner: 0 none, 1..3 which kind */
    uint8_t beside;                     /* 1: prints go beside the raws   */
    uint8_t full;                       /* a roll is full: FULL_...       */
    uint8_t no_count;                   /* 1: nothing on the screen after a photo */
    uint8_t no_picture;                 /* 1: no start picture            */
    uint8_t length;                     /* the last roll's                */
    uint8_t sharp;                      /* 1: pages with 1024 x 682 dots; see ml/ */
    uint8_t at_work;                    /* 1: a roll is being developed. Still 1 after switching on: it was cut off. 2: a photo came first, it goes on */
    uint8_t cut;                        /* how many times in a row that happened */
    uint8_t stayed;                     /* most minutes developed in one go without falling asleep */
    uint8_t fault;                      /* the last photo that couldn't be developed: why ... */
    uint8_t detail;                     /* 1: a detailed log              */
    uint32_t fault_key;                 /* ... and which                  */
    uint32_t last;                      /* the last photo when the card was looked at, as the camera counts */
    uint16_t ms[2];                     /* what a print took, 1/10 s: full size, phone size */
    uint32_t job_one;                   /* at_work: only this photo, if not 0 */
    uint16_t job_roll;                  /* ... of this roll; 0: all that wait */
    char     prefix[5];                 /* what the names of your photos begin with */
    uint8_t  spare1;
    uint16_t ms_half;                   /* what a print took at half size */
    uint8_t  spare[18];
} settings;
_Static_assert(sizeof(settings) == 60 && offsetof(settings, ms_half) == 40, "old state files have to fit");

typedef struct {
    settings set;
    uint16_t next_number;
    uint16_t looked;                    /* raws on the card, the last time */
    roll     r[ROLLS];                  /* newest first                   */
} state;
extern state st;
int   state_load(void);                 /* 1: it is known since now     */
void  changed(void);                    /* the maker saves it at its next chance */
int   state_save(void);                 /* now, if there is something to save */
int   state_unsaved(void);
int   roll_get(int number, roll *out);  /* a copy. 0: the loaded one. Returns 0 if there is none */
void  roll_put(const roll *r);          /* the copy, changed              */
int   roll_add(roll *r);                /* gives it a number. 0: the list is full of unfinished rolls */
int   rolls_that_are(int is);           /* how many                       */
int   roll_older(const roll *r, uint32_t key);        /* how many older ones have this photo too */

/* ---- marks.c */
#define EV_MOST 6                       /* thirds of a stop, either way   */
int   mark_ev(uint32_t key);            /* lighter or darker              */
int   mark_out(uint32_t key);           /* no print of this one           */
int   mark_printed(uint32_t key);       /* by itself, before its roll     */
void  mark_set(uint32_t key, int ev, int out, int printed);
void  marks_load(void);
void  marks_save(void);                 /* if there is something new      */
int   marks_unsaved(void);

/* ---- rolls.c */
#define PHOTOS 12000
extern uint32_t *photo;                 /* every raw on the card, in order */
extern int      photos;
extern volatile int looks;              /* how often the card has been read since Filmback opened */
extern volatile int taken;              /* photos since the last look at the card */
extern int      jpeg_only;              /* photos after the newest raw that are JPEG only */
void  rolls_look(uint32_t *list, uint32_t *room);   /* reads the card's folders. list: PHOTOS of them, and as many half words */
uint32_t photo_mark(uint32_t key);      /* tells it from another raw of the same name; from its size and time */
uint32_t photo_newest(void);            /* the last one taken, as the camera counts */
int   photo_after(uint32_t key);        /* index of the first one after   */
void  rolls_start(void);                /* once, when the camera knows its last photo's number: photos since the last look */
int   frame_now(int *of);               /* which frame of the roll the last photo is. 0: no film */
void  newest_look(void);                /* is the last photo a raw? Sets jpeg_only. Needs no list */
int   roll_photos(const roll *r, int *first);       /* how many there are, and where in photo[] */
int   frames_of(const roll *r);         /* the same, also before the card has been read */
void  photo_name(uint32_t key, char *out);          /* 1X5A0736           */
void  photo_path(uint32_t key, char *out);          /* B:/DCIM/100EOS_R/1X5A0736.CR3 */
void  photo_tag(uint32_t key, char *out);           /* 100-0736, for the log: 12 letters of room */
#define PATH 56
void  print_path(const roll *r, uint32_t key, int beside, char *out);
int   roll_load(const char *file, int length);      /* a new roll, after the last photo. 0: too many wait */
void  roll_end(void);                   /* the loaded one is over, if it has frames. Nothing is loaded then */
int   roll_again(const roll *r, const char *file);  /* its photos once more, on this film. Its number */
void  roll_film(const roll *r, const char *file);   /* another film for it, before it is developed */

/* ---- films.c */
#define FILMS 56
typedef struct {
    char     file[FILE_NAME], name[FB_NAME_MAX], maker[FB_NAME_MAX], desc[FB_DESC_MAX], words[FB_WORDS_MAX];
    uint8_t  accent[3], accent2[3], accent3[3], label, kind, glow;
    int8_t   packed;                    /* its place among those that are ready; -1: made here when it is needed */
    uint16_t iso;
    uint32_t size, stamp;               /* its file, as the card lists it */
} film_card;
extern film_card film[FILMS];
extern int films;
void  films_ready(void);                /* what they were the last time   */
int   films_look(char *room);           /* what is on the card now; room: 16 KB. 1: something is new */
int   film_find(const char *file);      /* -1: not on the card            */
int   film_read(const char *file, fb_film *f, char *room);      /* FB_OK or what is wrong */
enum { GROUP_NEGATIVE, GROUP_SLIDE, GROUP_BW, GROUP_CINE, GROUP_OTHER, GROUPS };
enum { CAN_HIE = 26, CAN_AEROCHROME = 28, CAN_CINE400 = 33 };   /* LABEL in their recipes */
int   film_group(int i);                /* what kind of film it is, for somebody who looks for one: GROUP_... */
void  film_label(const film_card *c, fb_film *f);   /* what can_draw() needs */
uint32_t film_color(const uint8_t *accent);         /* 0xRRGGBB, bright enough for a button */
/* The films that come with Filmback have been made ready on a computer: their tables, and their
 * cartridges in the sizes that the pages have. All of that is in one file. */
#define PACK OUR "/FILMS.PAK"
#define PACK_MAGIC 0x4B504246u          /* "FBPK" */
#define PACK_BAKE  2                    /* goes up when the tables or the cartridges change */
typedef struct {
    uint32_t magic, bake, count, table_size;
    uint32_t tables_at, cans_at[2][CANS], can_size[2][CANS];    /* 720 dots across, 1024 dots across */
    uint32_t check[FILMS];              /* of the recipes                 */
    uint32_t mine;                      /* of all this                    */
} pack_head;
extern pack_head pack;                  /* magic 0: there is none         */
/* And a photo to look at, for a card that has none: as many dots as in half of a small raw
 * each way, 64 bytes behind the beginning, and behind them the light for the glow. */
#define SAMPLE OUR "/SAMPLE.NEG"
#define SAMPLE_MAGIC 0x4E534246u        /* "FBSN" */
#define SAMPLE_STEP 2
typedef struct { uint32_t magic; uint16_t w, h; fb_seen seen; } sample_head;

/* ---- cache.c, maker.c */
enum { A_CAN = 1, A_PICTURE, A_TABLE, A_NEGATIVE, A_PROOFS };
typedef struct {
    uint8_t  is, film;                  /* A_...; place in film[]         */
    int8_t   ev;                        /* thirds of a stop               */
    uint8_t  step;                      /* A_NEGATIVE: a dot for so many of the small raw's. A_PICTURE: 1: a part of it, dot for dot */
    uint16_t w, h;                      /* the room for it, in dots       */
    int16_t  x, y;                      /* the part: its middle, 1/1000ths */
    uint32_t key;                       /* the photo; A_PROOFS: the roll and the page of it */
} thing;
#define A_SAMPLE 1u                     /* as a photo: the picture that comes with Filmback */
/* What a page needs while it draws. NULL: not there yet, or it can't be made; then the maker knows of it now. */
const image *want_can(int film, int which);                         /* CAN_... */
const image *want_photo(uint32_t key, int film, int ev, int w, int h);      /* w, h: units. As large as it fits, turned as the camera was held */
void want_soon(uint32_t key, int film, int ev, int w, int h);        /* made ahead of time, if there is room */
const image *want_part(uint32_t key, int film, int ev, int w, int h, int x, int y);     /* dot for dot from the small raw; x, y: where to look, 1/1000ths */
const image *small_photo(uint32_t key, int film, int ev, int w, int h);     /* the same, only smaller, if there is one: to enlarge until the right one is there */
int   want_trouble(uint32_t key);       /* why there is no picture: FB_E_..., 0: none yet */
void  wants_begin(void);                /* a page is drawn from scratch   */
void  wants_end(void);
int   wants_open(void);                 /* some are still to come         */
void  wants_again(void);                /* somebody has done something: what couldn't be made gets another chance */
extern volatile int news;               /* goes up whenever something new is there to be shown */

void  cache_begin(void *mem, uint32_t size);
void  cache_end(void);
uint8_t *cache_new(const thing *t, uint32_t size);      /* room for it, NULL: none left */
void  cache_trim(const thing *t, uint32_t size);        /* so much of it is enough */
void  cache_done(const thing *t, int ok);               /* it can be used now */
uint8_t *cache_find(const thing *t);
uint8_t *cache_like(const thing *t);    /* the same photo as large, but on another film */
uint8_t *cache_small(const thing *t);   /* the same photo on the same film, but smaller */
uint8_t *cache_negative(uint32_t key, int step, int *is);   /* that or a larger one */
void  cache_hold(const uint8_t *p);     /* what this lies in stays, until ... */
void  cache_let_go(void);
int   cache_soon(const thing *t);       /* is it there? The page may want it next */
void  cache_ahead(int is);              /* 1: what is made now isn't for the page yet: what is, or may be next, stays */
uint8_t *cache_shrink(uint32_t keep, uint32_t *rest);       /* the upper end of the memory, for developing */
void  cache_grow(uint32_t by);
uint32_t cache_room(void);
void  cache_drop(int is);               /* all of these; 0: all           */
void  cache_forget(const thing *t);
void  cache_draw(void);                 /* what is asked for from now on belongs to a new page */
void  cache_page(void (*fn)(void *ctx, const thing *t, const uint8_t *p, uint32_t size), void *ctx);
void  cache_drop_photo(uint32_t key);
/* In front of every picture in there. 64 bytes: the card's own transport writes to round addresses */
typedef struct { image im; uint8_t spare[64 - sizeof(image)]; } picture;
uint32_t picture_id(void);

/* ---- warm.c: the first page's pictures, kept on the card */
void  warm_begin(void);
void  warm_load(void);
void  warm_check(void);                 /* the card has been read: are they still right? */
int   warm_save(void);
uint32_t warm_key(int i);               /* before the card has been read: the roll's newest photo is 0. 0: not known */

enum { DO_LOOK = 1, DO_FILMS = 2, DO_DEVELOP = 4, DO_REPORT = 8, DO_DELETE = 16 };
void  maker_begin(void *mem, uint32_t size);
int   maker_step(void);                 /* does one thing; 0: there is nothing to do */
void  maker_end(int hurry);             /* the memory goes back. 1: somebody takes a photo, so nothing is written any more */
int   maker_left(void);                 /* is there something that isn't on the card yet? */
void  maker_save(void);                 /* then this puts it there. It needs none of that memory */
int   maker_serve(int cans);            /* one thing that the page has asked for; cans: only a cartridge */
void  look_opts(fb_opts *o, int ev);    /* as the settings have it        */
/* the engine's files */
typedef struct { int raw, print, full; uint32_t at[2], waited, moved; } files;      /* full: the card didn't take all of it */
void  files_start(void *ctx, fb_job *j);
void  files_finish(void *ctx, fb_job *j);
void  maker_do(int what);
void  maker_undo(int what);             /* it hasn't been started yet, and isn't wanted any more */
int   maker_doing(void);                /* DO_..., waiting or at work     */
extern volatile int maker_result;       /* FB_...: how the last report or deleting went */
void  looks_change(void);               /* a setting has: pictures are made anew */
extern uint32_t proofs_new;             /* small photos that aren't on the card yet: which page of which roll. 0: none */
void  proofs_save(void);
int   film_tables(int film, fb_tables **t);         /* FB_OK, or why not. Only for the maker */
extern uint8_t *work_mem; extern uint32_t work_len;     /* the engine's   */
extern uint8_t *room_mem;               /* FB_SHOW_ROOM bytes, for anything short */
int   maker_tick(void);                 /* between two pieces of work, every few milliseconds: lets others go. 1: stop */

/* ---- lab.c */
typedef struct {
    volatile int  on;                   /* developing                     */
    volatile int  stop;                 /* finish early                   */
    volatile int  roll, frame, frames;  /* of this roll, from 1           */
    volatile uint32_t key;              /* the photo                      */
    volatile int  ev, film;             /* how, and place in film[]       */
    volatile int  total, done;          /* of this job                    */
    volatile int  row, rows;            /* of this print                  */
    volatile int  prints, failed;       /* so far                         */
    volatile int  result;               /* FB_... of the last job; -1: none yet */
    volatile uint32_t since;            /* now() when it began            */
    uint32_t bad; int bad_frame;        /* a photo that couldn't be developed */
    uint8_t accent[3], kind;
    char name[FB_NAME_MAX];
} lab_view;
extern lab_view lab;
extern int lab_roll;                    /* what to develop: 0 all that wait, or this roll's number */
extern uint32_t lab_one;                /* and only this photo of it, if not 0 */
void  develop(void);                    /* the maker's                    */
void  lab_tidy(void);                   /* half a print is no use to anybody */
int   lab_untidy(void);                 /* there is one                   */
int   lab_ready(void);                  /* a roll is full, or half developed. 1: say so. 2: it can be developed at once */
int   lab_waiting(int *rolls);          /* frames there are to develop    */
int   lab_left(const roll *r);          /* of this roll                   */
int   lab_minutes(void);                /* until it is done, about        */
int   lab_guess(int frames);            /* seconds that so many will take */
uint16_t *lab_took(int size);           /* how long a print of this size took, 1/10 s */
int   lab_is_done(const roll *r, uint32_t key);     /* there is a print of it */
void  prints_delete(int number);

/* ---- report.c */
void  note(const char *f, ...) __attribute__((format(printf, 1, 2)));   /* a line in the log */
void  say(const char *f, ...) __attribute__((format(printf, 1, 2)));    /* a line in the report */
/* How long things take, for the report: what a computer can't tell. */
enum { ON_RAW, ON_CARD, ON_PICTURE, ON_FILM, ON_CAN, ON_PAGE, SPENT };
void  spent(int on, uint32_t ms);
enum { AT_PAGE, AT_MEMORY, AT_KEPT, AT_LIST, AT_ALL, MOMENTS };
void  reached(int what);                /* since Filmback was opened; the first time counts */
void  reached_none(void);
int   report_save(void);                /* 1: it is on the card           */
void  log_save(void);

/* ---- ui.c */
enum { K_NONE, K_PREV, K_NEXT, K_LEFT, K_RIGHT, K_UP, K_DOWN, K_SET, K_BACK, K_INFO, K_PLAY, K_CLOSE_UP };
enum { T_DOWN = 32, T_MOVE, T_UP };     /* a finger                       */
typedef struct {
    void (*enter)(void);                /* any of these may be NULL       */
    void (*draw)(void);
    void (*act)(int id);                /* SET on the filled one, or a tap */
    int  (*key)(int k);                 /* 1: done with. 0: what is usual */
    int  (*round)(void);                /* called all the time; 1: it has to be drawn again */
    void (*leave)(void);
} ui_page;
extern int ui_at;                       /* the id that is filled          */
extern int ui_fill;                     /* while drawing: if another button than that is to be filled */
extern int ui_came_back;                /* in enter(): 1: from a page that was opened here */
extern int ui_tapped;                   /* in act(): 1: by a finger       */
extern volatile int ui_shown;           /* the news that the page on the screen has */
extern uint32_t ui_since;               /* now() when Filmback was opened */
extern int ui_by_itself;                /* it was opened by a full roll   */
enum { OPEN_HOME, OPEN_DARKROOM };
void  app_start(void);                  /* once, when the camera is switched on */
void  ui_open(int why);
void  ui_event(int k, int x, int y);    /* from the camera's own task: takes a note */
int   ui_step(void);                    /* one round: 0: close            */
int   ui_shows(const ui_page *p);       /* this page, all of it, with everything on it */
void  ui_all(void);                     /* everything is to be drawn again */
void  ui_go(const ui_page *p);
void  ui_instead(const ui_page *p);     /* of the one that is open         */
void  ui_only(const ui_page *p);        /* over Home, forgetting how we got here */
void  ui_back(void);
void  ui_back_over(const ui_page *p);   /* and past this one, if it is what is behind */
void  ui_leave(void);
/* While drawing: what can be chosen and tapped */
#define ONLY_TOUCH 0x100
void  spot(int id, int x, int y, int w, int h);
void  button(int id, int x, int y, int w, int h, const char *words);        /* filled if it is chosen */
void  button_in(int id, int x, int y, int w, int h, const char *words, uint32_t rgb);       /* of this color, if it isn't chosen, and without a line around it */
void  back_arrow(int x, int y, int w, int h);       /* the same as MENU   */
#define BACK 0xFF
extern uint32_t ui_color;               /* the film's, for what is filled */
void  text_lines(int x, int y, int size, int step, uint32_t rgb, const char *s);        /* \n: the next line */
int   text_wrap(int x, int y, int w, int size, int step, uint32_t rgb, const char *s);  /* returns the next line's y */

/* ---- pages */
extern const ui_page home, kinds, shelf, sheet, one_photo, darkroom, prints, setup, help;
void  start_draw(int ms);               /* the picture for the time until the first page is there, so long after it began */
int   not_yet(void);                    /* 1: the camera is still saving photos, for so long that it should be said. -1: it has no memory to spare */
enum { SHELF_LOAD, SHELF_CHANGE, SHELF_AGAIN };
extern int shelf_for, shelf_roll;       /* SHELF_..., and the roll that gets the film */
extern uint32_t shelf_one;              /* SHELF_AGAIN: only this photo of it, if not 0 */
extern int shelf_group;                 /* GROUP_...: only these          */
extern uint8_t shelf_seen[GROUPS];
void  shelf_go(int what, int number, uint32_t one);     /* the way there: first the kind, then the shelf */
int   shelf_film(void);
int   shelf_first(void);
int   shelf_pick(int group);
void  shelf_soon(int group);
extern int sheet_roll, sheet_frame;     /* 0: the loaded one; the frame to begin with, 0: All */
extern int photo_roll, photo_frame;
void  darkroom_go(int roll, uint32_t one);
void  day_text(int day, char *t, int room);         /* 24 Dec             */
void  ev_text(int ev, char *t, int room);           /* +1 1/3             */
const char *trouble_word(uint32_t key);             /* why there is no picture */
int   photo_at(int x, int y, int w, int h, uint32_t key, int film, int ev);     /* 1: it is there */
void  print_at(int x, int y, int w, int h, int edge, uint32_t key, int film, int ev);
void  tag_at(int x, int y, int right, const char *s);
uint32_t roll_color(const roll *r);
void  head_line(const char *name, const char *aside);

#endif
