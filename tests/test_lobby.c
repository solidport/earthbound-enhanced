/* The internet game list's request and reply text (common/lobby.c). */
#include "lobby.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(int argc, char **argv)
{
    char b[512];
    if (argc > 1 && !strcmp(argv[1], "body")) {          /* for the live check: what a host sends */
        lobby_register_body(b, sizeof b, "", "Check \"quotes\" {game}", "Ness", "0.0.0-check", 52525, 1, 16, "192.168.1.9", "K7Q2PX", 0);
        puts(b);
        return 0;
    }
    /* quotes and backslashes in names are escaped; other characters dropped */
    int n = lobby_register_body(b, sizeof b, "", "Ness \"big\" \\ game\x01", "Ness", "0.9.0", 52525, 1, 16, "192.168.1.5", "K7Q2PX", 1);
    CHECK(n > 0);
    CHECK(strstr(b, "\"name\":\"Ness \\\"big\\\" \\\\ game\"") != NULL);
    CHECK(strstr(b, "\"port\":52525,\"players\":1,\"max\":16") != NULL);
    CHECK(strstr(b, "\"relay\":\"K7Q2PX\",\"open\":1}") != NULL);
    CHECK(lobby_register_body(b, 20, "", "x", "y", "z", 1, 1, 2, "", "", 0) == -1);
    lobby_unregister_body(b, sizeof b, "abc");
    CHECK(!strcmp(b, "{\"id\":\"abc\"}"));

    char ip[16], id[33];
    CHECK(lobby_parse_register("{\"ok\":true,\"ip\":\"203.0.113.7\",\"id\":\"0123456789abcdef01234567\"}", ip, id));
    CHECK(!strcmp(ip, "203.0.113.7") && !strcmp(id, "0123456789abcdef01234567"));
    CHECK(!lobby_parse_register("{\"error\":\"bad game\"}", ip, id));

    lobby_game_t g[6];
    const char *list = "{\"games\":[{\"name\":\"Paula's {game}\",\"host\":\"Paula\",\"version\":\"0.9.0\",\"ip\":\"198.51.100.2\","
                       "\"port\":52525,\"players\":3,\"max\":16,\"local\":\"\",\"age\":4},"
                       "{\"name\":\"say \\\"hi\\\"\",\"host\":\"Jeff\",\"version\":\"0.9.0\",\"ip\":\"203.0.113.7\",\"port\":40000,"
                       "\"players\":1,\"max\":4,\"local\":\"192.168.1.5\",\"relay\":\"K7Q2PX\",\"open\":1,\"age\":0},"
                       "{\"name\":\"broken\",\"host\":\"x\",\"ip\":\"nope\",\"port\":1,\"players\":1,\"max\":2}]}";
    n = lobby_parse_list(list, g, 6);
    CHECK(n == 2);
    CHECK(!strcmp(g[0].name, "Paula's {game}") && g[0].players == 3 && g[0].max == 16 && g[0].port == 52525 && !g[0].local[0]);
    CHECK(!strcmp(g[1].name, "say \"hi\"") && !strcmp(g[1].local, "192.168.1.5") && g[1].port == 40000);
    CHECK(!g[0].relay[0] && !strcmp(g[1].relay, "K7Q2PX") && !g[0].open && g[1].open);
    CHECK(!strcmp(g[0].version, "0.9.0") && !strcmp(g[1].version, "0.9.0"));
    CHECK(lobby_parse_list("{\"games\":[]}", g, 6) == 0);
    CHECK(lobby_parse_list("garbage", g, 6) == 0);
    CHECK(lobby_parse_list(list, g, 1) == 1);
    CHECK(lobby_ip("192.168.1.5") == 0xC0A80105u && !lobby_ip("1.2.3") && !lobby_ip("1.2.3.4x") && !lobby_ip("256.1.1.1"));

    /* optional: a reply saved from the real list (EB_LOBBY_LIST=file) */
    const char *path = getenv("EB_LOBBY_LIST");
    if (path) {
        FILE *f = fopen(path, "rb");
        static char buf[65536];
        size_t len = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
        if (f) fclose(f);
        buf[len] = 0;
        n = lobby_parse_list(buf, g, 6);
        printf("live list: %d game(s)", n);
        for (int i = 0; i < n; i++) printf("; %s by %s (%s) at %s:%u %d/%d relay %s", g[i].name, g[i].host, g[i].version, g[i].ip, g[i].port, g[i].players, g[i].max, g[i].relay[0] ? g[i].relay : "-");
        printf("\n");
    }
    printf(fails ? "test_lobby: %d failed\n" : "test_lobby: all passed\n", fails);
    return fails != 0;
}
