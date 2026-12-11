/* The PC game's plain-HTTP helper (net_plain.c): its parts, for the tests. */
#ifndef EB_NET_PLAIN_H
#define EB_NET_PLAIN_H
#include <stddef.h>
/* "http://host[:port]/path" -> its parts; 0 if it isn't a plain http address */
int  eb_net_plain_split(const char *url, char *host, size_t hcap, char *port, size_t pcap, char *path, size_t pathcap);
/* an answer as received -> its status and body (NUL-terminated in out);
 * the body's length, or -1 if cut short or not HTTP */
long eb_net_plain_parse(const char *in, size_t n, long *status, char *out, size_t cap);
#endif
