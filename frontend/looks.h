/* Looks: colour options, the day/night tint and the pixel filters (looks.c). */
#ifndef EB_LOOKS_H
#define EB_LOOKS_H
#include <stdint.h>

/* once a frame, before the next one is drawn: outdoors = walking around
 * outside (the day/night tint is only for being outside) */
void looks_frame(int outdoors);

/* pixel filter: 1 (off), 2 or 3 times the size */
int looks_filter_factor(void);
/* src w x h -> dst (w*f) x (h*f) */
void looks_filter(const uint16_t *src, int w, int h, uint16_t *dst);
#endif
