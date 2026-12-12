/* Player Profile (common/record.h) in the running game: watches battles,
 * bosses, game overs and walking, counts online games and trades, keeps
 * the record with each save (written when the game saves, as the second
 * page of goods is), and fills Enhanced Options > Player Profile. */
#ifndef EB_PLAYERPROFILE_H
#define EB_PLAYERPROFILE_H

#include "record.h"

/* once, at start-up: hears about the saves (inv_save_news) */
void pp_init(void);
/* every frame: in_game, a save being played (walking, in a battle, a scene) */
void pp_frame(int in_game);
/* online: a game hosted (what 0), joined (1), a trade done (2) */
void pp_online(int what);
/* the game is being closed (Exit, Restart, closing the app) with a battle
 * on: it counts as won if no enemy is still up (1), else as a game over
 * (0, nobody is left standing, or the party gave up). Not in a battle: -1 */
int pp_leave_battle(void);
/* the record of the save being played, and the menu's lines from it */
const eb_record *pp_record(void);
void pp_menu_refresh(void);
/* New Game+: the bosses beaten so far go on into the new playthrough's
 * save, each playthrough's lines as they were. capture: as the credits
 * start; store: the slot chosen for New Game+ (its file kept beside the
 * party's); start: a New Game+ begun in that slot (after inv_slot); done:
 * the New Game+ save has been made, the file is no longer needed */
void pp_ngplus_capture(void);
void pp_ngplus_store(int page, int slot);
void pp_ngplus_start(int page, int slot);
void pp_ngplus_done(int page, int slot);

#endif
