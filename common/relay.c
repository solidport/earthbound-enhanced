/* See relay.h. The relay's side is tools/relay/src/index.js. */
#include "relay.h"
#include "udp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OUT_MAX    16384               /* bytes waiting to go out on the connection */
#define IN_MAX     16384               /* bytes read and not yet taken apart */
#define BATCH_MAX  1400                /* packets gathered before they go */
#define RX_SLOTS   96                  /* packets that came, not yet taken */
#define RX_SIZE    1400
#define EV_SLOTS   16
#define FLUSH_MS   50                  /* packets go together, about 20 times a second */
#define PING_MS    20000               /* a word now and then keeps the connection open */
#define CONNECT_MS 8000                /* connected and answered within this, or it failed */

enum { ST_OFF, ST_TCP, ST_ASK, ST_OPEN, ST_FAILED };

struct eb_relay {
    int state, host, tcp;
    uint32_t t0, last_flush, last_ping, rng;
    char code[EB_RELAY_CODE_LEN + 1], error[128], name[64], path[32];
    uint8_t out[OUT_MAX]; int out_n, out_at;
    uint8_t in[IN_MAX]; int in_n;
    uint8_t msg[IN_MAX]; int msg_n, msg_op;          /* a message in pieces (continuation frames) */
    uint8_t batch[BATCH_MAX]; int batch_n;
    struct { int peer, len; uint8_t data[RX_SIZE]; } rx[RX_SLOTS];
    int rx_head, rx_count;
    struct { int kind, peer; } ev[EV_SLOTS];
    int ev_head, ev_count;
};

/* ---- the pieces ------------------------------------------------------------ */
int eb_relay_is_code(const char *s, char out[EB_RELAY_CODE_LEN + 1])
{
    int letters = 0;
    if (!s || strlen(s) != EB_RELAY_CODE_LEN) return 0;
    for (int i = 0; i < EB_RELAY_CODE_LEN; i++) {
        char c = s[i];
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        if (c >= 'A' && c <= 'Z') letters++;
        else if (!(c >= '0' && c <= '9')) return 0;
        if (out) out[i] = c;
    }
    if (out) out[EB_RELAY_CODE_LEN] = 0;
    return letters > 0;                                    /* (all digits: a port, or a number) */
}

int eb_ws_frame(uint8_t *out, int cap, int opcode, const void *data, int len, uint32_t mask)
{
    int head = len < 126 ? 2 : len < 65536 ? 4 : 10;
    if (len < 0 || head + 4 + len > cap) return -1;
    int n = 0;
    out[n++] = (uint8_t)(0x80 | (opcode & 15));            /* the whole message in this frame */
    if (len < 126) out[n++] = (uint8_t)(0x80 | len);
    else if (len < 65536) { out[n++] = 0x80 | 126; out[n++] = (uint8_t)(len >> 8); out[n++] = (uint8_t)len; }
    else {
        out[n++] = 0x80 | 127;
        for (int i = 7; i >= 0; i--) out[n++] = i >= 4 ? 0 : (uint8_t)((uint32_t)len >> (i * 8));
    }
    uint8_t m[4] = { (uint8_t)(mask >> 24), (uint8_t)(mask >> 16), (uint8_t)(mask >> 8), (uint8_t)mask };
    memcpy(out + n, m, 4); n += 4;
    const uint8_t *d = (const uint8_t *)data;
    for (int i = 0; i < len; i++) out[n + i] = d[i] ^ m[i & 3];
    return n + len;
}

int eb_ws_parse(uint8_t *in, int n, int *opcode, int *fin, uint8_t **payload, int *len)
{
    if (n < 2) return 0;
    int at = 2;
    uint32_t l = in[1] & 0x7F;
    int masked = in[1] & 0x80;
    if (in[0] & 0x70) return -1;                           /* (no extensions were asked for) */
    if (l == 126) {
        if (n < 4) return 0;
        l = (uint32_t)in[2] << 8 | in[3];
        at = 4;
    } else if (l == 127) {
        if (n < 10) return 0;
        if (in[2] | in[3] | in[4] | in[5] | (in[6] & 0x80)) return -1;
        l = (uint32_t)in[6] << 24 | (uint32_t)in[7] << 16 | (uint32_t)in[8] << 8 | in[9];
        at = 10;
    }
    if (l > IN_MAX) return -1;
    uint8_t m[4] = { 0 };
    if (masked) {
        if (n < at + 4) return 0;
        memcpy(m, in + at, 4);
        at += 4;
    }
    if ((uint32_t)(n - at) < l) return 0;
    if (masked) for (uint32_t i = 0; i < l; i++) in[at + i] ^= m[i & 3];
    *opcode = in[0] & 15;
    *fin = (in[0] & 0x80) != 0;
    *payload = in + at;
    *len = (int)l;
    return at + (int)l;
}

static void b64(const uint8_t *in, int n, char *out)
{
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int o = 0;
    for (int i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < n ? (uint32_t)in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        out[o++] = t[v >> 18 & 63];
        out[o++] = t[v >> 12 & 63];
        out[o++] = i + 1 < n ? t[v >> 6 & 63] : '=';
        out[o++] = i + 2 < n ? t[v & 63] : '=';
    }
    out[o] = 0;
}

int eb_ws_request(char *out, int cap, const char *name, const char *path, const char *key)
{
    int n = snprintf(out, (size_t)cap,
                     "GET %s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                     "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n"
                     "User-Agent: EarthBound-Enhanced\r\n\r\n", path, name, key);
    return n > 0 && n < cap ? n : -1;
}

/* ---- the connection --------------------------------------------------------- */
static uint32_t next_rand(eb_relay_t *r)
{
    uint32_t x = r->rng ? r->rng : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return r->rng = x;
}

static void send_frame(eb_relay_t *r, int opcode, const void *data, int len);
static void flush_batch(eb_relay_t *r, uint32_t now);

static void fail(eb_relay_t *r, const char *why)
{
    if (r->tcp >= 0) eb_tcp_close(r->tcp);
    r->tcp = -1;
    r->state = ST_FAILED;
    snprintf(r->error, sizeof r->error, "%s", why);
}

/* (not inlined: malloc then memset would become calloc, which the Wii U
 * engine can't count on: launcher 3 hasn't got it) */
__attribute__((noinline)) static void clear(void *p, size_t n) { memset(p, 0, n); }
eb_relay_t *eb_relay_create(void)
{
    eb_relay_t *r = (eb_relay_t *)malloc(sizeof *r);
    if (!r) return NULL;
    clear(r, sizeof *r);
    r->tcp = -1;
    return r;
}

void eb_relay_destroy(eb_relay_t *r)
{
    if (!r) return;
    eb_relay_close(r);
    free(r);
}

static int start(eb_relay_t *r, uint32_t ip, uint16_t port, const char *name, const char *path, int host, uint32_t now)
{
    eb_relay_close(r);
    r->rng ^= now * 2654435761u ^ ip ^ (uint32_t)(uintptr_t)r;
    r->host = host;
    r->t0 = now;
    snprintf(r->name, sizeof r->name, "%s", name ? name : EB_RELAY_NAME);
    snprintf(r->path, sizeof r->path, "%s", path);
    r->tcp = eb_tcp_open(ip, port ? port : EB_RELAY_PORT);
    if (r->tcp < 0) { char why[128]; snprintf(why, sizeof why, "no connection to the relay (%s)", eb_udp_error()); fail(r, why); return -1; }
    r->state = ST_TCP;
    return 0;
}

int eb_relay_host(eb_relay_t *r, uint32_t ip, uint16_t port, const char *name, uint32_t now)
{
    return r ? start(r, ip, port, name, "/host", 1, now) : -1;
}

int eb_relay_join(eb_relay_t *r, uint32_t ip, uint16_t port, const char *name, const char *code, uint32_t now)
{
    char c[EB_RELAY_CODE_LEN + 1], path[32];
    if (!r || !eb_relay_is_code(code, c)) return -1;
    snprintf(path, sizeof path, "/join/%s", c);
    if (start(r, ip, port, name, path, 0, now) != 0) return -1;
    memcpy(r->code, c, sizeof c);
    return 0;
}

void eb_relay_close(eb_relay_t *r)
{
    if (!r) return;
    if (r->tcp >= 0) {
        if (r->state == ST_OPEN) {                         /* what was waiting, then goodbye as WebSockets say it (best effort) */
            uint8_t why[2] = { 0x03, 0xE8 };               /* 1000: done */
            flush_batch(r, 0);
            send_frame(r, 8, why, 2);
            if (r->out_at < r->out_n) eb_tcp_send(r->tcp, r->out + r->out_at, r->out_n - r->out_at);
        }
        eb_tcp_close(r->tcp);
    }
    uint32_t rng = r->rng;
    memset(r, 0, sizeof *r);
    r->tcp = -1;
    r->rng = rng;
}

int eb_relay_state(const eb_relay_t *r)
{
    if (!r) return EB_RELAY_OFF;
    switch (r->state) {
    case ST_TCP: case ST_ASK: return EB_RELAY_CONNECTING;
    case ST_OPEN: return r->host && !r->code[0] ? EB_RELAY_CONNECTING : EB_RELAY_OPEN;
    case ST_FAILED: return EB_RELAY_FAILED;
    default: return EB_RELAY_OFF;
    }
}
int eb_relay_is_host(const eb_relay_t *r) { return r && r->host; }
const char *eb_relay_code(const eb_relay_t *r) { return r ? r->code : ""; }
const char *eb_relay_error(const eb_relay_t *r) { return r ? r->error : ""; }

/* bytes to go out (all or nothing) */
static int put_out(eb_relay_t *r, const uint8_t *b, int n)
{
    if (r->out_at && r->out_n + n > OUT_MAX) {             /* room at the front: move what's left there */
        memmove(r->out, r->out + r->out_at, (size_t)(r->out_n - r->out_at));
        r->out_n -= r->out_at;
        r->out_at = 0;
    }
    if (r->out_n + n > OUT_MAX) return -1;
    memcpy(r->out + r->out_n, b, (size_t)n);
    r->out_n += n;
    return 0;
}
static void send_frame(eb_relay_t *r, int opcode, const void *data, int len)
{
    static uint8_t f[BATCH_MAX + 16];
    int n = eb_ws_frame(f, sizeof f, opcode, data, len, next_rand(r));
    if (n > 0) put_out(r, f, n);
}
static void flush_batch(eb_relay_t *r, uint32_t now)
{
    if (r->batch_n) send_frame(r, 2, r->batch, r->batch_n);
    r->batch_n = 0;
    r->last_flush = now;
}

int eb_relay_send(eb_relay_t *r, int peer, const void *data, int len)
{
    if (!r || r->state != ST_OPEN || len <= 0 || len > RX_SIZE) return -1;
    int need = len + (r->host ? 3 : 2);
    if (r->batch_n + need > BATCH_MAX) flush_batch(r, r->last_flush);
    if (r->batch_n + need > BATCH_MAX) return -1;
    uint8_t *b = r->batch + r->batch_n;
    if (r->host) {
        if (peer < 1 || peer > 255) return -1;
        *b++ = (uint8_t)peer;
    }
    *b++ = (uint8_t)(len >> 8);
    *b++ = (uint8_t)len;
    memcpy(b, data, (size_t)len);
    r->batch_n += need;
    return 0;
}

static void rx_add(eb_relay_t *r, int peer, const uint8_t *d, int len)
{
    if (len <= 0 || len > RX_SIZE) return;
    if (r->rx_count == RX_SLOTS) { r->rx_head = (r->rx_head + 1) % RX_SLOTS; r->rx_count--; }   /* (the oldest dropped) */
    int k = (r->rx_head + r->rx_count++) % RX_SLOTS;
    r->rx[k].peer = peer;
    r->rx[k].len = len;
    memcpy(r->rx[k].data, d, (size_t)len);
}
static void ev_add(eb_relay_t *r, int kind, int peer)
{
    if (r->ev_count == EV_SLOTS) { r->ev_head = (r->ev_head + 1) % EV_SLOTS; r->ev_count--; }
    int k = (r->ev_head + r->ev_count++) % EV_SLOTS;
    r->ev[k].kind = kind;
    r->ev[k].peer = peer;
}

int eb_relay_recv(eb_relay_t *r, int *peer, void *buf, int cap)
{
    if (!r || !r->rx_count) return 0;
    int k = r->rx_head;
    r->rx_head = (r->rx_head + 1) % RX_SLOTS;
    r->rx_count--;
    int n = r->rx[k].len < cap ? r->rx[k].len : cap;
    memcpy(buf, r->rx[k].data, (size_t)n);
    if (peer) *peer = r->rx[k].peer;
    return n;
}

int eb_relay_event(eb_relay_t *r, int *peer)
{
    if (!r || !r->ev_count) return 0;
    int k = r->ev_head;
    r->ev_head = (r->ev_head + 1) % EV_SLOTS;
    r->ev_count--;
    if (peer) *peer = r->ev[k].peer;
    return r->ev[k].kind;
}

/* a whole message from the relay */
static void on_message(eb_relay_t *r, int opcode, uint8_t *d, int n)
{
    if (opcode == 1) {                                     /* text: the relay's own words */
        char t[64];
        int k = n < (int)sizeof t - 1 ? n : (int)sizeof t - 1;
        memcpy(t, d, (size_t)k); t[k] = 0;
        if (r->host && !memcmp(t, "room ", 5) && eb_relay_is_code(t + 5, r->code)) return;
        if (r->host && !memcmp(t, "join ", 5)) { ev_add(r, EB_RELAY_JOINED, atoi(t + 5)); return; }
        if (r->host && !memcmp(t, "left ", 5)) { ev_add(r, EB_RELAY_LEFT, atoi(t + 5)); return; }
        return;                                            /* ("pong") */
    }
    if (opcode != 2) return;
    int at = 0, peer = 0;
    if (r->host) { if (n < 1) return; peer = d[0]; at = 1; }
    while (at + 2 <= n) {
        int len = d[at] << 8 | d[at + 1];
        if (at + 2 + len > n) break;
        rx_add(r, peer, d + at + 2, len);
        at += 2 + len;
    }
}

static void read_frames(eb_relay_t *r)
{
    int used = 0;
    for (;;) {
        int op, fin, len;
        uint8_t *p;
        int k = eb_ws_parse(r->in + used, r->in_n - used, &op, &fin, &p, &len);
        if (k == 0) break;
        if (k < 0) { fail(r, "the relay sent something odd"); return; }
        used += k;
        if (op == 8) {                                     /* closed: why */
            int code = len >= 2 ? p[0] << 8 | p[1] : 0;
            fail(r, code == 4001 ? "the host left" : "the relay closed the connection");
            return;
        }
        if (op == 9) { send_frame(r, 10, p, len); continue; }   /* ping: pong */
        if (op == 10) continue;
        if (op == 0) {                                     /* more of a message */
            if (r->msg_n + len <= IN_MAX) { memcpy(r->msg + r->msg_n, p, (size_t)len); r->msg_n += len; }
            if (fin) { on_message(r, r->msg_op, r->msg, r->msg_n); r->msg_n = 0; }
            continue;
        }
        if (!fin) { r->msg_op = op; r->msg_n = 0; if (len <= IN_MAX) { memcpy(r->msg, p, (size_t)len); r->msg_n = len; } continue; }
        on_message(r, op, p, len);
    }
    if (used) { memmove(r->in, r->in + used, (size_t)(r->in_n - used)); r->in_n -= used; }
}

void eb_relay_tick(eb_relay_t *r, uint32_t now)
{
    if (!r || r->state == ST_OFF || r->state == ST_FAILED) return;
    if (r->state != ST_OPEN && now - r->t0 > CONNECT_MS) { fail(r, "the relay didn't answer"); return; }
    if (r->state == ST_TCP) {
        int k = eb_tcp_ready(r->tcp);
        if (k < 0) { char why[128]; snprintf(why, sizeof why, "no connection to the relay (%s)", eb_udp_error()); fail(r, why); return; }
        if (k == 0) return;
        uint8_t key[16];
        for (int i = 0; i < 16; i += 4) { uint32_t v = next_rand(r); memcpy(key + i, &v, 4); }
        char k64[32], req[384];
        b64(key, 16, k64);
        int n = eb_ws_request(req, sizeof req, r->name, r->path, k64);
        if (n < 0 || put_out(r, (const uint8_t *)req, n) != 0) { fail(r, "the request didn't fit"); return; }
        r->state = ST_ASK;
    }
    /* out: what is waiting (the request, frames) */
    if (r->batch_n && now - r->last_flush >= FLUSH_MS) flush_batch(r, now);
    if (r->state == ST_OPEN && now - r->last_ping >= PING_MS) { r->last_ping = now; send_frame(r, 1, "ping", 4); }
    while (r->out_at < r->out_n) {
        int k = eb_tcp_send(r->tcp, r->out + r->out_at, r->out_n - r->out_at);
        if (k < 0) { fail(r, "the connection to the relay broke"); return; }
        if (k == 0) break;
        r->out_at += k;
    }
    if (r->out_at == r->out_n) r->out_at = r->out_n = 0;
    /* in */
    int closed = 0;
    for (;;) {
        if (r->in_n >= IN_MAX) { fail(r, "the relay sent too much at once"); return; }
        int k = eb_tcp_recv(r->tcp, r->in + r->in_n, IN_MAX - r->in_n);
        if (k == -1) { closed = 1; break; }                /* (what came before it is still read) */
        if (k < 0) { fail(r, "the connection to the relay broke"); return; }
        if (k == 0) break;
        r->in_n += k;
    }
    if (r->state == ST_ASK) {
        r->in[r->in_n < IN_MAX ? r->in_n : IN_MAX - 1] = 0;
        char *end = strstr((char *)r->in, "\r\n\r\n");
        if (!end) { if (closed) fail(r, "the relay closed the connection"); return; }
        if (memcmp(r->in, "HTTP/1.1 101", 12) != 0) {
            int status = r->in_n > 12 ? atoi((char *)r->in + 9) : 0;
            fail(r, status == 404 ? "no game with that code" : status == 409 ? "that game is full" : "the relay said no");
            return;
        }
        int used = (int)(end + 4 - (char *)r->in);
        memmove(r->in, r->in + used, (size_t)(r->in_n - used));
        r->in_n -= used;
        r->state = ST_OPEN;
        r->last_ping = r->last_flush = now;
    }
    if (r->state == ST_OPEN) read_frames(r);
    if (closed && r->state == ST_OPEN) fail(r, r->host ? "the relay closed the connection" : "the host left");
}
