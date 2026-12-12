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
/* online: this save's profile for another player to see (eb_profile's
 * bytes; 0 when no save is being played), and another's shown in the menu
 * (title: "Paula's profile"; 0 if the bytes aren't a profile) */
int  pp_profile_bytes(uint8_t *out, int cap);
int  pp_show_profile_of(const char *title, const uint8_t *data, int n, const char *device, int cycle);   /* cycle: their New Game+ (0 the original) */
/* what this game runs on ("Wii U", "Windows", "Windows ARM", "Linux"...):
 * the profile's Device line, and what the others are told online */
const char *pp_device_name(void);
/* New Game+: the bosses beaten so far go on into the new playthrough's
 * save, each playthrough's lines as they were. capture: as the credits
 * start; store: the slot chosen for New Game+ (its file kept beside the
 * party's; a new game begun in that slot starts its record with them);
 * done: the New Game+ save has been made, the file is no longer needed */
void pp_ngplus_capture(void);
void pp_ngplus_store(int page, int slot);
void pp_ngplus_done(int page, int slot);
/* a New Game+ is being started in this slot (begin) until its party is put
 * back (end): its record starts from the bosses kept, however often the
 * slot's record is set up meanwhile (the game writes the slot early) */
void pp_ngplus_begin(int page, int slot);
void pp_ngplus_end(void);

#endif
