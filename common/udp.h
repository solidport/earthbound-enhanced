/* UDP sockets for online play, one small API on every platform.
 *
 * PC: POSIX sockets or Winsock. Wii U: the system's network library
 * (nsysnet), reached through the launcher's dynamic linker (launcher 5 and
 * later), so online play needs no new launcher. Everything is non-blocking:
 * the game polls once a frame.
 *
 * Addresses are IPv4, kept in host byte order (192.168.1.2 = 0xC0A80102). */
#ifndef EB_UDP_H
#define EB_UDP_H

#include <stdint.h>

/* 1 if sockets can be used here (on Wii U: launcher 5+ and nsysnet found). */
int  eb_udp_available(void);

/* Open a socket bound to port (0 = any free port). broadcast: allow sending
 * to broadcast addresses. Returns a handle >= 0, or -1 (error text in
 * eb_udp_error()). */
int  eb_udp_open(uint16_t port, int broadcast);
void eb_udp_close(int h);

/* Send one datagram. Returns 0 if handed to the system, -1 on error. */
int  eb_udp_send(int h, uint32_t ip, uint16_t port, const void *buf, int len);

/* Receive one datagram if one is waiting: returns its length (> 0), 0 when
 * nothing is waiting, -1 on a socket error. */
int  eb_udp_recv(int h, void *buf, int max, uint32_t *ip, uint16_t *port);

/* The port a socket ended up bound to (for port 0), or 0. */
uint16_t eb_udp_port(int h);

/* This device's address on the local network, or 0 if not known. */
uint32_t eb_udp_local_ip(void);

/* A host's address from its name ("eb.example.com") or a dotted quad: asks
 * the network's name server, so it can take a moment (blocking). Returns 0
 * on success, -1 if not found (error text in eb_udp_error()). */
int  eb_udp_resolve(const char *name, uint32_t *ip);
/* every address a name has (up to max; a dotted address is its own): how many */
int  eb_udp_resolve_all(const char *name, uint32_t *ips, int max);

/* TCP, for short plain requests on the home network (the router, UPnP):
 * everything non-blocking, polled once a frame. eb_tcp_open starts
 * connecting (a handle, or -1); eb_tcp_ready says 1 once connected, 0 not
 * yet, -1 if it failed; eb_tcp_send returns the bytes taken (0 if none
 * fit just now) or -1; eb_tcp_recv returns the bytes read, 0 if nothing
 * waits yet, -1 once the other side has closed, -2 on an error. */
int  eb_tcp_open(uint32_t ip, uint16_t port);
int  eb_tcp_ready(int h);
int  eb_tcp_send(int h, const void *buf, int len);
int  eb_tcp_recv(int h, void *buf, int max);
void eb_tcp_close(int h);

/* "a.b.c.d" -> address. Returns 0 on success, -1 if it isn't a dotted quad. */
int  eb_udp_parse_ip(const char *s, uint32_t *ip);
/* address -> "a.b.c.d" (out must hold 16 bytes) */
void eb_udp_format_ip(uint32_t ip, char *out);

const char *eb_udp_error(void);

#endif
