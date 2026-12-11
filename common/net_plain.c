/* See net.h. The PC game's stand-in for the network helper: plain HTTP only
 * (http:// addresses), answers kept in memory, one request at a time on a
 * thread. Enough for the online game list (common/lobby.h), which is plain
 * HTTP; downloads to a file and https:// are refused (the PC updater isn't
 * built on this). */
#include "net.h"
#include "net_plain.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define BAD_SOCK INVALID_SOCKET
#define closesock closesocket
#else
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int sock_t;
#define BAD_SOCK (-1)
#define closesock close
#endif

#define CONNECT_SECONDS 10
#define IO_SECONDS      15

static struct {
    char host[128], port[8], path[256], ua[64], content_type[64];
    char *post;
    size_t post_len;
    volatile int state;
    volatile long http_code;
    volatile size_t bytes;
    char error[96];
    volatile int abort;
    volatile sock_t sock;
} job = { .state = EB_NET_IDLE, .sock = BAD_SOCK };

static char mem[EB_NET_MEM_MAX + 1];
static char raw[EB_NET_MEM_MAX + 8192];     /* the whole answer: headers and body */
static SDL_Thread *thread;

static void fail(const char *msg)
{
    snprintf(job.error, sizeof job.error, "%s", msg);
    job.state = EB_NET_FAILED;
}

/* "http://host[:port]/path" -> its parts; 0 if it isn't a plain http address */
int eb_net_plain_split(const char *url, char *host, size_t hcap, char *port, size_t pcap, char *path, size_t pathcap)
{
    if (strncmp(url, "http://", 7) != 0) return 0;
    const char *h = url + 7, *e = h;
    while (*e && *e != '/' && *e != ':' && *e != '?') e++;
    if (e == h || (size_t)(e - h) >= hcap) return 0;
    memcpy(host, h, (size_t)(e - h));
    host[e - h] = 0;
    snprintf(port, pcap, "80");
    if (*e == ':') {
        const char *p = ++e;
        while (*e >= '0' && *e <= '9') e++;
        if (e == p || (size_t)(e - p) >= pcap) return 0;
        memcpy(port, p, (size_t)(e - p));
        port[e - p] = 0;
    }
    if (*e == '?') snprintf(path, pathcap, "/%s", e);
    else snprintf(path, pathcap, "%s", *e ? e : "/");
    return 1;
}

static int ieq_prefix(const char *s, const char *word)
{
    for (; *word; s++, word++)
        if (tolower((unsigned char)*s) != tolower((unsigned char)*word)) return 0;
    return 1;
}

/* An answer as received -> its status and body (into out, NUL-terminated).
 * Handles Content-Length and chunked bodies. Returns the body's length, or
 * -1 if the answer is cut short or not HTTP. */
long eb_net_plain_parse(const char *in, size_t n, long *status, char *out, size_t cap)
{
    *status = 0;
    if (n < 12 || strncmp(in, "HTTP/1.", 7) != 0) return -1;
    *status = strtol(in + 9, NULL, 10);
    const char *end = NULL;
    for (size_t i = 0; i + 3 < n; i++)
        if (in[i] == '\r' && in[i + 1] == '\n' && in[i + 2] == '\r' && in[i + 3] == '\n') { end = in + i + 4; break; }
    if (!end) return -1;
    int chunked = 0;
    long length = -1;
    for (const char *l = strstr(in, "\r\n"); l && l + 2 < end; l = strstr(l + 2, "\r\n")) {
        const char *h = l + 2;
        if (ieq_prefix(h, "transfer-encoding:")) {
            const char *v = h + 18;
            while (*v == ' ') v++;
            if (ieq_prefix(v, "chunked")) chunked = 1;
        } else if (ieq_prefix(h, "content-length:")) length = strtol(h + 15, NULL, 10);
    }
    const char *b = end, *stop = in + n;
    size_t got = 0;
    if (chunked) {
        for (;;) {
            char *after;
            long k = strtol(b, &after, 16);
            if (after == b || k < 0) return -1;
            const char *data = strstr(after, "\r\n");
            if (!data || data >= stop) return -1;
            data += 2;
            if (k == 0) break;
            if (data + k > stop || got + (size_t)k >= cap) return -1;
            memcpy(out + got, data, (size_t)k);
            got += (size_t)k;
            b = data + k;
            if (b + 2 > stop) return -1;
            b += 2;                                  /* the chunk's closing \r\n */
        }
    } else {
        size_t k = (size_t)(stop - b);
        if (length >= 0) {
            if ((size_t)length > k) return -1;      /* cut short */
            k = (size_t)length;
        }
        if (k >= cap) return -1;
        memcpy(out, b, k);
        got = k;
    }
    out[got] = 0;
    return (long)got;
}

static void set_timeouts(sock_t s)
{
#ifdef _WIN32
    DWORD ms = IO_SECONDS * 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&ms, sizeof ms);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&ms, sizeof ms);
#else
    struct timeval tv = { IO_SECONDS, 0 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
}

static void set_blocking(sock_t s, int on)
{
#ifdef _WIN32
    u_long nb = on ? 0 : 1;
    ioctlsocket(s, FIONBIO, &nb);
#else
    int f = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, on ? (f & ~O_NONBLOCK) : (f | O_NONBLOCK));
#endif
}

/* connect within CONNECT_SECONDS */
static int connect_timed(sock_t s, const struct sockaddr *a, int alen)
{
    set_blocking(s, 0);
    int r = connect(s, a, alen);
    if (r != 0) {
#ifdef _WIN32
        if (WSAGetLastError() != WSAEWOULDBLOCK) return -1;
#else
        if (errno != EINPROGRESS) return -1;
#endif
        fd_set w, x;
        FD_ZERO(&w); FD_SET(s, &w);
        FD_ZERO(&x); FD_SET(s, &x);
        struct timeval tv = { CONNECT_SECONDS, 0 };
        if (select((int)s + 1, NULL, &w, &x, &tv) <= 0 || FD_ISSET(s, &x)) return -1;
        int e = 0;
        socklen_t el = sizeof e;
        if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&e, &el) != 0 || e != 0) return -1;
    }
    set_blocking(s, 1);
    return 0;
}

static void run(void)
{
#ifdef _WIN32
    static int wsa;
    if (!wsa) {
        WSADATA w;
        if (WSAStartup(MAKEWORD(2, 2), &w) != 0) { fail("Network library failed to start"); return; }
        wsa = 1;
    }
#endif
    struct addrinfo hints, *res = NULL, *ai;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(job.host, job.port, &hints, &res) != 0 || !res) { fail("Couldn't find the server (no internet?)"); return; }
    sock_t s = BAD_SOCK;
    for (ai = res; ai && !job.abort; ai = ai->ai_next) {
        s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (s == BAD_SOCK) continue;
        if (connect_timed(s, ai->ai_addr, (int)ai->ai_addrlen) == 0) break;
        closesock(s);
        s = BAD_SOCK;
    }
    freeaddrinfo(res);
    if (s == BAD_SOCK) { fail("Couldn't connect to the server"); return; }
    job.sock = s;
    set_timeouts(s);

    char head[768];
    int hl;
    int default_port = strcmp(job.port, "80") == 0;
    if (job.post)
        hl = snprintf(head, sizeof head, "POST %s HTTP/1.0\r\nHost: %s%s%s\r\nUser-Agent: %s\r\nAccept: */*\r\n"
                      "Content-Type: %s\r\nContent-Length: %lu\r\nConnection: close\r\n\r\n",
                      job.path, job.host, default_port ? "" : ":", default_port ? "" : job.port, job.ua,
                      job.content_type, (unsigned long)job.post_len);
    else
        hl = snprintf(head, sizeof head, "GET %s HTTP/1.0\r\nHost: %s%s%s\r\nUser-Agent: %s\r\nAccept: */*\r\nConnection: close\r\n\r\n",
                      job.path, job.host, default_port ? "" : ":", default_port ? "" : job.port, job.ua);
    int ok = hl > 0 && hl < (int)sizeof head;
    for (int sent = 0; ok && sent < hl; ) {
        int k = (int)send(s, head + sent, hl - sent, 0);
        if (k <= 0) ok = 0; else sent += k;
    }
    for (size_t sent = 0; ok && job.post && sent < job.post_len; ) {
        int k = (int)send(s, job.post + sent, (int)(job.post_len - sent), 0);
        if (k <= 0) ok = 0; else sent += (size_t)k;
    }
    size_t n = 0;
    while (ok && !job.abort && n < sizeof raw - 1) {
        int k = (int)recv(s, raw + n, (int)(sizeof raw - 1 - n), 0);
        if (k < 0) ok = 0;
        if (k <= 0) break;
        n += (size_t)k;
    }
    job.sock = BAD_SOCK;
    closesock(s);
    if (job.abort) { fail("Stopped"); return; }
    if (!ok && n == 0) { fail("The server didn't answer"); return; }
    raw[n] = 0;
    long status = 0;
    long len = eb_net_plain_parse(raw, n, &status, mem, sizeof mem);
    job.http_code = status;
    if (len < 0) { mem[0] = 0; fail(status ? "The answer was cut short" : "Not a web server's answer"); return; }
    if (status < 200 || status > 299) {
        char m[64];
        snprintf(m, sizeof m, "The server answered %ld", status);
        fail(m);
        return;
    }
    job.bytes = (size_t)len;
    job.state = EB_NET_DONE;
}

static int thread_main(void *u) { (void)u; run(); return 0; }

static int start(const char *url, const char *path, const char *user_agent,
                 const char *body, size_t len, const char *content_type)
{
    if (job.state == EB_NET_BUSY) return -1;
    if (thread) { SDL_WaitThread(thread, NULL); thread = NULL; }
    if (path) return -1;                               /* memory answers only */
    if (!eb_net_plain_split(url, job.host, sizeof job.host, job.port, sizeof job.port, job.path, sizeof job.path))
        return -1;                                     /* plain http:// only */
    free(job.post);
    job.post = NULL;
    job.post_len = 0;
    if (body) {
        job.post = malloc(len + 1);
        if (!job.post) return -1;
        memcpy(job.post, body, len);
        job.post[len] = 0;
        job.post_len = len;
        snprintf(job.content_type, sizeof job.content_type, "%s", content_type ? content_type : "application/json");
    }
    snprintf(job.ua, sizeof job.ua, "%s", user_agent ? user_agent : "EarthBound-Enhanced");
    job.http_code = 0;
    job.bytes = 0;
    job.error[0] = 0;
    job.abort = 0;
    mem[0] = 0;
    job.state = EB_NET_BUSY;
    thread = SDL_CreateThread(thread_main, "eb-net", NULL);
    if (!thread) { fail("Couldn't start the network thread"); return -1; }
    return 0;
}

int eb_net_begin(const char *url, const char *path, const char *ca_file, const char *user_agent)
{
    (void)ca_file;
    return start(url, path, user_agent, NULL, 0, NULL);
}

int eb_net_post(const char *url, const char *body, size_t len, const char *content_type,
                const char *ca_file, const char *user_agent)
{
    (void)ca_file;
    return start(url, NULL, user_agent, body, len, content_type);
}

void eb_net_shutdown(void)
{
    job.abort = 1;
    sock_t s = job.sock;
    if (s != BAD_SOCK) shutdown(s, 2);                 /* wakes a waiting receive */
    if (thread) { SDL_WaitThread(thread, NULL); thread = NULL; }
}

void eb_net_poll(eb_net_info_t *out)
{
    out->state = job.state;
    out->progress = job.state == EB_NET_DONE ? 100 : 0;
    out->http_code = job.http_code;
    out->bytes = job.bytes;
    out->data = mem;
    snprintf(out->error, sizeof out->error, "%s", job.state == EB_NET_FAILED ? job.error : "");
}
