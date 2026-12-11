/* The PC game's plain-HTTP helper (common/net_plain.c): splitting addresses,
 * reading answers (plain, sized and chunked), and one real request and
 * answer over this computer's own network (127.0.0.1). */
#include "net.h"
#include "net_plain.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static int server_sock = -1, server_port;
static char got_request[2048];
static const char *answer;

static int serve_once(void *u)
{
    (void)u;
    int c = (int)accept(server_sock, NULL, NULL);
    if (c < 0) return 0;
    int n = 0, k;
    while (n < (int)sizeof got_request - 1 && (k = (int)recv(c, got_request + n, (int)sizeof got_request - 1 - n, 0)) > 0) {
        n += k;
        got_request[n] = 0;
        const char *e = strstr(got_request, "\r\n\r\n");
        const char *cl = strstr(got_request, "Content-Length: ");
        if (e && (!cl || (int)(e + 4 - got_request) + atoi(cl + 16) <= n)) break;
    }
    send(c, answer, (int)strlen(answer), 0);
#ifdef _WIN32
    closesocket(c);
#else
    close(c);
#endif
    return 0;
}

static int listen_local(void)
{
#ifdef _WIN32
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
#endif
    server_sock = (int)socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(0x7F000001);
    if (bind(server_sock, (struct sockaddr *)&a, sizeof a) != 0 || listen(server_sock, 2) != 0) return -1;
    socklen_t l = sizeof a;
    getsockname(server_sock, (struct sockaddr *)&a, &l);
    server_port = ntohs(a.sin_port);
    return 0;
}

static int wait_done(eb_net_info_t *n)
{
    for (int i = 0; i < 500; i++) {
        eb_net_poll(n);
        if (n->state != EB_NET_BUSY) return n->state;
        SDL_Delay(10);
    }
    return -1;
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    char host[64], port[8], path[128], body[256];
    long st;

    CHECK(eb_net_plain_split("http://eb-lobby.example.dev/list?version=0.9.9", host, sizeof host, port, sizeof port, path, sizeof path));
    CHECK(!strcmp(host, "eb-lobby.example.dev") && !strcmp(port, "80") && !strcmp(path, "/list?version=0.9.9"));
    CHECK(eb_net_plain_split("http://192.0.2.5:8080", host, sizeof host, port, sizeof port, path, sizeof path));
    CHECK(!strcmp(host, "192.0.2.5") && !strcmp(port, "8080") && !strcmp(path, "/"));
    CHECK(!eb_net_plain_split("https://example.com/", host, sizeof host, port, sizeof port, path, sizeof path));
    CHECK(!eb_net_plain_split("http:///x", host, sizeof host, port, sizeof port, path, sizeof path));

    const char *plain = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n\r\n{\"games\":[]}";
    CHECK(eb_net_plain_parse(plain, strlen(plain), &st, body, sizeof body) == 12 && st == 200 && !strcmp(body, "{\"games\":[]}"));
    const char *sized = "HTTP/1.1 200 OK\r\ncontent-length: 4\r\n\r\nabcdEXTRA";
    CHECK(eb_net_plain_parse(sized, strlen(sized), &st, body, sizeof body) == 4 && !strcmp(body, "abcd"));
    const char *chunked = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\n{\"ok\"\r\nB;x=1\r\n:true,\"a\":1\r\n1\r\n}\r\n0\r\n\r\n";
    CHECK(eb_net_plain_parse(chunked, strlen(chunked), &st, body, sizeof body) == 17 && !strcmp(body, "{\"ok\":true,\"a\":1}"));
    const char *cut = "HTTP/1.1 200 OK\r\nContent-Length: 50\r\n\r\nshort";
    CHECK(eb_net_plain_parse(cut, strlen(cut), &st, body, sizeof body) == -1);
    const char *moved = "HTTP/1.1 301 Moved Permanently\r\nLocation: https://x/\r\nContent-Length: 0\r\n\r\n";
    CHECK(eb_net_plain_parse(moved, strlen(moved), &st, body, sizeof body) == 0 && st == 301);
    CHECK(eb_net_plain_parse("garbage", 7, &st, body, sizeof body) == -1);

    /* https:// and downloads to a file are refused at once */
    CHECK(eb_net_begin("https://example.com/", NULL, NULL, "t") == -1);
    CHECK(eb_net_begin("http://example.com/", "file.bin", NULL, "t") == -1);

    if (SDL_Init(0) != 0 || listen_local() != 0) { printf("test_net_plain: no local network, round trip skipped\n"); }
    else {
        char url[64];
        eb_net_info_t n;
        /* a POST, like a host's heartbeat: the request as sent, the answer as read */
        answer = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 39\r\n\r\n{\"ok\":true,\"ip\":\"127.0.0.1\",\"id\":\"abc\"}";
        SDL_Thread *t = SDL_CreateThread(serve_once, "server", NULL);
        snprintf(url, sizeof url, "http://127.0.0.1:%d/register", server_port);
        CHECK(eb_net_post(url, "{\"name\":\"x\"}", 12, "application/json", NULL, "EB-test") == 0);
        CHECK(eb_net_begin(url, NULL, NULL, "busy") == -1);             /* one at a time */
        CHECK(wait_done(&n) == EB_NET_DONE);
        SDL_WaitThread(t, NULL);
        CHECK(n.http_code == 200 && !strcmp(n.data, "{\"ok\":true,\"ip\":\"127.0.0.1\",\"id\":\"abc\"}"));
        CHECK(strstr(got_request, "POST /register HTTP/1.0\r\n") == got_request);
        CHECK(strstr(got_request, "Content-Length: 12\r\n") && strstr(got_request, "User-Agent: EB-test\r\n"));
        CHECK(strstr(got_request, "\r\n\r\n{\"name\":\"x\"}") != NULL);
        /* a GET answered in chunks */
        answer = chunked;
        t = SDL_CreateThread(serve_once, "server", NULL);
        snprintf(url, sizeof url, "http://127.0.0.1:%d/list", server_port);
        CHECK(eb_net_begin(url, NULL, NULL, "EB-test") == 0);
        CHECK(wait_done(&n) == EB_NET_DONE && !strcmp(n.data, "{\"ok\":true,\"a\":1}"));
        SDL_WaitThread(t, NULL);
        CHECK(strstr(got_request, "GET /list HTTP/1.0\r\n") == got_request);
        /* an error status fails, with the status in the message */
        answer = "HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\n\r\n";
        t = SDL_CreateThread(serve_once, "server", NULL);
        CHECK(eb_net_begin(url, NULL, NULL, "EB-test") == 0);
        CHECK(wait_done(&n) == EB_NET_FAILED && strstr(n.error, "503"));
        SDL_WaitThread(t, NULL);
        /* nobody there: fails, doesn't hang */
        snprintf(url, sizeof url, "http://127.0.0.1:1/list");
        CHECK(eb_net_begin(url, NULL, NULL, "EB-test") == 0);
        CHECK(wait_done(&n) == EB_NET_FAILED);
        eb_net_shutdown();
    }
    printf(fails ? "test_net_plain: %d failed\n" : "test_net_plain: all passed\n", fails);
    return fails != 0;
}
