/* Town map on the GamePad (townmap.c) */
#ifndef EB_TOWNMAP_H
#define EB_TOWNMAP_H
#include <stdint.h>

/* the town map (1..6) covering world position x,y and the game's marker
 * position on it; 0 outside towns */
int townmap_at(int x, int y, int *mx, int *my);

/* the town map for world position x,y into out (256x224 RGB565, colours
 * through conv, the PPU's colour table); 0 (nothing drawn) outside towns */
int townmap_draw(uint16_t *out, int x, int y, unsigned frame, const uint16_t *conv);
#endif
