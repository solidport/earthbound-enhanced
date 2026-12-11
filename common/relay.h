/* The internet relay (tools/relay): for players who can't reach each
 * other directly (the host's router keeps its port closed), the game's
 * packets go through a relay on the internet instead, over a WebSocket
 * (plain HTTP on port 80, like the game list, over common/udp.h's TCP).
 *
 * The host opens a room and gets its code (six letters and digits); a
 * player joins the room by its code. The host's packets carry the player
 * they are for (1..15), and the packets it gets say who sent them; a
 * player's go to the host. Packets are gathered and sent together about
 * twenty times a second, to keep the relay's work (and its free plan)
 * small. Everything is polled with the time passed in; nothing blocks.
 * Several relays can be open in one program (tests). */
#ifndef EB_RELAY_H
#define EB_RELAY_H

#include <stdint.h>

#define EB_RELAY_NAME "eb-relay.solidport.workers.dev"
#define EB_RELAY_PORT 80
#define EB_RELAY_CODE_LEN 6

enum { EB_RELAY_OFF, EB_RELAY_CONNECTING, EB_RELAY_OPEN, EB_RELAY_FAILED };
enum { EB_RELAY_JOINED = 1, EB_RELAY_LEFT = 2 };

typedef struct eb_relay eb_relay_t;

eb_relay_t *eb_relay_create(void);
void eb_relay_destroy(eb_relay_t *r);

/* Host: a new room (its code comes once it is open). Join: into the room
 * with that code. ip and port: the relay's address; name: its host name
 * (for the request). 0 if started, -1 if not. */
int  eb_relay_host(eb_relay_t *r, uint32_t ip, uint16_t port, const char *name, uint32_t now);
int  eb_relay_join(eb_relay_t *r, uint32_t ip, uint16_t port, const char *name, const char *code, uint32_t now);
void eb_relay_close(eb_relay_t *r);

/* every frame: connects, reads what came, sends what is due */
void eb_relay_tick(eb_relay_t *r, uint32_t now);
int  eb_relay_state(const eb_relay_t *r);
int  eb_relay_is_host(const eb_relay_t *r);
const char *eb_relay_code(const eb_relay_t *r);     /* the room's code ("" until known) */
const char *eb_relay_error(const eb_relay_t *r);    /* why it failed, for the log and the menu */

/* a packet: host, to player `peer`; player, to the host (peer ignored).
 * 0 if queued, -1 if not open or too full (dropped, as UDP would). */
int  eb_relay_send(eb_relay_t *r, int peer, const void *data, int len);
/* the next packet that came (host: *peer says from whom); its length, 0 none */
int  eb_relay_recv(eb_relay_t *r, int *peer, void *buf, int cap);
/* host: a player came in or left the room (EB_RELAY_*), 0 nothing new */
int  eb_relay_event(eb_relay_t *r, int *peer);

/* ---- the pieces, on their own (tested) -------------------------------- */
/* "ABC123"-like: 1 if s is a room code (case is ignored; out: upper case) */
int  eb_relay_is_code(const char *s, char out[EB_RELAY_CODE_LEN + 1]);
/* a WebSocket frame from this end (masked with mask): its length, or -1 */
int  eb_ws_frame(uint8_t *out, int cap, int opcode, const void *data, int len, uint32_t mask);
/* the first frame in in[0..n): bytes it takes (0: not all here yet; -1:
 * not a frame this end can take), its opcode, whether it ends a message,
 * its payload (unmasked in place if it was masked) */
int  eb_ws_parse(uint8_t *in, int n, int *opcode, int *fin, uint8_t **payload, int *len);
/* the HTTP request that opens the WebSocket */
int  eb_ws_request(char *out, int cap, const char *name, const char *path, const char *key);

#endif
