/* The internet relay's pieces (WebSocket frames, room codes, the request),
 * and, with EB_RELAY_TEST=host:port (a stand-in relay, or the real one), a
 * whole game through it: a host and two players who only meet there. */
#include "relay.h"
#include "netplay.h"
#include "udp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
static void nap(void) { Sleep(5); }
#else
#include <unistd.h>
static void nap(void) { usleep(5000); }
#endif

static int fails;
#define CHECK(c, ...) do { if (c) printf("ok   " __VA_ARGS__), printf("\n"); else { printf("FAIL " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint32_t ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

static void pieces(void)
{
    char c[8];
    CHECK(eb_relay_is_code("k7q2px", c) && !strcmp(c, "K7Q2PX"), "a code, made upper case");
    CHECK(!eb_relay_is_code("123456", c) && !eb_relay_is_code("ABC12", c) && !eb_relay_is_code("ABC1234", c)
          && !eb_relay_is_code("AB-123", c) && !eb_relay_is_code("", c), "not codes");
    char req[384];
    CHECK(eb_ws_request(req, sizeof req, "eb-relay.example.workers.dev", "/join/K7Q2PX", "dGhlIHNhbXBsZSBub25jZQ==") > 0
          && strstr(req, "GET /join/K7Q2PX HTTP/1.1\r\n") == req && strstr(req, "Upgrade: websocket\r\n")
          && strstr(req, "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n") && strstr(req, "\r\n\r\n"), "the request");
    /* a frame this end makes is masked; taken apart again it gives the same */
    uint8_t data[300], f[400];
    for (int i = 0; i < 300; i++) data[i] = (uint8_t)(i * 7);
    for (int len = 0; len <= 300; len += 50) {
        int n = eb_ws_frame(f, sizeof f, 2, data, len, 0x12345678u);
        int op, fin, l;
        uint8_t *p;
        CHECK(n > 0 && (f[1] & 0x80) && eb_ws_parse(f, n, &op, &fin, &p, &l) == n && op == 2 && fin && l == len
              && !memcmp(p, data, (size_t)len), "a frame of %d", len);
        if (n > 1) { int k = eb_ws_parse(f, n - 1, &op, &fin, &p, &l); CHECK(k == 0, "not all here yet: wait (%d)", len); }
    }
    /* the relay's own (unmasked) frames */
    uint8_t s[] = { 0x81, 4, 'r', 'o', 'o', 'm', 0x82, 2, 1, 2 };
    int op, fin, l;
    uint8_t *p;
    int k = eb_ws_parse(s, sizeof s, &op, &fin, &p, &l);
    CHECK(k == 6 && op == 1 && l == 4 && !memcmp(p, "room", 4), "text from the relay");
    k = eb_ws_parse(s + 6, 4, &op, &fin, &p, &l);
    CHECK(k == 4 && op == 2 && l == 2 && p[0] == 1, "binary from the relay");
    uint8_t bad[] = { 0xC2, 0 };
    CHECK(eb_ws_parse(bad, 2, &op, &fin, &p, &l) == -1, "an extension bit: refused");
}

static int run(np_t **all, int n, int msecs, uint32_t *now)
{
    uint32_t end = ms() + (uint32_t)msecs;
    while ((int32_t)(ms() - end) < 0) {
        *now = ms();
        for (int i = 0; i < n; i++) np_tick(all[i], *now);
        nap();
    }
    return 0;
}

static void game(const char *where)
{
    char name[128];
    snprintf(name, sizeof name, "%s", where);
    char *colon = strrchr(name, ':');
    int port = 80;
    if (colon) { *colon = 0; port = atoi(colon + 1); }
    uint32_t ip;
    if (eb_udp_resolve(name, &ip) != 0) { printf("FAIL can't find %s\n", name); fails++; return; }
    const char *host_name = strcmp(name, "127.0.0.1") ? name : EB_RELAY_NAME;
    uint32_t now = ms();
    eb_relay_t *rh = eb_relay_create(), *ra = eb_relay_create(), *rb = eb_relay_create();
    np_t *host = np_create("0.9.14"), *ann = np_create("0.9.14"), *bob = np_create("0.9.14");
    np_t *all[] = { host, ann, bob };
    np_set_platform(host, "Wii U"); np_set_platform(ann, "Windows"); np_set_platform(bob, "Linux");
    CHECK(np_host(host, (uint16_t)(42000 + rand() % 2000), "Ness", "Relay run", 4) == 0, "hosting");
    np_set_relay(host, rh);
    CHECK(eb_relay_host(rh, ip, (uint16_t)port, host_name, now) == 0, "the room asked for");
    for (int i = 0; i < 400 && eb_relay_state(rh) != EB_RELAY_OPEN && eb_relay_state(rh) != EB_RELAY_FAILED; i++) run(all, 1, 10, &now);
    CHECK(eb_relay_state(rh) == EB_RELAY_OPEN && strlen(eb_relay_code(rh)) == 6, "the room is open: %s (%s)", eb_relay_code(rh), eb_relay_error(rh));
    const char *code = eb_relay_code(rh);
    run(all, 3, 20, &now);                                 /* (everyone's clock started) */
    np_set_relay(ann, ra);
    CHECK(eb_relay_join(ra, ip, (uint16_t)port, host_name, code, now) == 0, "ann asks for the room");
    CHECK(np_join(ann, NP_RELAY_IP(0), NP_RELAY_PORT, "Ann") == 0, "ann joins through the relay");
    run(all, 2, 3000, &now);
    CHECK(np_state(ann) == NP_CONNECTED, "ann is in: %s", np_status(ann));
    np_set_relay(bob, rb);
    eb_relay_join(rb, ip, (uint16_t)port, host_name, code, now);
    np_join(bob, NP_RELAY_IP(0), NP_RELAY_PORT, "Bob");
    run(all, 3, 3000, &now);
    CHECK(np_state(bob) == NP_CONNECTED, "bob is in: %s", np_status(bob));
    np_player_t pl[NP_MAX_PLAYERS];
    CHECK(np_players(bob, pl, NP_MAX_PLAYERS) == 3, "bob sees three players");
    /* chat both ways, and where everyone is */
    np_chat(ann, "Hi from Ann!");
    np_presence_t pr = { 1234, 567, 1, 3, 2, NP_PF_SHOWN, 0 };
    np_set_presence(bob, &pr);
    run(all, 3, 1500, &now);
    np_chat_t c;
    int heard = 0, joined = 0;
    while (np_chat_next(bob, &c)) { if (strstr(c.text, "Hi from Ann!")) heard = 1; }
    int note = 0;
    while (np_chat_next(host, &c)) {
        if (strstr(c.text, "from Windows")) joined = 1;
        if (strstr(c.text, "(to you) Bob") && strstr(c.text, "through your relay room")) note = 1;
    }
    CHECK(note, "the host was told bob came in through the relay room");
    CHECK(heard, "bob hears ann");
    CHECK(joined, "the host was told ann plays on Windows");
    int seen = 0;
    int n = np_players(ann, pl, NP_MAX_PLAYERS);
    for (int i = 0; i < n; i++) if (!strcmp(pl[i].name, "Bob") && pl[i].has_presence && pl[i].presence.x == 1234) seen = 1;
    CHECK(seen, "ann sees where bob is");
    /* bob leaves the room: the host lets him go at once */
    eb_relay_close(rb);
    np_set_relay(bob, NULL);
    run(all, 2, 1500, &now);
    CHECK(np_players(host, pl, NP_MAX_PLAYERS) == 2, "bob gone (%d left)", np_players(host, pl, NP_MAX_PLAYERS));
    /* a code no one has */
    eb_relay_t *rc = eb_relay_create();
    eb_relay_join(rc, ip, (uint16_t)port, host_name, "ZZZZZ9", now);
    for (int i = 0; i < 300 && eb_relay_state(rc) == EB_RELAY_CONNECTING; i++) { eb_relay_tick(rc, ms()); nap(); }
    CHECK(eb_relay_state(rc) == EB_RELAY_FAILED && !strcmp(eb_relay_error(rc), "no game with that code"), "no such room: %s", eb_relay_error(rc));
    /* the host goes: ann is told */
    np_leave(host);
    eb_relay_close(rh);
    run(all, 2, 2000, &now);
    CHECK(np_state(ann) == NP_FAILED, "ann: %s", np_status(ann));
    for (int i = 0; i < 3; i++) np_destroy(all[i]);
    eb_relay_destroy(rh); eb_relay_destroy(ra); eb_relay_destroy(rb); eb_relay_destroy(rc);
}

int main(void)
{
    srand((unsigned)time(NULL));
    pieces();
    const char *where = getenv("EB_RELAY_TEST");
    if (where && *where) {
        if (!eb_udp_available()) printf("no sockets here: the game part skipped\n");
        else game(where);
    } else printf("(no EB_RELAY_TEST: the game through a relay skipped)\n");
    printf(fails ? "test_relay: %d failed\n" : "test_relay: all passed\n", fails);
    return fails != 0;
}
