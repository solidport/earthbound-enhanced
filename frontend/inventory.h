/* A second page of goods, a bag (common/eb_items.h, "page 2 as a bag"): L
 * and R in the pause menu's Goods show it and page 1 again; goods spill
 * into it when page 1 is full (the game's hooks); it is kept with each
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
/* the game's progress was just put into a slot directly (Save when
 * closing), not by the game saving: the second page goes with it as given
 * (taken at the same moment as the rest), and the others who keep a file
 * with each save are told (inv_save_news 1); written by inv_flush */
void inv_saved_now(int page, int slot, const ei_pages_t *pg);
/* the save page is about to change (another SRAM): nothing saved meanwhile */
void inv_page_switch(void);
/* the buttons for this frame: L/R in Goods turn the page; afterwards the
 * menu is redrawn by closing and opening Goods (the game's own way); Goods
 * shut, page 1 is back. Also hooks the game's goods code (g_eb_goods).
 * Returns the buttons for the game */
uint16_t inv_pad(uint16_t pad, int in_game, int battle);
/* 1 while Goods is being closed and opened again for a page turned (or a
 * list changed): the frontend shows a still picture of the list meanwhile,
 * so the steps in between (the first one's goods, the cursor moving to
 * whoever's they were) don't show: only the page turning */
int  inv_redrawing(void);
/* a fingerprint of the goods window's picture (pic: the game's 256-wide
 * picture), to tell when its list has finished printing; 0: no window */
uint32_t inv_goods_print(const uint16_t *pic);
int      inv_goods_ink(const uint16_t *pic);   /* how much is written in its list (0: nothing yet) */
int  inv_has_overlay(void);
void inv_draw(uint16_t *buf, int width);
const ei_pages_t *inv_pages(void);
/* Others that keep a file with each save (frontend/rematch.c) hear about
 * it here: what 0, a save is about to be played (slot 0: none; in_use 0: a
 * new game); 1, the game saved that slot; 2, it was erased; 3, it was
 * copied from slot `from` on the file screen; 4, the save file was just
 * written (inv_flush). NULL: no one to tell. */
extern void (*inv_save_news)(int what, int page, int slot, int from);
#endif
