/* See udp.h. */
#include "udp.h"

#include <stdio.h>
#include <string.h>

static char err[96];
const char *eb_udp_error(void) { return err; }

static void set_err(const char *what, int code)
{
    snprintf(err, sizeof err, "%s (%d)", what, code);
}

int eb_udp_parse_ip(const char *s, uint32_t *ip)
{
    unsigned a, b, c, d;
    char tail;
    if (!s || sscanf(s, "%u.%u.%u.%u%c", &a, &b, &c, &d, &tail) != 4) return -1;
    if (a > 255 || b > 255 || c > 255 || d > 255) return -1;
    *ip = (a << 24) | (b << 16) | (c << 8) | d;
    return 0;
}

void eb_udp_format_ip(uint32_t ip, char *out)
{
    snprintf(out, 16, "%u.%u.%u.%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255),
             (unsigned)(ip >> 8 & 255), (unsigned)(ip & 255));
}

#if defined(__WIIU__)
/* ---- Wii U: nsysnet through the launcher's dynamic linker ---------------
 * The launcher (wut) has already started the socket library. The engine
 * only imports what launchers provide, so the socket functions are looked
 * up at run time (launcher 5 and later give OSDynLoad). nsysnet's own
 * constants are used: they are not the PC ones. */
extern int OSDynLoad_Acquire(const char *name, void **module) __attribute__((weak));
extern int OSDynLoad_FindExport(void *module, int is_data, const char *name, void **addr) __attribute__((weak));

#define NSN_AF_INET      2
#define NSN_SOCK_DGRAM   2
#define NSN_SOCK_STREAM  1
#define NSN_IPPROTO_TCP  6
#define NSN_IPPROTO_UDP  17
#define NSN_SOL_SOCKET   (-1)
#define NSN_SO_REUSEADDR 0x0004
#define NSN_SO_BROADCAST 0x0020
#define NSN_SO_NONBLOCK  0x1016
#define NSN_MSG_DONTWAIT 0x0020
#define NSN_EWOULDBLOCK  6
#define NSN_SO_ERROR     0x1007     /* getsockopt: the connection's own error */
#define NSN_EALREADY     10
#define NSN_EINPROGRESS  22

struct nsn_sin {                /* PowerPC is big-endian: fields as stored */
    uint16_t family, port;
    uint32_t addr;
    uint8_t zero[8];
};

static struct {
    int tried, ok;
    int (*socket)(int, int, int);
    int (*bind)(int, const void *, int);
    int (*sendto)(int, const void *, int, int, const void *, int);
    int (*recvfrom)(int, void *, int, int, void *, int *);
    int (*setsockopt)(int, int, int, const void *, int);
    int (*getsockname)(int, void *, int *);
    int (*close)(int);
    int (*lasterr)(void);
    int (*ac_address)(uint32_t *);
    void *(*gethostbyname)(const char *);
    int (*connect)(int, const void *, int);           /* TCP (UPnP): optional */
    int (*send)(int, const void *, int, int);
    int (*recv)(int, void *, int, int);
    int (*select)(int, uint32_t *, uint32_t *, uint32_t *, void *);
    int (*getsockopt)(int, int, int, void *, int *);   /* (to learn how a connection went) */
} nsn;

static void *find(void *m, const char *name)
{
    void *p = NULL;
    if (m) OSDynLoad_FindExport(m, 0, name, &p);
    return p;
}

static int load(void)
{
    if (nsn.tried) return nsn.ok;
    nsn.tried = 1;
    if (!OSDynLoad_Acquire || !OSDynLoad_FindExport) {
        snprintf(err, sizeof err, "online play needs launcher 5 or later");
        return 0;
    }
    void *m = NULL, *ac = NULL;
    if (OSDynLoad_Acquire("nsysnet.rpl", &m) != 0 || !m) {
        snprintf(err, sizeof err, "network library not found");
        return 0;
    }
    nsn.socket = find(m, "socket");
    nsn.bind = find(m, "bind");
    nsn.sendto = find(m, "sendto");
    nsn.recvfrom = find(m, "recvfrom");
    nsn.setsockopt = find(m, "setsockopt");
    nsn.getsockname = find(m, "getsockname");
    nsn.close = find(m, "socketclose");
    nsn.lasterr = find(m, "socketlasterr");
    nsn.gethostbyname = find(m, "gethostbyname");
    nsn.connect = find(m, "connect");
    nsn.send = find(m, "send");
    nsn.recv = find(m, "recv");
    nsn.select = find(m, "select");
    nsn.getsockopt = find(m, "getsockopt");
    if (OSDynLoad_Acquire("nn_ac.rpl", &ac) == 0 && ac)
        nsn.ac_address = find(ac, "ACGetAssignedAddress");
    nsn.ok = nsn.socket && nsn.bind && nsn.sendto && nsn.recvfrom && nsn.setsockopt &&
             nsn.close && nsn.lasterr;
    if (!nsn.ok) snprintf(err, sizeof err, "network functions missing");
    return nsn.ok;
}

int eb_udp_available(void) { return load(); }

int eb_udp_open(uint16_t port, int broadcast)
{
    if (!load()) return -1;
    int s = nsn.socket(NSN_AF_INET, NSN_SOCK_DGRAM, NSN_IPPROTO_UDP);
    if (s < 0) { set_err("socket failed", nsn.lasterr()); return -1; }
    int one = 1;
    nsn.setsockopt(s, NSN_SOL_SOCKET, NSN_SO_NONBLOCK, &one, sizeof one);
    if (broadcast) nsn.setsockopt(s, NSN_SOL_SOCKET, NSN_SO_BROADCAST, &one, sizeof one);
    struct nsn_sin a;
    memset(&a, 0, sizeof a);
    a.family = NSN_AF_INET;
    a.port = port;
    if (nsn.bind(s, &a, sizeof a) < 0) {
        set_err(port ? "port already in use" : "bind failed", nsn.lasterr());
        nsn.close(s);
        return -1;
    }
    return s;
}

void eb_udp_close(int h)
{
    if (h >= 0 && nsn.ok) nsn.close(h);
}

int eb_udp_send(int h, uint32_t ip, uint16_t port, const void *buf, int len)
{
    struct nsn_sin a;
    memset(&a, 0, sizeof a);
    a.family = NSN_AF_INET;
    a.port = port;
    a.addr = ip;
    if (nsn.sendto(h, buf, len, 0, &a, sizeof a) < 0) {
        int e = nsn.lasterr();
        if (e == NSN_EWOULDBLOCK) return 0;      /* dropped, like a lost packet */
        set_err("send failed", e);
        return -1;
    }
    return 0;
}

int eb_udp_recv(int h, void *buf, int max, uint32_t *ip, uint16_t *port)
{
    struct nsn_sin a;
    int alen = sizeof a;
    int n = nsn.recvfrom(h, buf, max, NSN_MSG_DONTWAIT, &a, &alen);
    if (n < 0) {
        int e = nsn.lasterr();
        if (e == NSN_EWOULDBLOCK) return 0;
        set_err("receive failed", e);
        return -1;
    }
    if (n == 0) return 0;
    if (ip) *ip = a.addr;
    if (port) *port = a.port;
    return n;
}

uint16_t eb_udp_port(int h)
{
    struct nsn_sin a;
    int alen = sizeof a;
    if (!nsn.getsockname || nsn.getsockname(h, &a, &alen) < 0) return 0;
    return a.port;
}

uint32_t eb_udp_local_ip(void)
{
    uint32_t ip = 0;
    if (load() && nsn.ac_address && nsn.ac_address(&ip) >= 0) return ip;
    return 0;
}

struct nsn_hostent {            /* nsysnet's struct hostent (32-bit pointers) */
    char *name;
    char **aliases;
    int addrtype, length;
    char **addr_list;
};

int eb_udp_resolve(const char *name, uint32_t *ip)
{
    if (eb_udp_parse_ip(name, ip) == 0) return 0;
    if (!load()) return -1;
    if (!nsn.gethostbyname) { snprintf(err, sizeof err, "can't look up names here"); return -1; }
    const struct nsn_hostent *h = nsn.gethostbyname(name);
    if (!h || h->addrtype != NSN_AF_INET || h->length != 4 || !h->addr_list || !h->addr_list[0]) {
        snprintf(err, sizeof err, "no such name");
        return -1;
    }
    const uint8_t *b = (const uint8_t *)h->addr_list[0];
    *ip = (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
    return 0;
}

int eb_udp_resolve_all(const char *name, uint32_t *ips, int max)
{
    if (max < 1) return 0;
    if (eb_udp_parse_ip(name, ips) == 0) return 1;
    if (!load()) return 0;
    if (!nsn.gethostbyname) { snprintf(err, sizeof err, "can't look up names here"); return 0; }
    const struct nsn_hostent *h = nsn.gethostbyname(name);
    if (!h || h->addrtype != NSN_AF_INET || h->length != 4 || !h->addr_list || !h->addr_list[0]) {
        snprintf(err, sizeof err, "no such name");
        return 0;
    }
    int n = 0;
    for (int i = 0; n < max && h->addr_list[i] && i < 16; i++) {
        const uint8_t *b = (const uint8_t *)h->addr_list[i];
        ips[n++] = (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
    }
    return n;
}

/* TCP: nsysnet's select takes 32-bit masks (sockets below 32) */
struct nsn_tv { long sec, usec; };
int eb_tcp_open(uint32_t ip, uint16_t port)
{
    if (!load() || !nsn.connect || !nsn.send || !nsn.recv || !nsn.select) { snprintf(err, sizeof err, "no TCP here"); return -1; }
    int s = nsn.socket(NSN_AF_INET, NSN_SOCK_STREAM, NSN_IPPROTO_TCP);
    if (s < 0) { set_err("no socket", nsn.lasterr()); return -1; }
    if (s >= 32) { nsn.close(s); snprintf(err, sizeof err, "socket %d: too many in use", s); return -1; }
    int one = 1;
    nsn.setsockopt(s, NSN_SOL_SOCKET, NSN_SO_NONBLOCK, &one, sizeof one);
    struct nsn_sin a;
    memset(&a, 0, sizeof a);
    a.family = NSN_AF_INET;
    a.port = port;
    a.addr = ip;
    err[0] = 0;
    if (nsn.connect(s, &a, sizeof a) < 0) {       /* (under way: eb_tcp_ready says how it went) */
        int e = nsn.lasterr();
        if (e != NSN_EINPROGRESS && e != NSN_EWOULDBLOCK && e != NSN_EALREADY) set_err("connect said", e);   /* (logged if it fails) */
    }
    return s;
}

/* how a connection under way went: select says the socket is writable (or
 * has an exception), then the socket's own error says which */
int eb_tcp_ready(int h)
{
    if (h < 0 || h >= 32 || !nsn.ok) { snprintf(err, sizeof err, "no such socket (%d)", h); return -1; }
    uint32_t w = 1u << h, e = 1u << h;
    struct nsn_tv tv = { 0, 0 };
    int n = nsn.select(h + 1, NULL, &w, &e, &tv);
    if (n < 0) {
        int le = nsn.lasterr();
        if (le == NSN_EWOULDBLOCK || le == NSN_EINPROGRESS || le == NSN_EALREADY) return 0;   /* (not yet) */
        set_err("select failed", le);
        return -1;
    }
    int writable = (w & (1u << h)) != 0, broken = (e & (1u << h)) != 0;
    if (!writable && !broken) return 0;
    if (nsn.getsockopt) {
        int so = 0, len = sizeof so;
        if (nsn.getsockopt(h, NSN_SOL_SOCKET, NSN_SO_ERROR, &so, &len) == 0) {
            if (so == 0) return writable ? 1 : 0;
            if (so == NSN_EINPROGRESS || so == NSN_EALREADY || so == NSN_EWOULDBLOCK) return 0;
            set_err("connection failed", so);
            return -1;
        }
    }
    if (broken) { snprintf(err, sizeof err, "connection failed (no reason given)"); return -1; }
    return 1;
}

int eb_tcp_send(int h, const void *buf, int len)
{
    int n = nsn.send(h, buf, len, NSN_MSG_DONTWAIT);
    if (n < 0) {
        int e = nsn.lasterr();
        if (e == NSN_EWOULDBLOCK) return 0;
        set_err("send failed", e);
        return -1;
    }
    return n;
}

int eb_tcp_recv(int h, void *buf, int max)
{
    int n = nsn.recv(h, buf, max, NSN_MSG_DONTWAIT);
    if (n < 0) {
        int e = nsn.lasterr();
        if (e == NSN_EWOULDBLOCK) return 0;
        set_err("receive failed", e);
        return -2;
    }
    return n ? n : -1;
}

void eb_tcp_close(int h)
{
    if (h >= 0 && nsn.ok) nsn.close(h);
}

#else
/* ---- PC: Winsock or POSIX sockets ---------------------------------------- */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define BAD_SOCK INVALID_SOCKET
#define last_error() WSAGetLastError()
#define would_block(e) ((e) == WSAEWOULDBLOCK || (e) == WSAECONNRESET)
#define closesock closesocket
typedef int socklen_t_;
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock_t;
#define BAD_SOCK (-1)
#define last_error() errno
#define would_block(e) ((e) == EAGAIN || (e) == EWOULDBLOCK || (e) == ECONNREFUSED || (e) == EINTR)
#define closesock close
typedef socklen_t socklen_t_;
#endif

#define MAX_SOCKS 32
static sock_t socks[MAX_SOCKS];
static int used[MAX_SOCKS];

static int start(void)
{
#ifdef _WIN32
    static int done;
    if (!done) {
        WSADATA w;
        if (WSAStartup(MAKEWORD(2, 2), &w) != 0) { snprintf(err, sizeof err, "Winsock didn't start"); return 0; }
        done = 1;
    }
#endif
    return 1;
}

int eb_udp_available(void) { return start(); }

static void nonblocking(sock_t s)
{
#ifdef _WIN32
    u_long one = 1;
    ioctlsocket(s, FIONBIO, &one);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
}

int eb_udp_open(uint16_t port, int broadcast)
{
    if (!start()) return -1;
    int h = -1;
    for (int i = 0; i < MAX_SOCKS; i++) if (!used[i]) { h = i; break; }
    if (h < 0) { snprintf(err, sizeof err, "too many sockets"); return -1; }
    sock_t s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == BAD_SOCK) { set_err("socket failed", last_error()); return -1; }
    nonblocking(s);
    int one = 1;
    if (broadcast) setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&one, sizeof one);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (struct sockaddr *)&a, sizeof a) != 0) {
        set_err(port ? "port already in use" : "bind failed", last_error());
        closesock(s);
        return -1;
    }
    socks[h] = s;
    used[h] = 1;
    return h;
}

void eb_udp_close(int h)
{
    if (h < 0 || h >= MAX_SOCKS || !used[h]) return;
    closesock(socks[h]);
    used[h] = 0;
}

int eb_udp_send(int h, uint32_t ip, uint16_t port, const void *buf, int len)
{
    if (h < 0 || h >= MAX_SOCKS || !used[h]) return -1;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(ip);
    if (sendto(socks[h], (const char *)buf, len, 0, (struct sockaddr *)&a, sizeof a) < 0) {
        int e = last_error();
        if (would_block(e)) return 0;
        set_err("send failed", e);
        return -1;
    }
    return 0;
}

int eb_udp_recv(int h, void *buf, int max, uint32_t *ip, uint16_t *port)
{
    if (h < 0 || h >= MAX_SOCKS || !used[h]) return -1;
    for (;;) {
        struct sockaddr_in a;
        socklen_t_ alen = sizeof a;
        int n = (int)recvfrom(socks[h], (char *)buf, max, 0, (struct sockaddr *)&a, &alen);
        if (n < 0) {
            int e = last_error();
#ifdef _WIN32
            if (e == WSAECONNRESET) continue;    /* an earlier send got "port unreachable" */
#endif
            if (would_block(e)) return 0;
            set_err("receive failed", e);
            return -1;
        }
        if (n == 0) return 0;
        if (ip) *ip = ntohl(a.sin_addr.s_addr);
        if (port) *port = ntohs(a.sin_port);
        return n;
    }
}

uint16_t eb_udp_port(int h)
{
    if (h < 0 || h >= MAX_SOCKS || !used[h]) return 0;
    struct sockaddr_in a;
    socklen_t_ alen = sizeof a;
    if (getsockname(socks[h], (struct sockaddr *)&a, &alen) != 0) return 0;
    return ntohs(a.sin_port);
}

uint32_t eb_udp_local_ip(void)
{
    /* the address a packet to the internet would leave from (nothing is
     * sent: connect on a UDP socket only picks the route) */
    if (!start()) return 0;
    sock_t s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == BAD_SOCK) return 0;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(53);
    a.sin_addr.s_addr = htonl(0x08080808u);
    uint32_t ip = 0;
    if (connect(s, (struct sockaddr *)&a, sizeof a) == 0) {
        socklen_t_ alen = sizeof a;
        if (getsockname(s, (struct sockaddr *)&a, &alen) == 0) ip = ntohl(a.sin_addr.s_addr);
    }
    closesock(s);
    return ip;
}

int eb_udp_resolve(const char *name, uint32_t *ip)
{
    if (eb_udp_parse_ip(name, ip) == 0) return 0;
    if (!start()) return -1;
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(name, NULL, &hints, &res) != 0 || !res) {
        snprintf(err, sizeof err, "no such name");
        return -1;
    }
    *ip = ntohl(((const struct sockaddr_in *)res->ai_addr)->sin_addr.s_addr);
    freeaddrinfo(res);
    return 0;
}

int eb_udp_resolve_all(const char *name, uint32_t *ips, int max)
{
    if (max < 1) return 0;
    if (eb_udp_parse_ip(name, ips) == 0) return 1;
    if (!start()) return 0;
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(name, NULL, &hints, &res) != 0 || !res) {
        snprintf(err, sizeof err, "no such name");
        return 0;
    }
    int n = 0;
    for (struct addrinfo *ai = res; ai && n < max; ai = ai->ai_next) {
        uint32_t ip = ntohl(((const struct sockaddr_in *)ai->ai_addr)->sin_addr.s_addr);
        int dup = 0;
        for (int i = 0; i < n; i++) dup |= ips[i] == ip;
        if (!dup) ips[n++] = ip;
    }
    freeaddrinfo(res);
    return n;
}

/* TCP */
int eb_tcp_open(uint32_t ip, uint16_t port)
{
    if (!start()) return -1;
    int h = -1;
    for (int i = 0; i < MAX_SOCKS; i++) if (!used[i]) { h = i; break; }
    if (h < 0) { snprintf(err, sizeof err, "too many sockets"); return -1; }
    sock_t s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == BAD_SOCK) { set_err("socket failed", last_error()); return -1; }
    nonblocking(s);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(ip);
    connect(s, (struct sockaddr *)&a, sizeof a);   /* (under way: eb_tcp_ready says how it went) */
    socks[h] = s;
    used[h] = 1;
    return h;
}

int eb_tcp_ready(int h)
{
    if (h < 0 || h >= MAX_SOCKS || !used[h]) return -1;
    fd_set w, e;
    FD_ZERO(&w); FD_ZERO(&e);
    FD_SET(socks[h], &w); FD_SET(socks[h], &e);
    struct timeval tv = { 0, 0 };
    int n = select((int)socks[h] + 1, NULL, &w, &e, &tv);
    if (n < 0) { set_err("select failed", last_error()); return -1; }
    int writable = FD_ISSET(socks[h], &w) != 0, broken = FD_ISSET(socks[h], &e) != 0;
    if (!writable && !broken) return 0;
    int so = 0;
    socklen_t_ len = sizeof so;
    if (getsockopt(socks[h], SOL_SOCKET, SO_ERROR, (char *)&so, &len) == 0 && so) { set_err("connection failed", so); return -1; }
    if (broken) { snprintf(err, sizeof err, "connection failed"); return -1; }
    return 1;
}

int eb_tcp_send(int h, const void *buf, int len)
{
    if (h < 0 || h >= MAX_SOCKS || !used[h]) return -1;
    int n = (int)send(socks[h], (const char *)buf, len, 0);
    if (n < 0) {
        int e = last_error();
#ifdef _WIN32
        if (e == WSAEWOULDBLOCK) return 0;
#else
        if (e == EAGAIN || e == EWOULDBLOCK || e == EINTR) return 0;
#endif
        set_err("send failed", e);
        return -1;
    }
    return n;
}

int eb_tcp_recv(int h, void *buf, int max)
{
    if (h < 0 || h >= MAX_SOCKS || !used[h]) return -2;
    int n = (int)recv(socks[h], (char *)buf, max, 0);
    if (n < 0) {
        int e = last_error();
#ifdef _WIN32
        if (e == WSAEWOULDBLOCK) return 0;
#else
        if (e == EAGAIN || e == EWOULDBLOCK || e == EINTR) return 0;
#endif
        set_err("receive failed", e);
        return -2;
    }
    return n ? n : -1;
}

void eb_tcp_close(int h)
{
    if (h < 0 || h >= MAX_SOCKS || !used[h]) return;
    closesock(socks[h]);
    used[h] = 0;
}
#endif
