/* The internet game list (tools/lobby): the requests a host sends and the
 * replies it and players get back, as plain text. No network here: the
 * caller does the HTTP (eb_net) and hands the bodies in and out. */
#ifndef EB_LOBBY_H
#define EB_LOBBY_H
#include <stdint.h>
#include <stddef.h>

/* plain HTTP: the list is public, and a secure connection costs the console
 * a fifth of a second of work each time (the certificate list and the
 * handshake), felt as a stutter while playing */
#define LOBBY_URL "http://eb-lobby.solidport.workers.dev"

typedef struct {
    char name[25], host[17], ip[16], local[16];   /* local: only for players behind the host's own public address */
    char version[16];                              /* the host's version of the game */
    char relay[8];                                 /* its room on the internet relay ("" none) */
    int open;                                      /* its router lets players in (it opened its port): try it directly first */
    uint16_t port;
    int players, max;
} lobby_game_t;

/* {"id","name","host","version","port","players","max","local","relay","open"}; returns the length, or -1 if it didn't fit */
int lobby_register_body(char *out, size_t cap, const char *id, const char *name, const char *host,
                        const char *version, int port, int players, int max, const char *local, const char *relay, int open);
int lobby_unregister_body(char *out, size_t cap, const char *id);
/* the register reply: your public address and the game's id; 1 if it was a yes */
int lobby_parse_register(const char *body, char ip[16], char id[33]);
/* the list reply: up to max games; returns how many */
int lobby_parse_list(const char *body, lobby_game_t *games, int max);
uint32_t lobby_ip(const char *dotted);       /* 0 if not an IPv4 address */
#endif
