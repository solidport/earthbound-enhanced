/* Enhanced Options: settings and the in-game options menu.
 *
 * This part has no SDL in it. It draws into a 256x224 RGB565 picture (the
 * same size as the game's own) using EarthBound's main font, read from the
 * user's ROM, so the menu looks like part of the game. The frontend decides
 * how to show the picture and applies the settings.
 */
#ifndef EB_ENHANCED_H
#define EB_ENHANCED_H

#include <stddef.h>
#include <stdint.h>

#define EB_SCR_W 256
#define EB_SCR_H 224

enum { EB_SIZE_4_3, EB_SIZE_PIXEL, EB_SIZE_SQUARE, EB_SIZE_STRETCH, EB_SIZE_WIDE, EB_SIZE_COUNT };

/* Widescreen: 42 extra columns each side, 340x224 shown at 16:9 with the
 * same pixel shape as 4:3 mode. */
#define EB_WIDE_MARGIN 42
#define EB_WIDE_W (256 + 2 * EB_WIDE_MARGIN)
enum { EB_SMOOTH_OFF, EB_SMOOTH_SHARP, EB_SMOOTH_SOFT, EB_SMOOTH_COUNT };
enum { EB_SCAN_OFF, EB_SCAN_LIGHT, EB_SCAN_STRONG, EB_SCAN_COUNT };
enum { EB_BORDER_BLACK, EB_BORDER_AMBIENT, EB_BORDER_COUNT };

typedef struct {
    int picture_size;   /* EB_SIZE_*   */
    int smoothing;      /* EB_SMOOTH_* */
    int scanlines;      /* EB_SCAN_*   */
    int border;         /* EB_BORDER_* */
    int volume;         /* 0..10 (x10%) */
    int show_fps;       /* 0/1 */
    int bind[11];       /* EB_BIND_*: which controller buttons press each SNES button, or open a menu (EB_PB_* bits) */
    int stick_moves;    /* left stick walks, 0/1 */
    int check_updates;  /* look for a new version at start-up, 0/1 */
    int save_logs;      /* write logs/latest.log, 0/1 */
    int save_page;      /* save page shown on the file screen, 1..8 (saves.c); 0 = not set yet */
    int view3d;         /* EB_VIEW_*: the 3D view while walking around */
    int gamepad_view;   /* Wii U: 0 GamePad shows the TV picture, 1 the original 2D view, 2 the town map,
                         * 3 the players in the online game, 4 the chat */
    int colours;        /* EB_COLOURS_* */
    int day_night;      /* tint the world by the real time of day, 0/1 */
    int pixel_filter;   /* EB_FILTER_* */
    int v3_smooth;      /* 3D view: smooth the distant ground, 0/1 */
    int v3_shadows;     /* 3D view: shadows under characters, 0/1 */
    int renderer;       /* 3D view: 0 drawn by the CPU, 1 by the GPU (the Wii U's graphics chip) */
    int sound_engine;   /* 0 the CPU mixes the sound, 1 the sound chip's voices play it (Wii U) */
    int instant_text;   /* text appears a whole window at a time, 0/1 */
    int quick_battle;   /* battle messages move on sooner, 0/1 */
    int rumble;         /* SMAAAAASH hits shake the controllers, 0/1 (off at first) */
    int save_on_exit;   /* Exit / Restart / closing the app saves the game where you stand, 0/1 (off at first) */
    int chat_window;    /* online: EB_CHATWIN_* */
    int chat_size;      /* online: the chat window, and its letters: 0 small, 1 medium, 2 large */
    int trade_news;     /* online: the chat tells everyone about your trades, 0/1 (on at first) */
    int upnp;           /* online: hosting asks the router to open the game's port (UPnP), 0/1 (off at first: less secure) */
    int relay;          /* online: hosting opens a room on the internet relay too, 0/1 (on at first) */
    int pic_width;      /* the TV picture's width: 0 all of it (100%) .. 20 (80%), to fit a TV that hides the edges */
    int pic_height;     /* and its height, the same way */
    int fullscreen;     /* PC: 0 a window, 1 full screen (F11 switches too) */
    char join_address[64]; /* online: the last address typed in Join by address ("" none) */
} eb_settings;
enum { EB_CHATWIN_SHOWN, EB_CHATWIN_NEW, EB_CHATWIN_HIDDEN, EB_CHATWIN_COUNT };

enum { EB_COLOURS_ORIGINAL, EB_COLOURS_WARM, EB_COLOURS_VIVID, EB_COLOURS_PASTEL, EB_COLOURS_SEPIA,
       EB_COLOURS_GREY, EB_COLOURS_GAMEBOY, EB_COLOURS_COUNT };
enum { EB_FILTER_OFF, EB_FILTER_2X, EB_FILTER_3X, EB_FILTER_COUNT };

enum { EB_VIEW_ORIGINAL, EB_VIEW_THIRD, EB_VIEW_FIRST, EB_VIEW_COUNT };   /* settings "view"; the runtime's g_v3_mode is 0, 2 or 3 */

/* what the buttons do (index into bind[]): the SNES buttons (the first
 * EB_BIND_GAME), then the port's own: Enhanced Options, Online (preview),
 * switching the camera. A controller button does one of them; the port's
 * own always have exactly one. */
enum { EB_BIND_A, EB_BIND_B, EB_BIND_X, EB_BIND_Y, EB_BIND_L, EB_BIND_R, EB_BIND_START, EB_BIND_SELECT,
       EB_BIND_GAME, EB_BIND_MENU = EB_BIND_GAME, EB_BIND_ONLINE, EB_BIND_CAMERA, EB_BIND_COUNT };
/* settings: a button that does two things, or one of the port's own with
 * no button (or two), put right (theirs kept; the game's lose it) */
void eb_binds_fix(eb_settings *s);

/* Physical controller buttons, as bits. Numbers 0-14 follow SDL's game
 * controller buttons; ZL and ZR (analog triggers on most pads) are extra. */
enum { EB_PB_A = 0, EB_PB_B = 1, EB_PB_X = 2, EB_PB_Y = 3, EB_PB_MINUS = 4, EB_PB_HOME = 5, EB_PB_PLUS = 6,
       EB_PB_LSTICK = 7, EB_PB_RSTICK = 8, EB_PB_L = 9, EB_PB_R = 10, EB_PB_ZL = 21, EB_PB_ZR = 22, EB_PB_COUNT = 23 };
#define EB_PBIT(n) (1 << (n))

/* Remapping: while this returns 1 the menu waits for a button; the frontend
 * passes the first newly pressed physical button (EB_PB_*) to capture. */
int  eb_menu_capturing(void);
void eb_menu_capture(int pb);

extern eb_settings g_settings;

void eb_settings_defaults(eb_settings *s);
int  eb_settings_load(const char *path);          /* 1 if a file was read */
int  eb_settings_save(const char *path);          /* 0 on success */

/* SNES pad bits (same layout as $4218) used to drive the menu. */
enum { EBM_R = 0x0010, EBM_L = 0x0020, EBM_X = 0x0040, EBM_A = 0x0080,
       EBM_RIGHT = 0x0100, EBM_LEFT = 0x0200, EBM_DOWN = 0x0400, EBM_UP = 0x0800,
       EBM_START = 0x1000, EBM_SELECT = 0x2000, EBM_Y = 0x4000, EBM_B = 0x8000,
       EBM_ZR = 0x0001, EBM_ZL = 0x0002 };          /* (ZL, ZR: not the SNES's; the chat box's own) */

/* rom: the verified, headerless ROM image. Returns 0 if the font is missing. */
int  eb_menu_init(const uint8_t *rom, size_t size);
int  eb_menu_check_help(void (*report)(const char *page, const char *label, const char *text));   /* tests: explanations that do not fit */
int  eb_menu_check_notes(int *versions, int *lines, int top, uint16_t *shot, void (*report)(const char *line));   /* tests: release notes lines that do not fit */
void eb_menu_open(void);
void eb_menu_open_online(void);         /* the menu at Online (preview): the left stick button, in a game */
int  eb_menu_online_pick_player(int line);   /* the Online page open: the cursor on player line 0..3 (1 done) */
void eb_menu_set_info(const char *line);   /* shown on the About page */
int  eb_menu_active(void);
/* (the tests) the page shown, the option the cursor is on, its first line */
const char *eb_menu_where(const char **item, const char **first);
void eb_menu_close(void);          /* shut it from outside (the game's setup questions stay) */
/* One frame of menu input. Returns EB_MENU_CHANGED when a setting's value
 * changed (preview it), EB_MENU_SAVE when the player confirmed it with A. */
#define EB_MENU_CHANGED 1
#define EB_MENU_SAVE    2
int  eb_menu_update(uint16_t pad, int close_pressed);
/* Restart / Exit, chosen and confirmed in the menu (the menu has closed).
 * eb_menu_take_request returns one of these once, then EB_REQ_NONE. */
enum { EB_REQ_NONE, EB_REQ_RESTART, EB_REQ_EXIT };
int  eb_menu_take_request(void);
/* "Game Session" page: five lines about the save being played */
void eb_menu_set_game_info(const char *l1, const char *l2, const char *l3, const char *l4, const char *l5);
/* Game Session while online: the game's name, its address and its relay room ("" none) */
void eb_menu_set_online_session(const char *game, const char *address, const char *room);
#define EB_MENU_TEXT_W 192    /* a line of text's room in the menu window, in pixels (eb_text_width) */
void eb_menu_show_game_info(int show);   /* "Game Session" in the menu: only while playing */
/* "Player Profile" (shown with Game Session): its lines, the bosses line
 * (opens the boss pages) and a line for each boss variant beaten */
#define EB_PROFILE_LINES 12
#define EB_RECORD_BOSSES_MAX 96
void eb_menu_set_profile(const char *const *lines, int n, const char *bosses, const char *const *boss_lines, int nb);
/* someone else's profile (Online, a player, View profile): the page opens
 * titled so with one line ("Asking Paula..."), then their lines come (only
 * while that page, with that title, is still the one asked for) */
void eb_menu_profile_wait(const char *title, const char *line);
/* the profile's "Game mode:" line in this New Game+ colour (ngcolour.h; 0
 * none): your own (someone 0) or someone else's, set before its lines */
void eb_menu_profile_mode(int someone, int tier);
void eb_menu_show_profile_of(const char *title, const char *const *lines, int n, const char *bosses, const char *const *boss_lines, int nb);
/* Questions asked in the game's own new-game setup, as a modal window (no
 * way out except answering). Run them like the menu: eb_menu_update and
 * eb_menu_draw until eb_menu_active() is 0, then read the answer. */
void eb_menu_open_newgame(void);
int  eb_menu_newgame_mode(void);      /* eb_rando_mode; -2 B (go back), -1 not answered */
/* After the credits: which slot of this page gets New Game+ (labels shown) */
void eb_menu_open_ngplus(const char *slot1, const char *slot2, const char *slot3);
int  eb_menu_ngplus_slot(void);       /* 1..3, 0 not now, -1 not answered */
/* whether Restart can also start a newly installed update (a full relaunch) */
void eb_menu_set_can_relaunch(int yes);
/* Advanced > Test the graphics chip / sound chip (Wii U): the hardware
 * engine's tests */
void eb_menu_set_hw_tests(int (*gpu)(char *out, size_t cap), int (*snd)(char *out, size_t cap));
/* "Save when closing": possible now (your progress is known), and the slot */
void eb_menu_set_can_save(int yes, int slot);
/* "Save when closing" locked on (played online this time, until a restart):
 * shown On and greyed, and it can't be changed */
void eb_menu_set_save_forced(int on);
/* Draws the dimmed game picture plus the menu into out. */
void eb_menu_draw(uint16_t *out, const uint16_t *game);

/* Small text helpers, also used for the FPS counter. */
int  eb_text_width(const char *s);
void eb_draw_text(uint16_t *buf, int x, int y, const char *s, uint16_t color);
void eb_draw_fps(uint16_t *buf, int width, double fps);
/* a one-line notice in a small box at the bottom of the picture */
void eb_draw_toast(uint16_t *buf, int width, const char *text);   /* width: 256 or EB_WIDE_W */
/* a small window, two lines (line2 may be empty; color2 0 = gold) */
void eb_draw_panel(uint16_t *buf, int width, int y, const char *line1, const char *line2, const char *line3, const char *line4, uint16_t color2);
/* Darkens a picture the way the open menu does (for widescreen sides). */
void eb_dim(uint16_t *px, size_t n);

/* ---- Online page: the frontend runs the game session; the menu shows its
 * lines and passes the player's choices back. */
/* JOINING: still connecting to the host's game (only the status, Leave
 * and Back are shown until it answers) */
enum { EB_ONLINE_OFF, EB_ONLINE_IN_GAME, EB_ONLINE_UNAVAILABLE, EB_ONLINE_JOINING };
typedef struct {
    void (*host)(void);
    void (*scan)(int on);            /* look for games on the network while the list is open */
    void (*join)(int game);          /* one of the listed games */
    void (*leave)(void);
    void (*chat)(void);              /* open the chat box (the menu closes) */
    void (*whisper)(int player);     /* one of the player lines: say something to them only (the menu closes) */
    void (*trade)(int action, int with, int item, int money);   /* EB_TRADE_*, with the Trade page's picks */
    void (*join_address)(void);      /* type a host's address and join it (the menu closes) */
    void (*join_code)(void);         /* type a relay code and join through it (the menu closes) */
    int  (*player)(int line, char *name, int cap);   /* a player line: their name; 0 another player, 1 you, -1 no one */
    void (*profile)(int line);       /* see their profile (eb_menu_profile_wait, then eb_menu_show_profile_of) */
    int  (*trade_ok)(int line);      /* 1: they can be asked to trade (on the screen with you) */
    void (*trade_with)(int line);    /* ask them to trade (then eb_menu_open_trade) */
} eb_online_hooks;
#define EB_ONLINE_PLAYERS 16         /* Online players: lines at most */
enum { EB_TRADE_PICK, EB_TRADE_READY, EB_TRADE_CANCEL,     /* a pick changed; ready (or not); call it off */
       EB_TRADE_ACCEPT, EB_TRADE_DECLINE };                 /* someone asked to trade: yes, or no */
void eb_menu_set_online(const eb_online_hooks *h);
/* state: EB_ONLINE_*; status: one line; players: up to EB_ONLINE_PLAYERS
 * lines (you first), of max_players in a game; games: up to 6 */
void eb_menu_online_info(int state, const char *status, const char *const *players, int nplayers, int max_players,
                         const char *const *games, int ngames);
/* Online players: each line's status, set before eb_menu_online_info (the
 * lines being the names): away (a yellow dot, "Away"; else green,
 * "Online"), what's said on the right ("you, host", "in a battle", "40 ms"),
 * and which one is you */
/* you: 1 for your own line; plus a New Game+ colour (ngcolour.h) << 8 */
void eb_menu_online_rows(const char *const *details, const int *away, const int *you, int n);
/* the Trade page: a swap with one player near you. Each puts up goods
 * and money (the picks), each says ready; when both are ready on the same
 * offers it happens, and any change takes both readies back. */
#define EB_TRADE_LIST 60
typedef struct {
    const char *status;                 /* the top line */
    const char *theirs;                 /* what they put up ("" none yet, or no trade) */
    const char *const *with; int nwith; /* players near enough to trade with */
    const char *const *items; int nitems;   /* your goods ("Nothing" first) */
    const char *const *money; int nmoney;   /* amounts ("None" first) */
    int with_sel, item_sel, money_sel;  /* set these picks (-1: leave them) */
    int session;                        /* trading with someone: Ready and Call it off show */
    int ready;                          /* you said ready */
    int locked;                         /* the swap is going through: no changes */
    int others;                         /* anyone else in the game: the Trade page is there */
    const char *purse;                  /* the money you carry ("Cash: $1,234"; NULL or "": not shown) */
} eb_trade_info;
void eb_menu_trade(const eb_trade_info *t);
/* Someone asks to trade with you: "<who> would like to trade with you."
 * with Accept and Reject (the hooks' trade: EB_TRADE_ACCEPT,
 * EB_TRADE_DECLINE; B rejects). Shown
 * at once if the menu is open, else when eb_menu_open_trade_ask opens it. */
void eb_menu_trade_ask(const char *who);
void eb_menu_open_trade_ask(void);
void eb_menu_open_trade(void);              /* the menu (opened if need be) at Trade */
/* asked someone to trade: "Waiting for <who> to answer...", the seconds
 * left, and Cancel (and B: the hooks' trade, EB_TRADE_CANCEL); set, then
 * shown (the menu opened if need be) */
void eb_menu_trade_wait(const char *who, int seconds);
void eb_menu_open_trade_wait(void);
/* a trade went through: "It's a deal!" with what you gave and got (A or B
 * closes it); opened over the Trade page, or on its own */
void eb_menu_trade_done(const char *who, const char *gave, const char *got);
void eb_menu_open_trade_done(void);
void eb_menu_trade_off(void);               /* the trade, or the question, is off: their page closes the menu */
/* the GamePad's touch screen: a tap at x, y of the menu's picture (256 x 224) */
void eb_menu_touch(int x, int y);
/* a mouse (x, y as for eb_menu_touch): the option under it gets the cursor;
 * the wheel (up > 0); the right button (back) */
void eb_menu_hover(int x, int y);
void eb_menu_wheel(int dy);
void eb_menu_scroll(int d);                 /* the right stick: up (-1) or down (1) through the release notes */
void eb_menu_back_press(void);
void eb_menu_escape(void);                  /* Esc: back one page (the first page: closes) */
/* a tap on the chat box drawn in a picture `width` wide: as eb_chat_update */
int  eb_chat_touch(int x, int y, int width);
void eb_chat_wheel(int dy);                 /* the mouse wheel: the phrases' pages */
/* the chat window (eb_draw_chat_glass) was last drawn over x, y (in that picture) */
int  eb_chat_glass_hit(int x, int y);

/* ---- Chat box: a line typed with an on-screen keyboard (D-pad and A), a
 * real keyboard, or picked from quick phrases. */
enum { EB_KEY_RETURN = 1, EB_KEY_BACKSPACE, EB_KEY_ESCAPE, EB_KEY_TAB };
void eb_chat_open(void);
void eb_chat_open_as(const char *prompt, const char *initial);   /* another label ("Game name:"), a line already typed */
void eb_chat_allow_emoji(int on);   /* after opening: 0 for a game name, an address or a code (no emoji there) */
void eb_chat_close(void);
int  eb_chat_active(void);
/* One frame (pad: EBM_* bits). Returns 1 when a line is ready to send
 * (eb_chat_line), -1 when closed without sending, 0 otherwise. */
int  eb_chat_update(uint16_t pad);
void eb_chat_type(const char *utf8);       /* letters from a real keyboard */
int  eb_chat_key(int key);                 /* EB_KEY_*: same results as eb_chat_update */
/* the buttons (and a keyboard's keys) under the emoji and the phrases */
#define EB_CHAT_HINT_EMOJI   "A or Enter: add it    B, X or Esc: letters"
#define EB_CHAT_HINT_PHRASES "A or Enter: send it   B or Esc: letters"
#define EB_CHAT_BOX_W        248                   /* the chat box, and the room for a line in it */
#define EB_CHAT_TEXT_W       (EB_CHAT_BOX_W - 24)
const char *eb_chat_line(void);
const char *eb_chat_text(void);           /* the line as typed so far (the box open) */
/* "@" and a name's first letters: the players whose names start so, to
 * pick (Tab or Y: the next, Enter: that one; a tap). The names: the other
 * players in the game, kept up to date by the frontend. eb_chat_suggest:
 * the names to show now (up to max, as "@Name") and the one picked; 0: no
 * list. eb_chat_pick_name: that one (a tap). */
#define EB_CHAT_NAMES_MAX 8
#define EB_CHAT_HINT_NAMES "Tab or Y: next   Enter: pick"
void eb_chat_set_names(const char *const *names, int n);
int  eb_chat_suggest(const char **names, int max, int *pick);
void eb_chat_pick_name(int i);
void eb_chat_draw(uint16_t *buf, int width);
/* GamePad screen "Chat": a dark screen with the chat box at the bottom, as
 * when typing; closed, its keyboard waits for a tap ("Tap a letter to
 * type"). eb_chat_box_hit: x, y on the box (closed or open) */
void eb_draw_chat_screen(uint16_t *buf, int width, int has_lines);
int  eb_chat_box_hit(int x, int y, int width);
/* GamePad screen "Online players": everyone in the online game, a dot by each name
 * (green: playing, yellow: away) with "Online" or "Away" beside it, and
 * what they're doing; more than fit: "...and N more" */
#define EB_PLAYERS_ROWS 10
typedef struct { const char *name, *detail; int away, you; } eb_gp_player;   /* you: 1 yours; | New Game+ colour << 8 */
void eb_draw_players_screen(uint16_t *buf, int width, const char *game, const eb_gp_player *pl, int n, int max);
int  eb_players_screen_hit(int x, int y);   /* the row tapped, or -1 */
#define EB_PLAYERS_HINT "Tap a player: whisper or profile"
/* the last chat lines, bottom left; fade: 0..256 each (256 = solid) */
void eb_draw_chat_log(uint16_t *buf, int width, const char *const *lines, const int *fade, int n, int bottom);
/* a player's name over their head: centred on cx, ending at bottom */
void eb_draw_name_tag(uint16_t *buf, int width, int cx, int bottom, const char *name, int tier);   /* tier: New Game+ colour (ngcolour.h), 0 gold */
/* the glass chat window, bottom left: the last `rows` lines; kinds: 0 said
 * to all, 1 the game's own, 2 said to one player, 3 news */
/* the online chat window: the newest `rows` lines (NP_LINE_* kinds) in the
 * game's small font on half see-through glass, its bottom-left corner at
 * (x, bottom) */
/* a short line in the game's small font on a dark tag, at (x, y) */
void eb_draw_tag(uint16_t *buf, int width, int x, int y, const char *text);
/* size: 0 small letters, 1 the game's own, 2 the small ones twice as big */
void eb_draw_chat_glass(uint16_t *buf, int width, const char *const *lines, const int *kinds, int n, int rows,
                        int x, int bottom, int size);

extern const char *const eb_size_names[EB_SIZE_COUNT];
extern const char *const eb_smooth_names[EB_SMOOTH_COUNT];

#endif
