/* Boss rematches (common/rematch.h) in the running game: a beaten boss
 * waits at its old spot a day after it was last beaten, while the player
 * is in an online game; talking to it asks for a rematch (the game's own
 * text window, Yes/No, its own battle twice as tough, twice the EXP and
 * money). When each boss was last beaten is kept with each save, written
 * when the game saves (as the second page of goods is). */
#ifndef EB_FRONTEND_REMATCH_H
#define EB_FRONTEND_REMATCH_H

#include <stddef.h>
#include <stdint.h>
#include "remote.h"

/* once, at start-up: hooks the game (g_eb_rematch) and the saves (inv_save_news) */
void rematch_init(void);
/* every frame: in_game, a save being played; online, in an online game */
void rematch_frame(int in_game, int online);
/* the bosses waiting nearby, to be drawn with the other players: the
 * i-th one (0 first), 1 if there is one */
int rematch_figure(int i, eb_remote_t *out);
/* 1 while a rematch's battle is being fought */
int rematch_fighting(void);

/* main_native.c: the ROM image the game reads, made writable (a copy of
 * it, the same until changed); its length. NULL if there's no room */
uint8_t *eb_rom_writable(size_t *len);
int eb_game_ngplus(void);                 /* the save being played: its New Game+ cycle (0: the original) */

#endif
