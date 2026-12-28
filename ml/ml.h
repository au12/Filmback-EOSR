/*
 * ml.h - what the files in ml/ offer each other.
 *
 *     filmback.c  the module: opening, closing, buttons, touch, the two tasks
 *     camera.c    time, what the camera is doing, and whether it has written every photo
 *     files.c     the card
 *     screen.c    the display
 *     notice.c    the number after a photo, and the word when a roll is full
 *
 * This folder is the only one that knows an EOS R. It is built against the headers of riz's
 * Magic Lantern for the EOS R, and calls nothing but it, and Canon through it. Every name
 * that it uses is in tests/proven.txt, with who has called it on a real camera, and how.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FB_ML_H
#define FB_ML_H

#include <module.h>
#include <dryos.h>
#include <bmp.h>
#include <menu.h>
#include <property.h>
#include <exmem.h>
#include <fio-ml.h>

/* both have these */
#undef MIN
#undef MAX
#undef ABS
#undef COUNT
#include "../app/app.h"

/* ---- of Magic Lantern, but in none of its headers */
struct MARV { uint32_t signature; uint8_t *bitmap_data, *opacity_data; uint32_t flags, width, height; void *pmem; };
extern struct MARV *rgb_vram_info;      /* its layer over the picture: 960 x 540 dots, 0xAARRGGBB */
extern volatile int r_refresh_hold;     /* 1: it draws nothing itself     */
extern int menu_redraw_blocked;
extern uint32_t ml_refresh_display_needed;
extern void r_menu_draw_begin(void);
extern void r_menu_draw_end(void);
extern void rgba_buffer_clear(void);
extern void XimrExe(void *);
extern struct semaphore *winsys_sem;    /* whoever has it may touch the display */
extern int  display_is_on(void);
extern int  display_idle(void);
extern int  gui_menu_shown(void);
extern void gui_open_menu(void);
extern int  ml_shutdown_requested;
extern int  lv_movie_select;            /* 1 photo, 2 movie               */
extern int  auto_power_off_time;
extern int  battery_level_bars;
extern int  image_review_time;          /* seconds; 255: until a button is pressed */
extern char camera_model[], firmware_version[];
extern const char build_version[];
extern void CancelDateTimer(void);
extern char *get_file_prefix(void);

#define MEMORY(a) (*(volatile uint32_t *)(a))
#define CANON_SHOWS (*(volatile int *)0x8700)       /* which of its dialogs; 0: none */
#define ML_DIALOG 0x68                  /* the one that Magic Lantern's menu lies over */
#define PAST_CACHE(p) ((void *)((uint32_t)(p) | 0x40000000))    /* the same memory, but not through the cache */
#define CACHED(p)     ((void *)((uint32_t)(p) & ~0x40000000))

/* ---- filmback.c */
enum { CLOSED, OPENING, OPEN, LEAVING, GRACE };
extern volatile int stage, touched_ms;  /* touched_ms: now() of the last button, whoever it was for */
extern volatile int given_back;         /* our task hung, and Canon has its picture and its buttons back */
void module_about(void);
int  open_up(int why);                  /* OPEN_HOME ...; 1: it opens     */
void ask_push(void);                    /* the maker has fb_ui call screen_push(), and waits for it */

/* ---- camera.c */
int  camera_known(void);                /* is this the camera and the firmware that all of this is for? */
void camera_heap(void);
void camera_look(void);                 /* what takes longer to ask for: the date, Canon's memory */
int  camera_second(void);               /* once a second. Photos since the last time */
int  written(int ms);                   /* every photo is on the card, and nobody has touched the shutter for so long */
int  since_photo(void);                 /* milliseconds                   */
int  photo_view(void);                  /* the display shows the picture and nothing else */
int  in_finder(void);
extern volatile int shutter_ms;         /* now() when the shutter was touched last */
extern volatile int owed;               /* ring() was called while nobody else could run: unlock() makes up for it */

/* ---- files.c */
void files_begin(void);
void files_end(void);                   /* closes what was left open when the memory went back */
void clean(const void *p, uint32_t n);  /* out of the cache               */
extern uint32_t lent_at, lent_to;       /* the memory that Canon has lent */

/* ---- screen.c */
void screen_begin(void);                /* the display is ours            */
void screen_canvas(uint32_t *px);       /* pages are drawn there from now on; NULL: on the display itself */
uint32_t screen_needs(void);            /* bytes for that                 */
void screen_push(void);                 /* what is on the layer is shown  */
void screen_round(void);                /* what is to be done from time to time */
void screen_again(void);                /* everything is shown anew       */
void screen_end(void);
void screen_about(void);

/* ---- notice.c */
extern volatile int notice_up;          /* 0: nothing                     */
void notice_second(int photos);
void notice_key(int code);              /* somebody has pressed something: it goes away at once */
void notice_off(void);

#endif
