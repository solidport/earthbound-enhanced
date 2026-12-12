/* Online play sessions: host or join a game, see the other players, chat.
 *
 * One host, up to NP_MAX_PLAYERS - 1 joiners, over UDP (udp.h). The host
 * relays what each player sends to the others. Messages are either
 * reliable (chat, players joining and leaving: resent until acknowledged,
 * delivered in order) or latest-wins (where each player is: sent 20 times a
 * second, old ones dropped).
 *
 * Nothing here knows about the game: the engine fills in np_presence_t and
 * draws what comes back. Time is passed in (milliseconds), so tests can run
 * several sessions in one process. */
#ifndef EB_NETPLAY_H
#define EB_NETPLAY_H

#include <stdint.h>

#define NP_PORT        52525
#define NP_PROTO       3
#define NP_MAX_PLAYERS 16
#define NP_NAME_MAX    16      /* player and game names, without the NUL */
#define NP_CHAT_MAX    80      /* one chat line */
#define NP_VERSION_MAX 15
#define NP_PLATFORM_MAX 11    /* "Wii U", "Windows", "Linux"... */
/* players through the internet relay (relay.h) have addresses of their own:
 * 0.0.1.N (N their number in the relay's room; 0 the host), port 1 */
#define NP_RELAY_IP(n) (0x00000100u | (uint32_t)(n))
#define NP_RELAY_PORT  1

enum { NP_OFFLINE, NP_HOSTING, NP_CONNECTING, NP_CONNECTED, NP_FAILED };

/* where a player's party leader is and how it looks */
typedef struct {
    uint16_t x, y;             /* world position, pixels */
    uint16_t sprite;           /* the game's sprite group */
    uint8_t  dir;              /* 0..7, the game's directions */
    uint8_t  frame;            /* walking frame */
    uint8_t  flags;            /* NP_PF_* */
    uint8_t  reserved;         /* bits 0-1: the sprite's priority; 2-7: the New Game+ cycle (63 and on) */
} np_presence_t;

enum {
    NP_PF_SHOWN  = 1,          /* on the map (not in a battle, menu or scene) */
    NP_PF_BATTLE = 2,          /* in a battle */
    NP_PF_AWAY   = 4,          /* away: no button, key or tap for 15 minutes */
};

typedef struct {
    uint8_t  id;               /* 0 = host */
    char     name[NP_NAME_MAX + 1];
    int      has_presence;
    np_presence_t presence;
    uint32_t presence_ms;      /* when it last changed */
    uint32_t ping_ms;          /* to the host (the host itself: 0) */
    int      is_you;
    char     platform[NP_PLATFORM_MAX + 1];   /* what they play on ("" not said) */
} np_player_t;

enum { NP_LINE_CHAT, NP_LINE_GAME, NP_LINE_WHISPER, NP_LINE_NOTE,
       NP_LINE_NOTE_NG,       /* NP_LINE_NOTE_NG + 0..8: news from New Game+ 1 .. 8, and 9 or later */
       NP_LINE_GOOD = NP_LINE_NOTE_NG + 9,   /* news in green: a SMAAAAASH!! the party landed */
       NP_LINE_BAD,           /* news in red: a SMAAAAASH!! landed on the party */
       NP_LINE_KINDS };
typedef struct {
    uint8_t from;              /* player id, or 0xFF for game messages */
    uint8_t kind;              /* NP_LINE_*: said to all, the game's own, said to you alone (or by you), news */
    char    text[NP_CHAT_MAX + NP_NAME_MAX + 32];
} np_chat_t;

#define NP_TRADE_MAX 200       /* one trade message (the frontend's own format) */

typedef struct {
    uint32_t ip;
    uint16_t port;
    uint8_t  players, max_players;
    char     host[NP_NAME_MAX + 1];
    char     game[NP_NAME_MAX + 1];
    char     version[NP_VERSION_MAX + 1];
    uint32_t seen_ms;
} np_lan_game_t;

typedef struct np np_t;

np_t *np_create(const char *version);       /* this game's version string */
void  np_destroy(np_t *np);                 /* leaves any game first */
/* what this device is, for the others' "joined from..." line ("" not said) */
void  np_set_platform(np_t *np, const char *platform);
/* hosting with a relay room open: its code, for the host's note of how
 * someone came in ("" or NULL: no room) */
void  np_set_room_code(np_t *np, const char *code);
/* the internet relay to use (its packets come and go as above), or NULL;
 * the caller keeps it and opens it (host a room, or join one: then join
 * NP_RELAY_IP(0):NP_RELAY_PORT); np_tick drives it */
struct eb_relay;
void  np_set_relay(np_t *np, struct eb_relay *relay);

/* Host a game on port (0 = NP_PORT). Returns 0 or -1 (see np_status). */
int   np_host(np_t *np, uint16_t port, const char *player_name, const char *game_name, int max_players);
/* Join the game at ip:port. Returns 0 if trying, -1 if it couldn't start. */
int   np_join(np_t *np, uint32_t ip, uint16_t port, const char *player_name);
/* Leave (joiners) or close (host) the game; the others are told. */
void  np_leave(np_t *np);

/* Call every frame: receives, resends, keeps the connection alive. */
void  np_tick(np_t *np, uint32_t now_ms);

int   np_state(const np_t *np);
const char *np_status(const np_t *np);      /* a line for the menu */
int   np_my_id(const np_t *np);

/* The local player's party leader; sent on the next ticks. NULL: hidden. */
void  np_set_presence(np_t *np, const np_presence_t *p);

/* Everyone in the game, you included. Returns how many. */
int   np_players(const np_t *np, np_player_t *out, int max);

/* Send a chat line to everyone. Returns 0, or -1 if not in a game or the
 * line couldn't be queued. */
int   np_chat(np_t *np, const char *text);
/* Next line for the chat log (chat and game messages). Returns 1 or 0. */
int   np_chat_next(np_t *np, np_chat_t *out);
/* say something to one player only (their id); 0 if sent */
int   np_whisper(np_t *np, int to, const char *text);
/* news everyone sees as a line of its own (someone found something) */
int   np_note(np_t *np, const char *text);
/* the same, from a New Game+ cycle (0: the original game): its own colour */
int   np_note_tier(np_t *np, const char *text, int cycle);
/* the same in green (good: 1) or red (bad: 0) */
int   np_note_tint(np_t *np, const char *text, int good);
/* trading: a message to one player, and the next one that came for you */
int   np_trade_send(np_t *np, int to, const uint8_t *data, int len);
int   np_trade_next(np_t *np, int *from, uint8_t *data, int *len);
/* the game's name (what the host called it) */
const char *np_game_name(const np_t *np);

/* LAN games: start looking (target 0 = broadcast on the network; port 0 =
 * NP_PORT), list what answers. */
int   np_lan_scan(np_t *np, uint32_t target, uint16_t port);
void  np_lan_stop(np_t *np);
int   np_lan_games(const np_t *np, np_lan_game_t *out, int max);

/* Tests: drop this share of outgoing packets (0-100). */
void  np_test_loss(np_t *np, int percent, uint32_t seed);

#endif
