/* Online play in the game (milestone M7, docs/ONLINE.md): the session
 * (common/netplay), the Online page of the Enhanced menu, the other players
 * on the map (native/runtime/remote), name tags, the chat log and box.
 *
 * Each player plays their own save; while in a game together they see each
 * other walk around and can chat. */
#ifndef EB_ONLINE_H
#define EB_ONLINE_H

#include "chatlayer.h"

#include <stdint.h>

void online_init(const char *version);
/* every game frame, after input: what you do goes out, the others come in */
void online_frame(int in_game);
/* every frame while the game is paused (the menu is open): the connection
 * stays up and the menu's lines stay fresh */
void online_paused(int in_game);
/* the chat box: open, and its input for this frame (pad: EBM_* bits from the
 * controllers' own buttons). Returns the pad the game gets (nothing while
 * the box is open). */
int  online_chat_open(void);
void online_chat_input(uint16_t menu_pad);
void online_text(const char *utf8);          /* typed letters (real keyboard) */
void online_touch(int screen, int x, int y, int width);  /* a tap on the chat box, in a picture `width` wide (screen: 0 TV, 1 GamePad) */
int  online_key(int eb_key);                 /* EB_KEY_*: 1 if the chat box took it */
int  online_can_chat(void);                  /* in a game: Enter (or T) on a keyboard opens the box */
void online_open_chat(void);
int  online_glass_tap(int screen, int x, int y);   /* a tap or click on the chat window: the box opens (1) */
int  online_player_tap(int x, int y, int width);   /* a tap or click on another player: Online opens on them (1) */
uint16_t online_talk_input(uint16_t pad);    /* A on another player: Online on them; the pad the game gets */
int  online_talk_to_faced(void);             /* Talk to found no one: another player there? (1: Online on them) */
void online_chat_scroll(int more);
void online_chat_stick(int step);            /* the right stick: up (-1) back through the chat window, down (1) on */           /* back through the chat (more > 0: older lines) */
int  online_chat_wheel(int x, int y, int dy);   /* the wheel over the TV's chat window: back (up) or on; 1 if it was there */
/* the chat window, for the layer over the picture (chatlayer.h): 0 none
 * now; version changes whenever it would look different */
int  online_chat_view(eb_chat_view *v, unsigned *version);
/* GamePad screen "Chat": the chat's lines over the GamePad's chat box, open
 * or not (0: not online, or no lines yet) */
int  online_chat_view_gamepad(eb_chat_view *v, unsigned *version);
/* a button, key, tap or click: not away. Away (15 minutes without one) shows
 * yellow on the others' Players screen and "away" on their Online page */
void online_activity(void);
/* GamePad screen "Online players": everyone in the online game, drawn in a picture
 * 256 wide (0: not in an online game), and a tap on it (1: someone picked:
 * Enhanced Options opens on their page) */
int  online_draw_players(uint16_t *buf);
int  online_players_tap(int x, int y);
/* GamePad screen "Chat": a tap on it while the chat box is closed (on the
 * keyboard: the box opens and the key is pressed; the arrows: back through
 * the chat) */
void online_chat_screen_tap(int x, int y, int width);
void online_battle_begun(int boss);          /* a script starts a battle; boss: the story boss in it (0 none): news */
void online_battle_done(int won);            /* a battle a script started is over (a boss: news) */
/* name tags, the chat log, the chat box, over the picture shown */
int  online_has_overlay(void);
void online_draw(uint16_t *buf, int width, int showing_3d);
/* the page to open Enhanced Options at, once: 1 Online (a join by
 * address under way, or a player picked), 2 the trade question, 3 Trade,
 * 4 a trade request waiting for its answer; 0 none */
int  online_take_menu_request(void);
/* leaving: the others are told */
void online_shutdown(void);

#endif
