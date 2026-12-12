/* See online.h. */
#include "online.h"
#include "netplay.h"
#include "udp.h"
#include "remote.h"
#include "enhanced.h"
#include "platform.h"
#include "snes_hw.h"
#include "cpu65.h"
#include "version.h"
#include "lobby.h"
#include "eb_items.h"
#include "inventory.h"
#include "rematch.h"
#include "playerprofile.h"
#include "record.h"                 /* (eb_record_number) */
#include "../common/rematch.h"      /* (eb_rm_facing) */
#include "upnp.h"
#include "relay.h"
#include "chatlayer.h"
#include "ngcolour.h"
#ifdef EB_HAVE_LOBBY
#include "net.h"
#include "updater.h"
#endif

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern int g_wide_battle;

#define GS              0x97F5                     /* GAME_STATE */
#define GS_LEADER_X     (GS + 130)
#define GS_LEADER_Y     (GS + 134)
#define GS_PARTY_ENTS   (GS + 162)                 /* party_entities: [0] is the leader */
#define PARTY_CHARS     0x99CE                     /* PARTY_CHARACTERS: name (5 bytes) first */
#define ENT_SCRIPT      0x0A62
#define ENT_ANIM_FRAME  0x10F2
#define ENT_DIRECTION   0x2AF6
#define ENT_SPRITE_IDS  0x2CD6
#define ENT_MAX         30
#define ENT_TICK_HIGH   0x10B6                     /* ENTITY_TICK_CALLBACK_HIGH: bit 15 no ticks, bit 14 no moves */
#define ENT_TICK_LOW    0x107A                     /* ENTITY_TICK_CALLBACK_LOW */
#define PARTY_LEADER_TICK 0xC05200u                /* the tick that walks the party with the buttons */
#define ENT_NEXT        0x0A9E                     /* ENTITY_NEXT_ENTITY_TABLE (offsets, negative: the end) */
#define ENT_FIRST       0x0A50                     /* FIRST_ENTITY */
#define WR_WINDOW_HEAD  0x88E0                     /* WINDOW_HEAD: 0xFFFF no window open */
#define WR_OPEN_WINDOWS 0x88E4                     /* OPEN_WINDOW_TABLE */
#define WIN_COMMAND     0x00                       /* the pause menu's commands (Talk to, Goods...) */
#define WIN_TEXT        0x01
#define FROZEN          0xC000
#define MAX_PLAYERS_HOSTED 16

static inline uint16_t wram16(uint32_t a) { return (uint16_t)(g_wram[a] | g_wram[a + 1] << 8); }

static np_t *np;
static int joinable_lan, joinable_net[6], n_joinable_net;   /* the Join list: network games first, then internet ones (index into net_games) */
static int naming;                                         /* the chat box is asking for the game's name */
static int addressing;                                     /* the chat box is asking for a host's address */
static char addr_note[64];                                 /* Join by address: why it couldn't start ("" none) */
static int want_menu;                                      /* show the Online page (a join by address under way) */
static int menu_kind;                                      /* or another: 2 the trade question, 3 Trade, 4 waiting, 5 done */
static int whisper_to = -1;                                /* the chat box is for one player (their id) */
static int line_player[NP_MAX_PLAYERS];                    /* the Online players lines: ids (you: -1) */
static int line_you[NP_MAX_PLAYERS], line_count;           /* (which line is you; how many lines) */
static uint32_t last_activity;                             /* a button, key, tap or click (SDL_GetTicks) */
#define AWAY_MS (15u * 60u * 1000u)
void online_activity(void) { last_activity = SDL_GetTicks() | 1; }
static int me_away(void)
{
    if (!last_activity) last_activity = SDL_GetTicks() | 1;
    return SDL_GetTicks() - last_activity > AWAY_MS;
}
static int pending_player = -1;                            /* a player clicked on the map: the Online page opens on them */
static int was_state = NP_OFFLINE, in_game_now, scanning, ignore_text;
static int my_prio = 2;                                    /* the sprite priority the game gave our leader */
static uint32_t frames;

/* the others on the map, smoothed between the 20 updates a second */
static struct { int used; uint8_t id; float x, y; char name[NP_NAME_MAX + 1]; int battle, cycle; } rp[EB_REMOTE_MAX];
/* each player's New Game+ cycle, as their presence says (their name's colour) */
static uint8_t pl_cycle[NP_MAX_PLAYERS];

/* this console's address on its network: asked of the system now and
 * then, not every frame (the menu shows it) */
static uint32_t local_ip(void)
{
    static uint32_t ip, at;
    uint32_t now = SDL_GetTicks();
    if (!at || now - at > 10000) { ip = eb_udp_local_ip(); at = now | 1; }
    return ip;
}

/* the chat history: the last lines, shown in the glass window while in a
 * game (more of them while typing); kinds as np_chat_t's (NP_LINE_*) */
#define LOG_LINES 100
static char log_text[LOG_LINES][NP_CHAT_MAX + NP_NAME_MAX + 32];
static int log_kind[LOG_LINES];
static long long log_time[LOG_LINES];   /* when each came (the console's clock) */
static int log_link[LOG_LINES];         /* a "Trade" link's player (EB_CHAT_KIND_TRADE lines), else -1 */
static int log_n;
static uint32_t log_last;               /* when the newest line came (frames) */
static unsigned log_version;            /* changes whenever the window would look different */
static int log_scroll;                  /* the newest lines left out: looking back (0: the newest shown) */
static uint32_t log_scrolled_at;        /* when it was last scrolled (SDL ticks) */

static void log_kind_add(const char *text, int kind)
{
    if (log_n == LOG_LINES) {
        memmove(log_text, log_text + 1, sizeof log_text[0] * (LOG_LINES - 1));
        memmove(log_kind, log_kind + 1, sizeof log_kind[0] * (LOG_LINES - 1));
        memmove(log_time, log_time + 1, sizeof log_time[0] * (LOG_LINES - 1));
        memmove(log_link, log_link + 1, sizeof log_link[0] * (LOG_LINES - 1));
        log_n--;
    }
    snprintf(log_text[log_n], sizeof log_text[log_n], "%s", text);
    log_time[log_n] = (long long)time(NULL);
    log_link[log_n] = -1;
    log_kind[log_n++] = kind;
    if (log_scroll > 0 && log_scroll < log_n - 1) log_scroll++;   /* looking back: the same lines stay in view */
    log_last = frames;
    log_version++;
    eb_log("online: %s", text);
}
static void log_add(const char *text) { log_kind_add(text, NP_LINE_GAME); }
/* to you alone, with "Trade" in it a link to a trade request with them */
static void log_trade_link(const char *text, int player)
{
    log_kind_add(text, EB_CHAT_KIND_TRADE);
    log_link[log_n - 1] = player;
}
static void whisper_me(const char *text) { log_kind_add(text, NP_LINE_WHISPER); }

/* ---- the internet game list (tools/lobby) ---------------------------------- */
#define LOBBY_CA  EB_DATA_ROOT "/cacert.pem"
#define LOBBY_UA  "EarthBound-Enhanced/" EB_VERSION_STRING
#define NET_GAMES 16                       /* read from the list; the Join page shows up to 6 */
static lobby_game_t net_games[NET_GAMES];
static int n_net_games;
enum { LJ_NONE, LJ_REGISTER, LJ_UNREGISTER, LJ_LIST };
static int lobby_job, lobby_listing, lobby_failed;
static uint32_t lobby_next_register, lobby_next_list;
static char lobby_id[33], public_ip[16];
static eb_relay_t *relay;                  /* the internet relay (see below) */
static int joined_far;                     /* the last join was over the internet (by the list or an address) */
static char joined_addr[64];               /* the host's address (or name), as joined; "" none known (Game Session) */
static char joined_code[8];                /* the game's relay code (its join code), as joined; "" none */
static void note_joined(uint32_t ip, uint16_t port)
{
    char a[16];
    eb_udp_format_ip(ip, a);
    if (port && port != NP_PORT) snprintf(joined_addr, sizeof joined_addr, "%s:%u", a, (unsigned)port);
    else snprintf(joined_addr, sizeof joined_addr, "%s", a);
}

#ifdef EB_HAVE_LOBBY
static int net_free(void)
{
    const upd_status_t *u = upd_status();
    if (u && (u->state == UPD_CHECKING || u->state == UPD_DOWNLOADING)) return 0;   /* the updater's turn */
    eb_net_info_t n;
    eb_net_poll(&n);
    return n.state != EB_NET_BUSY;
}
extern int eb_launcher_version;                    /* 0 when built in; POST came with launcher v4 */
#ifdef __WIIU__
/* (weak: the engine still loads on launcher 3, which hasn't got it) */
extern __typeof__(eb_net_post) eb_net_post __attribute__((weak));
#endif
static void lobby_post(int job, const char *path, const char *body)
{
    if (eb_launcher_version && eb_launcher_version < 4) return;
#ifdef __WIIU__
    if (!eb_net_post) return;
#endif
    char url[128];
    snprintf(url, sizeof url, "%s%s", LOBBY_URL, path);
    uint32_t t0 = SDL_GetTicks();
    if (eb_net_post(url, body, strlen(body), "application/json", LOBBY_CA, LOBBY_UA) == 0) lobby_job = job;
    uint32_t took = SDL_GetTicks() - t0;
    if (took > 20) eb_log("online: starting a request to the game list took %u ms", (unsigned)took);
}
static void lobby_tick(void)
{
    uint32_t now = SDL_GetTicks();
    if (lobby_job != LJ_NONE) {
        eb_net_info_t n;
        eb_net_poll(&n);
        if (n.state == EB_NET_BUSY) return;
        int job = lobby_job;
        lobby_job = LJ_NONE;
        if (n.state != EB_NET_DONE || !n.data) {
            if (!lobby_failed) eb_log("online: the internet game list didn't answer (%s)", n.error);
            lobby_failed = 1;
            return;
        }
        lobby_failed = 0;
        if (job == LJ_REGISTER) {
            char ip[16], id[33];
            if (lobby_parse_register(n.data, ip, id)) {
                if (strcmp(ip, public_ip) != 0) eb_log("online: listed on the internet; your public address is %s", ip);
                snprintf(public_ip, sizeof public_ip, "%s", ip);
                snprintf(lobby_id, sizeof lobby_id, "%s", id);
            }
        } else if (job == LJ_LIST) {
            /* every version's games: yours first, the others marked (needs ...) */
            static lobby_game_t all[NET_GAMES];
            int got = lobby_parse_list(n.data, all, NET_GAMES), k = 0;
            for (int pass = 0; pass < 2; pass++)
                for (int i = 0; i < got; i++)
                    if ((strcmp(all[i].version, EB_VERSION_STRING) == 0) == (pass == 0)) net_games[k++] = all[i];
            n_net_games = k;
        }
        return;
    }
    if (!net_free()) return;
    int st = np_state(np);
    if (st == NP_HOSTING && (int32_t)(now - lobby_next_register) >= 0) {
        np_player_t pl[NP_MAX_PLAYERS];
        int players = np_players(np, pl, NP_MAX_PLAYERS);
        char local[16] = "", body[384];
        uint32_t me = local_ip();
        if (me) eb_udp_format_ip(me, local);
        const char *code = relay && eb_relay_state(relay) == EB_RELAY_OPEN && eb_relay_is_host(relay) ? eb_relay_code(relay) : "";
        if (lobby_register_body(body, sizeof body, lobby_id, np_game_name(np), pl[0].name, EB_VERSION_STRING,
                                NP_PORT, players < 1 ? 1 : players, MAX_PLAYERS_HOSTED, local, code, eb_upnp_state() == EB_UPNP_OPEN) < 0) return;
        lobby_post(LJ_REGISTER, "/register", body);
        lobby_next_register = now + 60000;
    } else if (lobby_listing && st != NP_HOSTING && (int32_t)(now - lobby_next_list) >= 0) {
        char url[128];
        snprintf(url, sizeof url, "%s/list", LOBBY_URL);
        if (eb_net_begin(url, NULL, LOBBY_CA, LOBBY_UA) == 0) lobby_job = LJ_LIST;
        lobby_next_list = now + 8000;
    }
}
static void lobby_unlist(void)
{
    if (!lobby_id[0]) return;
    char body[96];
    lobby_unregister_body(body, sizeof body, lobby_id);
    lobby_id[0] = 0;
    if (lobby_job == LJ_NONE && net_free()) lobby_post(LJ_UNREGISTER, "/unregister", body);
}
#else   /* a build without the network helper: network games only */
static void lobby_tick(void) {}
static void lobby_unlist(void) {}
#endif

/* ---- the internet relay (relay.h) ------------------------------------------
 * A host opens a room on the relay as well (Online > Relay, on at first),
 * and lists its code with the game; a player who can't reach the host
 * directly in a few seconds goes through the relay instead. A friend can
 * also type the code in Join by address (it shows in Game Session). */
#define RELAY_IPS 4
static uint32_t relay_ips[RELAY_IPS], relay_resolved_at;
static int relay_nips, relay_next_ip;      /* the relay's addresses (its name has a few): tried in turn */
static int relay_said;                     /* the host's room: its code told (1), the failure (2), closed after being open (3) */
static int relay_code_said;            /* the room's code said in the chat (once a game: /showjoin after that) */
static uint32_t relay_retry_at;
static int relay_trying;                   /* a try to open the room is under way (not yet counted) */
static int relay_fails;                    /* tries in a row that didn't work */
/* soon, then less often: 2, 4, 8, 15 and 30 seconds, then every minute */
static uint32_t relay_wait(int fails)
{
    static const uint32_t w[] = { 2000, 4000, 8000, 15000, 30000 };
    return fails >= 1 && fails <= 5 ? w[fails - 1] : 60000;
}
static char join_code[8];                  /* the game joined has a room: the way in if direct doesn't answer */
static uint32_t join_started;
static int join_via_relay;
static int relay_on;                       /* hosting asked the relay for a room (the setting, as it was then or since) */
/* the address to try next (looked up again every half hour, or after a
 * failed try asked for it: relay_resolved_at = 0) */
static uint32_t relay_address(void)
{
    uint32_t now = SDL_GetTicks();
    if (!relay_nips || !relay_resolved_at || now - relay_resolved_at >= 30u * 60u * 1000u) {
        uint32_t ips[RELAY_IPS];
        int n = eb_udp_resolve_all(EB_RELAY_NAME, ips, RELAY_IPS);
        if (n <= 0) {
            eb_log("online: relay: couldn't find it (%s)", eb_udp_error());
            if (!relay_nips) return 0;                     /* (the addresses known before, if any) */
        } else {
            memcpy(relay_ips, ips, sizeof ips[0] * (size_t)n);
            if (n != relay_nips) relay_next_ip = 0;
            relay_nips = n;
            relay_resolved_at = now ? now : 1;
        }
    }
    return relay_ips[relay_next_ip++ % relay_nips];
}
static void relay_stop(void)
{
    if (relay) eb_relay_close(relay);
    if (np) { np_set_relay(np, NULL); np_set_room_code(np, ""); }
    join_code[0] = 0;
    join_via_relay = 0;
    relay_said = 0;
    relay_trying = 0;
    relay_fails = 0;
}
/* To you alone, once, as you start hosting: your IP address on your
 * network and on the internet (waiting a moment for the game list to say
 * the second); never again by itself: /showip says it whenever asked */
static uint32_t host_note_at;          /* hosting began (frames | 1): the note waits for the internet address */
static void my_ip_line(char *t, size_t cap, const char *lead)
{
    char me[16];
    uint32_t ip = local_ip();
    eb_udp_format_ip(ip, me);
    int hosting = np && np_state(np) == NP_HOSTING;   /* (the internet address: known while hosting, from the game list) */
    if (ip && hosting && public_ip[0]) snprintf(t, cap, "%sYour IP address: %s on your network, %s on the internet.", lead, me, public_ip);
    else if (ip) snprintf(t, cap, "%sYour IP address on your network: %s.", lead, me);
    else if (hosting && public_ip[0]) snprintf(t, cap, "%sYour IP address on the internet: %s.", lead, public_ip);
    else snprintf(t, cap, "%sYour IP address isn't known just now.", lead);
}
static void hosting_note(void)
{
    char lead[NP_NAME_MAX + 32], t[NP_CHAT_MAX + 96];
    const char *who = "You";
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np_players(np, pl, NP_MAX_PLAYERS);
    for (int i = 0; i < n; i++) if (pl[i].is_you && pl[i].name[0]) who = pl[i].name;
    snprintf(lead, sizeof lead, "(to you) %s is hosting. ", who);
    my_ip_line(t, sizeof t, lead);
    whisper_me(t);
}
static void hosting_note_tick(void)
{
    if (!host_note_at) return;
    if (np_state(np) != NP_HOSTING) { host_note_at = 0; return; }
    if (!public_ip[0] && frames - host_note_at < 6 * 60) return;   /* (the game list answers within a few seconds) */
    host_note_at = 0;
    hosting_note();
}
/* To you alone, once you're in: whose game, and how you came in (the
 * host's IP address and the relay code, whichever there are) */
static uint32_t joined_note_at;
static void joined_note(void)
{
    if (!joined_note_at || np_state(np) != NP_CONNECTED) { joined_note_at = 0; return; }
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np_players(np, pl, NP_MAX_PLAYERS);
    const char *host = NULL;
    for (int i = 0; i < n; i++) if (pl[i].id == 0) host = pl[i].name;
    if (!host && frames - joined_note_at < 180) return;  /* (the host's name comes just after the welcome) */
    joined_note_at = 0;
    char addr[64] = "", how[96] = "", t[NP_CHAT_MAX + 96];
    snprintf(addr, sizeof addr, "%s", joined_addr);
    char *colon = strchr(addr, ':');
    if (colon && !strchr(colon + 1, ':')) *colon = 0;      /* (the address without its port) */
    int is_ip = addr[0] != 0;
    for (const char *c = addr; *c; c++) if ((*c < '0' || *c > '9') && *c != '.') is_ip = 0;
    if (addr[0] && joined_code[0]) snprintf(how, sizeof how, ": %s %s, relay code %s", is_ip ? "IP address" : "address", addr, joined_code);
    else if (addr[0]) snprintf(how, sizeof how, ": %s %s", is_ip ? "IP address" : "address", addr);
    else if (joined_code[0]) snprintf(how, sizeof how, ": relay code %s", joined_code);
    const char *game = np_game_name(np);
    if (host && game && game[0]) snprintf(t, sizeof t, "(to you) You joined %s's game \"%s\"%s.", host, game, how);
    else if (host) snprintf(t, sizeof t, "(to you) You joined %s's game%s.", host, how);
    else snprintf(t, sizeof t, "(to you) You joined the game%s.", how);
    whisper_me(t);
}

static int relay_open_room(void)
{
    if (!relay) relay = eb_relay_create();
    if (!relay) return -1;
    relay_trying = 1;                                      /* (counted by relay_news if it doesn't open) */
    uint32_t ip = relay_address();
    if (!ip) { eb_relay_close(relay); return -1; }
    char a[16];
    eb_udp_format_ip(ip, a);
    eb_log("online: relay: opening a room (%s, try %d)", a, relay_fails + 1);
    if (eb_relay_host(relay, ip, EB_RELAY_PORT, EB_RELAY_NAME, SDL_GetTicks()) != 0) return -1;
    np_set_relay(np, relay);
    return 0;
}
static int relay_join_room(const char *code, const char *name)
{
    if (!relay) relay = eb_relay_create();
    if (!relay) return -1;
    uint32_t ip = relay_address();
    if (!ip) return -1;
    if (eb_relay_join(relay, ip, EB_RELAY_PORT, EB_RELAY_NAME, code, SDL_GetTicks()) != 0) {
        eb_log("online: relay: %s", eb_relay_error(relay));
        return -1;
    }
    np_set_relay(np, relay);
    join_via_relay = 1;
    return np_join(np, NP_RELAY_IP(0), NP_RELAY_PORT, name);
}
/* joining: straight to the host (ip, port; 0 none known), or through its
 * room (code; "" none). relay_first: the room before the host itself (its
 * router keeps players out); the other way is tried if the first fails. */
static uint32_t join_direct_ip;
static uint16_t join_direct_port;
static char join_name[16];
static int join_tried_other;
/* joining through the relay alone (a code, no other way in): a connection
 * that didn't get through is tried again twice, after 2 and 5 seconds */
static int join_retries;
static uint32_t join_retry_at;
static char retry_code[8], retry_name[16];
static void start_join(uint32_t ip, uint16_t port, const char *name, const char *code, int relay_first)
{
    relay_stop();
    if (!join_retry_at) join_retries = 0;                /* (a new join, not a try again) */
    join_retry_at = 0;
    join_direct_ip = ip;
    join_direct_port = port;
    snprintf(join_name, sizeof join_name, "%s", name);
    snprintf(join_code, sizeof join_code, "%s", code ? code : "");
    snprintf(joined_code, sizeof joined_code, "%s", join_code);   /* (Game Session: the host's address and the code, whichever are known) */
    joined_addr[0] = 0;
    if (ip) note_joined(ip, port);
    join_tried_other = 0;
    join_started = SDL_GetTicks();
    if (join_code[0] && (relay_first || !ip)) {
        if (relay_join_room(join_code, name) == 0) { eb_log("online: joining through the relay (room %s) as %s", join_code, name); return; }
        eb_log("online: the relay can't be reached; straight to the host");
        join_tried_other = 1;
        np_set_relay(np, NULL);
        join_via_relay = 0;
    }
    if (!ip) { snprintf(addr_note, sizeof addr_note, "The relay can't be reached just now."); return; }
    note_joined(ip, port);
    char a[16];
    eb_udp_format_ip(ip, a);
    if (np_join(np, ip, port, name) == 0) eb_log("online: joining %s:%u as %s", a, (unsigned)port, name);
}
/* a relay failure worth trying again: not getting through (not "no such
 * room" or "full", which the relay itself said) */
static int starts_with(const char *s, const char *start)
{
    while (*start) if (*s++ != *start++) return 0;          /* (strncmp: not in launcher 3) */
    return 1;
}
static int relay_failure_passing(void)
{
    const char *e = relay ? eb_relay_error(relay) : "";
    return starts_with(e, "no connection") || starts_with(e, "the relay didn't answer") || starts_with(e, "the connection to the relay broke");
}
/* every frame while joining: the other way in, if the first didn't work */
static void join_tick(void)
{
    if (join_retry_at && (int32_t)(SDL_GetTicks() - join_retry_at) >= 0) {   /* the relay again */
        join_retry_at = 1;                                 /* (start_join: a try again) */
        eb_log("online: joining through the relay again (room %s, try %d)", retry_code, join_retries + 1);
        joined_far = 1;
        start_join(0, 0, retry_name, retry_code, 1);
        return;
    }
    int st0 = np_state(np);
    if (join_via_relay && !join_direct_ip && st0 == NP_FAILED && join_retries < 2 && relay_failure_passing()) {
        eb_log("online: the relay wasn't reached (%s); trying again", eb_relay_error(relay));
        join_retries++;
        snprintf(retry_code, sizeof retry_code, "%s", join_code);
        snprintf(retry_name, sizeof retry_name, "%s", join_name);
        join_retry_at = SDL_GetTicks() + (join_retries == 1 ? 2000u : 5000u);
        snprintf(addr_note, sizeof addr_note, "Reaching the relay... (try %d of 3)", join_retries + 1);
        np_leave(np);                                      /* (offline until then: quietly) */
        return;
    }
    if (!join_code[0] || join_tried_other) return;
    int st = np_state(np);
    if (!join_via_relay && st == NP_CONNECTING && SDL_GetTicks() - join_started > 3000) {
        eb_log("online: no answer from the host directly; through the relay (room %s)", join_code);
        join_tried_other = 1;
        np_leave(np);
        if (relay_join_room(join_code, join_name) != 0) { relay_stop(); snprintf(addr_note, sizeof addr_note, "No answer, and the relay can't be reached."); }
    } else if (join_via_relay && st == NP_FAILED && join_direct_ip) {
        eb_log("online: through the relay didn't work (%s); straight to the host", relay ? eb_relay_error(relay) : "");
        join_tried_other = 1;
        relay_stop();
        note_joined(join_direct_ip, join_direct_port);
        np_join(np, join_direct_ip, join_direct_port, join_name);
    }
}

/* the hero's name, from the game's own letters (ASCII + 0x30) */
static void hero_name(char *out, int cap)
{
    int n = 0;
    for (int i = 0; i < 5 && n < cap - 1; i++) {
        uint8_t c = g_wram[PARTY_CHARS + i];
        if (!c) break;
        out[n++] = c >= 0x50 && c < 0xAF ? (char)(c - 0x30) : '?';
    }
    out[n] = 0;
    if (!n) snprintf(out, (size_t)cap, "Player");
}

/* where the local party leader is and how it looks, if it is on the map */
static int leader_presence(np_presence_t *p)
{
    if (!in_game_now || !g_wide_overworld) return 0;
    int e = wram16(GS_PARTY_ENTS);
    if (e < 0 || e >= ENT_MAX || wram16(ENT_SCRIPT + e * 2) == 0xFFFF) return 0;
    memset(p, 0, sizeof *p);
    p->x = wram16(GS_LEADER_X);
    p->y = wram16(GS_LEADER_Y);
    p->sprite = wram16(ENT_SPRITE_IDS + e * 2);
    p->dir = g_wram[ENT_DIRECTION + e * 2] & 7;
    p->frame = wram16(ENT_ANIM_FRAME + e * 2) == 2;          /* walkers: step 0 or 2 */
    /* the priority the game gave the leader's sprites (lower behind a roof
     * or a fence): the sprites drawn where the leader stands. None there:
     * the leader isn't drawn (riding in something), so not shown */
    static uint8_t buf[64 * 80];                         /* (not on the engine's stack) */
    int w, h, mx, my;
    if (!remote_picture(p->sprite, p->dir, p->frame, buf, sizeof buf, &w, &h, &mx, &my)) return 0;
    int hofs = 0, vofs = 0;
    remote_screen_origin(&hofs, &vofs);
    int ox = (int16_t)p->x - hofs + mx, oy = (int16_t)p->y - vofs + my - 1;
    int found = -1;
    for (int i = 0; i < 128 && found < 0; i++) {
        const uint8_t *o = &g_ppu.oam[i * 4];
        uint8_t hi = (uint8_t)(g_ppu.oam[0x200 + i / 4] >> ((i & 3) * 2));
        int sx = o[0] | ((hi & 1) << 8);
        if (sx >= 256 + 64) sx -= 512;
        /* sprites lag the entity by a frame: near is enough. The game's top
         * sprite can start 8 lines above the picture (an odd number of
         * tiles high leaves its first row empty) */
        int dx = sx - ox, dy = o[1] - oy;
        if (dx >= -3 && dx <= 3 && dy >= -11 && dy <= 3) found = i;
    }
    if (found < 0) return 0;
    p->reserved = (g_ppu.oam[found * 4 + 3] >> 4) & 3;
    p->flags = NP_PF_SHOWN;
    return 1;
}

static void update_remotes(void)
{
    int st = np_state(np);
    if (st != NP_HOSTING && st != NP_CONNECTED) {
        g_nremote = 0;
        memset(rp, 0, sizeof rp);
        return;
    }
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np_players(np, pl, NP_MAX_PLAYERS), k = 0;
    for (int i = 0; i < n && k < EB_REMOTE_MAX; i++) {
        if (pl[i].is_you) continue;
        if (!rp[k].used || rp[k].id != pl[i].id) {
            memset(&rp[k], 0, sizeof rp[k]);
            rp[k].used = 1;
            rp[k].id = pl[i].id;
        }
        snprintf(rp[k].name, sizeof rp[k].name, "%s", pl[i].name);
        rp[k].cycle = pl[i].has_presence ? pl[i].presence.reserved >> 2 : 0;
        eb_remote_t *r = &g_remote[k];
        const np_presence_t *p = &pl[i].presence;
        int shown = pl[i].has_presence && (p->flags & NP_PF_SHOWN);
        if (shown) {
            float tx = (float)(int16_t)p->x, ty = (float)(int16_t)p->y;
            float dx = tx - rp[k].x, dy = ty - rp[k].y;
            if (!r->shown || dx * dx + dy * dy > 64.0f * 64.0f) { rp[k].x = tx; rp[k].y = ty; }   /* appeared, or a door */
            else { rp[k].x += dx * 0.35f; rp[k].y += dy * 0.35f; }
            r->x = (int16_t)(rp[k].x + (rp[k].x >= 0 ? 0.5f : -0.5f));
            r->y = (int16_t)(rp[k].y + (rp[k].y >= 0 ? 0.5f : -0.5f));
            r->sprite = p->sprite;
            r->dir = p->dir & 7;
            r->step = p->frame & 1;
            r->prio = p->reserved & 3;
        }
        rp[k].battle = shown && (p->flags & NP_PF_BATTLE);   /* (stands where the battle began: the tag says so) */
        r->shown = (uint8_t)shown;
        k++;
    }
    /* bosses waiting for a rematch nearby (rematch.h), drawn as the players are */
    for (int f = 0; k < EB_REMOTE_MAX; f++) {
        eb_remote_t b;
        if (!rematch_figure(f, &b)) break;
        if (!rp[k].used || rp[k].id != (uint8_t)(0xF0 + f)) {
            memset(&rp[k], 0, sizeof rp[k]);
            rp[k].used = 1;
            rp[k].id = (uint8_t)(0xF0 + f);
        }
        snprintf(rp[k].name, sizeof rp[k].name, "Rematch!");
        rp[k].battle = 0;
        rp[k].cycle = 0;
        b.prio = (uint8_t)my_prio;
        g_remote[k] = b;
        k++;
    }
    for (int i = k; i < EB_REMOTE_MAX; i++) rp[i].used = 0;
    g_nremote = k;
}

/* ---- menu --------------------------------------------------------------- */
/* label and value in one line of the menu: a shorter label if it's too
 * wide, and the value cut short (...) only if it still doesn't fit */
static void fit_line(char *out, size_t cap, const char *label, const char *shorter, const char *value)
{
    snprintf(out, cap, "%s%s", label, value);
    if (eb_text_width(out) <= EB_MENU_TEXT_W) return;
    char v[64];
    snprintf(v, sizeof v, "%s", value);
    size_t L = strlen(v);
    int cut = 0;
    for (;;) {
        snprintf(out, cap, "%s%s%s", shorter, v, cut ? "..." : "");
        if (eb_text_width(out) <= EB_MENU_TEXT_W || L <= 1) break;
        v[--L] = 0;
        cut = 1;
    }
}
static void menu_lines(void)
{
    static char status[64], ply[NP_MAX_PLAYERS][48], games[6][48];
    const char *pp[NP_MAX_PLAYERS], *gp[6];
    int st = np_state(np), state, nplayers = 0, ngames = 0;
    if (!eb_udp_available()) {
        state = EB_ONLINE_UNAVAILABLE;
        snprintf(status, sizeof status, "Not available: %s.", eb_udp_error());
    } else if (st == NP_HOSTING || st == NP_CONNECTING || st == NP_CONNECTED) {
        state = st == NP_CONNECTING ? EB_ONLINE_JOINING : EB_ONLINE_IN_GAME;
        if (st != NP_HOSTING) {                                   /* Game Session: the game, where its host is, its code */
            char addr[48] = "", code[40] = "";
            if (joined_addr[0]) fit_line(addr, sizeof addr, "Host's address: ", "Host: ", joined_addr);
            if (joined_code[0]) snprintf(code, sizeof code, "Game join code: %s", joined_code);
            eb_menu_set_online_session(np_game_name(np), addr, code);
        }
        if (st == NP_HOSTING) {
            char ip[16] = "";
            uint32_t me = local_ip();
            if (me) eb_udp_format_ip(me, ip);
            snprintf(status, sizeof status, "%s: Hosting.", np_game_name(np));
            /* the address on your network, and the one the internet sees */
            char addr[48], both[40];
            snprintf(both, sizeof both, "%s%s%s", ip[0] ? ip : "?", public_ip[0] ? " / " : "", public_ip);
            fit_line(addr, sizeof addr, "Address: ", "", both);
            char room[40] = "";                                   /* the relay room's code, for a friend to type */
            if (relay_on && relay && eb_relay_is_host(relay)) {
                int rs = eb_relay_state(relay);
                if (rs == EB_RELAY_OPEN) snprintf(room, sizeof room, "Game join code: %s", eb_relay_code(relay));
                else if (rs == EB_RELAY_CONNECTING) snprintf(room, sizeof room, "Game join code: (asking...)");
                else snprintf(room, sizeof room, "Relay: can't be reached just now");
            }
            eb_menu_set_online_session(np_game_name(np), addr, room);
        } else if (np_game_name(np)[0]) snprintf(status, sizeof status, "%s: %s", np_game_name(np), np_status(np));
        else snprintf(status, sizeof status, "%s", np_status(np));   /* (the name comes when the host answers) */
        /* Online players: you first, then everyone else */
        np_player_t pl[NP_MAX_PLAYERS];
        int n = np_players(np, pl, NP_MAX_PLAYERS);
        /* each line: the name; and its status (as on the GamePad's Online
         * players): away or not, and what's said on the right */
        static char det[NP_MAX_PLAYERS][24];
        const char *dp[NP_MAX_PLAYERS];
        int away[NP_MAX_PLAYERS], you[NP_MAX_PLAYERS];
        for (int pass = 0; pass < 2; pass++)
            for (int i = 0; i < n && nplayers < NP_MAX_PLAYERS; i++) {
                if (pl[i].is_you != !pass) continue;
                int k = nplayers;
                line_player[k] = pl[i].is_you ? -1 : pl[i].id;
                line_you[k] = pl[i].is_you;
                snprintf(ply[k], sizeof ply[k], "%s", pl[i].name);
                if (pl[i].is_you) snprintf(det[k], sizeof det[k], "%s", pl[i].id == 0 ? "you, host" : "you");
                else if (pl[i].has_presence && (pl[i].presence.flags & NP_PF_BATTLE)) snprintf(det[k], sizeof det[k], "in a battle");
                else if (pl[i].id == 0) snprintf(det[k], sizeof det[k], "host");
                else snprintf(det[k], sizeof det[k], "%u ms", (unsigned)pl[i].ping_ms);
                away[k] = pl[i].is_you ? me_away() : pl[i].has_presence && (pl[i].presence.flags & NP_PF_AWAY);
                you[k] = pl[i].is_you | eb_ng_tier(pl[i].is_you ? eb_game_ngplus() : pl[i].has_presence ? pl[i].presence.reserved >> 2 : 0) << 8;
                dp[k] = det[k];
                pp[k] = ply[k];
                nplayers++;
            }
        eb_menu_online_rows(dp, away, you, nplayers);
    } else if (!in_game_now) {
        state = EB_ONLINE_UNAVAILABLE;
        snprintf(status, sizeof status, "Load a save to play online.");
    } else {
        state = EB_ONLINE_OFF;
        if (addr_note[0]) snprintf(status, sizeof status, "%s", addr_note);
        else if (st == NP_FAILED && joined_far && strstr(np_status(np), "No answer from ") == np_status(np))
            snprintf(status, sizeof status, "Disconnected. Host or join a game to start");   /* (the address, and no answer, in the log) */
        else if (st == NP_FAILED) snprintf(status, sizeof status, "%s", np_status(np));
#ifdef EB_HAVE_LOBBY
        else snprintf(status, sizeof status, "Play alongside others, near or far.");
#else
        else snprintf(status, sizeof status, "Play alongside others on your network.");
#endif
        np_lan_game_t g[6];
        int nlan = np_lan_games(np, g, 6);
        static int last_ngames = -1;
        if (nlan != last_ngames) {
            if (nlan >= 0 && scanning) eb_log("online: %d game(s) on the network", nlan);
            last_ngames = nlan;
        }
        for (int i = 0; i < nlan; i++) {
            if (strcmp(g[i].version, EB_VERSION_STRING) != 0)
                snprintf(games[i], sizeof games[i], "%s (needs %s)", g[i].game, g[i].version);
            else snprintf(games[i], sizeof games[i], "%s  %u/%u", g[i].game, g[i].players, g[i].max_players);
            gp[i] = games[i];
        }
        ngames = nlan < 0 ? 0 : nlan;
        joinable_lan = ngames;
        n_joinable_net = 0;
        /* then the internet's, leaving out any also found on the network */
        for (int i = 0; i < n_net_games && ngames < 6; i++) {
            int dup = 0;
            for (int k = 0; k < nlan; k++) {
                char lip[16];
                eb_udp_format_ip(g[k].ip, lip);
                if (!strcmp(lip, net_games[i].local) || !strcmp(lip, net_games[i].ip)) dup = 1;
            }
            if (dup) continue;
            if (strcmp(net_games[i].version, EB_VERSION_STRING) != 0)
                snprintf(games[ngames], sizeof games[ngames], "%.19s (internet, needs %s)", net_games[i].name,
                         net_games[i].version[0] ? net_games[i].version : "another");
            else snprintf(games[ngames], sizeof games[ngames], "%s  %d/%d  (internet)", net_games[i].name, net_games[i].players, net_games[i].max);
            gp[ngames] = games[ngames];
            joinable_net[n_joinable_net++] = i;
            ngames++;
        }
    }
    if (state != EB_ONLINE_IN_GAME && state != EB_ONLINE_JOINING) eb_menu_set_online_session("", "", "");
    line_count = state == EB_ONLINE_IN_GAME ? nplayers : 0;
    eb_menu_online_info(state, status, pp, nplayers, MAX_PLAYERS_HOSTED, gp, ngames);
    if (pending_player >= 0) {                                  /* picked on the map: the cursor on them */
        int line = -1;
        for (int n = 0; n < nplayers; n++) if (line_player[n] == pending_player) line = n;
        if (line < 0 || eb_menu_online_pick_player(line)) pending_player = -1;
    }
}

/* hosting: first the game's name, in the chat box (Name's game to start) */
static void hook_host(void)
{
    char name[16], game[40];
    hero_name(name, sizeof name);
    snprintf(game, sizeof game, "%s's game", name);
    naming = 1;
    eb_chat_open_as("Game name:", game);
    eb_chat_allow_emoji(0);
    ignore_text = 1;
}
static int upnp_on;      /* hosting asked the router to open the door (Open router port, as it was then or since) */
static void host_named(const char *game)
{
    addr_note[0] = 0;
    join_retry_at = 0;                                   /* (a join waiting to try the relay again: not now) */
    upnp_on = g_settings.upnp;
    char name[16];
    hero_name(name, sizeof name);
    if (np_host(np, NP_PORT, name, game, MAX_PLAYERS_HOSTED) == 0) {
        eb_log("online: hosting \"%s\" on port %d as %s", np_game_name(np), NP_PORT, name);
        if (g_settings.upnp) eb_upnp_open(NP_PORT, local_ip(), SDL_GetTicks());   /* the router: let the internet in */
        relay_on = g_settings.relay;
        relay_said = 0;
        relay_fails = 0;
        if (relay_on) relay_open_room();                 /* (relay_news tells how it went, and tries again if it must) */
        lobby_next_register = SDL_GetTicks();            /* on the internet's list now */
        lobby_id[0] = 0;
        public_ip[0] = 0;
    } else eb_log("online: couldn't host: %s", np_status(np));
    menu_lines();
}
static void hook_scan(int on)
{
    if (on) addr_note[0] = 0;
    scanning = on;
    lobby_listing = on;
    if (on) lobby_next_list = SDL_GetTicks();
    if (on) {
        if (np_lan_scan(np, 0, 0) != 0) eb_log("online: couldn't look for games: %s", eb_udp_error());
        else eb_log("online: looking for games on the network");
    }
    else np_lan_stop(np);
}
static void hook_join(int i)
{
    char name[16], ip[16];
    hero_name(name, sizeof name);
    addr_note[0] = 0;
    if (i >= joinable_lan) {                                     /* a game on the internet */
        int k = i - joinable_lan;
        if (k < 0 || k >= n_joinable_net) return;
        const lobby_game_t *g = &net_games[joinable_net[k]];
        /* the same home network as the host: its local address */
        const char *addr = g->local[0] ? g->local : g->ip;
        uint32_t a = lobby_ip(addr);
        if (!a) return;
        np_lan_stop(np);
        scanning = 0; lobby_listing = 0;
        joined_far = !g->local[0];
        eb_log("online: joining %s at %s:%u%s%s", g->name, addr, g->port, joined_far && g->relay[0] ? ", room " : "", joined_far ? g->relay : "");
        /* over the internet with a room: through it first, unless the host's router is known to let players in */
        start_join(a, g->port, name, joined_far ? g->relay : "", !g->open);
        menu_lines();
        return;
    }
    np_lan_game_t g[6];
    int n = np_lan_games(np, g, 6);
    if (i < 0 || i >= n) return;
    eb_udp_format_ip(g[i].ip, ip);
    np_lan_stop(np);
    scanning = 0; lobby_listing = 0;
    joined_far = 0;
    relay_stop();
    joined_code[0] = 0;
    note_joined(g[i].ip, g[i].port);
    if (np_join(np, g[i].ip, g[i].port, name) == 0) eb_log("online: joining %s at %s:%u as %s", g[i].game, ip, g[i].port, name);
    menu_lines();
}
/* Join by address: the host's address typed in the chat box, a dotted
 * address or a name ("eb.example.com"), with ":port" if not the usual one */
static void hook_join_address(void)
{
    naming = 0;
    whisper_to = -1;
    addressing = 1;
    addr_note[0] = 0;
    eb_chat_open_as("Address:", g_settings.join_address);
    eb_chat_allow_emoji(0);
    ignore_text = 1;
}
static int private_ip(uint32_t a)
{
    return (a >> 24) == 10 || (a >> 20) == 0xAC1 || (a >> 16) == 0xC0A8 || (a >> 24) == 127;
}
static void join_typed(const char *text)
{
    char host[64];
    unsigned long port = NP_PORT;
    while (*text == ' ') text++;
    snprintf(host, sizeof host, "%s", text);
    size_t L = strlen(host);
    while (L && host[L - 1] == ' ') host[--L] = 0;
    if (!host[0]) return;
    want_menu = 1;                                   /* the Online page shows how it goes */
    snprintf(g_settings.join_address, sizeof g_settings.join_address, "%s", host);
    if (eb_settings_save(EB_SETTINGS_FILE) != 0) eb_log("online: couldn't save the address in %s", EB_SETTINGS_FILE);
    char code[8];
    if (eb_relay_is_code(host, code)) {              /* a relay code (a friend's Game Session shows it) */
        char name[16];
        hero_name(name, sizeof name);
        np_lan_stop(np);
        scanning = 0; lobby_listing = 0;
        joined_far = 1;
        start_join(0, 0, name, code, 1);
        return;
    }
    char *colon = strrchr(host, ':');
    if (colon) {
        char *end;
        port = strtoul(colon + 1, &end, 10);
        if (end == colon + 1 || *end || port < 1 || port > 65535) {
            snprintf(addr_note, sizeof addr_note, "After the colon goes a port (1 to 65535).");
            return;
        }
        *colon = 0;
    }
    if (!host[0] || strchr(host, ' ')) { snprintf(addr_note, sizeof addr_note, "That isn't an address."); return; }
    uint32_t ip, t0 = SDL_GetTicks();
    if (eb_udp_resolve(host, &ip) != 0) {
        eb_log("online: couldn't find %s (%s)", host, eb_udp_error());
        snprintf(addr_note, sizeof addr_note, "Couldn't find %.36s.", host);
        return;
    }
    char a[16], name[16];
    eb_udp_format_ip(ip, a);
    if (strcmp(a, host) != 0) eb_log("online: %s is %s (found in %u ms)", host, a, (unsigned)(SDL_GetTicks() - t0));
    hero_name(name, sizeof name);
    np_lan_stop(np);
    scanning = 0; lobby_listing = 0;
    joined_far = !private_ip(ip);
    relay_stop();
    joined_code[0] = 0;
    if (strcmp(a, host) != 0) {                        /* a name: shown as typed */
        if (port != NP_PORT) snprintf(joined_addr, sizeof joined_addr, "%.50s:%lu", host, port);
        else snprintf(joined_addr, sizeof joined_addr, "%s", host);
    } else note_joined(ip, (uint16_t)port);
    if (np_join(np, ip, (uint16_t)port, name) == 0) eb_log("online: joining %s:%lu by its address as %s", a, port, name);
}
/* Join by relay code: the six letters typed in the chat box */
static void hook_join_code(void)
{
    naming = 0;
    whisper_to = -1;
    addressing = 2;
    addr_note[0] = 0;
    eb_chat_open_as("Relay code:", "");
    eb_chat_allow_emoji(0);
    ignore_text = 1;
}
static void join_code_typed(const char *text)
{
    char t[24], code[8], name[16];
    while (*text == ' ') text++;
    snprintf(t, sizeof t, "%s", text);
    size_t L = strlen(t);
    while (L && t[L - 1] == ' ') t[--L] = 0;
    if (!t[0]) return;
    want_menu = 1;                                   /* the Online page shows how it goes */
    if (!eb_relay_is_code(t, code)) { snprintf(addr_note, sizeof addr_note, "A relay code is six letters and numbers."); return; }
    hero_name(name, sizeof name);
    np_lan_stop(np);
    scanning = 0; lobby_listing = 0;
    joined_far = 1;
    eb_log("online: joining by relay code %s as %s", code, name);
    start_join(0, 0, name, code, 1);
}
/* the menu to open for online play: 0 none, 1 Online, 2 the trade
 * question, 3 Trade, 4 a trade request waiting for its answer, 5 a trade
 * done */
int online_take_menu_request(void)
{
    int w = menu_kind ? menu_kind : want_menu ? 1 : 0;
    want_menu = 0;
    menu_kind = 0;
    return w;
}
static void hook_whisper(int line)
{
    if (line < 0 || line >= line_count || !online_can_chat()) return;
    if (line_you[line]) {                                   /* to yourself: a note only you see */
        whisper_to = np_my_id(np);
        eb_chat_open_as("To yourself:", "");
        ignore_text = 1;
        return;
    }
    if (line_player[line] < 0) return;
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np_players(np, pl, NP_MAX_PLAYERS);
    for (int i = 0; i < n; i++) if (pl[i].id == line_player[line]) {
        char prompt[24];
        snprintf(prompt, sizeof prompt, "To %s:", pl[i].name);
        whisper_to = pl[i].id;
        eb_chat_open_as(prompt, "");
        ignore_text = 1;
        return;
    }
}
static void hook_leave(void)
{
    join_retry_at = 0;
    lobby_unlist();
    np_leave(np);
    relay_stop();
    log_add("You left the game.");
    menu_lines();
}
static void hook_chat(void) { online_open_chat(); }

static void hook_trade(int action, int with, int item, int money);
static int hook_player(int line, char *name, int cap);
static void hook_profile(int line);
static int hook_trade_ok(int line);
static void hook_trade_with(int line);
static const eb_online_hooks hooks = { hook_host, hook_scan, hook_join, hook_leave, hook_chat, hook_whisper, hook_trade, hook_join_address, hook_join_code,
                                       hook_player, hook_profile, hook_trade_ok, hook_trade_with };


/* ---- trading --------------------------------------------------------------
 * A swap between two players on the screen together. Each puts up goods
 * and/or money (numbered: every change counts up), each says ready on what
 * both put up; any change makes those readies stale. When both are ready on
 * the same offers, the one with the lower player number checks their side
 * and tells the other to go ahead; that one checks theirs, swaps and says
 * done; then the first swaps too. Only goods that can be traded (no key
 * items, nothing equipped) and money up to what the game lets you carry.
 * Nothing changes during a battle. Finished trades are cheered in the chat
 * when both players have Trade announcements on. */
enum { T_OFFER = 1, T_READY, T_COMMIT, T_DONE, T_CLOSE,
       T_PROFILE_ASK = 0x20, T_PROFILE_PART };             /* (a profile asked for, and sent: see "profiles") */
enum { WHY_NO, WHY_GONE, WHY_ROOM, WHY_RICH, WHY_LEFT, WHY_FAR, WHY_BUSY, WHY_CHANGED, WHY_BATTLE, WHY_QUIET, WHY_DECLINED, WHY_SOON };
#define TRADE_DX 192                   /* "on the screen together": this far apart at most */
#define TRADE_DY 112
static struct {
    int on, peer;
    uint32_t tid;                      /* this trade's number (the one who started it picked it) */
    int my_item; uint32_t my_money; uint16_t my_ver;
    int their_item; uint32_t their_money; uint16_t their_ver; int have_theirs;
    int i_ready; uint16_t ready_mine, ready_theirs;          /* I said ready on these */
    int they_ready, they_news; uint16_t they_mine, they_theirs;   /* they did, on theirs and mine */
    int committing; uint32_t commit_at; /* (the lower number) told them to go ahead */
    int done_pending;                   /* (the lower number) their side is done: mine, outside a battle */
    int picks_from_them;                /* they started it: the page's picks follow */
    uint32_t asked;                     /* I asked them: when (waiting for their answer until have_theirs) */
} tr;
static int tr_waiting(void) { return tr.on && tr.asked && !tr.have_theirs; }
/* ms since I asked (tr.asked is the tick | 1: never below 0) */
static uint32_t tr_asked_ms(void) { int32_t d = (int32_t)(SDL_GetTicks() - tr.asked); return d < 0 ? 0 : (uint32_t)d; }
static uint32_t tr_seq;
/* Someone asks to trade with you: a question first ("<who> would like to
 * trade with you." Accept / Reject), then you both go to the Trade page.
 * The one asking waits ("Waiting for <who> to answer...", Cancel) until
 * then. No answer in 60 seconds is a no. */
static struct {
    int on, from, asked;               /* (asked: the question is on the screen) */
    uint32_t tid, at;
    int item; uint32_t money; uint16_t ver;
} invite;
#define INVITE_MS 60000
/* At most one trade request every 30 seconds, asking or asked: a guard
 * against someone asking over and over */
#define TRADE_ASK_GAP_MS 30000
static uint32_t asked_at;              /* when I last asked someone to trade (0 never) */
static int refused_from = -1;          /* who last asked me, and when that ended (asked again too soon: refused) */
static uint32_t refused_at;
static int tr_with_ids[NP_MAX_PLAYERS], tr_nwith_ids;          /* the Trade page's lists, as last shown */
static uint8_t tr_item_ids[EB_TRADE_LIST];
static int tr_nitem_ids;
static uint32_t tr_money_vals[12];
static int tr_nmoney_vals;
static int rare_resync;                /* the party's goods changed by a trade: don't call them finds */

static void put32(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }

static const char *player_name(int id)
{
    static char name[NP_NAME_MAX + 1];
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np_players(np, pl, NP_MAX_PLAYERS);
    for (int i = 0; i < n; i++) if (pl[i].id == id) { snprintf(name, sizeof name, "%s", pl[i].name); return name; }
    return "someone";
}

/* a player's New Game+ cycle (yours: the save being played) */
static void cycles_refresh(void)
{
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np ? np_players(np, pl, NP_MAX_PLAYERS) : 0;
    memset(pl_cycle, 0, sizeof pl_cycle);
    for (int i = 0; i < n; i++)
        if (pl[i].id < NP_MAX_PLAYERS && pl[i].has_presence) pl_cycle[pl[i].id] = (uint8_t)(pl[i].presence.reserved >> 2);
}
static int player_cycle(int id)
{
    if (np && id == np_my_id(np)) return eb_game_ngplus();
    return id >= 0 && id < NP_MAX_PLAYERS ? pl_cycle[id] : 0;
}
/* a chat line that starts with its sayer's name: the name in their New
 * Game+ colour ("Name: ...", "Name (to you): ...") */
static int named_kind(const np_chat_t *c)
{
    int k = c->kind;
    if ((k != NP_LINE_CHAT && k != NP_LINE_WHISPER) || c->from >= NP_MAX_PLAYERS) return k;
    int tier = eb_ng_tier(player_cycle(c->from));
    const char *nm = player_name(c->from);
    int len = (int)strlen(nm);
    if (!tier || !len || len > 255 || memcmp(c->text, nm, (size_t)len) != 0) return k;
    if (c->text[len] != ':' && c->text[len] != ' ') return k;
    return EB_CHAT_NAMED(k, tier, len);
}
/* "a Magic truffle and $120", "$50", "nothing" */
static void describe(char *out, size_t cap, int item, uint32_t money)
{
    char name[32] = "";
    if (item) ei_name(g_rom, item, name, sizeof name);
    const char *a = !item ? "" : strchr("AEIOUaeiou", name[0]) ? "an " : "a ";
    if (item && money) snprintf(out, cap, "%s%s and $%u", a, name, (unsigned)money);
    else if (item) snprintf(out, cap, "%s%s", a, name);
    else if (money) snprintf(out, cap, "$%u", (unsigned)money);
    else snprintf(out, cap, "nothing");
}
/* the same, short, for a menu line: "Magic truffle + $120" */
static void describe_short(char *out, size_t cap, int item, uint32_t money)
{
    char name[32] = "";
    if (item) ei_name(g_rom, item, name, sizeof name);
    if (item && money) snprintf(out, cap, "%s + $%u", name, (unsigned)money);
    else if (item) snprintf(out, cap, "%s", name);
    else if (money) snprintf(out, cap, "$%u", (unsigned)money);
    else snprintf(out, cap, "nothing");
}
/* can I give this and take that? 0 or a WHY_ */
static int can_swap(int give, uint32_t give_m, int get, uint32_t get_m)
{
    int ch, slot;
    if (give && (!ei_tradeable(g_rom, give) || !ei_find(g_wram, give, &ch, &slot))) return WHY_GONE;
    if (give_m > ei_money(g_wram)) return WHY_GONE;
    if (get && ei_free_slots(g_wram) + (give ? 1 : 0) < 1) return WHY_ROOM;
    if (ei_money(g_wram) - give_m + get_m > EI_MONEY_MAX) return WHY_RICH;
    return 0;
}
static void do_swap(int give, uint32_t give_m, int get, uint32_t get_m)
{
    int ch, slot;
    if (give && ei_find(g_wram, give, &ch, &slot)) ei_remove(g_wram, ch, slot);
    if (get) ei_add(g_wram, get);
    uint32_t m = ei_money(g_wram);
    m = (give_m > m ? 0 : m - give_m) + get_m;
    ei_set_money(g_wram, m > EI_MONEY_MAX ? EI_MONEY_MAX : m);
    rare_resync = 1;
}
static const char *why_text(int why)
{
    switch (why) {
    case WHY_GONE: return "the goods or money aren't there any more";
    case WHY_ROOM: return "no room for more goods";
    case WHY_RICH: return "that's more money than anyone can carry";
    case WHY_LEFT: return "they left";
    case WHY_FAR: return "too far apart";
    case WHY_BUSY: return "they're trading with someone else";
    case WHY_CHANGED: return "something changed";
    case WHY_BATTLE: return "a battle came first";
    case WHY_QUIET: return "no answer";
    case WHY_DECLINED: return "they said no";
    case WHY_SOON: return "asked again too soon (wait 30 seconds)";
    default: return "they called it off";
    }
}
static char tr_msg[64];                /* the latest of these, on the Trade page for a while */
static uint32_t tr_msg_at;
/* a line in the chat window (to you), and a short one for the Trade page (or none) */
static void tr_line(const char *t, const char *page_line)
{
    if (t) log_kind_add(t, NP_LINE_WHISPER);
    if (page_line) {
        snprintf(tr_msg, sizeof tr_msg, "%s", page_line);
        tr_msg_at = SDL_GetTicks() | 1;
    }
}
static void tr_say(const char *t) { tr_line(NULL, t); }
static void trade_note(const char *page_line, const char *fmt, const char *a, const char *b, const char *c)
{
    char t[NP_CHAT_MAX + NP_NAME_MAX + 32];
    snprintf(t, sizeof t, fmt, a, b, c);
    tr_line(t, page_line);
}
/* a trade (or the asking) is off: why, said the game's way */
static void trade_off_note(const char *page_line, const char *who, int why)
{
    switch (why) {
    case WHY_DECLINED: trade_note(page_line, "%s said \"No, thanks.\" Maybe next time!%s%s", who, "", ""); break;
    case WHY_QUIET:    trade_note(page_line, "%s didn't answer... napping, maybe? The trade's off.%s%s", who, "", ""); break;
    case WHY_BUSY:     trade_note(page_line, "%s is busy making another deal. Try again soon!%s%s", who, "", ""); break;
    case WHY_SOON:     trade_note(page_line, "Whoa, slow down! Wait 30 seconds to ask %s again.%s%s", who, "", ""); break;
    case WHY_LEFT:     trade_note(page_line, "%s left the game. The trade's off.%s%s", who, "", ""); break;
    case WHY_FAR:      trade_note(page_line, "%s wandered too far away. The trade's off.%s%s", who, "", ""); break;
    case WHY_BATTLE:   trade_note(page_line, "Yikes, a battle! The trade with %s is off.%s%s", who, "", ""); break;
    case WHY_NO:       trade_note(page_line, "%s walked away from the deal. No trade this time!%s%s", who, "", ""); break;
    default:           trade_note(page_line, "The trade with %s is off: %s.%s", who, why_text(why), ""); break;
    }
}
/* a trade waits (not ready any more): why, the game's way */
static void trade_wait_note(const char *page_line, const char *who, int why)
{
    switch (why) {
    case WHY_FAR:     trade_note(page_line, "You're too far apart! Get close to %s, then say ready again.%s%s", who, "", ""); break;
    case WHY_BATTLE:  trade_note(page_line, "Yikes, a battle! The trade with %s will wait.%s%s", who, "", ""); break;
    case WHY_ROOM:    trade_note(page_line, "No room for more goods! Make some, then say ready again.%s%s%s", "", "", ""); break;
    case WHY_RICH:    trade_note(page_line, "Whoa! That's more money than anyone can carry.%s%s%s", "", "", ""); break;
    case WHY_GONE:    trade_note(page_line, "Hmm, the goods or money aren't there any more.%s%s%s", "", "", ""); break;
    case WHY_CHANGED: trade_note(page_line, "Something changed! Say ready again to trade with %s.%s%s", who, "", ""); break;
    default:          trade_note(page_line, "The trade with %s waits: %s.%s", who, why_text(why), ""); break;
    }
}

static void tr_send(int kind, uint16_t va, uint16_t vb, int flags, int why)
{
    uint8_t b[16];
    b[0] = (uint8_t)kind;
    put32(b + 1, tr.tid);
    b[5] = (uint8_t)tr.my_item;
    put32(b + 6, tr.my_money);
    b[10] = (uint8_t)va; b[11] = (uint8_t)(va >> 8);
    b[12] = (uint8_t)vb; b[13] = (uint8_t)(vb >> 8);
    b[14] = (uint8_t)flags; b[15] = (uint8_t)why;
    np_trade_send(np, tr.peer, b, 16);
}
static void tr_send_to(int peer, uint32_t tid, int kind, int why)   /* to someone we aren't trading with */
{
    uint8_t b[16] = { 0 };
    b[0] = (uint8_t)kind; put32(b + 1, tid); b[15] = (uint8_t)why;
    np_trade_send(np, peer, b, 16);
}
static int tr_leader(void) { return np_my_id(np) < tr.peer; }
static int tr_my_ready(void) { return tr.on && tr.i_ready && tr.ready_mine == tr.my_ver && tr.ready_theirs == tr.their_ver; }
static int tr_their_ready(void) { return tr.on && tr.they_ready && tr.they_mine == tr.their_ver && tr.they_theirs == tr.my_ver; }
static int tr_picks_reset;             /* a trade ended: the page's picks go back to nothing */
static void tr_end(void) { if (tr.on) tr_picks_reset = 1; memset(&tr, 0, sizeof tr); }
static void tr_close(int why) { if (tr.on) tr_send(T_CLOSE, 0, 0, 0, why); tr_end(); }
static void invite_end(void)
{
    if (invite.on) { refused_from = invite.from; refused_at = SDL_GetTicks() | 1; }
    if (invite.asked) eb_menu_trade_off();
    memset(&invite, 0, sizeof invite);
}

/* where you and they stand: on the screen together? */
static int near_player(int id)
{
    if (!in_game_now || !g_wide_overworld || g_wide_battle) return 0;
    int mx = (int16_t)wram16(GS_LEADER_X), my = (int16_t)wram16(GS_LEADER_Y);
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np_players(np, pl, NP_MAX_PLAYERS);
    for (int i = 0; i < n; i++) {
        if (pl[i].id != id || pl[i].is_you) continue;
        if (!pl[i].has_presence || !(pl[i].presence.flags & NP_PF_SHOWN) || (pl[i].presence.flags & NP_PF_BATTLE)) return 0;
        int dx = (int16_t)pl[i].presence.x - mx, dy = (int16_t)pl[i].presence.y - my;
        return dx >= -TRADE_DX && dx <= TRADE_DX && dy >= -TRADE_DY && dy <= TRADE_DY;
    }
    return 0;
}

/* the chat cheers a finished trade: a gave aw, b gave bw */
static void trade_news(const char *a, const char *aw, const char *b, const char *bw)
{
    char t[160];
    unsigned pick = frames / 7;
    int none_a = !strcmp(aw, "nothing"), none_b = !strcmp(bw, "nothing");
    if (none_a || none_b) {
        const char *giver = none_b ? a : b, *gift = none_b ? aw : bw, *to = none_b ? b : a;
        if (pick & 1) snprintf(t, sizeof t, "%s gave %s to %s! How generous!", giver, gift, to);
        else snprintf(t, sizeof t, "Surprise! %s got %s from %s! Ding!", to, gift, giver);
    } else {
        static const char *const deal[] = {
            "Ding! %s and %s made a deal: %s for %s!",
            "Handshake! %s and %s swapped %s for %s. Fuzzy pickles!",
            "What a bargain! %s and %s traded %s for %s!",
        };
        snprintf(t, sizeof t, deal[pick % 3], a, b, aw, bw);
    }
    if (strlen(t) > NP_CHAT_MAX) snprintf(t, sizeof t, "Ding! %s and %s made a trade! Fuzzy pickles!", a, b);
    np_note(np, t);
}

static void trade_finished(void)
{
    char gave[64], got[64];
    describe(gave, sizeof gave, tr.my_item, tr.my_money);
    describe(got, sizeof got, tr.their_item, tr.their_money);
    char who[NP_NAME_MAX + 1];
    snprintf(who, sizeof who, "%s", player_name(tr.peer));
    char t[NP_CHAT_MAX + NP_NAME_MAX + 32];
    int none_gave = !strcmp(gave, "nothing"), none_got = !strcmp(got, "nothing");
    if (none_gave) snprintf(t, sizeof t, "It's a deal! You got %s from %s. Fuzzy pickles!", got, who);
    else if (none_got) snprintf(t, sizeof t, "It's a deal! You gave %s to %s. Fuzzy pickles!", gave, who);
    else snprintf(t, sizeof t, "It's a deal! You gave %s to %s and got %s. Fuzzy pickles!", gave, who, got);
    if (strlen(t) > NP_CHAT_MAX + NP_NAME_MAX) snprintf(t, sizeof t, "It's a deal! You gave %s to %s and got %s.", gave, who, got);
    tr_line(t, "It's a deal!");
    pp_online(2);
    /* a window says so too: A or B closes it */
    char gs[40], ts[40];
    describe_short(gs, sizeof gs, tr.my_item, tr.my_money);
    describe_short(ts, sizeof ts, tr.their_item, tr.their_money);
    eb_menu_trade_done(who, gs, ts);
    if (eb_menu_active()) eb_menu_open_trade_done(); else menu_kind = 5;
}

/* the lower number: both ready on the same offers, near, not in a battle: go */
static void tr_try_commit(void)
{
    if (!tr.on || !tr_leader() || tr.committing || tr.done_pending) return;
    if (!tr_my_ready() || !tr_their_ready()) return;
    int why = !near_player(tr.peer) ? WHY_FAR : can_swap(tr.my_item, tr.my_money, tr.their_item, tr.their_money);
    if (why) {
        tr.i_ready = 0;
        tr_send(T_READY, tr.my_ver, tr.their_ver, 0, why);
        trade_wait_note("Not this time.", player_name(tr.peer), why);
        return;
    }
    tr.committing = 1;
    tr.commit_at = SDL_GetTicks();
    tr_send(T_COMMIT, tr.my_ver, tr.their_ver, 0, 0);
}

/* a pick or a new offer from them: what I put up changes */
static void tr_set_mine(int item, uint32_t money)
{
    if (item == tr.my_item && money == tr.my_money) return;
    tr.my_item = item; tr.my_money = money; tr.my_ver++;
    tr_send(T_OFFER, tr.my_ver, 0, 0, 0);
}
static void tr_start(int peer, int item, uint32_t money)
{
    if (tr.on) tr_close(WHY_NO);
    tr_end();
    tr.on = 1; tr.peer = peer;
    tr.tid = (++tr_seq ^ (uint32_t)SDL_GetTicks() << 8) | 1;
    tr.my_item = item; tr.my_money = money; tr.my_ver = 1;
    tr_send(T_OFFER, tr.my_ver, 0, 0, 0);
}

/* ---- profiles ---------------------------------------------------------------
 * A player on the Online page (or picked on the map), View profile: asked
 * of them; their game sends its Player Profile (eb_profile's bytes) in
 * parts, as trade messages; shown when all have come. Your own line: yours,
 * straight away. Nothing comes back from someone not playing a save. */
#define PROF_PART 180
static struct {
    int want;                          /* the player asked (-1: none) */
    uint8_t req;                       /* the asking's number */
    uint32_t at;
    char title[40], name[NP_NAME_MAX + 1], device[NP_PLATFORM_MAX + 1];
    uint8_t buf[EB_PROFILE_FILE];
    int parts, got;                    /* (bits: the parts come) */
    uint32_t have;
    int len;
} pv = { -1 };
static uint32_t prof_answered[NP_MAX_PLAYERS];   /* when each player's last asking was answered (not too often) */

static int hook_player(int line, char *name, int cap)
{
    if (line < 0 || line >= line_count || !np) return -1;
    if (line_you[line]) {
        np_player_t pl[NP_MAX_PLAYERS];
        int n = np_players(np, pl, NP_MAX_PLAYERS);
        for (int i = 0; i < n; i++) if (pl[i].is_you) { snprintf(name, (size_t)cap, "%s", pl[i].name); return 1; }
        return -1;
    }
    if (line_player[line] < 0) return -1;                  /* ("...and 2 more") */
    snprintf(name, (size_t)cap, "%s", player_name(line_player[line]));
    return 0;
}

static void hook_profile(int line)
{
    char name[NP_NAME_MAX + 1], title[40];
    int k = hook_player(line, name, sizeof name);
    if (k < 0) return;
    if (k == 1) {                                          /* your own */
        snprintf(title, sizeof title, "Your profile");
        eb_menu_profile_wait(title, "");
        static uint8_t b[EB_PROFILE_FILE];
        int n = pp_profile_bytes(b, sizeof b);
        if (!n || !pp_show_profile_of(title, b, n, pp_device_name(), eb_game_ngplus())) eb_menu_profile_wait(title, "You're not playing a save just now.");
        return;
    }
    memset(&pv, 0, sizeof pv);
    pv.want = line_player[line];
    static uint8_t req;
    pv.req = ++req;
    pv.at = SDL_GetTicks();
    snprintf(pv.name, sizeof pv.name, "%s", name);
    snprintf(pv.title, sizeof pv.title, "%s's profile", name);
    {   /* what they play on, as their game told everyone when they came in */
        np_player_t pl[NP_MAX_PLAYERS];
        int n = np_players(np, pl, NP_MAX_PLAYERS);
        for (int i = 0; i < n; i++) if (pl[i].id == pv.want) snprintf(pv.device, sizeof pv.device, "%s", pl[i].platform);
    }
    char wait[64];
    snprintf(wait, sizeof wait, "Asking %s...", name);
    eb_menu_profile_wait(pv.title, wait);
    uint8_t m[16] = { T_PROFILE_ASK, pv.req };
    if (np_trade_send(np, pv.want, m, sizeof m) != 0) { eb_menu_profile_wait(pv.title, "They've left the game."); pv.want = -1; }
    eb_log("online: asked %s for their profile", name);
}

static void profile_message(int from, const uint8_t *b, int len)
{
    if (b[0] == T_PROFILE_ASK) {                           /* asked: this save's profile, in parts */
        uint32_t now = SDL_GetTicks();
        if (from < 0 || from >= NP_MAX_PLAYERS || (prof_answered[from] && now - prof_answered[from] < 1500)) return;   /* (not too often) */
        prof_answered[from] = now ? now : 1;
        static uint8_t data[EB_PROFILE_FILE];
        int n = pp_profile_bytes(data, sizeof data);
        int parts = n ? (n + PROF_PART - 1) / PROF_PART : 0;
        uint8_t m[8 + PROF_PART];
        if (!parts) {                                      /* (no save being played: nothing to show) */
            memset(m, 0, 16);
            m[0] = T_PROFILE_PART; m[1] = b[1];
            np_trade_send(np, from, m, 16);
            return;
        }
        for (int i = 0; i < parts; i++) {
            int k = n - i * PROF_PART < PROF_PART ? n - i * PROF_PART : PROF_PART;
            memset(m, 0, sizeof m);
            m[0] = T_PROFILE_PART; m[1] = b[1]; m[2] = (uint8_t)i; m[3] = (uint8_t)parts; m[4] = (uint8_t)k;
            memcpy(m + 5, data + i * PROF_PART, (size_t)k);
            np_trade_send(np, from, m, 5 + k < 16 ? 16 : 5 + k);
        }
        eb_log("online: profile sent to %s (%d bytes)", player_name(from), n);
        return;
    }
    /* a part of the one asked for */
    if (from != pv.want || b[1] != pv.req) return;
    int part = b[2], parts = b[3], k = b[4];
    if (!parts) {
        char t[64];
        snprintf(t, sizeof t, "%s isn't playing a save just now.", pv.name);
        eb_menu_profile_wait(pv.title, t);
        pv.want = -1;
        return;
    }
    if (parts > (EB_PROFILE_FILE + PROF_PART - 1) / PROF_PART || part >= parts || k > PROF_PART || len < 5 + k) return;
    memcpy(pv.buf + part * PROF_PART, b + 5, (size_t)k);
    if (part == parts - 1) pv.len = part * PROF_PART + k;
    pv.have |= 1u << part;
    pv.parts = parts;
    if (pv.have != (1u << parts) - 1) return;
    cycles_refresh();
    if (!pp_show_profile_of(pv.title, pv.buf, pv.len, pv.device, player_cycle(pv.want))) eb_menu_profile_wait(pv.title, "Their profile couldn't be read.");
    eb_log("online: %s's profile came (%d bytes)", pv.name, pv.len);
    pv.want = -1;
}

static void profile_tick(void)
{
    if (pv.want >= 0 && SDL_GetTicks() - pv.at > 6000) {  /* no answer */
        char t[64];
        snprintf(t, sizeof t, "No answer from %s.", pv.name);
        eb_menu_profile_wait(pv.title, t);
        pv.want = -1;
    }
}

static void trade_tick(void)
{
    int st = np_state(np);
    if (st != NP_HOSTING && st != NP_CONNECTED) { tr_end(); return; }
    int from, len;
    uint8_t b[NP_TRADE_MAX];
    while (np_trade_next(np, &from, b, &len)) {
        if (len < 16) continue;                          /* (an older version's message) */
        if (b[0] == T_PROFILE_ASK || b[0] == T_PROFILE_PART) { profile_message(from, b, len); continue; }
        int kind = b[0], item = b[5], flags = b[14], why = b[15];
        uint32_t tid = get32(b + 1), money = get32(b + 6);
        uint16_t va = (uint16_t)(b[10] | b[11] << 8), vb = (uint16_t)(b[12] | b[13] << 8);
        if (item && !ei_tradeable(g_rom, item)) item = 0;            /* (never a key item, whatever comes in) */
        if (money > EI_MONEY_MAX) money = EI_MONEY_MAX;
        int mine = tr.on && tr.peer == from;
        switch (kind) {
        case T_OFFER:
            if (tr.on && tr.peer != from) { tr_send_to(from, tid, T_CLOSE, WHY_BUSY); break; }
            if (!tr.on) {                                    /* they ask me to trade: the question first */
                if (invite.on && (invite.from != from || invite.tid != tid)) { tr_send_to(from, tid, T_CLOSE, WHY_BUSY); break; }
                if (!invite.on && refused_from == from && SDL_GetTicks() - refused_at < TRADE_ASK_GAP_MS) {
                    tr_send_to(from, tid, T_CLOSE, WHY_SOON);   /* (asked again too soon: not shown) */
                    break;
                }
                if (!invite.on) {
                    memset(&invite, 0, sizeof invite);
                    invite.on = 1; invite.from = from; invite.tid = tid; invite.at = SDL_GetTicks();
                    trade_note(NULL, "Knock knock! %s would like to trade with you!%s%s", player_name(from), "", "");
                }
                invite.item = item; invite.money = money; invite.ver = va;   /* (what they put up, as it changes) */
                break;
            } else if (!tr.have_theirs && tid == tr.tid) {  /* the one I asked said yes: on to the Trade page */
                trade_note("They said yes!", "%s said yes! Let's make a deal!%s%s", player_name(from), "", "");
                if (eb_menu_active()) eb_menu_open_trade(); else menu_kind = 3;
            } else if (tid != tr.tid) {                      /* both started at once: the lower number wins */
                if (tid < tr.tid) tr.tid = tid;
                tr_send(T_OFFER, tr.my_ver, 0, 0, 0);
            }
            if (tr.committing) tr.committing = 0;            /* (they changed theirs: the go-ahead is stale) */
            tr.their_item = item; tr.their_money = money; tr.their_ver = va; tr.have_theirs = 1;
            break;
        case T_READY:
            if (!mine || tid != tr.tid) break;
            tr.they_ready = flags & 1; tr.they_news = (flags >> 1) & 1;
            tr.they_mine = va; tr.they_theirs = vb;
            if (!(flags & 1) && why) {
                if (tr.committing) tr.committing = 0;
                trade_note("They're not ready.", "%s isn't ready yet: %s. Hang tight!%s", player_name(from), why_text(why), "");   /* (their side's reason) */
            } else if (flags & 1) trade_note("They're ready!", "%s is ready to trade! Your move!%s%s", player_name(from), "", "");
            break;
        case T_COMMIT:                                       /* (to the higher number) go ahead */
            if (!mine || tid != tr.tid) break;
            {
                int w = va != tr.their_ver || vb != tr.my_ver || !tr_my_ready() ? WHY_CHANGED
                      : g_wide_battle || !in_game_now ? WHY_BATTLE
                      : !near_player(from) ? WHY_FAR
                      : can_swap(tr.my_item, tr.my_money, tr.their_item, tr.their_money);
                if (w) {
                    tr.i_ready = 0;
                    tr_send(T_READY, tr.my_ver, tr.their_ver, 0, w);
                    trade_wait_note("Not this time.", player_name(from), w);
                    break;
                }
                do_swap(tr.my_item, tr.my_money, tr.their_item, tr.their_money);
                tr_send(T_DONE, va, vb, 0, 0);
                trade_finished();
                tr_end();
            }
            break;
        case T_DONE:                                         /* (to the lower number) their side is done */
            if (mine && tid == tr.tid && tr.committing && va == tr.my_ver && vb == tr.their_ver) tr.done_pending = 1;
            break;
        case T_CLOSE:
            if (invite.on && from == invite.from && tid == invite.tid) {   /* they asked, then called it off */
                trade_note(NULL, "%s changed their mind. No trade this time!%s%s", player_name(from), "", "");
                invite_end();
                break;
            }
            if (mine && tid == tr.tid && !tr.done_pending) {
                trade_off_note("The trade is off.", player_name(from), why);
                tr_end();
                eb_menu_trade_off();                         /* (its page goes, for them too) */
            }
            break;
        default: break;
        }
    }
    if (invite.on) {
        np_player_t ip[NP_MAX_PLAYERS];
        int ni = np_players(np, ip, NP_MAX_PLAYERS), there = 0;
        for (int i = 0; i < ni; i++) there |= ip[i].id == invite.from;
        if (!there) invite_end();
        else if (SDL_GetTicks() - invite.at > INVITE_MS) {           /* no answer: no */
            tr_send_to(invite.from, invite.tid, T_CLOSE, WHY_QUIET);
            trade_note(NULL, "You didn't answer %s in time. Maybe next time!%s%s", player_name(invite.from), "", "");
            invite_end();
        } else if (!invite.asked && in_game_now && !g_wide_battle) {   /* the question, when it can be asked */
            invite.asked = 1;
            eb_menu_trade_ask(player_name(invite.from));
            if (!eb_menu_active()) menu_kind = 2;
        }
    }
    if (!tr.on) return;
    /* they left: it's off (unless their side is already done) */
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np_players(np, pl, NP_MAX_PLAYERS), here = 0;
    for (int i = 0; i < n; i++) here |= pl[i].id == tr.peer;
    if (!here && !tr.done_pending) { trade_note("The trade is off: they left.", "Your trading partner left the game. The trade's off.%s%s%s", "", "", ""); tr_end(); eb_menu_trade_off(); return; }
    /* asked, waiting for their answer: the seconds left; none: it's off */
    if (tr_waiting()) {
        uint32_t el = tr_asked_ms();
        if (el > INVITE_MS + 3000) {                  /* (theirs says no at a minute: this, if that's lost) */
            trade_off_note(NULL, player_name(tr.peer), WHY_QUIET);
            tr_close(WHY_QUIET);
            eb_menu_trade_off();
            return;
        }
        eb_menu_trade_wait(player_name(tr.peer), el >= INVITE_MS ? 0 : (int)((INVITE_MS - el + 999) / 1000));
        return;
    }
    /* what I put up isn't there any more (used, sold, spent): the offer follows */
    if (!tr.committing && !tr.done_pending) {
        int ch, slot, item = tr.my_item;
        uint32_t money = tr.my_money, have = ei_money(g_wram);
        if (item && !ei_find(g_wram, item, &ch, &slot)) item = 0;
        if (money > have) money = have;
        if (item != tr.my_item || money != tr.my_money) {
            tr_set_mine(item, money);
            tr_line("Hmm! You don't have all of your offer any more, so it changed.", "Your offer changed.");
        }
    }
    /* walked apart, or a battle: not ready any more */
    if (tr.i_ready && !tr.committing && !tr.done_pending && !near_player(tr.peer)) {
        tr.i_ready = 0;
        tr_send(T_READY, tr.my_ver, tr.their_ver, 0, WHY_FAR);
    }
    /* the lower number: their side done, mine now (outside a battle) */
    if (tr.done_pending && !g_wide_battle && in_game_now) {
        char a[64], b2[64];
        describe_short(a, sizeof a, tr.my_item, tr.my_money);
        describe_short(b2, sizeof b2, tr.their_item, tr.their_money);
        do_swap(tr.my_item, tr.my_money, tr.their_item, tr.their_money);
        trade_finished();
        if (g_settings.trade_news && tr.they_news) {
            char me[NP_NAME_MAX + 1];
            snprintf(me, sizeof me, "%s", player_name(np_my_id(np)));
            trade_news(me, a, player_name(tr.peer), b2);
        }
        tr_end();
        return;
    }
    if (tr.committing && SDL_GetTicks() - tr.commit_at > 60000) {   /* never heard back */
        trade_note("The trade is off: no answer.", "No word from %s... The trade's off.%s%s", player_name(tr.peer), "", "");
        tr_close(WHY_QUIET);
        return;
    }
    tr_try_commit();
}

static void hook_trade(int action, int with, int item, int money)
{
    int st = np_state(np);
    if ((st != NP_HOSTING && st != NP_CONNECTED) || !in_game_now) return;
    if (action == EB_TRADE_ACCEPT || action == EB_TRADE_DECLINE) {
        if (!invite.on) return;
        int from = invite.from;
        if (action == EB_TRADE_DECLINE) {
            tr_send_to(from, invite.tid, T_CLOSE, WHY_DECLINED);
            trade_note(NULL, "You said \"No, thanks\" to %s. Maybe next time!%s%s", player_name(from), "", "");
            refused_from = from; refused_at = SDL_GetTicks() | 1;
            memset(&invite, 0, sizeof invite);
            return;
        }
        if (tr.on) tr_close(WHY_BUSY);
        tr_end();
        tr.on = 1; tr.peer = from; tr.tid = invite.tid; tr.my_ver = 1; tr.picks_from_them = 1;
        tr.their_item = invite.item; tr.their_money = invite.money; tr.their_ver = invite.ver; tr.have_theirs = 1;
        memset(&invite, 0, sizeof invite);
        tr_send(T_OFFER, tr.my_ver, 0, 0, 0);                       /* (in: they go to the Trade page too) */
        trade_note("Trading with them.", "You said yes! Let's make a deal with %s!%s%s", player_name(from), "", "");
        eb_menu_open_trade();
        return;
    }
    if (tr.committing || tr.done_pending) { tr_say("Just a moment! The swap is going through..."); return; }
    int give = item > 0 && item < tr_nitem_ids ? tr_item_ids[item] : 0;
    uint32_t give_m = money > 0 && money < tr_nmoney_vals ? tr_money_vals[money] : 0;
    if (action == EB_TRADE_PICK) {
        if (with < 0 || with >= tr_nwith_ids) return;
        int peer = tr_with_ids[with];
        if (can_swap(give, give_m, 0, 0)) { tr_say("You don't have that any more."); return; }
        if (tr_waiting()) return;                         /* (not until they've said yes) */
        if (!tr.on || tr.peer != peer) {
            if (!near_player(peer)) { tr_say("Get closer to them to trade."); return; }
            if (asked_at && SDL_GetTicks() - asked_at < TRADE_ASK_GAP_MS) {
                char t[64];
                snprintf(t, sizeof t, "Whoa, slow down! Wait %u seconds to ask again.", (unsigned)((TRADE_ASK_GAP_MS - (SDL_GetTicks() - asked_at)) / 1000 + 1));
                tr_say(t);
                return;
            }
            asked_at = SDL_GetTicks() | 1;
            tr_start(peer, give, give_m);
            trade_note("Waiting for their answer.", "You asked %s to trade. Fingers crossed!%s%s", player_name(peer), "", "");
        } else tr_set_mine(give, give_m);
    } else if (action == EB_TRADE_READY) {
        if (!tr.on) { tr_say("Pick what you give first."); return; }
        if (tr_my_ready()) {                              /* not after all */
            tr.i_ready = 0;
            tr_send(T_READY, tr.my_ver, tr.their_ver, 0, 0);
            tr_say("Not ready.");
            return;
        }
        if (!tr.have_theirs) { tr_say("Wait for their answer."); return; }
        if (!near_player(tr.peer)) { tr_say("Get closer to them to trade."); return; }
        if (!tr.my_item && !tr.my_money && !tr.their_item && !tr.their_money) { tr_say("Nothing to swap yet."); return; }
        int why = can_swap(tr.my_item, tr.my_money, tr.their_item, tr.their_money);
        if (why) {
            char t[96];
            snprintf(t, sizeof t, "Can't: %s.", why == WHY_GONE ? "you don't have what you picked" : why == WHY_ROOM ? "no room" : "too much money");
            tr_say(t);
            return;
        }
        tr.i_ready = 1; tr.ready_mine = tr.my_ver; tr.ready_theirs = tr.their_ver;
        tr_send(T_READY, tr.my_ver, tr.their_ver, 1 | (g_settings.trade_news ? 2 : 0), 0);
        tr_say(tr_their_ready() ? "Both ready! Here goes..." : "Ready! Waiting for them...");
        tr_try_commit();
    } else if (action == EB_TRADE_CANCEL) {
        if (!tr.on || tr.committing || tr.done_pending) return;   /* (the swap is going through: it finishes) */
        trade_note("You called it off.", "You called off the trade with %s. Maybe next time!%s%s", player_name(tr.peer), "", "");
        tr_close(WHY_NO);
        eb_menu_trade_off();
    }
}

/* a player's page: Trade, for someone on the screen with you (or already
 * trading with you) */
static int hook_trade_ok(int line)
{
    if (line < 0 || line >= line_count || line_player[line] < 0 || !in_game_now) return 0;
    int st = np_state(np);
    if (st != NP_HOSTING && st != NP_CONNECTED) return 0;
    return (tr.on && tr.peer == line_player[line]) || near_player(line_player[line]);
}
/* ask someone to trade (their player id): you wait for their answer
 * ("Waiting for <who> to answer...", up to a minute; Cancel or B calls it
 * off); they're asked, Accept or Reject; Accept: the Trade page for both.
 * From their page in Online players, or the "Trade" in the chat's note */
static void wait_menu(void)
{
    uint32_t el = tr_asked_ms();
    eb_menu_trade_wait(player_name(tr.peer), el >= INVITE_MS ? 0 : (int)((INVITE_MS - el + 999) / 1000));
    if (eb_menu_active()) eb_menu_open_trade_wait(); else menu_kind = 4;
}
static void trade_request(int peer)
{
    int st = np_state(np);
    if ((st != NP_HOSTING && st != NP_CONNECTED) || !in_game_now || peer < 0 || peer == np_my_id(np)) return;
    if (tr.on && tr.peer == peer) {                           /* (already: back to it) */
        if (tr_waiting()) wait_menu();
        else if (eb_menu_active()) eb_menu_open_trade(); else menu_kind = 3;
        return;
    }
    if (!near_player(peer)) { trade_note(NULL, "%s is too far away! Get on the same screen to trade.%s%s", player_name(peer), "", ""); return; }
    if (tr.committing || tr.done_pending) { trade_note(NULL, "Just a moment! A swap is going through...%s%s%s", "", "", ""); return; }
    if (asked_at && SDL_GetTicks() - asked_at < TRADE_ASK_GAP_MS) {
        char t[64];
        snprintf(t, sizeof t, "Whoa, slow down! Wait %u seconds to ask again.", (unsigned)((TRADE_ASK_GAP_MS - (SDL_GetTicks() - asked_at)) / 1000 + 1));
        trade_note(NULL, "%s%s%s", t, "", "");
        return;
    }
    if (tr.on) { tr_close(WHY_NO); eb_menu_trade_off(); }       /* (someone else: that one's off) */
    asked_at = SDL_GetTicks() | 1;
    tr_start(peer, 0, 0);
    tr.asked = asked_at;
    trade_note(NULL, "You asked %s to trade. Fingers crossed!%s%s", player_name(peer), "", "");
    wait_menu();
}
static void hook_trade_with(int line)
{
    if (line < 0 || line >= line_count || line_player[line] < 0) return;
    trade_request(line_player[line]);
}

/* the Trade page's lines */
static void trade_lines(void)
{
    static char with_s[NP_MAX_PLAYERS][NP_NAME_MAX + 1], item_s[EB_TRADE_LIST][32], money_s[12][20], status[64], theirs[64];
    const char *with_p[NP_MAX_PLAYERS], *item_p[EB_TRADE_LIST], *money_p[12];
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np_players(np, pl, NP_MAX_PLAYERS), others = 0, with_sel = -1;
    tr_nwith_ids = 0;
    for (int i = 0; i < n; i++) if (!pl[i].is_you) {
        others++;
        if (!near_player(pl[i].id) && !(tr.on && tr.peer == pl[i].id)) continue;   /* only those near (and whoever you trade with) */
        if (tr.on && tr.peer == pl[i].id) with_sel = tr_nwith_ids;
        snprintf(with_s[tr_nwith_ids], sizeof with_s[0], "%s", pl[i].name);
        with_p[tr_nwith_ids] = with_s[tr_nwith_ids];
        tr_with_ids[tr_nwith_ids++] = pl[i].id;
    }
    uint8_t ids[EB_TRADE_LIST];
    int ng = in_game_now ? ei_goods(g_rom, g_wram, ids, EB_TRADE_LIST - 1) : 0;
    tr_nitem_ids = 0;
    snprintf(item_s[0], sizeof item_s[0], "Nothing");
    item_p[0] = item_s[0]; tr_item_ids[tr_nitem_ids++] = 0;
    int item_sel = tr.on ? 0 : -1;
    for (int i = 0; i < ng; i++) {
        if (tr.on && ids[i] == tr.my_item) item_sel = tr_nitem_ids;
        ei_name(g_rom, ids[i], item_s[tr_nitem_ids], sizeof item_s[0]);
        item_p[tr_nitem_ids] = item_s[tr_nitem_ids];
        tr_item_ids[tr_nitem_ids++] = ids[i];
    }
    static const uint32_t steps[] = { 0, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
    uint32_t have = in_game_now ? ei_money(g_wram) : 0;
    tr_nmoney_vals = 0;
    int money_sel = tr.on ? 0 : -1;
    for (unsigned i = 0; i < sizeof steps / sizeof steps[0] && steps[i] <= have; i++) {
        tr_money_vals[tr_nmoney_vals] = steps[i];
        snprintf(money_s[tr_nmoney_vals], sizeof money_s[0], i ? "$%u" : "None", (unsigned)steps[i]);
        money_p[tr_nmoney_vals] = money_s[tr_nmoney_vals];
        tr_nmoney_vals++;
    }
    if (have && have != tr_money_vals[tr_nmoney_vals - 1]) {
        tr_money_vals[tr_nmoney_vals] = have;
        snprintf(money_s[tr_nmoney_vals], sizeof money_s[0], "All: $%u", (unsigned)have);
        money_p[tr_nmoney_vals] = money_s[tr_nmoney_vals];
        tr_nmoney_vals++;
    }
    for (int i = 0; tr.on && i < tr_nmoney_vals; i++) if (tr_money_vals[i] == tr.my_money) money_sel = i;
    if (tr.on && tr.my_money && !money_sel && tr_nmoney_vals < 12) {   /* (an amount no longer on the list: shown as it is) */
        tr_money_vals[tr_nmoney_vals] = tr.my_money;
        snprintf(money_s[tr_nmoney_vals], sizeof money_s[0], "$%u", (unsigned)tr.my_money);
        money_p[tr_nmoney_vals] = money_s[tr_nmoney_vals];
        money_sel = tr_nmoney_vals++;
    }
    char what[64];
    const char *peer = tr.on ? player_name(tr.peer) : "";
    if (tr_msg_at && SDL_GetTicks() - tr_msg_at < 6000) snprintf(status, sizeof status, "%s", tr_msg);
    else if (!tr.on) snprintf(status, sizeof status, "%s", tr_nwith_ids ? "Pick who to trade with." : "Nobody's close. Stand by someone!");
    else if (tr.committing || tr.done_pending) snprintf(status, sizeof status, "Swapping... just a moment!");
    else if (!near_player(tr.peer)) snprintf(status, sizeof status, "Get closer to %s to trade.", peer);
    else if (tr_my_ready() && tr_their_ready()) snprintf(status, sizeof status, "Both ready!");
    else if (tr_their_ready()) snprintf(status, sizeof status, "%s is ready!", peer);
    else if (tr_my_ready()) snprintf(status, sizeof status, "Waiting for %s...", peer);
    else snprintf(status, sizeof status, "Trading with %s", peer);
    theirs[0] = 0;
    if (tr.on) {
        if (tr.have_theirs) describe_short(what, sizeof what, tr.their_item, tr.their_money);
        snprintf(theirs, sizeof theirs, "%s gives: %s", peer, tr.have_theirs ? what : "...");
    }
    if (tr_picks_reset && !tr.on) { item_sel = 0; money_sel = 0; tr_picks_reset = 0; }
    static char purse[32];                            /* the money you carry (not what's in the bank) */
    if (in_game_now) {
        char num[16];
        eb_record_number(have, num, sizeof num);
        snprintf(purse, sizeof purse, "Cash: $%s", num);
    } else purse[0] = 0;
    eb_trade_info t = {
        status, theirs, with_p, tr_nwith_ids, item_p, tr_nitem_ids, money_p, tr_nmoney_vals,
        tr.on ? with_sel : -1, item_sel, money_sel,
        tr.on, tr_my_ready(), tr.committing || tr.done_pending, others > 0, purse,
    };
    eb_menu_trade(&t);
}

/* ---- rare finds: goods sold in no shop or worth $1000 and more, said to everyone
 * Counted across the party, storage and deliveries, so moving things about
 * isn't a find; a count must go past the most there has been lately. */
static uint16_t rare_high[256];
static uint32_t rare_low_since[256];
static int rare_ready;
static void rare_tick(void)
{
    int st = np_state(np);
    if ((st != NP_HOSTING && st != NP_CONNECTED) || !in_game_now) { rare_ready = 0; return; }
    uint16_t c[256];
    ei_counts_all(g_wram, inv_pages(), c);        /* (the second page of goods too: flipping isn't finding) */
    static uint8_t key_said[256];                     /* key items cheered this time online: once each */
    if (!rare_ready) memset(key_said, 0, sizeof key_said);
    if (!rare_ready || rare_resync) {
        memcpy(rare_high, c, sizeof c);
        memset(rare_low_since, 0, sizeof rare_low_since);
        rare_ready = 1; rare_resync = 0;
        return;
    }
    /* money just paid: what came with it was bought, not found (a shop's
     * goods; one sold nowhere is still a find) */
    static uint32_t money_was, paid_at;
    uint32_t money = ei_money(g_wram);
    if (money < money_was) paid_at = frames | 1;
    money_was = money;
    int bought = paid_at && frames - paid_at < 180;
    int found[8], nf = 0, more = 0, keys[4], nk = 0;
    for (int id = 1; id < 256; id++) {
        if (c[id] > rare_high[id]) {
            if (ei_rare(g_rom, id) && !(bought && ei_sold(g_rom, id))) { if (nf < 8) found[nf++] = id; else more++; }
            else if (ei_key_news(g_rom, id) && !key_said[id]) { if (nk < 4) keys[nk++] = id; else more++; }
            rare_high[id] = c[id];
            rare_low_since[id] = 0;
        } else if (c[id] < rare_high[id]) {                 /* used up, sold, given: forget after ten seconds */
            if (!rare_low_since[id]) rare_low_since[id] = frames | 1;
            else if (frames - rare_low_since[id] > 600) { rare_high[id] = c[id]; rare_low_since[id] = 0; }
        } else rare_low_since[id] = 0;
    }
    if (nf + nk > 2 || more) return;                         /* a whole new inventory at once: a load, not a find */
    for (int i = 0; i < nk; i++) {                           /* a key item: the story moves on */
        char who[16], t[NP_CHAT_MAX + 1];
        hero_name(who, sizeof who);
        key_said[keys[i]] = 1;
        if (ei_key_line(g_rom, keys[i], who, frames / 7 + (unsigned)keys[i], t, sizeof t)) np_note(np, t);
    }
    static const char *const cheers[] = {
        "%s found %s! Fuzzy pickles!",
        "Boing! %s got %s!",
        "%s picked up %s. Ding!",
        "Whoa, %s found %s! Yippee!",
        "%s got %s! Zoom, zoom!",
        "Look! %s found %s! Ding ding!",
    };
    for (int i = 0; i < nf; i++) {
        char who[16], what[64], t[NP_CHAT_MAX + 1];
        hero_name(who, sizeof who);
        describe(what, sizeof what, found[i], 0);
        snprintf(t, sizeof t, cheers[(frames / 7 + (unsigned)found[i]) % (sizeof cheers / sizeof cheers[0])], who, what);
        np_note(np, t);
    }
}

/* ---- what happens to the party, in the chat ------------------------------------
 * Said to everyone: someone in the party knocked out (and by which enemy,
 * with which move when it has a name), a game over (the whole party down),
 * a level that ends in 0 (and 99), a friend joining (the four, and
 * everyone who travels with them: Pokey, King, the Flying Men...). Watched
 * from the party's own numbers; nothing for a while after joining or
 * loading (that's not news). In a battle, the last enemy to go after each
 * of the four is remembered (the battle's attacker and target). */
static int ev_ready, ev_since;
static uint8_t ev_down[5], ev_level[5], ev_in[5], ev_over, ev_mem[EI_MEMBERS];
#define BATTLERS     0x9FAC                        /* BATTLERS_TABLE: battler structs */
#define BATTLER_SIZE 78
#define BATTLER_MAX  32
#define BT_ATTACKER  0xA970                        /* CURRENT_ATTACKER: the battler acting (its address) */
#define BT_TARGET    0xA972                        /* CURRENT_TARGET */
static uint16_t hit_enemy[5], hit_move[5], last_ko_enemy;
static int was_battle;
static uint16_t boss_seen, boss_beaten;            /* a boss in this battle; one beaten (its news to come) */
static int script_battle, boss_told;               /* a script started this battle; its boss is in the news */
static uint16_t script_boss;                       /* that battle's boss, from the battle itself (0: none) */
/* a notable foe (a Starman, a Kraken, Evil Mani-Mani) in a battle no script
 * began: its line as it begins (once in a while), and when it's beaten */
static uint16_t foe_seen;
static int foe_told, foe_alive, foe_end;           /* its line said; still standing; the battle just ended */
static uint32_t foe_told_at;
static int battler_at(uint16_t a) { return a >= BATTLERS && a < BATTLERS + BATTLER_MAX * BATTLER_SIZE && (a - BATTLERS) % BATTLER_SIZE == 0; }
static void watch_battle(void)
{
    if (g_wide_battle && !was_battle) { memset(hit_enemy, 0, sizeof hit_enemy); memset(hit_move, 0, sizeof hit_move); last_ko_enemy = 0; boss_seen = 0; }
    if (!g_wide_battle && was_battle && !script_boss) script_battle = 0;   /* (over: the next one says again if a script began it) */
    if (g_wide_battle && !was_battle) { foe_seen = 0; foe_told = 0; foe_alive = 0; foe_end = 0; }
    if (!g_wide_battle && was_battle && foe_seen) foe_end = 1;
    was_battle = g_wide_battle;
    if (!g_wide_battle) return;
    if (!script_battle) {                                     /* a notable foe, and whether one still stands */
        int alive = 0;
        for (int i = 0; i < BATTLER_MAX; i++) {
            const uint8_t *B = g_wram + BATTLERS + i * BATTLER_SIZE;
            int id = B[0] | B[1] << 8;
            if (B[14] != 1 || !ei_enemy_notable(id)) continue;
            if (B[12] && !foe_seen) foe_seen = (uint16_t)id;
            if (B[12]) alive = 1;
        }
        foe_alive = alive;
    }
    for (int i = 0; i < BATTLER_MAX && !boss_seen; i++) {     /* a boss among the enemies (enemy_data::boss) */
        const uint8_t *B = g_wram + BATTLERS + i * BATTLER_SIZE;
        int id = B[0] | B[1] << 8;
        if (B[12] && B[14] == 1 && ei_enemy_boss(g_rom, id)) boss_seen = (uint16_t)id;   /* (conscious, an enemy) */
    }
    uint16_t a = wram16(BT_ATTACKER), t = wram16(BT_TARGET);
    if (!battler_at(a) || !battler_at(t)) return;
    const uint8_t *A = g_wram + a, *T = g_wram + t;
    int c = T[0] | T[1] << 8;
    if (A[14] == 1 && T[14] == 0 && c >= 1 && c <= 4) {      /* an enemy after one of the four */
        hit_enemy[c] = (uint16_t)(A[0] | A[1] << 8);
        hit_move[c] = (uint16_t)(A[4] | A[5] << 8);
    }
}
/* a SMAAAAASH!! (its sound effect queued: SOUND_EFFECT_QUEUE, 8 entries,
 * the end index at $CA): who landed it on whom, from the battle's current
 * attacker and target. One of the party on an enemy: green; an enemy on
 * one of the party: red. */
#define WR_SFX_QUEUE     0x1AC2
#define WR_SFX_QUEUE_END 0x00CA
#define SFX_SMAAAAASH     31
static void smash_news(int quiet)
{
    static int idx = -1;
    static uint32_t last;
    int end = g_wram[WR_SFX_QUEUE_END] & 7, smash = 0;
    if (idx < 0) idx = end;
    while (idx != end) {
        if ((g_wram[WR_SFX_QUEUE + idx] & 0x7F) == SFX_SMAAAAASH) smash = 1;
        idx = (idx + 1) & 7;
    }
    if (!smash || quiet || !g_wide_battle || frames - last < 60) return;   /* (once a second at most) */
    uint16_t a = wram16(BT_ATTACKER), t = wram16(BT_TARGET);
    if (!battler_at(a) || !battler_at(t)) return;
    const uint8_t *A = g_wram + a, *T = g_wram + t;
    int mine = A[14] == 0 && T[14] == 1;                 /* one of the party on an enemy */
    int theirs = A[14] == 1 && T[14] == 0;               /* an enemy on one of the party */
    const uint8_t *P = mine ? A : T, *E = mine ? T : A;
    int c = P[0] | P[1] << 8, e = E[0] | E[1] << 8;
    if ((!mine && !theirs) || c < 1 || c > 4) return;
    char hero[16], who[16], enemy[40] = "", line[NP_CHAT_MAX + 32];
    hero_name(hero, sizeof hero);
    ei_char_name(g_wram, c, who, sizeof who);
    ei_enemy_name(g_rom, e, enemy, sizeof enemy);
    ei_smash_line(line, sizeof line, mine, who, c == 1 ? "" : hero, enemy, frames / 7);
    np_note_tint(np, line, mine);
    eb_log("online: news: %s", line);
    last = frames;
}
#define CH_SIZE      0x5F
#define CH_LEVEL     5
#define CH_STATUS    14                            /* afflictions[0]: 1 knocked out */
#define SAY_ALL(...) do { char t_[NP_CHAT_MAX + 1]; snprintf(t_, sizeof t_, __VA_ARGS__); np_note(np, t_); } while (0)
static void teleport_news(int quiet);
static void trade_range_news(int quiet);
static void events_tick(void)
{
    int st = np_state(np);
    if ((st != NP_HOSTING && st != NP_CONNECTED) || !in_game_now) { ev_ready = 0; ev_since = 0; return; }
    int chars[4], n = ei_party(g_wram, chars);
    uint8_t in[5] = { 0 }, down[5] = { 0 }, level[5] = { 0 };
    int alive = 0;
    for (int i = 0; i < n; i++) {
        int c = chars[i];
        const uint8_t *cs = g_wram + PARTY_CHARS + (uint32_t)(c - 1) * CH_SIZE;
        in[c] = 1; down[c] = cs[CH_STATUS] == 1; level[c] = cs[CH_LEVEL];
        alive += !down[c];
    }
    int over = n > 0 && !alive;
    watch_battle();
    smash_news(!ev_ready || ev_since < 180);
    uint8_t mem[EI_MEMBERS];
    ei_members(g_wram, mem);
    if (!ev_ready || ++ev_since < 180) {             /* (just in: how things are, no news) */
        if (!ev_ready) ev_since = 0;
        ev_ready = 1;
        memcpy(ev_in, in, sizeof in); memcpy(ev_down, down, sizeof down); memcpy(ev_level, level, sizeof level);
        memcpy(ev_mem, mem, sizeof mem);
        ev_over = (uint8_t)over;
        teleport_news(1);
        trade_range_news(1);
        boss_beaten = 0;
        return;
    }
    char hero[16], who[16];
    hero_name(hero, sizeof hero);
    int news = 0;
    for (int c = 1; c <= 4; c++) if (in[c] != ev_in[c] || down[c] != ev_down[c] || level[c] != ev_level[c]) news++;
    for (int m = 5; m < EI_MEMBERS; m++) news += mem[m] != ev_mem[m];
    if (news <= 3) {                                  /* (a whole new party at once: a load) */
        unsigned pick = frames / 7;
        for (int c = 1; c <= 4; c++)                     /* knocked out: who did it */
            if (in[c] && ev_in[c] && down[c] && !ev_down[c]) {
                if (over && !ev_over) {                       /* the last one down: the game over line says it */
                    if (hit_enemy[c]) last_ko_enemy = hit_enemy[c];
                    continue;
                }
                char enemy[40] = "", move[32] = "", t[NP_CHAT_MAX + 32];
                if (hit_enemy[c] && ei_enemy_name(g_rom, hit_enemy[c], enemy, sizeof enemy)) {
                    last_ko_enemy = hit_enemy[c];
                    ei_move_name(g_rom, hit_move[c], move, sizeof move);
                }
                ei_char_name(g_wram, c, who, sizeof who);
                ei_ko_line(t, sizeof t, who, c == 1 ? "" : hero, enemy, move, pick + (unsigned)c);
                np_note(np, t);
            }
        if (over && !ev_over) {
            char enemy[40] = "", t[NP_CHAT_MAX + 32];
            if (last_ko_enemy) ei_enemy_name(g_rom, last_ko_enemy, enemy, sizeof enemy);
            ei_beaten_line(t, sizeof t, hero, enemy, pick);
            np_note(np, t);
        }
        for (int m = 2; m < EI_MEMBERS; m++) {           /* someone new in the party */
            char t[NP_CHAT_MAX + 1];
            if (mem[m] && !ev_mem[m] && ei_join_line(g_wram, m, pick + (unsigned)m, t, sizeof t)) np_note(np, t);
        }
        for (int c = 1; c <= 4; c++) {
            ei_char_name(g_wram, c, who, sizeof who);
            if (in[c] && ev_in[c] && level[c] > ev_level[c] && ev_level[c]) {
                int l = level[c];
                if (l % 10 == 0 || l == 99) {
                    if (c == 1) SAY_ALL("%s reached level %d! Yippee!", who, l);
                    else SAY_ALL("%s from %s's party reached level %d! Yippee!", who, hero, l);
                }
            }
        }
    }
    if (foe_seen && !foe_told && g_wide_battle && !script_battle) {   /* a notable foe: a line, once in two minutes at most */
        foe_told = 2;                                   /* (not told: nothing when it's beaten either) */
        if (!foe_told_at || frames - foe_told_at > 120 * 60) {
            char foe[40] = "", t[NP_CHAT_MAX + 32];
            ei_enemy_name(g_rom, foe_seen, foe, sizeof foe);
            ei_foe_line(t, sizeof t, hero, foe, 0, frames / 7);
            np_note(np, t);
            eb_log("online: news: %s", t);
            foe_told = 1;
            foe_told_at = frames;
        }
    }
    if (foe_end) {                                      /* that battle is over: beaten (not run from, not lost)? */
        if (foe_told == 1 && !foe_alive && !over) {
            char foe[40] = "", t[NP_CHAT_MAX + 32];
            ei_enemy_name(g_rom, foe_seen, foe, sizeof foe);
            ei_foe_line(t, sizeof t, hero, foe, 1, frames / 7);
            np_note(np, t);
            eb_log("online: news: %s", t);
        }
        foe_end = 0; foe_seen = 0; foe_told = 0;
    }
    uint16_t fight = script_boss ? script_boss : g_wide_battle ? boss_seen : 0;
    if (script_battle && fight && !boss_told) {         /* a boss fight begins */
        char boss[40] = "", named[52], t[NP_CHAT_MAX + 32];
        int cycle = eb_game_ngplus();
        ei_enemy_name(g_rom, fight, boss, sizeof boss);
        if (cycle > 0 && boss[0]) snprintf(named, sizeof named, "%s (NG+%d)", boss, cycle);
        else snprintf(named, sizeof named, "%s", boss);
        ei_boss_start_line(t, sizeof t, hero, named, frames / 7);
        np_note_tier(np, t, cycle);
        eb_log("online: news: %s", t);
        boss_told = 1;
    }
    if (boss_beaten) {                                  /* a boss down */
        char boss[40] = "", named[52], t[NP_CHAT_MAX + 32];
        int cycle = eb_game_ngplus();
        ei_enemy_name(g_rom, boss_beaten, boss, sizeof boss);
        if (cycle > 0 && boss[0]) snprintf(named, sizeof named, "%s (NG+%d)", boss, cycle);   /* New Game+: which round, in its own colour */
        else snprintf(named, sizeof named, "%s", boss);
        ei_boss_line(t, sizeof t, hero, named, frames / 7);
        np_note_tier(np, t, cycle);
        boss_beaten = 0;
    }
    teleport_news(0);
    trade_range_news(0);
    memcpy(ev_in, in, sizeof in); memcpy(ev_down, down, sizeof down); memcpy(ev_level, level, sizeof level);
    memcpy(ev_mem, mem, sizeof mem);
    ev_over = (uint8_t)over;
}

/* a battle a script started is over (won: the party won it). A boss among
 * its enemies makes the news: bosses come by script, so a wandering enemy
 * the game marks the same way doesn't. */
void online_battle_begun(int boss)
{
    script_battle = 1;
    script_boss = (uint16_t)boss;
    boss_told = 0;
    if (boss) eb_log("online: a boss battle begins (enemy %d)", boss);
}
void online_battle_done(int won)
{
    uint16_t b = script_boss ? script_boss : boss_seen;   /* (the battle's own boss first: it doesn't depend on the screen) */
    if (b) eb_log("online: the boss battle is over (enemy %d, %s)", b, won ? "won" : "not won");
    if (won && b) boss_beaten = b;
    boss_seen = 0;
    script_battle = 0;
    script_boss = 0;
    boss_told = 0;
}

/* PSI Teleport (the party's own, not the story's): where to, or a crash */
#define WR_TELE_DEST  0x9F3F                       /* PSI_TELEPORT_DESTINATION */
#define WR_TELE_STYLE 0x9F41                       /* PSI_TELEPORT_STYLE: 1 alpha, 2 beta, 3 instant (story), 4, 5 the lesson */
#define WR_TELE_STATE 0x9F43                       /* PSI_TELEPORT_STATE: 0 on the way, 1 there, 2 crashed */
static void teleport_news(int quiet)
{
    static uint16_t was = 0xFFFF;
    uint16_t st = wram16(WR_TELE_STATE), style = wram16(WR_TELE_STYLE);
    if (!quiet && was == 0 && (st == 1 || st == 2) && (style == 1 || style == 2 || style == 4 || style == 5)) {
        char hero[16], place[32] = "", t[NP_CHAT_MAX + 32];
        hero_name(hero, sizeof hero);
        if (st == 1) ei_teleport_place(g_rom, wram16(WR_TELE_DEST), place, sizeof place);
        ei_teleport_line(t, sizeof t, hero, place, st == 1, frames / 7);
        np_note(np, t);
    }
    was = st;
}

/* someone came close enough to trade: said to you alone, as they come into
 * range after being out of it for 2 minutes or more (or the first time):
 * not while you stay close, nor when you meet again soon after */
#define TRADE_NEWS_GAP (2 * 60 * 60)                 /* frames out of range before it's said again */
static void trade_range_news(int quiet)
{
    static uint8_t was[NP_MAX_PLAYERS];
    static uint32_t last_near[NP_MAX_PLAYERS];      /* the last frame they were in range (0: never) */
    if (frames % 15) return;
    if (quiet) { memset(was, 0, sizeof was); return; }   /* (just in: those already close get it once it's over) */
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np_players(np, pl, NP_MAX_PLAYERS);
    uint8_t now[NP_MAX_PLAYERS] = { 0 }, here[NP_MAX_PLAYERS] = { 0 };
    for (int i = 0; i < n; i++) {
        int id = pl[i].id;
        if (pl[i].is_you || id >= NP_MAX_PLAYERS) continue;
        here[id] = 1;
        now[id] = (uint8_t)near_player(id);
        if (!now[id]) continue;
        int away_long = !last_near[id] || frames - last_near[id] >= TRADE_NEWS_GAP;
        last_near[id] = frames | 1;
        if (was[id] || tr.on || !away_long) continue;
        char t[NP_CHAT_MAX + 32];
        snprintf(t, sizeof t, "Psst! You're close to %s. You can Trade now. How about it?", pl[i].name);
        log_trade_link(t, id);                           /* ("Trade": a tap or a click asks them) */
    }
    for (int id = 0; id < NP_MAX_PLAYERS; id++) if (!here[id]) last_near[id] = 0;   /* (left: someone new may come in as them) */
    memcpy(was, now, sizeof was);
}

/* ---- API ---------------------------------------------------------------- */
void online_init(const char *version)
{
    if (!np) np = np_create(version);
    np_set_platform(np, pp_device_name());
    eb_menu_set_online(&hooks);
    if (!eb_udp_available()) eb_log("online: not available (%s)", eb_udp_error());
}

/* what the router said about opening the door (UPnP), once, in the chat */
static void upnp_news(void)
{
    static int said = EB_UPNP_OFF;
    int st = eb_upnp_state();
    int closed = eb_upnp_closed();
    if (closed) eb_log("online: UPnP: %s", closed > 0 ? "the router closed port 52525 again" : "the router didn't confirm closing port 52525 (its lease ends within the hour)");
    if (st == said) return;
    said = st;
    if (st == EB_UPNP_OFF || st == EB_UPNP_LOOKING) return;
    eb_log("online: %s", eb_upnp_note());
    if (st == EB_UPNP_OPEN) log_add("Your router opened the door: friends on the internet can join!");
    else if (strstr(eb_upnp_note(), "another device")) log_add("Your router sends port 52525 to another device. Players on your network can still join.");
    else log_add("Your router didn't open the door by itself. Players on your network can still join.");
}

/* the host's relay room: its code once it is open (and the list told),
 * or why not; tried again now and then */
static void relay_news(void)
{
    if (np_state(np) != NP_HOSTING || !relay_on || !relay) return;
    uint32_t now = SDL_GetTicks();
    int rs = eb_relay_state(relay);
    if (rs == EB_RELAY_OPEN && eb_relay_is_host(relay)) {
        relay_trying = 0;
        relay_fails = 0;
        if (relay_said != 1) {
            relay_said = 1;
            eb_log("online: relay: room %s", eb_relay_code(relay));
            np_set_room_code(np, eb_relay_code(relay));
            char t[NP_CHAT_MAX + 1];
            if (!relay_code_said) snprintf(t, sizeof t, "Friends anywhere can join you through the relay (code %s).", eb_relay_code(relay));
            else snprintf(t, sizeof t, "The relay room is open again, with a new code: /showjoin shows it.");
            relay_code_said = 1;                         /* (the code itself: once a game; /showjoin after that) */
            log_add(t);
            lobby_next_register = now;
        }
        return;
    }
    if (rs != EB_RELAY_FAILED && rs != EB_RELAY_OFF) return;   /* (connecting) */
    if (relay_said == 1) {                                 /* it was open, and closed: a new one soon */
        relay_said = 3;
        relay_trying = 0;
        relay_fails = 1;
        eb_log("online: relay: the room closed (%s)", eb_relay_error(relay)[0] ? eb_relay_error(relay) : "no reason given");
        log_add("The relay room closed. Opening a new one...");
        relay_retry_at = now + relay_wait(relay_fails);
        lobby_next_register = now;
    } else if (relay_trying) {                             /* a try that didn't work: again, a little later each time */
        relay_trying = 0;
        relay_fails++;
        uint32_t wait = relay_wait(relay_fails);
        eb_log("online: relay: %s (try %d; again in %u s)", eb_relay_error(relay)[0] ? eb_relay_error(relay) : "not reached",
               relay_fails, (unsigned)(wait / 1000));
        if (relay_fails == 5 && relay_said == 0) {         /* (about half a minute of tries) */
            relay_said = 2;
            log_add("The relay can't be reached just now; trying again every minute. Players on your network can still join.");
            lobby_next_register = now;
        }
        if (relay_fails % 2 == 0) relay_resolved_at = 0;   /* (its addresses looked up again too) */
        relay_retry_at = now + wait;
    } else if ((int32_t)(now - relay_retry_at) >= 0) {
        relay_open_room();                                 /* (a new room: said once it is open) */
    }
}

static void tick(int in_game)
{
    if (!np) return;
    in_game_now = in_game;
    int st = np_state(np);
    /* back at the title screen: you can't stay in a game without a save */
    if (!in_game && (st == NP_HOSTING || st == NP_CONNECTING || st == NP_CONNECTED)) {
        lobby_unlist();
        np_leave(np);
        log_add("You left the online game.");
    }
    if (scanning && !eb_menu_active()) { np_lan_stop(np); scanning = 0; lobby_listing = 0; }
    np_tick(np, SDL_GetTicks());
    join_tick();
    eb_upnp_tick(SDL_GetTicks());
    upnp_news();
    relay_news();
    lobby_tick();
    hosting_note_tick();
    joined_note();
    np_chat_t c;
    int fresh = 0;
    while (np_chat_next(np, &c)) {
        if (!fresh++) cycles_refresh();
        log_kind_add(c.text, named_kind(&c));
    }
    trade_tick();
    profile_tick();
    st = np_state(np);
    if (st != was_state) {
        if (st == NP_FAILED) log_add(np_status(np));
        if (st == NP_OFFLINE || st == NP_FAILED) relay_stop();   /* (out of the game: out of the room) */
        if (st == NP_CONNECTED) {
            log_add("You joined the game.");
            pp_online(1);
            joined_note_at = frames | 1;                     /* (to you: whose game, how: once the host's name is in) */
            eb_menu_close();                                 /* joined: straight back into the game */
        }
        if (st == NP_HOSTING && was_state != NP_HOSTING) {
            log_add("You are hosting. Others can join from Online.");
            pp_online(0);
            host_note_at = frames | 1;                       /* (to you: your IP address, once, when it's known) */
            relay_code_said = 0;
        }
        if (st == NP_OFFLINE || st == NP_FAILED) eb_chat_close();
        if (was_state == NP_HOSTING && st != NP_HOSTING) { eb_upnp_close(SDL_GetTicks()); relay_stop(); }   /* the router's door shut again, the room closed */
        was_state = st;
    }
    /* Relay changed while hosting: the room opens or closes now */
    if (st == NP_HOSTING && g_settings.relay != relay_on) {
        relay_on = g_settings.relay;
        relay_said = 0;
        relay_fails = 0;
        if (relay_on) relay_open_room();
        else {
            relay_stop();
            log_add("Your relay room is closed. Players on your network can still join.");
        }
        lobby_next_register = SDL_GetTicks();                /* (the list learns of it) */
    }
    /* UPnP changed while hosting: the door opens or shuts now */
    if (st == NP_HOSTING && g_settings.upnp != upnp_on) {
        upnp_on = g_settings.upnp;
        if (upnp_on) eb_upnp_open(NP_PORT, local_ip(), SDL_GetTicks());
        else {
            if (eb_upnp_state() == EB_UPNP_OPEN) log_add("Your router's door is shut again. Players on your network can still join.");
            eb_upnp_close(SDL_GetTicks());
        }
    }
}

/* ---- the world goes on under the game's own menus (online) -------------------
 * Opening the pause menu freezes everyone on the map until it closes.
 * Online the world goes on, as under Enhanced Options: everyone who was
 * walking before the menu, except your own party, walks on while your menu
 * (the commands: Talk to, Goods...) is open. As soon as anything is said (a
 * text window: you talked to someone, or a scene began) they are paused
 * again just as the game had them, and from then on the game alone decides
 * who moves: a scene's people walk to their places as in the original. */
static uint16_t ent_was[ENT_MAX];      /* their pause bits before the menu */
static uint16_t ent_ours[ENT_MAX];     /* the pause bits taken off here, to give back */
static int ent_known, ent_any_ours;
static int is_party_ent(int slot)
{
    for (int i = 0; i < 6; i++) if (wram16(GS_PARTY_ENTS + i * 2) == slot) return 1;
    /* the entity that walks the party with the buttons (not in the list):
     * running under a menu, the D-pad that moves the cursor walked Ness */
    uint32_t tick = (uint32_t)(wram16(ENT_TICK_HIGH + (uint32_t)slot * 2) & 0x00FF) << 16 | wram16(ENT_TICK_LOW + (uint32_t)slot * 2);
    return tick == (PARTY_LEADER_TICK & 0xFFFFFF) || tick == (PARTY_LEADER_TICK & 0x3FFFFF);
}
static void give_back(void)            /* paused again, as the game had them */
{
    for (int s = 0; s < ENT_MAX; s++)
        if (ent_ours[s]) {
            uint32_t a = ENT_TICK_HIGH + (uint32_t)s * 2;
            uint16_t v = (uint16_t)(wram16(a) | ent_ours[s]);
            g_wram[a] = (uint8_t)v; g_wram[a + 1] = (uint8_t)(v >> 8);
            ent_ours[s] = 0;
        }
    ent_any_ours = 0;
}
static void forget_ours(void)          /* the game let everyone go itself */
{
    memset(ent_ours, 0, sizeof ent_ours);
    ent_any_ours = 0;
}
static void world_live(void)
{
    int st = np_state(np);
    int windows = wram16(WR_WINDOW_HEAD) != 0xFFFF;
    if ((st != NP_HOSTING && st != NP_CONNECTED) || !in_game_now || g_wide_battle) {
        if (ent_any_ours) { if (windows && in_game_now && !g_wide_battle) give_back(); else forget_ours(); }
        ent_known = 0;
        return;
    }
    int lead = wram16(GS_PARTY_ENTS);
    if (lead < 0 || lead >= ENT_MAX) { forget_ours(); ent_known = 0; return; }
    int lead_frozen = (wram16(ENT_TICK_HIGH + lead * 2) & FROZEN) != 0;
    if (!windows) {                                   /* no window: how everyone is now */
        forget_ours();
        if (!lead_frozen) {
            for (int s = 0; s < ENT_MAX; s++) ent_was[s] = wram16(ENT_TICK_HIGH + s * 2) & FROZEN;
            ent_known = 1;
        }
        return;
    }
    /* your menu: the commands open, nothing being said, the party paused */
    int menu = wram16(WR_OPEN_WINDOWS + WIN_COMMAND * 2) != 0xFFFF && wram16(WR_OPEN_WINDOWS + WIN_TEXT * 2) == 0xFFFF;
    if (!menu || !ent_known || !lead_frozen) {        /* talking, a scene, or not your menu: the game's own way */
        if (ent_any_ours) give_back();
        return;
    }
    int x = (int16_t)wram16(ENT_FIRST), guard = 0;
    while (x >= 0 && x < ENT_MAX * 2 && guard++ < ENT_MAX) {
        int s = x / 2;
        if (!is_party_ent(s)) {
            uint32_t a = ENT_TICK_HIGH + (uint32_t)x;
            uint16_t v = wram16(a), want = (uint16_t)((v & ~FROZEN) | ent_was[s]);
            if (want != v) {
                ent_ours[s] |= (uint16_t)(v & ~want & FROZEN);
                if (ent_ours[s]) ent_any_ours = 1;
                g_wram[a] = (uint8_t)want; g_wram[a + 1] = (uint8_t)(want >> 8);
            }
        }
        x = (int16_t)wram16(ENT_NEXT + (uint32_t)x);
    }
}

void online_frame(int in_game)
{
    frames++;
    ignore_text = 0;
    tick(in_game);
    {
        int st = np ? np_state(np) : NP_OFFLINE;
        rematch_frame(in_game, st == NP_HOSTING || st == NP_CONNECTED);
    }
    if (!np) return;
    np_presence_t p;
    int have = leader_presence(&p);
    if (have) my_prio = p.reserved & 3;
#ifdef NP_TRACE
    if (frames % 120 == 0 && (np_state(np) == NP_HOSTING || np_state(np) == NP_CONNECTED)) {
        np_player_t pl[NP_MAX_PLAYERS];
        int n = np_players(np, pl, NP_MAX_PLAYERS);
        eb_log("trace: me %d at %u,%u sprite %u prio %u | ow %d | %d players", have, p.x, p.y, p.sprite, p.reserved, g_wide_overworld, n);
        for (int i = 0; i < n; i++) eb_log("trace:  %s you %d pres %d flags %u at %u,%u | remote %d shown %d tag %d", pl[i].name, pl[i].is_you, pl[i].has_presence, pl[i].presence.flags, pl[i].presence.x, pl[i].presence.y, g_nremote, g_nremote ? g_remote[0].shown : -1, g_remote_tag[0].drawn);
    }
#endif
    /* In a battle the party stays where it was on the map for everyone
     * else: the last place, standing, marked as in a battle. Just as one
     * starts (the swirl, the map gone), and for a moment at a door, the
     * last place too, so nobody flickers out and back */
    static np_presence_t last_p;
    static int last_ok;
    static uint32_t last_at;
    uint8_t away = me_away() ? NP_PF_AWAY : 0;         /* (on the others' Players screen and Online page) */
    int cyc = eb_game_ngplus();
    uint8_t ngbits = (uint8_t)((cyc < 0 ? 0 : cyc > 63 ? 63 : cyc) << 2);   /* (our New Game+ cycle: our name's colour for the others) */
    if (have) {
        p.flags |= away;
        p.reserved = (uint8_t)((p.reserved & 3) | ngbits);
        np_set_presence(np, &p);
        last_p = p; last_ok = 1; last_at = frames;
    } else if (last_ok && in_game_now && (g_wide_battle || frames - last_at < 90)) {
        np_presence_t stay = last_p;
        stay.frame = 0;                                  /* (standing) */
        stay.flags = NP_PF_SHOWN | (g_wide_battle ? NP_PF_BATTLE : 0) | away;
        stay.reserved = (uint8_t)((stay.reserved & 3) | ngbits);
        np_set_presence(np, &stay);
        if (g_wide_battle) last_at = frames;             /* (the moment after a battle, too) */
    } else {
        np_presence_t hidden;
        memset(&hidden, 0, sizeof hidden);
        hidden.flags = (g_wide_battle ? NP_PF_BATTLE : 0) | away;
        hidden.reserved = ngbits;
        np_set_presence(np, &hidden);
        last_ok = 0;
    }
    update_remotes();
    world_live();
#ifdef EB_ONLINE_TEST
    {   /* development: EB_TEST_GIVE="frame:item" puts an item in the party then (a find) */
        const char *g = getenv("EB_TEST_GIVE");
        static int given;
        if (g && !given && frames >= (uint32_t)atoi(g) && strchr(g, ':')) { given = 1; ei_add(g_wram, atoi(strchr(g, ':') + 1)); }
    }
#endif
    rare_tick();
    events_tick();
    if (eb_menu_active()) { menu_lines(); trade_lines(); }   /* the menu open over the running game */
}

void online_paused(int in_game)
{
    tick(in_game);
    if (np) { menu_lines(); trade_lines(); }
}

int online_chat_open(void) { return eb_chat_active(); }

/* a line from the chat box: the game's name when hosting; to one player
 * when picked on the Online page (or typed "@Name ..." on a keyboard);
 * anything else to everyone */
static int name_is(const char *s, const char *name, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        int a = (unsigned char)s[i], b = (unsigned char)name[i];
        if (a >= 'a' && a <= 'z') a -= 32;
        if (b >= 'a' && b <= 'z') b -= 32;
        if (a != b) return 0;
    }
    return 1;
}
/* chat commands, typed as a line of their own and never sent: /showip
 * (your IP address), /showjoin (how friends join this game: its code). 0:
 * not a command (a line that only starts with "/" and a letter is one) */
static int chat_command(const char *line)
{
    while (*line == ' ') line++;
    if (line[0] != '/' || !((line[1] >= 'a' && line[1] <= 'z') || (line[1] >= 'A' && line[1] <= 'Z'))) return 0;
    char cmd[16];
    int k = 0;
    for (const char *c = line + 1; *c && *c != ' ' && k < 15; c++) cmd[k++] = (char)(*c >= 'A' && *c <= 'Z' ? *c + 32 : *c);
    cmd[k] = 0;
    char t[NP_CHAT_MAX + 96];
    if (!strcmp(cmd, "showip")) {
        my_ip_line(t, sizeof t, "(to you) ");
        whisper_me(t);
    } else if (!strcmp(cmd, "showjoin")) {
        int st = np ? np_state(np) : NP_OFFLINE;
        if (st == NP_HOSTING) {
            if (relay_on && relay && eb_relay_is_host(relay) && eb_relay_state(relay) == EB_RELAY_OPEN)
                snprintf(t, sizeof t, "(to you) Game join code: %s. Friends anywhere: Online > Join a game > Join by relay code.", eb_relay_code(relay));
            else if (relay_on) snprintf(t, sizeof t, "(to you) The relay room isn't open just now. Players on your network can join from Online.");
            else snprintf(t, sizeof t, "(to you) The relay is off, so there's no code. Players on your network can join from Online.");
        } else if (joined_code[0]) snprintf(t, sizeof t, "(to you) Game join code: %s.", joined_code);
        else snprintf(t, sizeof t, "(to you) You didn't join with a code. The host can type /showjoin to see it.");
        whisper_me(t);
    } else {
        snprintf(t, sizeof t, "(to you) There's no /%s. Try /showip or /showjoin.", cmd);
        whisper_me(t);
    }
    eb_log("online: /%s typed", cmd);
    return 1;
}

static void send_line(void)
{
    const char *line = eb_chat_line();
    if (naming) { naming = 0; host_named(line); return; }
    if (addressing) { int a = addressing; addressing = 0; if (a == 2) join_code_typed(line); else join_typed(line); return; }
    if (chat_command(line)) { whisper_to = -1; return; }   /* (/showip, /showjoin: to you, never sent) */
    if (whisper_to >= 0) {
        int to = whisper_to;
        whisper_to = -1;
        if (np_whisper(np, to, line) != 0) log_add("Couldn't send that: they may have left.");
        return;
    }
    if (line[0] == '@') {
        np_player_t pl[NP_MAX_PLAYERS];
        int n = np_players(np, pl, NP_MAX_PLAYERS), best = -1;
        size_t bestlen = 0;
        for (int i = 0; i < n; i++) {
            size_t L = strlen(pl[i].name);
            if (!pl[i].is_you && L > bestlen && name_is(line + 1, pl[i].name, L) && (line[1 + L] == ' ' || line[1 + L] == 0)) { best = i; bestlen = L; }
        }
        if (best < 0) { log_add("No one by that name here. (@Name and your message)"); return; }
        const char *msg = line + 1 + bestlen;
        while (*msg == ' ') msg++;
        if (!*msg || np_whisper(np, pl[best].id, msg) != 0) log_add("Couldn't send that.");
        return;
    }
    if (np_chat(np, line) != 0) log_add("Couldn't send that: not in a game.");
}

/* the chat box's "@Name": the other players in the game (not while typing
 * a game's name, an address or a code) */
static void chat_names_update(void)
{
    static char buf[EB_CHAT_NAMES_MAX][NP_NAME_MAX + 1];
    const char *nm[EB_CHAT_NAMES_MAX];
    int k = 0;
    if (np && online_can_chat() && !naming && !addressing) {
        np_player_t pl[NP_MAX_PLAYERS];
        int n = np_players(np, pl, NP_MAX_PLAYERS);
        for (int i = 0; i < n && k < EB_CHAT_NAMES_MAX; i++)
            if (!pl[i].is_you && pl[i].name[0]) { snprintf(buf[k], sizeof buf[k], "%s", pl[i].name); nm[k] = buf[k]; k++; }
    }
    eb_chat_set_names(nm, k);
}

void online_chat_input(uint16_t menu_pad)
{
    if (!eb_chat_active()) return;
    chat_names_update();
    /* ZL and ZR: back through the chat, and on (held: on and on) */
    static uint16_t zprev;
    static int zheld;
    uint16_t z = menu_pad & (EBM_ZL | EBM_ZR);
    if (z && z == zprev) { if (++zheld > 18 && zheld % 4 == 0) online_chat_scroll(z & EBM_ZL ? 1 : -1); }
    else { zheld = 0; if (z) online_chat_scroll(z & EBM_ZL ? 1 : -1); }
    zprev = z;
    int r = eb_chat_update((uint16_t)(menu_pad & ~(EBM_ZL | EBM_ZR)));
    if (r == 1) send_line();
    else if (r == -1) naming = 0, addressing = 0, whisper_to = -1;   /* hosting, joining or the private line called off */
}

void online_touch(int screen, int x, int y, int width)
{
    if (!eb_chat_active()) return;
    chat_names_update();
    int h = eb_chat_layer_hit(screen, x, y);
    if (h >= 4) { eb_chat_pick_name(h - 4); return; }          /* "@Pa": a name picked */
    if (h == 2 || h == 3) { online_chat_scroll(h == 2 ? 3 : -3); return; }   /* the lines above: further back, or on */
    int r = eb_chat_touch(x, y, width);
    if (r == 1) send_line();
    else if (r == -1) naming = 0, addressing = 0, whisper_to = -1;
}

void online_text(const char *utf8)
{
    if (!eb_chat_active()) return;
    chat_names_update();
    if (!ignore_text) eb_chat_type(utf8);   /* not the key that opened the box */
}

int online_key(int eb_key)
{
    if (!eb_chat_active()) return 0;
    chat_names_update();
    int r = eb_chat_key(eb_key);
    if (r == 1) send_line();
    else if (r == -1) naming = 0, addressing = 0, whisper_to = -1;
    return 1;
}

int online_can_chat(void)
{
    int st = np ? np_state(np) : NP_OFFLINE;
    return st == NP_HOSTING || st == NP_CONNECTED;
}

void online_open_chat(void)
{
    if (online_can_chat()) { naming = 0; addressing = 0; whisper_to = -1; eb_chat_open(); ignore_text = 1; }
}

/* the chat window: always (but in battles, where the game's windows sit
 * low, only a while after a new line), only after new lines, or never;
 * always while typing */
static int glass_shown(void)
{
    if (eb_chat_active()) return 1;
    if (!online_can_chat()) return 0;
    int recent = frames - log_last < 8 * 60;
    switch (g_settings.chat_window) {
    case EB_CHATWIN_HIDDEN: return 0;
    case EB_CHATWIN_NEW: return recent;
    default: return 1;                                     /* (in battles too: it's see-through) */
    }
}
/* a tap or a click on the chat window (x, y in that picture): the chat box
 * opens, to type */
int online_glass_tap(int screen, int x, int y)
{
    if (eb_chat_active() || eb_menu_active() || !online_can_chat() || naming || !log_n || !glass_shown()) return 0;
    int h = eb_chat_layer_hit(screen, x, y);
    if (!h) return 0;
    int ln = eb_chat_layer_link(screen, x, y);
    if (h == 2 || h == 3) online_chat_scroll(h == 2 ? 3 : -3);   /* its arrows: further back, or on */
    else if (ln >= 0 && ln < log_n && log_link[ln] >= 0) { eb_log("online: the chat's Trade link (%s)", player_name(log_link[ln])); trade_request(log_link[ln]); }
    else online_open_chat();
    return 1;
}
/* looking back through the chat (more > 0: older lines) */
void online_chat_scroll(int more)
{
    if (!log_n || !more) return;
    int s0 = log_scroll;
    log_scroll += more;
    if (log_scroll > log_n - 1) log_scroll = log_n - 1;
    if (log_scroll < 0) log_scroll = 0;
    log_scrolled_at = SDL_GetTicks();
    if (log_scroll != s0) log_version++;
}
/* the right stick, up (-1) or down (1): back through the chat window, or on */
void online_chat_stick(int step)
{
    if (eb_menu_active() || !log_n || !glass_shown() || naming) return;
    online_chat_scroll(-step);
}
/* the mouse wheel over the chat window (up > 0: further back); 1 if it was there */
int online_chat_wheel(int x, int y, int dy)
{
    if (eb_menu_active() || !log_n || !glass_shown() || !eb_chat_layer_hit(0, x, y)) return 0;
    online_chat_scroll(dy > 0 ? 1 : -1);
    return 1;
}
/* the chat window for the layer over the picture (chatlayer.h); 0: none now */
int online_chat_view(eb_chat_view *v, unsigned *version)
{
    static const char *lines[LOG_LINES];
    static int was_typing;
    int typing = eb_chat_active();
    if (was_typing && !typing && log_scroll) { log_scroll = 0; log_version++; }   /* the box closed: the newest again */
    was_typing = typing;
    if (!typing && log_scroll && SDL_GetTicks() - log_scrolled_at > 15000) { log_scroll = 0; log_version++; }   /* (back to the newest by itself) */
    static const char *sug[5];                               /* typing "@Pa": the names to pick */
    int pick = 0, nsug = typing ? eb_chat_suggest(sug, 5, &pick) : 0;
    if (eb_menu_active() || !glass_shown() || (!log_n && !nsug) || naming) return 0;
    for (int i = 0; i < log_n; i++) lines[i] = log_text[i];
    v->lines = lines;
    v->kinds = log_kind;
    v->times = log_time;
    v->n = log_n;
    v->scroll = log_scroll;
    v->typing = typing;
    v->size = g_settings.chat_size;
    v->names = nsug ? sug : NULL;
    v->nnames = nsug;
    v->pick = pick;
    v->names_hint = EB_CHAT_HINT_NAMES;
    *version = log_version;
    if (nsug) {                                              /* (drawn again when the names or the pick change) */
        uint32_t h = 2166136261u ^ (uint32_t)(nsug * 31 + pick);
        for (int i = 0; i < nsug; i++)
            for (const char *c = sug[i]; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
        *version ^= h | 0x80000000u;
    }
    return 1;
}
/* GamePad screen "Chat": all the chat, laid out over the chat box (as while
 * typing), whether the box is open or not */
int online_chat_view_gamepad(eb_chat_view *v, unsigned *version)
{
    static const char *lines[LOG_LINES];
    static const char *sug[5];
    if (!online_can_chat() || naming || addressing) return 0;
    int pick = 0, nsug = eb_chat_active() ? eb_chat_suggest(sug, 5, &pick) : 0;
    if (!log_n && !nsug) return 0;
    for (int i = 0; i < log_n; i++) lines[i] = log_text[i];
    memset(v, 0, sizeof *v);
    v->lines = lines;
    v->kinds = log_kind;
    v->times = log_time;
    v->n = log_n;
    v->scroll = log_scroll;
    v->typing = 1;
    v->size = g_settings.chat_size;
    v->names = nsug ? sug : NULL;
    v->nnames = nsug;
    v->pick = pick;
    v->names_hint = EB_CHAT_HINT_NAMES;
    *version = log_version;
    if (nsug) {
        uint32_t h = 2166136261u ^ (uint32_t)(nsug * 31 + pick);
        for (int i = 0; i < nsug; i++)
            for (const char *c = sug[i]; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
        *version ^= h | 0x80000000u;
    }
    return 1;
}
void online_chat_screen_tap(int x, int y, int width)
{
    if (!online_can_chat() || eb_chat_active() || eb_menu_active()) return;
    int h = eb_chat_layer_hit(1, x, y);
    if (h == 2 || h == 3) { online_chat_scroll(h == 2 ? 3 : -3); return; }   /* the arrows: further back, or on */
    int ln = eb_chat_layer_link(1, x, y);
    if (ln >= 0 && ln < log_n && log_link[ln] >= 0) { eb_log("online: the chat's Trade link (%s)", player_name(log_link[ln])); trade_request(log_link[ln]); return; }
    if (!eb_chat_box_hit(x, y, width)) return;
    online_open_chat();                                       /* the box opens, and the key tapped is pressed */
    online_touch(1, x, y, width);
}

/* GamePad screen "Online players": everyone in the game (you first), green while they're
 * playing, yellow when away; a tap on someone opens their page */
static int players_ids[EB_PLAYERS_ROWS];
static int players_n;
int online_draw_players(uint16_t *buf)
{
    players_n = 0;
    if (!np || !online_can_chat()) return 0;
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np_players(np, pl, NP_MAX_PLAYERS);
    static char details[NP_MAX_PLAYERS][24];
    eb_gp_player rows[NP_MAX_PLAYERS];
    int k = 0;
    for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < n && k < NP_MAX_PLAYERS; i++) {
        if (pl[i].is_you != !pass) continue;
        int away = pl[i].is_you ? me_away() : pl[i].has_presence && (pl[i].presence.flags & NP_PF_AWAY);
        if (pl[i].is_you) snprintf(details[k], sizeof details[k], pl[i].id == 0 ? "you, host" : "you");
        else if (pl[i].has_presence && (pl[i].presence.flags & NP_PF_BATTLE)) snprintf(details[k], sizeof details[k], "in a battle");
        else if (pl[i].id == 0) snprintf(details[k], sizeof details[k], "host");
        else snprintf(details[k], sizeof details[k], "%u ms", (unsigned)pl[i].ping_ms);
        rows[k].name = pl[i].name;
        rows[k].detail = details[k];
        rows[k].away = away;
        rows[k].you = pl[i].is_you | eb_ng_tier(pl[i].is_you ? eb_game_ngplus() : pl[i].has_presence ? pl[i].presence.reserved >> 2 : 0) << 8;
        if (k < EB_PLAYERS_ROWS) players_ids[k] = pl[i].is_you ? -1 : pl[i].id;
        k++;
    }
    players_n = k < EB_PLAYERS_ROWS ? k : EB_PLAYERS_ROWS;
    char sub[64];
    int st = np_state(np);
    snprintf(sub, sizeof sub, "%s%s", np_game_name(np)[0] ? np_game_name(np) : "Online", st == NP_HOSTING ? ": hosting" : "");
    eb_draw_players_screen(buf, 256, sub, rows, k, MAX_PLAYERS_HOSTED);
    return 1;
}
int online_players_tap(int x, int y)
{
    if (!online_can_chat() || eb_chat_active() || eb_menu_active()) return 0;
    int r = eb_players_screen_hit(x, y);
    if (r < 0 || r >= players_n || players_ids[r] < 0) return 0;
    pending_player = players_ids[r];
    want_menu = 1;
    eb_log("online: %s picked on the GamePad", player_name(players_ids[r]));
    return 1;
}

/* a tap or a click on another player on the map (x, y in a picture this
 * wide): the Online page opens with them picked, to say something to them
 * alone (or trade, from there) */
static int tags_shown;          /* the name tags were drawn on the picture last shown */
int online_player_tap(int x, int y, int width)
{
    if (eb_chat_active() || eb_menu_active() || !online_can_chat() || !tags_shown) return 0;
    int best = -1, bd = 0;
    for (int i = 0; i < g_nremote; i++) {
        if (!g_remote_tag[i].drawn || !rp[i].used || rp[i].id >= 0xF0) continue;   /* (not a boss waiting for a rematch) */
        int cx = g_remote_tag[i].x - (width == 256 ? g_wide_margin : 0) + (width > 256 && !g_wide_margin ? (width - 256) / 2 : 0);
        int ty = g_remote_tag[i].y;                            /* the name tag's bottom; the character just under it */
        int dx = x - cx, dy = y - (ty + 8);
        if (dx < -14 || dx > 14 || y < ty - 13 || y > ty + 28) continue;
        if (best < 0 || dx * dx + dy * dy < bd) { best = i; bd = dx * dx + dy * dy; }
    }
    if (best < 0) return 0;
    pending_player = rp[best].id;
    want_menu = 1;
    eb_log("online: %s picked on the map", rp[best].name);
    return 1;
}
/* the player your hero is facing, right next to you (their id, or -1):
 * pressing A on them, or Talk to, opens the Online page on them */
static int faced_player(int windows_ok)
{
    if (!online_can_chat() || !in_game_now || !g_wide_overworld || g_wide_battle || eb_chat_active()) return -1;
    if (!windows_ok && wram16(WR_WINDOW_HEAD) != 0xFFFF) return -1;   /* (A: only while walking around) */
    int lead = wram16(GS_PARTY_ENTS);
    if (lead < 0 || lead >= ENT_MAX) return -1;
    int mx = (int16_t)wram16(GS_LEADER_X), my = (int16_t)wram16(GS_LEADER_Y), dir = g_wram[ENT_DIRECTION + lead * 2] & 7;
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np_players(np, pl, NP_MAX_PLAYERS), best = -1, bd = 0;
    for (int i = 0; i < n; i++) {
        if (pl[i].is_you || !pl[i].has_presence || !(pl[i].presence.flags & NP_PF_SHOWN) || (pl[i].presence.flags & NP_PF_BATTLE)) continue;
        int px = (int16_t)pl[i].presence.x, py = (int16_t)pl[i].presence.y, dx = px - mx, dy = py - my;
        if (dx < -28 || dx > 28 || dy < -28 || dy > 28) continue;    /* (closer than the rematch bosses: one step) */
        if (!eb_rm_facing(mx, my, dir, px, py)) continue;
        int d = dx * dx + dy * dy;
        if (best < 0 || d < bd) { best = pl[i].id; bd = d; }
    }
    return best;
}
static int talk_to(int id, const char *how)
{
    if (id < 0) return 0;
    np_player_t pl[NP_MAX_PLAYERS];
    int n = np_players(np, pl, NP_MAX_PLAYERS);
    for (int i = 0; i < n; i++) if (pl[i].id == id) eb_log("online: talking to %s (%s)", pl[i].name, how);
    pending_player = id;
    want_menu = 1;
    return 1;
}
/* A, just pressed, facing another player: the Online page on them (the
 * game doesn't see that A); the pad the game gets */
uint16_t online_talk_input(uint16_t pad)
{
    static uint16_t prev;
    static int swallow;
    uint16_t a = pad & EBM_A;
    if (a && !(prev & EBM_A) && !swallow && talk_to(faced_player(0), "A")) swallow = 1;
    prev = pad;
    if (swallow) {
        if (a) pad &= (uint16_t)~EBM_A;
        else swallow = 0;
    }
    return pad;
}
/* Talk to (or L) found no one in the game itself: another player there? */
int online_talk_to_faced(void) { return talk_to(faced_player(1), "Talk to"); }

int online_has_overlay(void)
{
    if (eb_chat_active()) return 1;                         /* (the chat window itself is on a layer of its own) */
    for (int i = 0; i < g_nremote; i++) if (g_remote_tag[i].drawn) return 1;
    return 0;
}

void online_draw(uint16_t *buf, int width, int showing_3d)
{
    /* name tags, if they are for the picture being shown */
    tags_shown = g_remote_tags_3d == showing_3d;
    if (tags_shown)
        for (int i = 0; i < g_nremote; i++)
            if (g_remote_tag[i].drawn && rp[i].used) {
                if (rp[i].id >= 0xF0 && wram16(WR_WINDOW_HEAD) != 0xFFFF) continue;   /* a boss's tag: not over the game's windows */
                int x = g_remote_tag[i].x - (width == 256 ? g_wide_margin : 0) + (width > 256 && !g_wide_margin ? (width - 256) / 2 : 0);
                char tag[NP_NAME_MAX + 16];
                snprintf(tag, sizeof tag, rp[i].battle ? "%s (battle!)" : "%s", rp[i].name);
                eb_draw_name_tag(buf, width, x, g_remote_tag[i].y, tag, eb_ng_tier(rp[i].cycle));
            }
    /* (the chat window: a layer of its own over the picture, online_chat_view) */
    eb_chat_draw(buf, width);
}

void online_shutdown(void)
{
    if (np) { lobby_unlist(); np_leave(np); }
    eb_upnp_close(SDL_GetTicks());                       /* (best effort: the router's lease ends it within the hour anyway) */
}
