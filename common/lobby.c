#include "lobby.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void esc(char *out, size_t cap, const char *s)
{
    size_t n = 0;
    for (; s && *s && n + 2 < cap; s++) {
        unsigned char c = (unsigned char)*s;
        if (c < 0x20 || c > 0x7E) continue;             /* the list keeps plain text only */
        if (c == '"' || c == '\\') out[n++] = '\\';
        out[n++] = (char)c;
    }
    out[n] = 0;
}

int lobby_register_body(char *out, size_t cap, const char *id, const char *name, const char *host,
                        const char *version, int port, int players, int max, const char *local, const char *relay, int open)
{
    char eid[66], ename[52], ehost[36], ever[34], elocal[34], erelay[18];
    esc(eid, sizeof eid, id); esc(ename, sizeof ename, name); esc(ehost, sizeof ehost, host);
    esc(ever, sizeof ever, version); esc(elocal, sizeof elocal, local); esc(erelay, sizeof erelay, relay ? relay : "");
    int n = snprintf(out, cap, "{\"id\":\"%s\",\"name\":\"%s\",\"host\":\"%s\",\"version\":\"%s\",\"port\":%d,"
                     "\"players\":%d,\"max\":%d,\"local\":\"%s\",\"relay\":\"%s\",\"open\":%d}", eid, ename, ehost, ever, port, players, max, elocal, erelay, open ? 1 : 0);
    return n < 0 || (size_t)n >= cap ? -1 : n;
}

int lobby_unregister_body(char *out, size_t cap, const char *id)
{
    char eid[66];
    esc(eid, sizeof eid, id);
    int n = snprintf(out, cap, "{\"id\":\"%s\"}", eid);
    return n < 0 || (size_t)n >= cap ? -1 : n;
}

/* "key":"value" inside one object (keys are never inside values: quotes there are escaped) */
static int str_field(const char *obj, const char *key, char *out, int cap)
{
    char pat[24];
    snprintf(pat, sizeof pat, "\"%s\":\"", key);
    const char *p = strstr(obj, pat);
    out[0] = 0;
    if (!p) return 0;
    p += strlen(pat);
    int n = 0;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) p++;
        if (n < cap - 1) out[n++] = *p;
        p++;
    }
    out[n] = 0;
    return 1;
}
static long int_field(const char *obj, const char *key)
{
    char pat[24];
    snprintf(pat, sizeof pat, "\"%s\":", key);
    const char *p = strstr(obj, pat);
    return p ? strtol(p + strlen(pat), NULL, 10) : -1;
}

int lobby_parse_register(const char *body, char ip[16], char id[33])
{
    ip[0] = id[0] = 0;
    if (!body || !strstr(body, "\"ok\":true")) return 0;
    str_field(body, "ip", ip, 16);
    str_field(body, "id", id, 33);
    return id[0] != 0;
}

uint32_t lobby_ip(const char *s)
{
    unsigned a, b, c, d;
    char tail;
    if (!s || sscanf(s, "%u.%u.%u.%u%c", &a, &b, &c, &d, &tail) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return 0;
    return a << 24 | b << 16 | c << 8 | d;
}

int lobby_parse_list(const char *body, lobby_game_t *games, int max)
{
    int n = 0;
    const char *p = body ? strstr(body, "\"games\"") : NULL;
    if (!p) return 0;
    while (n < max && (p = strchr(p, '{')) != NULL) {
        const char *e = p + 1;                       /* the closing brace, skipping any inside names */
        int quoted = 0;
        for (; *e && (quoted || *e != '}'); e++) {
            if (quoted && *e == '\\' && e[1]) e++;
            else if (*e == '"') quoted = !quoted;
        }
        if (!*e) break;
        char obj[512];
        size_t len = (size_t)(e - p) < sizeof obj - 1 ? (size_t)(e - p) : sizeof obj - 1;
        memcpy(obj, p, len);
        obj[len] = 0;
        lobby_game_t *g = &games[n];
        memset(g, 0, sizeof *g);
        str_field(obj, "name", g->name, sizeof g->name);
        str_field(obj, "host", g->host, sizeof g->host);
        str_field(obj, "ip", g->ip, sizeof g->ip);
        str_field(obj, "local", g->local, sizeof g->local);
        str_field(obj, "version", g->version, sizeof g->version);
        str_field(obj, "relay", g->relay, sizeof g->relay);
        g->open = int_field(obj, "open") == 1;
        long port = int_field(obj, "port");
        g->port = (uint16_t)(port > 0 && port < 65536 ? port : 0);
        g->players = (int)int_field(obj, "players");
        g->max = (int)int_field(obj, "max");
        if (lobby_ip(g->ip) && g->port) n++;
        p = e + 1;
    }
    return n;
}
