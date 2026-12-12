/* See netplay.h.
 *
 * Packets start with 'E' 'B', the protocol number and a type byte; numbers
 * are big-endian.
 *
 *   LAN_QUERY  nonce                          (anyone -> broadcast)
 *   LAN_INFO   nonce port players max version host game   (host -> asker)
 *   CONNECT    token version name             (joiner -> host, repeated)
 *   ACCEPT     token session your-id          (host -> joiner)
 *   REJECT     token reason host-version      (host -> joiner)
 *   DATA       session from ack count messages
 *   BYE        session from
 *
 * A DATA message is: kind (bit 7 set = reliable), for reliable ones a
 * sequence number, a length byte and the payload. "ack" is the last
 * reliable message received in order: everything up to it may be dropped
 * from the sender's queue; the rest is sent again after a short wait. */
#include "netplay.h"
#include "emoji.h"
#include "udp.h"
#include "relay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef NP_TRACE
#define TRACE(...) fprintf(stderr, __VA_ARGS__)
#else
#define TRACE(...) ((void)0)
#endif

#define MTU               1200
#define SEND_MS           50       /* 20 packets a second to each player */
#define TIMEOUT_MS        8000
#define CONNECT_RETRY_MS  500
#define CONNECT_GIVEUP_MS 10000
#define PING_MS           1000
#define OUTQ              64       /* reliable messages waiting for an ack */
#define RWIN              32       /* reliable messages held out of order */
#define CHATQ             32
#define LAN_MAX           16
#define LAN_QUERY_MS      1000
#define LAN_EXPIRE_MS     4000

enum { P_LAN_QUERY = 1, P_LAN_INFO, P_CONNECT, P_ACCEPT, P_REJECT, P_DATA, P_BYE };
enum { M_PRESENCE = 1, M_PING, M_PONG, M_PINGS, M_CHAT = 0x80 | 1, M_JOINED = 0x80 | 2, M_LEFT = 0x80 | 3,
       M_WHISPER = 0x80 | 4, M_NOTE = 0x80 | 5, M_TRADE = 0x80 | 6, M_NOTE_NG = 0x80 | 7 };
#define NOTE_TIERS 11               /* news tiers: 0 plain, 1..9 New Game+ cycles, 10 green, 11 red */
#define M_RELIABLE 0x80
enum { R_VERSION = 1, R_FULL, R_CLOSED };
enum { LEFT_QUIT = 0, LEFT_TIMEOUT = 1, LEFT_SLOW = 2 };

typedef struct { uint16_t rseq; uint8_t kind, len; uint32_t sent_ms; uint8_t data[255]; } outmsg_t;
typedef struct { uint8_t have, kind, len; uint16_t rseq; uint8_t data[255]; } inmsg_t;

typedef struct {
    int      used;
    uint32_t ip;
    uint16_t port;
    uint8_t  id;
    uint32_t token;
    uint32_t last_recv, last_send, last_ping;
    uint16_t next_rseq, recv_rseq;
    outmsg_t out[OUTQ];
    int      nout;
    inmsg_t  win[RWIN];
    uint32_t rtt;
    int      rtt_valid;
    int      pong_pending;
    uint32_t pong_value;
} conn_t;

typedef struct {
    int      used;
    char     name[NP_NAME_MAX + 1];
    char     platform[NP_PLATFORM_MAX + 1];   /* what they play on ("Wii U", "Windows"...; "" not said) */
    int      has_pres;
    np_presence_t pres;
    uint16_t pres_seq;
    uint32_t pres_ms;
    uint32_t ping;
} player_t;

struct np {
    char     version[NP_VERSION_MAX + 1];
    int      state;
    char     status[96];
    int      sock;
    int      is_host;
    uint8_t  my_id;
    uint32_t session, token;
    char     my_name[NP_NAME_MAX + 1], game_name[NP_NAME_MAX + 1];
    char     platform[NP_PLATFORM_MAX + 1];   /* this device (np_set_platform) */
    char     room_code[12];                    /* the host's relay room, while open (np_set_room_code) */
    int      max_players;
    conn_t   conn[NP_MAX_PLAYERS];        /* host: by player id; joiner: [0] = host */
    player_t pl[NP_MAX_PLAYERS];
    np_presence_t my_pres;
    uint16_t my_pres_seq;
    uint32_t now, connect_start, last_connect_try, last_pings;
    uint32_t join_ip;
    uint16_t join_port;
    np_chat_t chat[CHATQ];
    int      chat_head, chat_count;
    struct { uint8_t from, len; uint8_t data[NP_TRADE_MAX]; } trade[8];
    int      trade_head, trade_count;
    int      lan_sock;
    uint32_t lan_target, lan_nonce, lan_last_query;
    uint16_t lan_port;
    np_lan_game_t lan[LAN_MAX];
    int      nlan;
    int      loss;
    uint32_t rng;
    eb_relay_t *relay;                    /* the internet relay, when there is one (np_set_relay) */
};

/* ---- bytes ---------------------------------------------------------------- */
typedef struct { uint8_t *p; int n, max, bad; } wb_t;
typedef struct { const uint8_t *p; int n, pos, bad; } rb_t;

static void w8(wb_t *w, unsigned v) { if (w->n < w->max) w->p[w->n++] = (uint8_t)v; else w->bad = 1; }
static void w16(wb_t *w, unsigned v) { w8(w, v >> 8); w8(w, v); }
static void w32(wb_t *w, uint32_t v) { w16(w, v >> 16); w16(w, v); }
static void wstr(wb_t *w, const char *s, int len)   /* fixed size, NUL padded */
{
    int i = 0;
    for (; s && s[i] && i < len; i++) w8(w, (uint8_t)s[i]);
    for (; i < len; i++) w8(w, 0);
}
static unsigned r8(rb_t *r) { if (r->pos < r->n) return r->p[r->pos++]; r->bad = 1; return 0; }
static unsigned r16(rb_t *r) { unsigned v = r8(r) << 8; return v | r8(r); }
static uint32_t r32(rb_t *r) { uint32_t v = (uint32_t)r16(r) << 16; return v | r16(r); }
static void rstr(rb_t *r, char *out, int len)
{
    for (int i = 0; i < len; i++) out[i] = (char)r8(r);
    out[len] = 0;
}

/* printable ASCII and the chat's emoji (emoji.h) only; any other
 * character (a whole UTF-8 sequence) becomes '?' */
static void clean(char *out, const char *in, int max)
{
    int n = 0;
    const unsigned char *s = (const unsigned char *)(in ? in : "");
    while (*s == ' ') s++;
    while (*s && n < max) {
        if (*s >= 0x20 && *s < 0x7F) out[n++] = (char)*s++;
        else if (eb_emoji_index(*s) >= 0) out[n++] = (char)*s++;
        else {
            if (*s >= 0x80) { s++; while ((*s & 0xC0) == 0x80) s++; }
            else s++;
            out[n++] = '?';
        }
    }
    while (n > 0 && out[n - 1] == ' ') n--;
    out[n] = 0;
}

static uint32_t rnd(np_t *np)
{
    uint32_t x = np->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return np->rng = x ? x : 0x9E3779B9u;
}

static int s16(uint16_t a, uint16_t b) { return (int16_t)(uint16_t)(a - b); }

/* ---- chat log ------------------------------------------------------------- */
static void log_kind(np_t *np, uint8_t from, int kind, const char *fmt, const char *a, const char *b)
{
    if (np->chat_count == CHATQ) { np->chat_head = (np->chat_head + 1) % CHATQ; np->chat_count--; }
    np_chat_t *c = &np->chat[(np->chat_head + np->chat_count++) % CHATQ];
    c->from = from;
    c->kind = (uint8_t)kind;
    char t[sizeof c->text];                     /* (a may be a name kept in np) */
    snprintf(t, sizeof t, fmt, a ? a : "", b ? b : "");
    memcpy(c->text, t, sizeof t);
}
static void log_line(np_t *np, uint8_t from, const char *fmt, const char *a, const char *b)
{
    log_kind(np, from, from == 0xFF ? NP_LINE_GAME : NP_LINE_CHAT, fmt, a, b);
}

static const char *pname(np_t *np, int id)
{
    return id >= 0 && id < NP_MAX_PLAYERS && np->pl[id].used ? np->pl[id].name : "Someone";
}

/* ---- packets -------------------------------------------------------------- */
static void head(wb_t *w, uint8_t *buf, int type)
{
    w->p = buf; w->n = 0; w->max = MTU; w->bad = 0;
    w8(w, 'E'); w8(w, 'B'); w8(w, NP_PROTO); w8(w, type);
}

static int relay_addr(uint32_t ip) { return (ip & 0xFFFFFF00u) == NP_RELAY_IP(0); }
static void send_to(np_t *np, int sock, uint32_t ip, uint16_t port, const wb_t *w)
{
    if (w->bad || sock < 0) return;
    if (np->loss && (int)(rnd(np) % 100) < np->loss) return;
    if (relay_addr(ip)) {                                  /* through the relay: to that player (or the host) */
        if (np->relay) eb_relay_send(np->relay, (int)(ip & 0xFF), w->p, w->n);
        return;
    }
    eb_udp_send(sock, ip, port, w->p, w->n);
}

static void set_status(np_t *np, int state, const char *text)
{
    char t[sizeof np->status];                  /* (text may be the old status) */
    snprintf(t, sizeof t, "%s", text);
    np->state = state;
    memcpy(np->status, t, sizeof t);
}

/* reliable message to one connection; -1 if its queue is full */
static int queue(conn_t *c, uint8_t kind, const uint8_t *data, int len)
{
    if (!c->used || c->nout >= OUTQ || len > 255) return -1;
    outmsg_t *m = &c->out[c->nout++];
    m->rseq = ++c->next_rseq;
    m->kind = kind;
    m->len = (uint8_t)len;
    m->sent_ms = 0;
    memcpy(m->data, data, len);
    return 0;
}

static void drop_conn(np_t *np, int id, int why);

/* host: to every joiner except one (-1: all) */
static void queue_all(np_t *np, int except, uint8_t kind, const uint8_t *data, int len)
{
    for (int i = 1; i < NP_MAX_PLAYERS; i++)
        if (np->conn[i].used && i != except && queue(&np->conn[i], kind, data, len) != 0)
            drop_conn(np, i, LEFT_SLOW);
}

static int joined_msg(np_t *np, int id, int is_new, uint8_t *buf)
{
    wb_t w = { buf, 0, 64, 0 };
    w8(&w, id); w8(&w, is_new); wstr(&w, np->pl[id].name, NP_NAME_MAX); wstr(&w, np->pl[id].platform, NP_PLATFORM_MAX);
    return w.n;
}

/* someone new in the game: with what they play on, in the game's spirit
 * (the same line for everyone: picked by their id) */
static void joined_line(np_t *np, int id)
{
    static const char *const lines[] = {
        "%s joined from %s! Welcome to Eagleland!",
        "%s hopped in from %s! The more, the merrier!",
        "%s arrived from %s. Say hi, everybody!",
        "A wild %s appeared from %s! (A friendly one.)",
    };
    const player_t *pl = &np->pl[id];
    if (pl->platform[0]) log_line(np, 0xFF, lines[id % 4], pl->name, pl->platform);
    else log_line(np, 0xFF, "%s joined the game.%s", pl->name, "");
}

/* to the host alone: how the newcomer came in (their device, and their IP
 * address, or the relay room and its code for someone who came that way) */
static void joined_note(np_t *np, int id, uint32_t ip)
{
    const player_t *pl = &np->pl[id];
    char how[64], t[NP_CHAT_MAX + 32];
    if ((ip & ~0xFFu) == NP_RELAY_IP(0)) {
        if (np->room_code[0]) snprintf(how, sizeof how, "through your relay room (code %s)", np->room_code);
        else snprintf(how, sizeof how, "through your relay room");
    } else {
        char a[16];
        eb_udp_format_ip(ip, a);
        snprintf(how, sizeof how, "from IP address %s", a);
    }
    if (pl->platform[0]) snprintf(t, sizeof t, "(to you) %s is playing on %s and came in %s.", pl->name, pl->platform, how);
    else snprintf(t, sizeof t, "(to you) %s came in %s.", pl->name, how);
    log_kind(np, 0xFF, NP_LINE_WHISPER, "%s%s", t, "");
}

static void drop_conn(np_t *np, int id, int why)
{
    if (!np->conn[id].used) return;
    np->conn[id].used = 0;
    static const char *how[] = { "%s left the game.%s", "%s lost connection.%s", "%s was too far behind and left.%s" };
    log_line(np, 0xFF, how[why], pname(np, id), "");
    np->pl[id].used = 0;
    uint8_t b[2] = { (uint8_t)id, (uint8_t)why };
    queue_all(np, -1, M_LEFT, b, 2);
}

static void reset_conn(conn_t *c, uint32_t ip, uint16_t port, uint8_t id, uint32_t token, uint32_t now)
{
    memset(c, 0, sizeof *c);
    c->used = 1;
    c->ip = ip; c->port = port; c->id = id; c->token = token;
    c->last_recv = c->last_send = c->last_ping = now;
}

/* ---- messages in ------------------------------------------------------------ */
static void on_msg(np_t *np, conn_t *c, uint8_t kind, const uint8_t *d, int len)
{
    rb_t r = { d, len, 0, 0 };
    switch (kind) {
    case M_PRESENCE: {
        unsigned about = r8(&r), seq = r16(&r);
        np_presence_t p;
        p.x = r16(&r); p.y = r16(&r); p.sprite = r16(&r);
        p.dir = r8(&r); p.frame = r8(&r); p.flags = r8(&r); p.reserved = r8(&r);
        if (r.bad || about >= NP_MAX_PLAYERS || about == np->my_id) return;
        if (np->is_host && about != c->id) return;          /* joiners only speak for themselves */
        player_t *pl = &np->pl[about];
        if (!pl->used) return;
        if (pl->has_pres && s16((uint16_t)seq, pl->pres_seq) <= 0) return;
        pl->has_pres = 1;
        pl->pres = p;
        pl->pres_seq = (uint16_t)seq;
        pl->pres_ms = np->now;
        break;
    }
    case M_PING:
        c->pong_value = r32(&r);
        if (!r.bad) c->pong_pending = 1;
        break;
    case M_PONG: {
        uint32_t t = r32(&r), sample = np->now - t;
        if (r.bad || sample > 10000) return;
        c->rtt = c->rtt_valid ? (c->rtt * 7 + sample) / 8 : sample;
        c->rtt_valid = 1;
        if (np->is_host) np->pl[c->id].ping = c->rtt;
        else np->pl[np->my_id].ping = c->rtt;
        break;
    }
    case M_PINGS: {
        if (np->is_host) return;
        unsigned n = r8(&r);
        for (unsigned i = 0; i < n && !r.bad; i++) {
            unsigned id = r8(&r), ms = r16(&r);
            if (!r.bad && id < NP_MAX_PLAYERS && id != np->my_id) np->pl[id].ping = ms;
        }
        break;
    }
    case M_CHAT: {
        unsigned from = r8(&r);
        char raw[256], text[NP_CHAT_MAX + 1];
        int n = len - 1;
        if (r.bad || n <= 0 || from >= NP_MAX_PLAYERS) return;
        memcpy(raw, d + 1, n);
        raw[n] = 0;
        clean(text, raw, NP_CHAT_MAX);
        if (!text[0]) return;
        if (np->is_host) {
            if (from != c->id) return;
            uint8_t b[1 + NP_CHAT_MAX];
            b[0] = (uint8_t)from;
            int tl = (int)strlen(text);
            memcpy(b + 1, text, tl);
            queue_all(np, c->id, M_CHAT, b, 1 + tl);
        }
        log_line(np, (uint8_t)from, "%s: %s", pname(np, from), text);
        break;
    }
    case M_WHISPER: {
        unsigned from = r8(&r), to = r8(&r);
        char raw[256], text[NP_CHAT_MAX + 1];
        int n = len - 2;
        if (r.bad || n <= 0 || from >= NP_MAX_PLAYERS || to >= NP_MAX_PLAYERS) return;
        memcpy(raw, d + 2, n);
        raw[n] = 0;
        clean(text, raw, NP_CHAT_MAX);
        if (!text[0]) return;
        if (np->is_host) {
            if (from != c->id) return;
            if (to != np->my_id) {                       /* for someone else: on to them alone */
                if (!np->conn[to].used) return;
                uint8_t b[2 + NP_CHAT_MAX];
                b[0] = (uint8_t)from; b[1] = (uint8_t)to;
                int tl = (int)strlen(text);
                memcpy(b + 2, text, tl);
                if (queue(&np->conn[to], M_WHISPER, b, 2 + tl) != 0) drop_conn(np, to, LEFT_SLOW);
                return;
            }
        } else if (to != np->my_id) return;
        log_kind(np, (uint8_t)from, NP_LINE_WHISPER, "%s (to you): %s", pname(np, from), text);
        break;
    }
    case M_NOTE:
    case M_NOTE_NG: {                                      /* [from] ([tier]) text */
        unsigned from = r8(&r), tier = kind == M_NOTE_NG ? r8(&r) : 0;
        int skip = kind == M_NOTE_NG ? 2 : 1;
        char raw[256], text[NP_CHAT_MAX + 1];
        int n = len - skip;
        if (r.bad || n <= 0 || from >= NP_MAX_PLAYERS || tier > NOTE_TIERS) return;
        memcpy(raw, d + skip, n);
        raw[n] = 0;
        clean(text, raw, NP_CHAT_MAX);
        if (!text[0]) return;
        if (np->is_host) {
            if (from != c->id) return;
            uint8_t b[2 + NP_CHAT_MAX];
            b[0] = (uint8_t)from;
            b[1] = (uint8_t)tier;
            int tl = (int)strlen(text);
            memcpy(b + skip, text, tl);
            queue_all(np, c->id, kind, b, skip + tl);
        }
        log_kind(np, (uint8_t)from, tier ? NP_LINE_NOTE_NG + (int)tier - 1 : NP_LINE_NOTE, "%s%s", text, "");
        break;
    }
    case M_TRADE: {
        unsigned from = r8(&r), to = r8(&r);
        int n = len - 2;
        if (r.bad || n <= 0 || n > NP_TRADE_MAX || from >= NP_MAX_PLAYERS || to >= NP_MAX_PLAYERS) return;
        if (np->is_host) {
            if (from != c->id) return;
            if (to != np->my_id) {
                if (!np->conn[to].used) return;
                if (queue(&np->conn[to], M_TRADE, d, len) != 0) drop_conn(np, to, LEFT_SLOW);
                return;
            }
        } else if (to != np->my_id) return;
        if (np->trade_count == 8) { np->trade_head = (np->trade_head + 1) % 8; np->trade_count--; }
        int k = (np->trade_head + np->trade_count++) % 8;
        np->trade[k].from = (uint8_t)from;
        np->trade[k].len = (uint8_t)n;
        memcpy(np->trade[k].data, d + 2, n);
        break;
    }
    case M_JOINED: {
        if (np->is_host) return;
        unsigned id = r8(&r), is_new = r8(&r);
        char name[NP_NAME_MAX + 1], nm[NP_NAME_MAX + 1], plat[NP_PLATFORM_MAX + 1] = "";
        rstr(&r, name, NP_NAME_MAX);
        if (r.bad || id >= NP_MAX_PLAYERS) return;
        rstr(&r, plat, NP_PLATFORM_MAX);
        if (r.bad) plat[0] = 0;                              /* (not said) */
        clean(nm, name, NP_NAME_MAX);
        player_t *pl = &np->pl[id];
        memset(pl, 0, sizeof *pl);
        pl->used = 1;
        snprintf(pl->name, sizeof pl->name, "%s", nm[0] ? nm : "Player");
        clean(pl->platform, plat, NP_PLATFORM_MAX);
        if (id == np->my_id) snprintf(np->my_name, sizeof np->my_name, "%s", pl->name);
        else if (is_new) joined_line(np, (int)id);
        break;
    }
    case M_LEFT: {
        if (np->is_host) return;
        unsigned id = r8(&r), why = r8(&r);
        if (r.bad || id >= NP_MAX_PLAYERS || id == np->my_id || !np->pl[id].used) return;
        static const char *how[] = { "%s left the game.%s", "%s lost connection.%s", "%s was too far behind and left.%s" };
        log_line(np, 0xFF, how[why < 3 ? why : 0], np->pl[id].name, "");
        np->pl[id].used = 0;
        break;
    }
    }
}

static void on_data(np_t *np, conn_t *c, rb_t *r)
{
    unsigned ack = r16(r), count = r8(r);
    if (r->bad) return;
    c->last_recv = np->now;
    /* what the other side has: drop it from our queue */
    int k = 0;
    for (int i = 0; i < c->nout; i++)
        if (s16(c->out[i].rseq, (uint16_t)ack) > 0) c->out[k++] = c->out[i];
    c->nout = k;
    for (unsigned i = 0; i < count && !r->bad; i++) {
        unsigned kind = r8(r), rseq = 0;
        if (kind & M_RELIABLE) rseq = r16(r);
        unsigned len = r8(r);
        if (r->bad || r->pos + (int)len > r->n) return;
        const uint8_t *d = r->p + r->pos;
        r->pos += len;
        if (!(kind & M_RELIABLE)) { on_msg(np, c, (uint8_t)kind, d, (int)len); continue; }
        int ahead = s16((uint16_t)rseq, c->recv_rseq);
        if (ahead <= 0 || ahead > RWIN) continue;            /* old, or too far ahead: resent later */
        inmsg_t *m = &c->win[rseq % RWIN];
        m->have = 1; m->rseq = (uint16_t)rseq; m->kind = (uint8_t)kind; m->len = (uint8_t)len;
        memcpy(m->data, d, len);
        for (;;) {                                           /* deliver in order */
            inmsg_t *n = &c->win[(uint16_t)(c->recv_rseq + 1) % RWIN];
            if (!n->have || n->rseq != (uint16_t)(c->recv_rseq + 1)) break;
            n->have = 0;
            c->recv_rseq++;
            on_msg(np, c, n->kind, n->data, n->len);
            if (!c->used) return;
        }
    }
}

/* ---- packets in ------------------------------------------------------------- */
static void host_on_connect(np_t *np, uint32_t ip, uint16_t port, rb_t *r)
{
    uint32_t token = r32(r);
    char ver[NP_VERSION_MAX + 1], raw[NP_NAME_MAX + 1], name[NP_NAME_MAX + 1];
    char plat[NP_PLATFORM_MAX + 1] = "";
    rstr(r, ver, NP_VERSION_MAX);
    rstr(r, raw, NP_NAME_MAX);
    if (r->bad) return;
    rstr(r, plat, NP_PLATFORM_MAX);
    if (r->bad) plat[0] = 0;                                 /* (not said) */
    uint8_t buf[MTU];
    wb_t w;
    int id = -1;
    for (int i = 1; i < NP_MAX_PLAYERS; i++) {
        conn_t *c = &np->conn[i];
        if (c->used && c->ip == ip && c->port == port) {
            if (c->token == token) id = i;                   /* our ACCEPT got lost: again */
            else drop_conn(np, i, LEFT_QUIT);                /* same address, a new start */
        }
    }
    if (id < 0) {
        int reason = 0;
        if (strcmp(ver, np->version) != 0) reason = R_VERSION;
        else {
            int count = 1;
            for (int i = 1; i < NP_MAX_PLAYERS; i++) count += np->conn[i].used;
            if (count >= np->max_players) reason = R_FULL;
            else for (int i = 1; i < np->max_players && id < 0; i++) if (!np->conn[i].used) id = i;
            if (id < 0) reason = R_FULL;
        }
        if (reason) {
            head(&w, buf, P_REJECT);
            w32(&w, token); w8(&w, reason); wstr(&w, np->version, NP_VERSION_MAX);
            send_to(np, np->sock, ip, port, &w);
            return;
        }
        clean(name, raw, NP_NAME_MAX);
        reset_conn(&np->conn[id], ip, port, (uint8_t)id, token, np->now);
        player_t *pl = &np->pl[id];
        memset(pl, 0, sizeof *pl);
        pl->used = 1;
        snprintf(pl->name, sizeof pl->name, "%s", name[0] ? name : "Player");
        clean(pl->platform, plat, NP_PLATFORM_MAX);
        /* the newcomer learns who is here (itself included); the others
         * learn about the newcomer */
        uint8_t m[64];
        for (int i = 0; i < NP_MAX_PLAYERS; i++)
            if (np->pl[i].used) queue(&np->conn[id], M_JOINED, m, joined_msg(np, i, 0, m));
        queue_all(np, id, M_JOINED, m, joined_msg(np, id, 1, m));
        joined_line(np, id);
        joined_note(np, id, ip);
    }
    head(&w, buf, P_ACCEPT);
    w32(&w, token); w32(&w, np->session); w8(&w, id); wstr(&w, np->game_name, NP_NAME_MAX);
    send_to(np, np->sock, ip, port, &w);
}

static void on_packet(np_t *np, const uint8_t *buf, int n, uint32_t ip, uint16_t port)
{
    rb_t r = { buf, n, 0, 0 };
    if (r8(&r) != 'E' || r8(&r) != 'B' || r8(&r) != NP_PROTO) return;
    unsigned type = r8(&r);
    uint8_t out[MTU];
    wb_t w;

    TRACE("np %p: packet type %u from %08x:%u (host %d state %d)\n", (void *)np, type, (unsigned)ip, port, np->is_host, np->state);
    if (np->is_host && np->state == NP_HOSTING) {
        if (type == P_LAN_QUERY) {
            uint32_t nonce = r32(&r);
            if (r.bad) return;
            int count = 0;
            for (int i = 0; i < NP_MAX_PLAYERS; i++) count += np->pl[i].used;
            head(&w, out, P_LAN_INFO);
            w32(&w, nonce); w16(&w, eb_udp_port(np->sock)); w8(&w, count); w8(&w, np->max_players);
            wstr(&w, np->version, NP_VERSION_MAX); wstr(&w, np->my_name, NP_NAME_MAX); wstr(&w, np->game_name, NP_NAME_MAX);
            send_to(np, np->sock, ip, port, &w);
        } else if (type == P_CONNECT) {
            host_on_connect(np, ip, port, &r);
        } else if (type == P_DATA || type == P_BYE) {
            uint32_t session = r32(&r);
            unsigned from = r8(&r);
            if (r.bad || session != np->session || from == 0 || from >= NP_MAX_PLAYERS) return;
            conn_t *c = &np->conn[from];
            if (!c->used || c->ip != ip || c->port != port) return;
            if (type == P_BYE) drop_conn(np, from, LEFT_QUIT);
            else on_data(np, c, &r);
        }
        return;
    }

    if (np->state == NP_CONNECTING && (type == P_ACCEPT || type == P_REJECT)) {
        if (ip != np->join_ip || port != np->join_port || r32(&r) != np->token) return;
        if (type == P_REJECT) {
            unsigned reason = r8(&r);
            char ver[NP_VERSION_MAX + 1];
            rstr(&r, ver, NP_VERSION_MAX);
            char msg[96];
            if (reason == R_VERSION) snprintf(msg, sizeof msg, "The host is running version %s.", ver);
            else if (reason == R_FULL) snprintf(msg, sizeof msg, "That game is full.");
            else snprintf(msg, sizeof msg, "The host closed the previous game.");
            eb_udp_close(np->sock);
            np->sock = -1;
            set_status(np, NP_FAILED, msg);
            return;
        }
        uint32_t session = r32(&r);
        unsigned id = r8(&r);
        if (r.bad || id == 0 || id >= NP_MAX_PLAYERS) return;
        {   char gn[NP_NAME_MAX + 1];
            rstr(&r, gn, NP_NAME_MAX);
            if (!r.bad) clean(np->game_name, gn, NP_NAME_MAX); }
        np->session = session;
        np->my_id = (uint8_t)id;
        reset_conn(&np->conn[0], ip, port, 0, np->token, np->now);
        np->pl[id].used = 1;
        snprintf(np->pl[id].name, sizeof np->pl[id].name, "%s", np->my_name);
        set_status(np, NP_CONNECTED, "Connected.");
        return;
    }
    if (np->state == NP_CONNECTED && (type == P_DATA || type == P_BYE)) {
        conn_t *c = &np->conn[0];
        uint32_t session = r32(&r);
        unsigned from = r8(&r);
        if (r.bad || session != np->session || from != 0 || ip != c->ip || port != c->port) return;
        if (type == P_BYE) {
            eb_udp_close(np->sock);
            np->sock = -1;
            c->used = 0;
            set_status(np, NP_FAILED, "The host closed the previous game.");
            return;
        }
        on_data(np, c, &r);
    }
}

static void lan_packet(np_t *np, const uint8_t *buf, int n, uint32_t ip)
{
    TRACE("np %p: LAN answer from %08x (%d bytes)\n", (void *)np, (unsigned)ip, n);
    rb_t r = { buf, n, 0, 0 };
    if (r8(&r) != 'E' || r8(&r) != 'B' || r8(&r) != NP_PROTO || r8(&r) != P_LAN_INFO) return;
    if (r32(&r) != np->lan_nonce) return;
    np_lan_game_t g;
    memset(&g, 0, sizeof g);
    g.ip = ip;
    g.port = (uint16_t)r16(&r);
    g.players = (uint8_t)r8(&r);
    g.max_players = (uint8_t)r8(&r);
    char v[NP_VERSION_MAX + 1], h[NP_NAME_MAX + 1], gm[NP_NAME_MAX + 1];
    rstr(&r, v, NP_VERSION_MAX); rstr(&r, h, NP_NAME_MAX); rstr(&r, gm, NP_NAME_MAX);
    if (r.bad) return;
    clean(g.version, v, NP_VERSION_MAX); clean(g.host, h, NP_NAME_MAX); clean(g.game, gm, NP_NAME_MAX);
    g.seen_ms = np->now;
    for (int i = 0; i < np->nlan; i++)
        if (np->lan[i].ip == g.ip && np->lan[i].port == g.port) { np->lan[i] = g; return; }
    if (np->nlan < LAN_MAX) np->lan[np->nlan++] = g;
}

/* ---- packets out ------------------------------------------------------------ */
static void put_presence(wb_t *w, int *count, int about, const player_t *pl)
{
    w8(w, M_PRESENCE); w8(w, 13);
    w8(w, about); w16(w, pl->pres_seq);
    w16(w, pl->pres.x); w16(w, pl->pres.y); w16(w, pl->pres.sprite);
    w8(w, pl->pres.dir); w8(w, pl->pres.frame); w8(w, pl->pres.flags); w8(w, pl->pres.reserved);
    (*count)++;
}

static void flush(np_t *np, conn_t *c, int force)
{
    uint32_t wait = c->rtt_valid ? c->rtt * 2 : 250;
    if (wait < 100) wait = 100;
    if (wait > 1000) wait = 1000;
    int due = force || np->now - c->last_send >= SEND_MS;
    for (int i = 0; i < c->nout && !due; i++)
        if (!c->out[i].sent_ms || np->now - c->out[i].sent_ms >= wait) due = 1;
    if (!due) return;

    uint8_t buf[MTU];
    wb_t w;
    head(&w, buf, P_DATA);
    w32(&w, np->session); w8(&w, np->my_id); w16(&w, c->recv_rseq);
    int count_at = w.n, count = 0;
    w8(&w, 0);
    for (int i = 0; i < c->nout; i++) {
        outmsg_t *m = &c->out[i];
        if (m->sent_ms && np->now - m->sent_ms < wait) continue;
        if (w.n + 4 + m->len > MTU - 64) break;              /* room kept for presence */
        w8(&w, m->kind); w16(&w, m->rseq); w8(&w, m->len);
        for (int j = 0; j < m->len; j++) w8(&w, m->data[j]);
        m->sent_ms = np->now ? np->now : 1;
        count++;
    }
    if (np->is_host) {
        for (int i = 0; i < NP_MAX_PLAYERS; i++)
            if (i != c->id && np->pl[i].used && np->pl[i].has_pres && w.n + 15 <= MTU) put_presence(&w, &count, i, &np->pl[i]);
        if (np->now - np->last_pings >= PING_MS && w.n + 2 + 3 * NP_MAX_PLAYERS <= MTU) {
            int n = 0;
            for (int i = 0; i < NP_MAX_PLAYERS; i++) n += np->pl[i].used;
            w8(&w, M_PINGS); w8(&w, 1 + 3 * n); w8(&w, n);
            for (int i = 0; i < NP_MAX_PLAYERS; i++)
                if (np->pl[i].used) { w8(&w, i); w16(&w, np->pl[i].ping > 65535 ? 65535 : np->pl[i].ping); }
            count++;
        }
    } else if (np->pl[np->my_id].has_pres) {
        put_presence(&w, &count, np->my_id, &np->pl[np->my_id]);
    }
    if (np->now - c->last_ping >= PING_MS) {
        w8(&w, M_PING); w8(&w, 4); w32(&w, np->now);
        c->last_ping = np->now;
        count++;
    }
    if (c->pong_pending) {
        w8(&w, M_PONG); w8(&w, 4); w32(&w, c->pong_value);
        c->pong_pending = 0;
        count++;
    }
    buf[count_at] = (uint8_t)count;
    send_to(np, np->sock, c->ip, c->port, &w);
    c->last_send = np->now;
}

static void send_connect(np_t *np)
{
    uint8_t buf[MTU];
    wb_t w;
    head(&w, buf, P_CONNECT);
    w32(&w, np->token); wstr(&w, np->version, NP_VERSION_MAX); wstr(&w, np->my_name, NP_NAME_MAX);
    wstr(&w, np->platform, NP_PLATFORM_MAX);
    send_to(np, np->sock, np->join_ip, np->join_port, &w);
    np->last_connect_try = np->now;
}

static void send_bye(np_t *np, conn_t *c)
{
    uint8_t buf[MTU];
    wb_t w;
    head(&w, buf, P_BYE);
    w32(&w, np->session); w8(&w, np->my_id);
    for (int k = 0; k < 2; k++) send_to(np, np->sock, c->ip, c->port, &w);
}

static void lan_query(np_t *np)
{
    TRACE("np %p: LAN query to %08x:%u\n", (void *)np, (unsigned)np->lan_target, np->lan_port);
    uint8_t buf[MTU];
    wb_t w;
    head(&w, buf, P_LAN_QUERY);
    w32(&w, np->lan_nonce);
    send_to(np, np->lan_sock, np->lan_target, np->lan_port, &w);
    uint32_t me = eb_udp_local_ip();
    if (np->lan_target == 0xFFFFFFFFu && me && (me >> 24) != 127)
        send_to(np, np->lan_sock, me | 0xFFu, np->lan_port, &w);  /* the usual /24 network too */
    np->lan_last_query = np->now;
}

/* ---- API ---------------------------------------------------------------------- */
np_t *np_create(const char *version)
{
    /* Launcher 3 gives the engine no calloc, and GCC turns malloc plus a
     * zeroing memset into calloc: zero it through a pointer it can't see
     * through */
    static void *(*volatile zero)(void *, int, size_t) = memset;
    np_t *np = malloc(sizeof *np);
    if (!np) return NULL;
    zero(np, 0, sizeof *np);
    snprintf(np->version, sizeof np->version, "%s", version ? version : "?");
    np->sock = np->lan_sock = -1;
    np->rng = (uint32_t)(uintptr_t)np ^ 0xA5A5F00Du;
    set_status(np, NP_OFFLINE, "Not in a game.");
    return np;
}

void np_set_relay(np_t *np, eb_relay_t *relay) { np->relay = relay; }

void np_set_room_code(np_t *np, const char *code)
{
    snprintf(np->room_code, sizeof np->room_code, "%s", code ? code : "");
}

void np_set_platform(np_t *np, const char *platform)
{
    clean(np->platform, platform ? platform : "", NP_PLATFORM_MAX);
}

void np_destroy(np_t *np)
{
    if (!np) return;
    np_leave(np);
    np_lan_stop(np);
    free(np);
}

static void clear_game(np_t *np)
{
    memset(np->conn, 0, sizeof np->conn);
    memset(np->pl, 0, sizeof np->pl);
    np->chat_count = np->chat_head = 0;
    np->my_id = 0;
    np->my_pres_seq = 0;
    np->is_host = 0;
}

int np_host(np_t *np, uint16_t port, const char *player_name, const char *game_name, int max_players)
{
    np_leave(np);
    clear_game(np);
    np->rng ^= np->now * 2654435761u;
    np->sock = eb_udp_open(port ? port : NP_PORT, 0);
    if (np->sock < 0) {
        char msg[96];
        snprintf(msg, sizeof msg, "Couldn't host: %s.", eb_udp_error());
        set_status(np, NP_FAILED, msg);
        return -1;
    }
    np->is_host = 1;
    np->session = rnd(np);
    np->max_players = max_players < 2 ? 2 : max_players > NP_MAX_PLAYERS ? NP_MAX_PLAYERS : max_players;
    clean(np->my_name, player_name, NP_NAME_MAX);
    if (!np->my_name[0]) snprintf(np->my_name, sizeof np->my_name, "Host");
    clean(np->game_name, game_name, NP_NAME_MAX);
    if (!np->game_name[0]) {
        char g[NP_NAME_MAX + 16];
        snprintf(g, sizeof g, "%s's game", np->my_name);
        snprintf(np->game_name, sizeof np->game_name, "%.*s", NP_NAME_MAX, g);
    }
    np->pl[0].used = 1;
    snprintf(np->pl[0].name, sizeof np->pl[0].name, "%s", np->my_name);
    snprintf(np->pl[0].platform, sizeof np->pl[0].platform, "%s", np->platform);
    set_status(np, NP_HOSTING, "Waiting for players.");
    return 0;
}

int np_join(np_t *np, uint32_t ip, uint16_t port, const char *player_name)
{
    np_leave(np);
    clear_game(np);
    np->rng ^= np->now * 2654435761u ^ ip;
    np->sock = eb_udp_open(0, 0);
    if (np->sock < 0) {
        char msg[96];
        snprintf(msg, sizeof msg, "Couldn't connect: %s.", eb_udp_error());
        set_status(np, NP_FAILED, msg);
        return -1;
    }
    np->join_ip = ip;
    np->join_port = port ? port : NP_PORT;
    np->token = rnd(np);
    clean(np->my_name, player_name, NP_NAME_MAX);
    if (!np->my_name[0]) snprintf(np->my_name, sizeof np->my_name, "Player");
    np->connect_start = np->now;
    set_status(np, NP_CONNECTING, "Connecting...");
    send_connect(np);
    return 0;
}

void np_leave(np_t *np)
{
    if (np->sock >= 0) {
        if (np->is_host) {
            for (int i = 1; i < NP_MAX_PLAYERS; i++) if (np->conn[i].used) send_bye(np, &np->conn[i]);
        } else if (np->state == NP_CONNECTED) {
            send_bye(np, &np->conn[0]);
        }
        eb_udp_close(np->sock);
        np->sock = -1;
    }
    clear_game(np);
    set_status(np, NP_OFFLINE, "Not in a game.");
}

void np_tick(np_t *np, uint32_t now_ms)
{
    np->now = now_ms;
    uint8_t buf[MTU + 16];
    uint32_t ip;
    uint16_t port;
    int n;

    if (np->lan_sock >= 0) {
        while ((n = eb_udp_recv(np->lan_sock, buf, sizeof buf, &ip, &port)) > 0) lan_packet(np, buf, n, ip);
        if (np->now - np->lan_last_query >= LAN_QUERY_MS) lan_query(np);
        int k = 0;
        for (int i = 0; i < np->nlan; i++)
            if (np->now - np->lan[i].seen_ms < LAN_EXPIRE_MS) np->lan[k++] = np->lan[i];
        np->nlan = k;
    }
    if (np->sock < 0) return;
    for (int guard = 0; guard < 256 && np->sock >= 0 && (n = eb_udp_recv(np->sock, buf, sizeof buf, &ip, &port)) > 0; guard++)
        on_packet(np, buf, n, ip, port);
    if (np->sock < 0) return;
    if (np->relay) {                                       /* the relay's packets: from its players' own addresses */
        int peer, ev;
        eb_relay_tick(np->relay, np->now);
        for (int guard = 0; guard < 256 && np->sock >= 0 && (n = eb_relay_recv(np->relay, &peer, buf, sizeof buf)) > 0; guard++)
            on_packet(np, buf, n, NP_RELAY_IP((uint32_t)peer), NP_RELAY_PORT);
        while ((ev = eb_relay_event(np->relay, &peer)) != 0)
            if (ev == EB_RELAY_LEFT && np->is_host)       /* gone from the room: gone from the game */
                for (int i = 1; i < NP_MAX_PLAYERS; i++)
                    if (np->conn[i].used && np->conn[i].ip == NP_RELAY_IP((uint32_t)peer)) drop_conn(np, i, LEFT_TIMEOUT);
        if (np->sock < 0) return;
        if (!np->is_host && relay_addr(np->join_ip) && eb_relay_state(np->relay) == EB_RELAY_FAILED
            && (np->state == NP_CONNECTING || np->state == NP_CONNECTED)) {
            char msg[96];
            const char *why = eb_relay_error(np->relay);
            snprintf(msg, sizeof msg, "%c%s.", why[0] >= 'a' && why[0] <= 'z' ? why[0] - 'a' + 'A' : why[0], why[0] ? why + 1 : "");
            eb_udp_close(np->sock);
            np->sock = -1;
            np->conn[0].used = 0;
            set_status(np, NP_FAILED, why[0] ? msg : "The relay closed the connection.");
            return;
        }
    }

    if (np->state == NP_CONNECTING) {
        if (np->now - np->connect_start >= CONNECT_GIVEUP_MS) {
            char a[16], msg[96];
            eb_udp_format_ip(np->join_ip, a);
            if (relay_addr(np->join_ip)) snprintf(msg, sizeof msg, "No answer from the host through the relay.");
            else snprintf(msg, sizeof msg, "No answer from %s.", a);
            eb_udp_close(np->sock);
            np->sock = -1;
            set_status(np, NP_FAILED, msg);
        } else if (np->now - np->last_connect_try >= CONNECT_RETRY_MS) {
            send_connect(np);
        }
        return;
    }
    if (np->is_host) {
        for (int i = 1; i < NP_MAX_PLAYERS; i++) {
            if (!np->conn[i].used) continue;
            if (np->now - np->conn[i].last_recv >= TIMEOUT_MS) { drop_conn(np, i, LEFT_TIMEOUT); continue; }
            flush(np, &np->conn[i], 0);
        }
        if (np->now - np->last_pings >= PING_MS) np->last_pings = np->now;
        int count = 0;
        for (int i = 1; i < NP_MAX_PLAYERS; i++) count += np->conn[i].used;
        char t[48];
        if (count > 1) snprintf(t, sizeof t, "%d players joined.", count);
        else snprintf(t, sizeof t, "%s", count ? "1 player joined." : "Waiting for players.");
        set_status(np, NP_HOSTING, t);
    } else if (np->state == NP_CONNECTED) {
        conn_t *c = &np->conn[0];
        if (np->now - c->last_recv >= TIMEOUT_MS) {
            eb_udp_close(np->sock);
            np->sock = -1;
            c->used = 0;
            set_status(np, NP_FAILED, "Lost connection to the host.");
            return;
        }
        flush(np, c, 0);
    }
}

int np_state(const np_t *np) { return np->state; }
const char *np_status(const np_t *np) { return np->status; }
int np_my_id(const np_t *np) { return np->my_id; }

void np_set_presence(np_t *np, const np_presence_t *p)
{
    if (np->state != NP_HOSTING && np->state != NP_CONNECTED) return;
    player_t *me = &np->pl[np->my_id];
    np_presence_t hidden;
    if (!p) {
        hidden = me->pres;
        hidden.flags = 0;
        p = &hidden;
    }
    if (me->has_pres && memcmp(&me->pres, p, sizeof *p) == 0) return;
    me->pres = *p;
    me->has_pres = 1;
    me->pres_seq = ++np->my_pres_seq;
    me->pres_ms = np->now;
}

int np_players(const np_t *np, np_player_t *out, int max)
{
    int n = 0;
    for (int i = 0; i < NP_MAX_PLAYERS && n < max; i++) {
        const player_t *pl = &np->pl[i];
        if (!pl->used) continue;
        np_player_t *o = &out[n++];
        memset(o, 0, sizeof *o);
        o->id = (uint8_t)i;
        snprintf(o->name, sizeof o->name, "%s", pl->name);
        o->has_presence = pl->has_pres;
        o->presence = pl->pres;
        o->presence_ms = pl->pres_ms;
        o->ping_ms = pl->ping;
        o->is_you = i == np->my_id;
        snprintf(o->platform, sizeof o->platform, "%s", o->is_you && np->platform[0] ? np->platform : pl->platform);
    }
    return n;
}

int np_chat(np_t *np, const char *text)
{
    if (np->state != NP_HOSTING && np->state != NP_CONNECTED) return -1;
    char t[NP_CHAT_MAX + 1];
    clean(t, text, NP_CHAT_MAX);
    if (!t[0]) return -1;
    uint8_t b[1 + NP_CHAT_MAX];
    b[0] = np->my_id;
    int tl = (int)strlen(t);
    memcpy(b + 1, t, tl);
    if (np->is_host) queue_all(np, -1, M_CHAT, b, 1 + tl);
    else if (queue(&np->conn[0], M_CHAT, b, 1 + tl) != 0) return -1;
    log_line(np, np->my_id, "%s: %s", np->my_name, t);
    return 0;
}

int np_whisper(np_t *np, int to, const char *text)
{
    if (np->state != NP_HOSTING && np->state != NP_CONNECTED) return -1;
    if (to < 0 || to >= NP_MAX_PLAYERS || !np->pl[to].used) return -1;
    char t[NP_CHAT_MAX + 1];
    clean(t, text, NP_CHAT_MAX);
    if (!t[0]) return -1;
    if (to == np->my_id) {                       /* to yourself: a note on your own screen, never sent */
        log_kind(np, np->my_id, NP_LINE_WHISPER, "(to yourself) %s", t, "");
        return 0;
    }
    uint8_t b[2 + NP_CHAT_MAX];
    b[0] = np->my_id; b[1] = (uint8_t)to;
    int tl = (int)strlen(t);
    memcpy(b + 2, t, tl);
    conn_t *c = np->is_host ? &np->conn[to] : &np->conn[0];
    if (queue(c, M_WHISPER, b, 2 + tl) != 0) return -1;
    log_kind(np, np->my_id, NP_LINE_WHISPER, "(to %s) %s", np->pl[to].name, t);
    return 0;
}

/* news: tier 0 plain, 1..9 New Game+ cycles, 10 green, 11 red (its line kind:
 * NP_LINE_NOTE_NG + tier - 1) */
static int note_send(np_t *np, const char *text, int tier)
{
    if (np->state != NP_HOSTING && np->state != NP_CONNECTED) return -1;
    char t[NP_CHAT_MAX + 1];
    clean(t, text, NP_CHAT_MAX);
    if (!t[0]) return -1;
    uint8_t b[2 + NP_CHAT_MAX], kind = tier ? M_NOTE_NG : M_NOTE;
    int skip = tier ? 2 : 1;
    b[0] = np->my_id;
    b[1] = (uint8_t)tier;
    int tl = (int)strlen(t);
    memcpy(b + skip, t, tl);
    if (np->is_host) queue_all(np, -1, kind, b, skip + tl);
    else if (queue(&np->conn[0], kind, b, skip + tl) != 0) return -1;
    log_kind(np, np->my_id, tier ? NP_LINE_NOTE_NG + tier - 1 : NP_LINE_NOTE, "%s%s", t, "");
    return 0;
}
int np_note_tier(np_t *np, const char *text, int cycle) { return note_send(np, text, cycle <= 0 ? 0 : cycle > 9 ? 9 : cycle); }
int np_note_tint(np_t *np, const char *text, int good) { return note_send(np, text, good ? 10 : 11); }
int np_note(np_t *np, const char *text) { return note_send(np, text, 0); }

int np_trade_send(np_t *np, int to, const uint8_t *data, int len)
{
    if (np->state != NP_HOSTING && np->state != NP_CONNECTED) return -1;
    if (to < 0 || to >= NP_MAX_PLAYERS || to == np->my_id || !np->pl[to].used || len <= 0 || len > NP_TRADE_MAX) return -1;
    uint8_t b[2 + NP_TRADE_MAX];
    b[0] = np->my_id; b[1] = (uint8_t)to;
    memcpy(b + 2, data, len);
    conn_t *c = np->is_host ? &np->conn[to] : &np->conn[0];
    return queue(c, M_TRADE, b, 2 + len);
}

int np_trade_next(np_t *np, int *from, uint8_t *data, int *len)
{
    if (!np->trade_count) return 0;
    int k = np->trade_head;
    *from = np->trade[k].from;
    *len = np->trade[k].len;
    memcpy(data, np->trade[k].data, np->trade[k].len);
    np->trade_head = (k + 1) % 8;
    np->trade_count--;
    return 1;
}

const char *np_game_name(const np_t *np) { return np->game_name; }

int np_chat_next(np_t *np, np_chat_t *out)
{
    if (!np->chat_count) return 0;
    *out = np->chat[np->chat_head];
    np->chat_head = (np->chat_head + 1) % CHATQ;
    np->chat_count--;
    return 1;
}

int np_lan_scan(np_t *np, uint32_t target, uint16_t port)
{
    np_lan_stop(np);
    np->lan_sock = eb_udp_open(0, 1);
    if (np->lan_sock < 0) return -1;
    np->lan_target = target ? target : 0xFFFFFFFFu;
    np->lan_port = port ? port : NP_PORT;
    np->lan_nonce = rnd(np);
    np->nlan = 0;
    lan_query(np);
    return 0;
}

void np_lan_stop(np_t *np)
{
    if (np->lan_sock >= 0) eb_udp_close(np->lan_sock);
    np->lan_sock = -1;
    np->nlan = 0;
}

int np_lan_games(const np_t *np, np_lan_game_t *out, int max)
{
    int n = np->nlan < max ? np->nlan : max;
    memcpy(out, np->lan, n * sizeof *out);
    return n;
}

void np_test_loss(np_t *np, int percent, uint32_t seed)
{
    np->loss = percent;
    if (seed) np->rng = seed;
}
