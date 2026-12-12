/* Online sessions over localhost: a host and players in one process, with
 * the clock passed in, so timeouts take no real time. */
#include "netplay.h"
#include "udp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#define getpid() ((int)GetCurrentProcessId())
#else
#include <unistd.h>
#endif

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const uint32_t LOCAL = 0x7F000001u;
static uint32_t now = 1000;
static uint16_t port;

/* chat lines a player received, gathered every frame as the game does */
static np_t *collect_from;
static char collected[16384];

static void run(np_t **all, int n, int ms)
{
    for (int t = 0; t < ms; t += 16) {
        now += 16;
        for (int i = 0; i < n; i++) if (all[i]) np_tick(all[i], now);
        np_chat_t c;
        while (collect_from && np_chat_next(collect_from, &c)) {
            strncat(collected, c.text, sizeof collected - strlen(collected) - 2);
            strcat(collected, "|");
        }
    }
}

static int find_player(np_t *np, const char *name, np_player_t *out)
{
    np_player_t p[NP_MAX_PLAYERS];
    int n = np_players(np, p, NP_MAX_PLAYERS);
    for (int i = 0; i < n; i++) if (!strcmp(p[i].name, name)) { if (out) *out = p[i]; return 1; }
    return 0;
}

/* collect the chat log into one string */
static void drain(np_t *np, char *out, int max)
{
    np_chat_t c;
    out[0] = 0;
    while (np_chat_next(np, &c)) {
        strncat(out, c.text, max - strlen(out) - 2);
        strncat(out, "|", max - strlen(out) - 1);
    }
}

static void test_basic(void)
{
    np_t *host = np_create("0.8.0"), *ann = np_create("0.8.0"), *bob = np_create("0.8.0");
    np_t *all[] = { host, ann, bob };
    char log[4096];
    CHECK(np_host(host, port, "Host", "Onett run", 4) == 0, "host: %s", np_status(host));
    CHECK(np_join(ann, LOCAL, port, "Ann") == 0, "join");
    run(all, 3, 300);
    CHECK(np_state(ann) == NP_CONNECTED, "ann connected: %s", np_status(ann));
    CHECK(np_join(bob, LOCAL, port, "B\xc3\xb6" "b\x01") == 0, "join");
    run(all, 3, 300);
    CHECK(np_state(bob) == NP_CONNECTED, "bob connected");
    CHECK(np_my_id(ann) == 1 && np_my_id(bob) == 2, "ids %d %d", np_my_id(ann), np_my_id(bob));
    CHECK(find_player(bob, "Host", NULL) && find_player(bob, "Ann", NULL) && find_player(bob, "B?b?", NULL), "bob's list (names cleaned)");
    CHECK(find_player(ann, "B?b?", NULL), "ann learns of bob");
    drain(ann, log, sizeof log);
    CHECK(strstr(log, "B?b? joined the game.") && !strstr(log, "Host joined"), "ann's log: %s", log);
    drain(host, log, sizeof log);
    CHECK(strstr(log, "Ann joined the game.") && strstr(log, "B?b? joined the game."), "host's log: %s", log);

    /* presence: ann walks, everyone sees it; the host's own too */
    np_presence_t p = { 1234, 567, 1, 3, 2, NP_PF_SHOWN, 0 };
    np_set_presence(ann, &p);
    np_presence_t hp = { 10, 20, 1, 0, 0, NP_PF_SHOWN, 0 };
    np_set_presence(host, &hp);
    run(all, 3, 200);
    np_player_t got;
    CHECK(find_player(bob, "Ann", &got) && got.has_presence && got.presence.x == 1234 && got.presence.y == 567 && got.presence.dir == 3,
          "bob sees ann at %u,%u", got.presence.x, got.presence.y);
    CHECK(find_player(host, "Ann", &got) && got.presence.x == 1234, "host sees ann");
    CHECK(find_player(ann, "Host", &got) && got.presence.x == 10 && got.presence.y == 20, "ann sees the host");
    p.x = 1240;
    np_set_presence(ann, &p);
    run(all, 3, 200);
    CHECK(find_player(bob, "Ann", &got) && got.presence.x == 1240, "ann moved: %u", got.presence.x);
    np_set_presence(ann, NULL);
    run(all, 3, 200);
    CHECK(find_player(bob, "Ann", &got) && !(got.presence.flags & NP_PF_SHOWN), "ann hidden");
    CHECK(find_player(ann, "Ann", &got) && got.ping_ms < 1000 && got.is_you, "ann's ping %u", got.ping_ms);

    /* chat */
    CHECK(np_chat(bob, "  hello   ") == 0, "chat");
    CHECK(np_chat(bob, "   ") != 0, "empty line refused");
    run(all, 3, 200);
    drain(ann, log, sizeof log);
    CHECK(!strcmp(log, "B?b?: hello|"), "ann's log: %s", log);
    drain(host, log, sizeof log);
    CHECK(!strcmp(log, "B?b?: hello|"), "host's log: %s", log);
    drain(bob, log, sizeof log);
    CHECK(strstr(log, "B?b?: hello|") != NULL, "bob sees his own line: %s", log);
    np_chat(host, "welcome");
    run(all, 3, 200);
    drain(ann, log, sizeof log);
    CHECK(!strcmp(log, "Host: welcome|"), "host's line: %s", log);

    /* leaving */
    np_leave(ann);
    run(all, 3, 200);
    drain(bob, log, sizeof log);
    CHECK(strstr(log, "Ann left the game.") != NULL, "bob: %s", log);
    CHECK(!find_player(host, "Ann", NULL) && !find_player(bob, "Ann", NULL), "ann gone");
    CHECK(np_state(ann) == NP_OFFLINE, "ann offline");

    /* the host closes */
    np_leave(host);
    run(all, 3, 200);
    CHECK(np_state(bob) == NP_FAILED && strstr(np_status(bob), "closed"), "bob: %s", np_status(bob));
    np_destroy(host); np_destroy(ann); np_destroy(bob);
}

static void test_refusals(void)
{
    np_t *host = np_create("0.8.0"), *old = np_create("0.7.7"), *a = np_create("0.8.0"), *b = np_create("0.8.0");
    np_t *all[] = { host, old, a, b };
    np_host(host, port, "Host", "", 2);
    np_join(old, LOCAL, port, "Old");
    run(all, 4, 300);
    CHECK(np_state(old) == NP_FAILED && strstr(np_status(old), "version 0.8.0"), "old: %s", np_status(old));
    np_join(a, LOCAL, port, "A");
    run(all, 4, 300);
    CHECK(np_state(a) == NP_CONNECTED, "a in");
    np_join(b, LOCAL, port, "B");
    run(all, 4, 300);
    CHECK(np_state(b) == NP_FAILED && strstr(np_status(b), "full"), "b: %s", np_status(b));

    /* the host goes quiet: the joiner gives up after the timeout */
    np_t *only_a[] = { a };
    run(only_a, 1, 9000);
    CHECK(np_state(a) == NP_FAILED && strstr(np_status(a), "Lost connection"), "a: %s", np_status(a));
    /* ...and the host drops the joiner */
    np_t *only_host[] = { host };
    run(only_host, 1, 9000);
    CHECK(!find_player(host, "A", NULL), "host dropped a");
    np_leave(host);

    /* nobody there */
    np_join(b, LOCAL, port, "B");
    np_t *only_b[] = { b };
    run(only_b, 1, 11000);
    CHECK(np_state(b) == NP_FAILED && strstr(np_status(b), "No answer from 127.0.0.1"), "b: %s", np_status(b));
    np_destroy(host); np_destroy(old); np_destroy(a); np_destroy(b);
}

static void test_loss(void)
{
    np_t *host = np_create("0.8.0"), *a = np_create("0.8.0"), *b = np_create("0.8.0");
    np_t *all[] = { host, a, b };
    np_test_loss(host, 30, 1234);
    np_test_loss(a, 30, 777);
    np_test_loss(b, 30, 4242);
    np_host(host, port, "Host", "", 4);
    np_join(a, LOCAL, port, "A");
    np_join(b, LOCAL, port, "B");
    run(all, 3, 3000);
    CHECK(np_state(a) == NP_CONNECTED && np_state(b) == NP_CONNECTED, "both in despite loss: %s / %s", np_status(a), np_status(b));
    char log[8192], want[8192] = "";
    drain(a, log, sizeof log);
    drain(b, log, sizeof log);
    collect_from = b;
    collected[0] = 0;
    for (int i = 0; i < 60; i++) {
        char line[32];
        snprintf(line, sizeof line, "line %d", i);
        CHECK(np_chat(a, line) == 0, "queue %d", i);
        char w[48];
        snprintf(w, sizeof w, "A: %s|", line);
        strcat(want, w);
        if (i % 7 == 0) run(all, 3, 50);
    }
    run(all, 3, 6000);
    collect_from = NULL;
    CHECK(!strcmp(collected, want), "every line once, in order, through 30%% loss each way\n got %s", collected);
    np_destroy(host); np_destroy(a); np_destroy(b);
}

static void test_lan(void)
{
    np_t *host = np_create("0.8.0"), *look = np_create("0.8.0");
    np_t *all[] = { host, look };
    np_host(host, port, "Ness", "Saturn Valley", 4);
    CHECK(np_lan_scan(look, LOCAL, port) == 0, "scan");
    run(all, 2, 300);
    np_lan_game_t g[4];
    int n = np_lan_games(look, g, 4);
    CHECK(n == 1 && g[0].port == port && g[0].players == 1 && g[0].max_players == 4 &&
          !strcmp(g[0].host, "Ness") && !strcmp(g[0].game, "Saturn Valley") && !strcmp(g[0].version, "0.8.0"),
          "lan list: %d %s %s", n, n ? g[0].host : "", n ? g[0].game : "");
    np_leave(host);
    run(all, 2, 5000);
    CHECK(np_lan_games(look, g, 4) == 0, "closed game leaves the list");
    np_lan_stop(look);
    np_destroy(host); np_destroy(look);
}

static void test_junk(void)
{
    np_t *host = np_create("0.8.0"), *a = np_create("0.8.0");
    np_t *all[] = { host, a };
    np_host(host, port, "Host", "", 4);
    np_join(a, LOCAL, port, "A");
    run(all, 2, 300);
    int s = eb_udp_open(0, 0);
    uint32_t r = 99;
    uint8_t buf[1400];
    for (int i = 0; i < 20000; i++) {
        int len = 0;
        r = r * 1103515245u + 12345u;
        len = (int)(r >> 16) % (int)sizeof buf;
        for (int j = 0; j < len; j++) { r = r * 1103515245u + 12345u; buf[j] = (uint8_t)(r >> 16); }
        if (len >= 4 && i % 3) { buf[0] = 'E'; buf[1] = 'B'; buf[2] = NP_PROTO; buf[3] = (uint8_t)(1 + i % 7); }
        eb_udp_send(s, LOCAL, port, buf, len);
        if (i % 50 == 0) run(all, 2, 16);
    }
    eb_udp_close(s);
    run(all, 2, 300);
    CHECK(np_state(a) == NP_CONNECTED && find_player(host, "A", NULL), "still fine after junk");
    np_destroy(host); np_destroy(a);
}

/* whispers reach one player only; news reaches all; trades go to one;
 * joiners learn the game's name */
static void test_private(void)
{
    np_t *host = np_create("0.9.0"), *ann = np_create("0.9.0"), *bob = np_create("0.9.0");
    np_t *all[] = { host, ann, bob };
    char log[4096];
    np_host(host, port, "Ness", "", 4);
    np_join(ann, LOCAL, port, "Ann");
    run(all, 3, 300);
    np_join(bob, LOCAL, port, "Bob");
    run(all, 3, 300);
    CHECK(!strcmp(np_game_name(bob), "Ness's game"), "bob's game name: %s", np_game_name(bob));
    drain(host, log, sizeof log); drain(ann, log, sizeof log); drain(bob, log, sizeof log);
    CHECK(np_whisper(ann, 2, "psst bob") == 0, "ann whispers to bob");
    CHECK(np_whisper(ann, 1, "to myself") == 0, "to yourself: a note on your own screen");
    run(all, 3, 200);
    drain(bob, log, sizeof log);
    CHECK(!strcmp(log, "Ann (to you): psst bob|"), "bob: %s", log);
    drain(host, log, sizeof log);
    CHECK(!strcmp(log, ""), "the host doesn't see it: %s", log);
    drain(ann, log, sizeof log);
    CHECK(!strcmp(log, "(to Bob) psst bob|(to yourself) to myself|"), "ann's own: %s", log);   /* (bob and the host: not the note) */
    CHECK(np_whisper(bob, 0, "hi host") == 0, "bob whispers to the host");
    run(all, 3, 200);
    drain(host, log, sizeof log);
    CHECK(!strcmp(log, "Bob (to you): hi host|"), "host: %s", log);
    drain(ann, log, sizeof log);
    CHECK(!strcmp(log, ""), "ann doesn't see it: %s", log);
    CHECK(np_note(bob, "Bob found a Sword of Kings!") == 0, "note");
    run(all, 3, 200);
    drain(ann, log, sizeof log);
    CHECK(!strcmp(log, "Bob found a Sword of Kings!|"), "ann: %s", log);
    drain(host, log, sizeof log);
    CHECK(!strcmp(log, "Bob found a Sword of Kings!|"), "host: %s", log);
    uint8_t t[3] = { 1, 2, 3 }, got[NP_TRADE_MAX];
    int from = -1, n = 0;
    CHECK(np_trade_send(ann, 2, t, 3) == 0, "trade sent");
    run(all, 3, 200);
    CHECK(!np_trade_next(host, &from, got, &n), "the host gets nothing");
    CHECK(np_trade_next(bob, &from, got, &n) && from == 1 && n == 3 && got[2] == 3, "bob gets ann's trade");
    CHECK(np_trade_send(host, 1, t, 2) == 0, "host trades with ann");
    run(all, 3, 200);
    CHECK(np_trade_next(ann, &from, got, &n) && from == 0 && n == 2, "ann gets the host's");
    np_destroy(host); np_destroy(ann); np_destroy(bob);
}

/* a full game: the host and 15 others see each other; a 17th is refused */
/* a newcomer's device in the "joined" line, the same line for everyone */
static void test_platform(void)
{
    np_t *host = np_create("0.9.0"), *ann = np_create("0.9.0"), *bob = np_create("0.9.0");
    np_t *all[] = { host, ann, bob };
    char log[4096];
    np_set_platform(host, "Wii U");
    np_set_platform(ann, "Wii U");
    np_set_platform(bob, "Windows");
    CHECK(np_host(host, port, "Host", "Onett run", 4) == 0, "host: %s", np_status(host));
    CHECK(np_join(ann, LOCAL, port, "Ann") == 0, "join");
    run(all, 3, 300);
    CHECK(np_join(bob, LOCAL, port, "Bob") == 0, "join");
    run(all, 3, 300);
    CHECK(np_state(bob) == NP_CONNECTED, "bob connected");
    drain(host, log, sizeof log);
    CHECK(strstr(log, "Ann hopped in from Wii U!") && strstr(log, "Bob arrived from Windows."), "host's log: %s", log);
    /* the host alone hears how each came in: device and IP address */
    CHECK(strstr(log, "(to you) Ann is playing on Wii U and came in from IP address 127.0.0.1.") &&
          strstr(log, "(to you) Bob is playing on Windows and came in from IP address 127.0.0.1."), "host's note: %s", log);
    drain(ann, log, sizeof log);
    CHECK(strstr(log, "Bob arrived from Windows. Say hi, everybody!"), "ann's log: %s", log);
    CHECK(!strstr(log, "(to you)") && !strstr(log, "IP address"), "ann isn't told bob's address: %s", log);
    /* news from New Game+: its cycle comes along, for its colour */
    CHECK(np_note_tier(ann, "Ann beat Frank (NG+2)!", 2) == 0, "note sent");
    run(all, 3, 100);
    np_chat_t c;
    int got = 0;
    while (np_chat_next(bob, &c)) if (strstr(c.text, "Frank (NG+2)")) got = c.kind;
    CHECK(got == NP_LINE_NOTE_NG + 1, "bob got it as New Game+ 2 news (%d)", got);
    /* SMAAAAASH!! news: green (the party's), red (an enemy's), through the host */
    CHECK(np_note_tint(ann, "SMAAAAASH!! Ann walloped Frank!", 1) == 0 && np_note_tint(ann, "SMAAAAASH!! Frank walloped Ann!", 0) == 0, "tints sent");
    run(all, 3, 100);
    int good = 0, bad = 0;
    while (np_chat_next(bob, &c)) {
        if (strstr(c.text, "Ann walloped Frank")) good = c.kind;
        if (strstr(c.text, "Frank walloped Ann")) bad = c.kind;
    }
    CHECK(good == NP_LINE_GOOD && bad == NP_LINE_BAD, "bob got them green and red (%d %d)", good, bad);
    for (int i = 0; i < 3; i++) np_destroy(all[i]);
}

static void test_sixteen(void)
{
    np_t *all[17];
    char nm[16];
    for (int i = 0; i < 17; i++) all[i] = np_create("0.9.0");
    CHECK(np_host(all[0], port, "Host", "Big game", 16) == 0, "host: %s", np_status(all[0]));
    for (int i = 1; i < 16; i++) {
        snprintf(nm, sizeof nm, "P%d", i);
        CHECK(np_join(all[i], LOCAL, port, nm) == 0, "join %d", i);
        run(all, 16, 120);
    }
    run(all, 16, 400);
    int ok = 1;
    for (int i = 1; i < 16; i++) ok &= np_state(all[i]) == NP_CONNECTED;
    CHECK(ok, "15 joiners connected");
    np_player_t pl[NP_MAX_PLAYERS];
    CHECK(np_players(all[15], pl, NP_MAX_PLAYERS) == 16, "P15 sees 16 players (%d)", np_players(all[15], pl, NP_MAX_PLAYERS));
    np_presence_t p = { 300, 400, 1, 2, 0, NP_PF_SHOWN, 0 };
    np_set_presence(all[15], &p);
    run(all, 16, 200);
    np_player_t got;
    CHECK(find_player(all[1], "P15", &got) && got.presence.x == 300, "P1 sees P15 move");
    CHECK(np_join(all[16], LOCAL, port, "Late") == 0, "join 17th");
    run(all, 17, 400);
    CHECK(np_state(all[16]) == NP_FAILED && strstr(np_status(all[16]), "full"), "17th: %s", np_status(all[16]));
    for (int i = 0; i < 17; i++) np_destroy(all[i]);
}

int main(void)
{
    port = (uint16_t)(40000 + getpid() % 20000);
    if (!eb_udp_available()) { printf("no sockets here: skipped\n"); return 0; }
    test_basic();
    test_refusals();
    test_loss();
    test_lan();
    test_junk();
    test_sixteen();
    test_private();
    test_platform();
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("netplay: all passed\n");
    return 0;
}
