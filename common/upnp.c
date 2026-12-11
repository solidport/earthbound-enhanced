/* See upnp.h. */
#include "upnp.h"
#include "udp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the text ----------------------------------------------------------- */
/* (no strncmp or memchr: the engine module only gets what launcher 3 has) */
static int starts(const char *s, const char *p) { size_t n = strlen(p); return strlen(s) >= n && !memcmp(s, p, n); }
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static const char *find_ci(const char *s, int n, const char *what)
{
    int w = (int)strlen(what);
    for (int i = 0; i + w <= n; i++) {
        int k = 0;
        while (k < w && lower((unsigned char)s[i + k]) == lower((unsigned char)what[k])) k++;
        if (k == w) return s + i;
    }
    return NULL;
}
static const char *find_cs(const char *s, int n, const char *what)
{
    int w = (int)strlen(what);
    for (int i = 0; i + w <= n; i++) if (!memcmp(s + i, what, (size_t)w)) return s + i;
    return NULL;
}

int eb_upnp_msearch(int kind, char *out, int cap)
{
    static const char *const st[] = {
        "urn:schemas-upnp-org:device:InternetGatewayDevice:1",
        "urn:schemas-upnp-org:device:InternetGatewayDevice:2",
        "urn:schemas-upnp-org:service:WANIPConnection:1",
    };
    if (kind < 0 || kind > 2) return -1;
    int n = snprintf(out, (size_t)cap, "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: %s\r\n\r\n", st[kind]);
    return n < cap ? n : -1;
}

int eb_upnp_location(const char *resp, int n, char *url, int cap)
{
    const char *l = resp;
    for (;;) {
        const char *hit = find_ci(l, n - (int)(l - resp), "location:");
        if (!hit) return 0;
        if (hit == resp || hit[-1] == '\n') {             /* (a header, at the start of a line) */
            const char *v = hit + 9, *end = resp + n;
            while (v < end && (*v == ' ' || *v == '\t')) v++;
            int k = 0;
            while (v < end && *v != '\r' && *v != '\n' && *v != ' ' && k < cap - 1) url[k++] = *v++;
            url[k] = 0;
            return k > 0;
        }
        l = hit + 9;
    }
}

int eb_upnp_split_url(const char *url, uint32_t *ip, uint16_t *port, char *path, int cap)
{
    if (!starts(url, "http://") && !starts(url, "HTTP://")) return 0;
    const char *h = url + 7, *e = h;
    while (*e && *e != ':' && *e != '/') e++;
    char host[32];
    if (e - h <= 0 || e - h >= (int)sizeof host) return 0;
    memcpy(host, h, (size_t)(e - h));
    host[e - h] = 0;
    if (eb_udp_parse_ip(host, ip) != 0) return 0;          /* (routers give their address) */
    unsigned long p = 80;
    if (*e == ':') {
        char *after;
        p = strtoul(e + 1, &after, 10);
        if (after == e + 1 || p < 1 || p > 65535) return 0;
        e = after;
    }
    *port = (uint16_t)p;
    if (snprintf(path, (size_t)cap, "%s", *e == '/' ? e : "/") >= cap) return 0;
    return 1;
}

/* the text of <tag>...</tag> within [s, s+n), 1 and copied */
static int tag_text(const char *s, int n, const char *tag, char *out, int cap)
{
    char open[48], close[48];
    snprintf(open, sizeof open, "<%s>", tag);
    snprintf(close, sizeof close, "</%s>", tag);
    const char *a = find_cs(s, n, open);
    if (!a) return 0;
    a += strlen(open);
    const char *b = find_cs(a, n - (int)(a - s), close);
    if (!b) return 0;
    while (a < b && (*a == ' ' || *a == '\r' || *a == '\n' || *a == '\t')) a++;
    while (b > a && (b[-1] == ' ' || b[-1] == '\r' || b[-1] == '\n' || b[-1] == '\t')) b--;
    if (b - a >= cap) return 0;
    memcpy(out, a, (size_t)(b - a));
    out[b - a] = 0;
    return 1;
}

int eb_upnp_control(const char *xml, int n, const char *location, char *url, int ucap, char *service, int scap)
{
    static const char *const want[] = { "WANIPConnection:", "WANPPPConnection:" };
    for (int w = 0; w < 2; w++) {
        const char *s = xml;
        for (;;) {
            const char *svc = find_cs(s, n - (int)(s - xml), "<service>");
            if (!svc) break;
            const char *end = find_cs(svc, n - (int)(svc - xml), "</service>");
            if (!end) break;
            int len = (int)(end - svc);
            char type[96], ctl[160];
            if (tag_text(svc, len, "serviceType", type, sizeof type) && strstr(type, want[w]) &&
                tag_text(svc, len, "controlURL", ctl, sizeof ctl)) {
                if (snprintf(service, (size_t)scap, "%s", type) >= scap) return 0;
                if (starts(ctl, "http://")) return snprintf(url, (size_t)ucap, "%s", ctl) < ucap;
                /* relative: to URLBase if there is one, else to where the description came from */
                char base[160];
                if (!tag_text(xml, n, "URLBase", base, sizeof base)) snprintf(base, sizeof base, "%s", location);
                const char *hp = starts(base, "http://") ? base + 7 : base;
                const char *slash = strchr(hp, '/');
                int keep = slash ? (int)(slash - base) : (int)strlen(base);
                while (keep > 0 && base[keep - 1] == '/') keep--;
                return snprintf(url, (size_t)ucap, "%.*s%s%s", keep, base, ctl[0] == '/' ? "" : "/", ctl) < ucap;
            }
            s = end + 10;
        }
    }
    return 0;
}

static void fmt_ip(uint32_t ip, char *out) { eb_udp_format_ip(ip, out); }

int eb_upnp_get(char *out, int cap, uint32_t ip, uint16_t port, const char *path)
{
    char a[16];
    fmt_ip(ip, a);
    int n = snprintf(out, (size_t)cap, "GET %s HTTP/1.1\r\nHost: %s:%u\r\nConnection: close\r\nUser-Agent: EarthBound-Enhanced UPnP/1.1\r\n\r\n",
                     path, a, (unsigned)port);
    return n < cap ? n : -1;
}

int eb_upnp_soap(char *out, int cap, uint32_t ip, uint16_t port, const char *path,
                 const char *service, const char *action, const char *args)
{
    char body[1024], a[16];
    int bn = snprintf(body, sizeof body,
        "<?xml version=\"1.0\"?>\r\n"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
        "<s:Body><u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>\r\n", action, service, args, action);
    if (bn >= (int)sizeof body) return -1;
    fmt_ip(ip, a);
    int n = snprintf(out, (size_t)cap,
        "POST %s HTTP/1.1\r\nHost: %s:%u\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"%s#%s\"\r\n"
        "Content-Length: %d\r\nConnection: close\r\nUser-Agent: EarthBound-Enhanced UPnP/1.1\r\n\r\n%s",
        path, a, (unsigned)port, service, action, bn, body);
    return n < cap ? n : -1;
}

int eb_upnp_add_args(char *out, int cap, uint16_t port, uint32_t client, unsigned lease, const char *what)
{
    char a[16];
    fmt_ip(client, a);
    int n = snprintf(out, (size_t)cap,
        "<NewRemoteHost></NewRemoteHost><NewExternalPort>%u</NewExternalPort><NewProtocol>UDP</NewProtocol>"
        "<NewInternalPort>%u</NewInternalPort><NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled>"
        "<NewPortMappingDescription>%s</NewPortMappingDescription><NewLeaseDuration>%u</NewLeaseDuration>",
        (unsigned)port, (unsigned)port, a, what, lease);
    return n < cap ? n : -1;
}

int eb_upnp_delete_args(char *out, int cap, uint16_t port)
{
    int n = snprintf(out, (size_t)cap, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%u</NewExternalPort><NewProtocol>UDP</NewProtocol>",
                     (unsigned)port);
    return n < cap ? n : -1;
}
int eb_upnp_entry_args(char *out, int cap, uint16_t port) { return eb_upnp_delete_args(out, cap, port); }

int eb_upnp_status(const char *resp, int n)
{
    if (n < 12 || memcmp(resp, "HTTP/1.", 7)) return 0;
    const char *sp = NULL;
    for (int i = 0; i < n && !sp; i++) if (resp[i] == ' ') sp = resp + i;
    if (!sp || sp + 4 > resp + n) return 0;
    int c = 0;
    for (int i = 1; i <= 3; i++) { if (sp[i] < '0' || sp[i] > '9') return 0; c = c * 10 + sp[i] - '0'; }
    return c;
}

int eb_upnp_fault(const char *resp, int n)
{
    char v[16];
    return tag_text(resp, n, "errorCode", v, sizeof v) ? atoi(v) : 0;
}

int eb_upnp_value(const char *resp, int n, const char *tag, char *out, int cap)
{
    return tag_text(resp, n, tag, out, cap);
}

/* ---- the conversation with the router ------------------------------------ */
enum { ST_IDLE, ST_SSDP, ST_DESC, ST_ADD, ST_ENTRY, ST_EXT, ST_DEL, ST_REDO };
#define SSDP_ASK_MS   900          /* the question again (UDP can be lost) */
#define SSDP_WAIT_MS  3200
#define HTTP_WAIT_MS  4000
#define LEASE_S       3600
#define RENEW_MS      (30u * 60u * 1000u)
#define DESCRIPTION   "EarthBound Enhanced"

static struct {
    int state, step;
    uint16_t port;
    uint32_t client;
    int udp, tcp, asked, heard;
    uint32_t t0, asked_at;
    char location[192];
    uint32_t cip; uint16_t cport;
    char ctl_path[160], service[96];
    char req[2048]; int req_n, req_sent;
    char resp[16384]; int resp_n;
    unsigned lease;
    int owned;                     /* the mapping is ours (we made it): ours to remove */
    int redone;                    /* an old mapping of ours was taken down to make it afresh */
    int closed;                    /* hosting stopped: 1 the router took it down, -1 it didn't say (0 not yet) */
    uint32_t renew_at;
    uint32_t ext_ip;
    char note[96];
} u = { .state = EB_UPNP_OFF, .step = ST_IDLE, .udp = -1, .tcp = -1 };

/* where the SSDP question goes (tests: a stand-in router) */
static uint32_t ssdp_ip = 0xEFFFFFFAu;          /* 239.255.255.250 */
static uint16_t ssdp_port = 1900;
void eb_upnp_ssdp_to(uint32_t ip, uint16_t port) { ssdp_ip = ip; ssdp_port = port; }

int eb_upnp_state(void) { return u.state; }
const char *eb_upnp_note(void) { return u.note; }
uint32_t eb_upnp_external_ip(void) { return u.ext_ip; }
int eb_upnp_closed(void) { int c = u.closed; u.closed = 0; return c; }

static void drop_sockets(void)
{
    if (u.udp >= 0) eb_udp_close(u.udp);
    if (u.tcp >= 0) eb_tcp_close(u.tcp);
    u.udp = u.tcp = -1;
}

static void finish(int state, const char *note)
{
    drop_sockets();
    u.state = state;
    u.step = ST_IDLE;
    if (note) snprintf(u.note, sizeof u.note, "%s", note);
}

/* a request to ip:port, the answer kept in u.resp */
static void http_start(int step, uint32_t ip, uint16_t port, uint32_t now)
{
    if (u.tcp >= 0) eb_tcp_close(u.tcp);
    u.step = step;
    u.req_sent = 0;
    u.resp_n = 0;
    u.t0 = now;
    u.tcp = eb_tcp_open(ip, port);
}
static void soap_start(int step, const char *action, const char *args, uint32_t now)
{
    u.req_n = eb_upnp_soap(u.req, sizeof u.req, u.cip, u.cport, u.ctl_path, u.service, action, args);
    if (u.req_n < 0) { finish(EB_UPNP_REFUSED, "UPnP: the request didn't fit"); return; }
    http_start(step, u.cip, u.cport, now);
}
static void ask_add(uint32_t now)
{
    char args[640];
    eb_upnp_add_args(args, sizeof args, u.port, u.client, u.lease, DESCRIPTION);
    soap_start(ST_ADD, "AddPortMapping", args, now);
}

/* 1 when the answer is complete (the router closed), -1 if it failed, 0 not yet */
static int http_poll(uint32_t now)
{
    if (u.tcp < 0) return -1;
    if (now - u.t0 > HTTP_WAIT_MS) return -1;
    if (u.req_sent < u.req_n) {
        int r = eb_tcp_ready(u.tcp);
        if (r < 0) return -1;
        if (!r) return 0;
        int s = eb_tcp_send(u.tcp, u.req + u.req_sent, u.req_n - u.req_sent);
        if (s < 0) return -1;
        u.req_sent += s;
        return 0;
    }
    for (int guard = 0; guard < 16; guard++) {
        int room = (int)sizeof u.resp - 1 - u.resp_n;
        if (room <= 0) break;                              /* (enough of it) */
        int r = eb_tcp_recv(u.tcp, u.resp + u.resp_n, room);
        if (r == 0) return 0;
        if (r == -1) break;                                /* closed: all there */
        if (r < 0) return u.resp_n ? 1 : -1;
        u.resp_n += r;
    }
    u.resp[u.resp_n] = 0;
    eb_tcp_close(u.tcp);
    u.tcp = -1;
    return 1;
}

void eb_upnp_open(uint16_t port, uint32_t local_ip, uint32_t now)
{
    drop_sockets();
    memset(u.note, 0, sizeof u.note);
    u.port = port;
    u.client = local_ip;
    u.lease = LEASE_S;
    u.owned = 0;
    u.redone = 0;
    u.closed = 0;
    u.ext_ip = 0;
    if (!local_ip) { finish(EB_UPNP_NONE, "UPnP: this device's network address isn't known"); return; }
    u.udp = eb_udp_open(0, 1);
    if (u.udp < 0) { finish(EB_UPNP_NONE, "UPnP: no socket for it"); return; }
    u.state = EB_UPNP_LOOKING;
    u.step = ST_SSDP;
    u.t0 = now;
    u.asked = 0;
    u.heard = 0;
    u.asked_at = now - SSDP_ASK_MS;
}

void eb_upnp_close(uint32_t now)
{
    int had = u.owned || (u.state == EB_UPNP_LOOKING && (u.step == ST_ADD || u.step == ST_REDO));
    drop_sockets();
    if (!had || !u.cip) { finish(EB_UPNP_OFF, ""); return; }
    char args[256];
    eb_upnp_delete_args(args, sizeof args, u.port);
    u.state = EB_UPNP_OFF;
    soap_start(ST_DEL, "DeletePortMapping", args, now);
}

void eb_upnp_tick(uint32_t now)
{
    switch (u.step) {
    case ST_IDLE:
        if (u.state == EB_UPNP_OPEN && u.lease && (int32_t)(now - u.renew_at) >= 0) {
            u.renew_at = now + RENEW_MS;
            ask_add(now);                                  /* the lease again (quietly) */
        }
        return;
    case ST_SSDP: {
        if (now - u.asked_at >= SSDP_ASK_MS && u.asked < 3) {
            char q[256];
            /* to everyone (the usual way), and straight to where routers
             * usually are on a home network (x.x.x.1 and .254): some only
             * hear one, and a firewall lets an answer through more readily
             * from where the question went */
            uint32_t to[3] = { ssdp_ip, (u.client & 0xFFFFFF00u) | 1u, (u.client & 0xFFFFFF00u) | 254u };
            int nto = ssdp_ip == 0xEFFFFFFAu && u.client ? 3 : 1;
            for (int k = 0; k < 3; k++) {
                int n = eb_upnp_msearch(k, q, sizeof q);
                for (int t = 0; t < nto && n > 0; t++) eb_udp_send(u.udp, to[t], t ? 1900 : ssdp_port, q, n);
            }
            u.asked++;
            u.asked_at = now;
        }
        char buf[1536];
        uint32_t from;
        uint16_t fport;
        int n;
        while ((n = eb_udp_recv(u.udp, buf, sizeof buf - 1, &from, &fport)) > 0) {
            buf[n] = 0;
            char path[160];
            u.heard++;
            if (!eb_upnp_location(buf, n, u.location, sizeof u.location)) continue;
            uint32_t ip; uint16_t port;
            if (!eb_upnp_split_url(u.location, &ip, &port, path, sizeof path)) continue;
            eb_udp_close(u.udp);
            u.udp = -1;
            u.req_n = eb_upnp_get(u.req, sizeof u.req, ip, port, path);
            http_start(ST_DESC, ip, port, now);
            return;
        }
        if (now - u.t0 > SSDP_WAIT_MS)
            finish(EB_UPNP_NONE, u.heard ? "UPnP: answers came, but none from a router" : "UPnP: no router answered (UPnP may be off)");
        return;
    }
    default:
        break;
    }
    int r = http_poll(now);
    if (r == 0) return;
    int st = r > 0 ? eb_upnp_status(u.resp, u.resp_n) : 0;
    int fault = r > 0 ? eb_upnp_fault(u.resp, u.resp_n) : 0;
    switch (u.step) {
    case ST_DESC: {
        char url[192], path[160];
        if (st != 200 || !eb_upnp_control(u.resp, u.resp_n, u.location, url, sizeof url, u.service, sizeof u.service) ||
            !eb_upnp_split_url(url, &u.cip, &u.cport, path, sizeof path)) {
            finish(EB_UPNP_NONE, "UPnP: the router has no port forwarding service");
            return;
        }
        snprintf(u.ctl_path, sizeof u.ctl_path, "%s", path);
        ask_add(now);
        return;
    }
    case ST_ADD:
        if (st == 200) {
            int first = u.state != EB_UPNP_OPEN;
            u.state = EB_UPNP_OPEN;
            u.owned = 1;
            u.renew_at = now + RENEW_MS;
            snprintf(u.note, sizeof u.note, "UPnP: the router opened port %u for this game", (unsigned)u.port);
            if (first) soap_start(ST_EXT, "GetExternalIPAddress", "", now);
            else u.step = ST_IDLE;
            return;
        }
        if (fault == 725 && u.lease) {                     /* OnlyPermanentLeasesSupported */
            u.lease = 0;
            ask_add(now);
            return;
        }
        if (fault == 718) {                                /* ConflictInMappingEntry: is it ours already? */
            char args[256];
            eb_upnp_entry_args(args, sizeof args, u.port);
            soap_start(ST_ENTRY, "GetSpecificPortMappingEntry", args, now);
            return;
        }
        if (u.state == EB_UPNP_OPEN) { u.step = ST_IDLE; return; }   /* (a renewal that failed: keep what's there) */
        if (r < 0) finish(EB_UPNP_REFUSED, "UPnP: the router didn't answer");
        else {
            snprintf(u.note, sizeof u.note, "UPnP: the router said no (error %d)", fault ? fault : st);
            finish(EB_UPNP_REFUSED, NULL);
        }
        return;
    case ST_ENTRY: {
        char who[32];
        uint32_t ip = 0;
        if (st == 200 && eb_upnp_value(u.resp, u.resp_n, "NewInternalClient", who, sizeof who) &&
            eb_udp_parse_ip(who, &ip) == 0 && ip == u.client) {
            char what[48];
            if (!u.redone && eb_upnp_value(u.resp, u.resp_n, "NewPortMappingDescription", what, sizeof what) &&
                strcmp(what, DESCRIPTION) == 0) {
                /* one this game made before (the app closed while hosting): take
                 * it down and make it afresh, so it's renewed and removed again */
                char args[256];
                u.redone = 1;
                eb_upnp_delete_args(args, sizeof args, u.port);
                soap_start(ST_REDO, "DeletePortMapping", args, now);
                return;
            }
            u.state = EB_UPNP_OPEN;
            u.lease = 0;                                   /* (already there: not ours to renew or remove) */
            u.owned = 0;
            snprintf(u.note, sizeof u.note, "UPnP: port %u already comes to this device", (unsigned)u.port);
            soap_start(ST_EXT, "GetExternalIPAddress", "", now);
            return;
        }
        snprintf(u.note, sizeof u.note, "The router already sends port %u to another device", (unsigned)u.port);
        finish(EB_UPNP_REFUSED, NULL);
        return;
    }
    case ST_EXT: {
        char a[32];
        uint32_t ip;
        if (st == 200 && eb_upnp_value(u.resp, u.resp_n, "NewExternalIPAddress", a, sizeof a) && eb_udp_parse_ip(a, &ip) == 0)
            u.ext_ip = ip;
        u.step = ST_IDLE;
        drop_sockets();
        return;
    }
    case ST_DEL:
        u.closed = st == 200 ? 1 : -1;
        finish(EB_UPNP_OFF, "");
        return;
    case ST_REDO:
        ask_add(now);                                      /* (a 718 again: it stays as it is, not ours) */
        return;
    }
}
