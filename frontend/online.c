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

#include <SDL.h>
#include <stdio.h>
#include <string.h>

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
#define MAX_PLAYERS_HOSTED 16

static inline uint16_t wram16(uint32_t a) { return (uint16_t)(g_wram[a] | g_wram[a + 1] << 8); }

static np_t *np;
static int was_state = NP_OFFLINE, in_game_now, scanning, ignore_text;
static uint32_t frames;

/* the others on the map, smoothed between the 20 updates a second */
static struct { int used; uint8_t id; float x, y; char name[NP_NAME_MAX + 1]; } rp[EB_REMOTE_MAX];

/* the chat log: the last lines, each shown for a while */
#define LOG_LINES 6
#define LOG_SHOW  (8 * 60)
#define LOG_FADE  60
static char log_text[LOG_LINES][NP_CHAT_MAX + NP_NAME_MAX + 32];
static uint32_t log_at[LOG_LINES];
static int log_n;

static void log_add(const char *text)
{
    if (log_n == LOG_LINES) {
        memmove(log_text, log_text + 1, sizeof log_text[0] * (LOG_LINES - 1));
        memmove(log_at, log_at + 1, sizeof log_at[0] * (LOG_LINES - 1));
        log_n--;
    }
    snprintf(log_text[log_n], sizeof log_text[log_n], "%s", text);
    log_at[log_n++] = frames;
    eb_log("online: %s", text);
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
        r->shown = (uint8_t)shown;
        k++;
    }
    for (int i = k; i < EB_REMOTE_MAX; i++) rp[i].used = 0;
    g_nremote = k;
}

/* ---- menu --------------------------------------------------------------- */
static void menu_lines(void)
{
    static char status[64], ply[4][48], games[6][48];
    const char *pp[4], *gp[6];
    int st = np_state(np), state, nplayers = 0, ngames = 0;
    if (!eb_udp_available()) {
        state = EB_ONLINE_UNAVAILABLE;
        snprintf(status, sizeof status, "Not available: %s.", eb_udp_error());
    } else if (st == NP_HOSTING || st == NP_CONNECTING || st == NP_CONNECTED) {
        state = EB_ONLINE_IN_GAME;
        if (st == NP_HOSTING) {
            char ip[16] = "";
            uint32_t me = eb_udp_local_ip();
            if (me) eb_udp_format_ip(me, ip);
            snprintf(status, sizeof status, "Hosting%s%s. %s", ip[0] ? " at " : "", ip, np_status(np));
        } else snprintf(status, sizeof status, "%s", np_status(np));
        np_player_t pl[NP_MAX_PLAYERS];
        int n = np_players(np, pl, NP_MAX_PLAYERS);
        for (int i = 0; i < n && nplayers < 4; i++) {
            if (pl[i].is_you) snprintf(ply[nplayers], sizeof ply[nplayers], "%s (you)", pl[i].name);
            else if (pl[i].has_presence && (pl[i].presence.flags & NP_PF_BATTLE))
                snprintf(ply[nplayers], sizeof ply[nplayers], "%s  in a battle", pl[i].name);
            else snprintf(ply[nplayers], sizeof ply[nplayers], "%s  %u ms", pl[i].name, (unsigned)pl[i].ping_ms);
            pp[nplayers] = ply[nplayers];
            nplayers++;
        }
    } else if (!in_game_now) {
        state = EB_ONLINE_UNAVAILABLE;
        snprintf(status, sizeof status, "Load a save to play online.");
    } else {
        state = EB_ONLINE_OFF;
        if (st == NP_FAILED) snprintf(status, sizeof status, "%s", np_status(np));
        else snprintf(status, sizeof status, "Play alongside others on your network.");
        np_lan_game_t g[6];
        ngames = np_lan_games(np, g, 6);
        static int last_ngames = -1;
        if (ngames != last_ngames) {
            if (ngames >= 0 && scanning) eb_log("online: %d game(s) on the network", ngames);
            last_ngames = ngames;
        }
        for (int i = 0; i < ngames; i++) {
            if (strcmp(g[i].version, EB_VERSION_STRING) != 0)
                snprintf(games[i], sizeof games[i], "%s (needs %s)", g[i].game, g[i].version);
            else snprintf(games[i], sizeof games[i], "%s  %u/%u", g[i].game, g[i].players, g[i].max_players);
            gp[i] = games[i];
        }
    }
    eb_menu_online_info(state, status, pp, nplayers, gp, ngames);
}

static void hook_host(void)
{
    char name[16];
    hero_name(name, sizeof name);
    if (np_host(np, NP_PORT, name, "", MAX_PLAYERS_HOSTED) == 0) eb_log("online: hosting on port %d as %s", NP_PORT, name);
    else eb_log("online: couldn't host: %s", np_status(np));
    menu_lines();
}
static void hook_scan(int on)
{
    scanning = on;
    if (on) {
        if (np_lan_scan(np, 0, 0) != 0) eb_log("online: couldn't look for games: %s", eb_udp_error());
        else eb_log("online: looking for games on the network");
    }
    else np_lan_stop(np);
}
static void hook_join(int i)
{
    np_lan_game_t g[6];
    int n = np_lan_games(np, g, 6);
    if (i < 0 || i >= n) return;
    char name[16], ip[16];
    hero_name(name, sizeof name);
    eb_udp_format_ip(g[i].ip, ip);
    np_lan_stop(np);
    scanning = 0;
    if (np_join(np, g[i].ip, g[i].port, name) == 0) eb_log("online: joining %s at %s:%u as %s", g[i].game, ip, g[i].port, name);
    menu_lines();
}
static void hook_leave(void)
{
    np_leave(np);
    log_add("You left the game.");
    menu_lines();
}
static void hook_chat(void) { online_open_chat(); }

static const eb_online_hooks hooks = { hook_host, hook_scan, hook_join, hook_leave, hook_chat };

/* ---- API ---------------------------------------------------------------- */
void online_init(const char *version)
{
    if (!np) np = np_create(version);
    eb_menu_set_online(&hooks);
    if (!eb_udp_available()) eb_log("online: not available (%s)", eb_udp_error());
}

static void tick(int in_game)
{
    if (!np) return;
    in_game_now = in_game;
    int st = np_state(np);
    /* back at the title screen: you can't stay in a game without a save */
    if (!in_game && (st == NP_HOSTING || st == NP_CONNECTING || st == NP_CONNECTED)) {
        np_leave(np);
        log_add("You left the online game.");
    }
    if (scanning && !eb_menu_active()) { np_lan_stop(np); scanning = 0; }
    np_tick(np, SDL_GetTicks());
    np_chat_t c;
    while (np_chat_next(np, &c)) log_add(c.text);
    st = np_state(np);
    if (st != was_state) {
        if (st == NP_FAILED) log_add(np_status(np));
        if (st == NP_CONNECTED) log_add("You joined the game.");
        if (st == NP_HOSTING && was_state != NP_HOSTING) log_add("You are hosting. Others can join from Online.");
        if (st == NP_OFFLINE || st == NP_FAILED) eb_chat_close();
        was_state = st;
    }
}

void online_frame(int in_game)
{
    frames++;
    ignore_text = 0;
    tick(in_game);
    if (!np) return;
    np_presence_t p;
    int have = leader_presence(&p);
#ifdef NP_TRACE
    if (frames % 120 == 0 && (np_state(np) == NP_HOSTING || np_state(np) == NP_CONNECTED)) {
        np_player_t pl[NP_MAX_PLAYERS];
        int n = np_players(np, pl, NP_MAX_PLAYERS);
        eb_log("trace: me %d at %u,%u sprite %u prio %u | ow %d | %d players", have, p.x, p.y, p.sprite, p.reserved, g_wide_overworld, n);
        for (int i = 0; i < n; i++) eb_log("trace:  %s you %d pres %d flags %u at %u,%u | remote %d shown %d tag %d", pl[i].name, pl[i].is_you, pl[i].has_presence, pl[i].presence.flags, pl[i].presence.x, pl[i].presence.y, g_nremote, g_nremote ? g_remote[0].shown : -1, g_remote_tag[0].drawn);
    }
#endif
    if (have) np_set_presence(np, &p);
    else {
        np_presence_t hidden;
        memset(&hidden, 0, sizeof hidden);
        hidden.flags = g_wide_battle ? NP_PF_BATTLE : 0;
        np_set_presence(np, &hidden);
    }
    update_remotes();
}

void online_paused(int in_game)
{
    tick(in_game);
    if (np) menu_lines();
}

int online_chat_open(void) { return eb_chat_active(); }

static void send_line(void)
{
    if (np_chat(np, eb_chat_line()) != 0) log_add("Couldn't send that: not in a game.");
}

void online_chat_input(uint16_t menu_pad)
{
    if (eb_chat_active() && eb_chat_update(menu_pad) == 1) send_line();
}

void online_text(const char *utf8)
{
    if (!ignore_text) eb_chat_type(utf8);   /* not the key that opened the box */
}

int online_key(int eb_key)
{
    if (!eb_chat_active()) return 0;
    if (eb_chat_key(eb_key) == 1) send_line();
    return 1;
}

int online_can_chat(void)
{
    int st = np ? np_state(np) : NP_OFFLINE;
    return st == NP_HOSTING || st == NP_CONNECTED;
}

void online_open_chat(void)
{
    if (online_can_chat()) { eb_chat_open(); ignore_text = 1; }
}

int online_has_overlay(void)
{
    if (eb_chat_active()) return 1;
    for (int i = 0; i < log_n; i++) if (frames - log_at[i] < LOG_SHOW + LOG_FADE) return 1;
    for (int i = 0; i < g_nremote; i++) if (g_remote_tag[i].drawn) return 1;
    return 0;
}

void online_draw(uint16_t *buf, int width, int showing_3d)
{
    /* name tags, if they are for the picture being shown */
    if (g_remote_tags_3d == showing_3d)
        for (int i = 0; i < g_nremote; i++)
            if (g_remote_tag[i].drawn && rp[i].used) {
                int x = g_remote_tag[i].x - (width == 256 ? g_wide_margin : 0) + (width > 256 && !g_wide_margin ? (width - 256) / 2 : 0);
                eb_draw_name_tag(buf, width, x, g_remote_tag[i].y, rp[i].name);
            }
    /* the chat log: recent lines (all of them while typing) */
    const char *lines[LOG_LINES];
    int fade[LOG_LINES], n = 0;
    for (int i = 0; i < log_n; i++) {
        uint32_t age = frames - log_at[i];
        int f = eb_chat_active() || age < LOG_SHOW ? 256 : age < LOG_SHOW + LOG_FADE ? (int)(256 * (LOG_SHOW + LOG_FADE - age) / LOG_FADE) : 0;
        if (!f) continue;
        lines[n] = log_text[i];
        fade[n++] = f;
    }
    if (n) eb_draw_chat_log(buf, width, lines, fade, n, eb_chat_active() ? EB_SCR_H - 124 : EB_SCR_H - 8);
    eb_chat_draw(buf, width);
}

void online_shutdown(void)
{
    if (np) np_leave(np);
}
