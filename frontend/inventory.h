/* A second page of goods (common/eb_items.h, "a second page"): L and R in
 * the pause menu's Goods flip to it and back; the page is kept with each
 * save, written when the game saves. */
#ifndef EB_INVENTORY_H
#define EB_INVENTORY_H
#include <stdint.h>
#include "eb_items.h"

/* the slot about to be played (page 1..8, slot 1..3; in_use: it has a save) */
void inv_slot(int page, int slot, int in_use);
/* every frame: notices the game saving (or copying, erasing on the file
 * screen) and keeps the page files in step. page: the save page shown */
void inv_watch(int page, int in_game);
/* the save file was just written: write the page files that go with it */
void inv_flush(void);
/* the save page is about to change (another SRAM): nothing saved meanwhile */
void inv_page_switch(void);
/* the buttons for this frame: L/R in Goods flip; afterwards the menu is
 * redrawn by closing and opening Goods (the game's own way). Returns the
 * buttons for the game. pressed: newly pressed this frame */
uint16_t inv_pad(uint16_t pad, int in_game, int battle);
int  inv_has_overlay(void);
void inv_draw(uint16_t *buf, int width);
const ei_pages_t *inv_pages(void);
#endif
