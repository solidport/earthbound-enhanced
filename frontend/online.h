/* Online play in the game (milestone M7, docs/ONLINE.md): the session
 * (common/netplay), the Online page of the Enhanced menu, the other players
 * on the map (native/runtime/remote), name tags, the chat log and box.
 *
 * Each player plays their own save; while in a game together they see each
 * other walk around and can chat. */
#ifndef EB_ONLINE_H
#define EB_ONLINE_H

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
void online_touch(int x, int y, int width);  /* a tap on the chat box, in a picture `width` wide */
int  online_key(int eb_key);                 /* EB_KEY_*: 1 if the chat box took it */
int  online_can_chat(void);                  /* in a game: Enter (or T) on a keyboard opens the box */
void online_open_chat(void);
int  online_glass_tap(int x, int y);         /* a tap or click on the chat window: the box opens (1) */
int  online_player_tap(int x, int y, int width);   /* a tap or click on another player: Online opens on them (1) */
void online_battle_done(int won);            /* a battle a script started is over (a boss: news) */
/* name tags, the chat log, the chat box, over the picture shown */
int  online_has_overlay(void);
void online_draw(uint16_t *buf, int width, int showing_3d);
/* 1 once after Join by address: open Enhanced Options at the Online page,
 * whose status line shows how the join goes */
int  online_take_menu_request(void);
/* leaving: the others are told */
void online_shutdown(void);

#endif
