/*
 * can.h - film cartridges: a cylinder with black caps, a label around it, and the
 * slot that the film comes out of.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FB_CAN_H
#define FB_CAN_H

#include "draw.h"
#include "../engine/filmback.h"

/* The sizes that the pages have */
enum { CAN_LARGE, CAN_ROW, CAN_SMALL, CANS };
extern const short can_units[CANS];     /* how high: 436, 100, 72 */

/* Where things are on a cartridge that is h dots high, in dots. */
typedef struct { int w, h;              /* the picture                    */
    int slot;                           /* where the film comes out       */
    int right;                          /* where the cylinder itself ends */
    int top, tall;                      /* the film is so high there      */
} can_place;
void can_size(int h, can_place *p);
uint32_t can_room(int h);               /* memory to work in, in bytes    */
/* px: w x h dots, 0xAARRGGBB with the colors times A, for d_image_over(). */
int  can_draw(const fb_film *f, int h, uint32_t *px, void *room);      /* FB_OK, or FB_STOPPED by fb_tick() */
int  can_text(const fb_film *f, const char *s, char *t, int room);     /* what a word of its label says */

#ifdef FB_WEB
uint32_t can_label_room(int wide, int tall);
void can_label(const fb_film *f, uint8_t *px, int wide, int tall, uint8_t *room);
#endif

#endif
