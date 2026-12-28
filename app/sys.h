/*
 * sys.h - all that the app asks of the camera.
 *
 * On a real one ml/ does these things, with Magic Lantern. On a computer tools/desk.c
 * does, for trying the app and for taking pictures of its pages.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FB_SYS_H
#define FB_SYS_H

#include <stdint.h>

#define CARD "B:/"                      /* the R has one card, and Magic Lantern calls it B */

/* ---- time, and the others */
uint32_t now(void);                     /* milliseconds                   */
void     rest(int ms);                  /* the maker's: the page may be drawn now, and then others have the processor */
unsigned lock(void);                    /* nobody else runs until ...     */
void     unlock(unsigned was);
void     ring(void);                    /* there is something for the maker to do */
extern volatile int stopping;           /* the maker has to give everything back, now */

/* ---- files. 0 is none. Only the maker uses them, and the start */
int  f_open(const char *path);          /* for reading                    */
int  f_create(const char *path);        /* empty; what was there is gone  */
int  f_read(int f, void *to, uint32_t n);           /* bytes read         */
int  f_write(int f, const void *p, uint32_t n);     /* bytes written      */
int  f_seek(int f, uint32_t at);        /* from its beginning. 0: no      */
void f_close(int f);
int  f_size(const char *path);          /* -1: no such file               */
void f_remove(const char *path);
void f_folder(const char *path);        /* makes it, if it isn't there    */
typedef struct { const char *name; uint32_t size, stamp; int folder; } f_entry;
typedef int f_each(void *ctx, const f_entry *e);        /* return 0 to stop */
int  f_list(const char *folder, f_each *fn, void *ctx);     /* 0: no such folder */

/* ---- the camera */
int  cam_folder(void);                  /* the last photo: its folder, 100..999 */
int  cam_number(void);                  /* and its number, 1..9999        */
int  cam_room(void);                    /* free on the card, in MB. -1: not known */
int  cam_battery(void);                 /* bars: 0 it is empty, 1 low ... */
int  cam_sleeps(void);                  /* switches itself off after so many seconds. 0: never */
int  cam_memory(void);                  /* what Canon has left for itself, in KB */
int  cam_today(void);                   /* (year - 2000) << 9 | month << 5 | day */
void cam_names(char *folder, char *letters);    /* the last photo's folder, 100EOS_R, and what its name begins with, 1X5A. 9 and 5 letters of room; empty: not known */
int  cam_lends(void);                   /* memory for all this: 1 it is there, 0 not yet, -1 the camera has none to spare */
void cam_about(void);                   /* writes what there is to say about it into the report, with say() */
void cam_menu(void);                    /* opens Magic Lantern's          */

/* ---- the screen */
void show(int x0, int y0, int x1, int y1);          /* this part of the page is new, in dots, without x1 and y1. It is seen after screen_shown() */
uint32_t *screen(int *pitch, int *w, int *h);       /* the screen itself, to draw on: for the start picture */
void screen_shown(void);                /* what was drawn there, or came with show(), can be seen now */

#endif
