/* UPnP: asking the home router to open the game's port while hosting, so
 * friends on the internet can join without anyone setting up the router.
 *
 * The router is found with SSDP (a question to 239.255.255.250:1900 on the
 * home network); its description (plain HTTP, on the home network) names
 * the control address of its WANIPConnection (or WANPPPConnection)
 * service; AddPortMapping asks it to send the port on to this device.
 * The mapping lasts an hour and is renewed while hosting; it is removed
 * when hosting stops. Routers that only keep mappings for good get one
 * that lasts until it is removed.
 *
 * Everything is polled once a frame (eb_upnp_tick) with the time passed
 * in, over common/udp.h's sockets; nothing blocks. The text parts (the
 * questions and the answers) are plain functions, tested on their own. */
#ifndef EB_UPNP_H
#define EB_UPNP_H

#include <stdint.h>

enum {
    EB_UPNP_OFF,          /* not asked */
    EB_UPNP_LOOKING,      /* looking for the router, asking it */
    EB_UPNP_OPEN,         /* the router forwards the port to this device */
    EB_UPNP_NONE,         /* no UPnP router answered (UPnP off, or none) */
    EB_UPNP_REFUSED,      /* the router said no (see eb_upnp_note) */
};

/* ask the router to open port (UDP) to local_ip; again after a failure */
void eb_upnp_open(uint16_t port, uint32_t local_ip, uint32_t now_ms);
/* hosting stopped: remove the mapping (best effort; only one this game made) */
void eb_upnp_close(uint32_t now_ms);
void eb_upnp_tick(uint32_t now_ms);
int  eb_upnp_state(void);
/* a short line for the log and the Online page ("" none); the router's
 * internet address when it told it (0 not known) */
const char *eb_upnp_note(void);
uint32_t eb_upnp_external_ip(void);
/* after eb_upnp_close: 1 the router took the mapping down, -1 it didn't
 * say so, 0 nothing (yet); cleared once read */
int eb_upnp_closed(void);
/* tests: send the SSDP question here instead of 239.255.255.250:1900 */
void eb_upnp_ssdp_to(uint32_t ip, uint16_t port);

/* ---- the text, on its own (tested) ---------------------------------- */
/* the SSDP question for a kind of device or service (0 IGD:1, 1 IGD:2,
 * 2 WANIPConnection:1) */
int eb_upnp_msearch(int kind, char *out, int cap);
/* the LOCATION of an SSDP answer: 1 and the URL */
int eb_upnp_location(const char *resp, int n, char *url, int cap);
/* "http://a.b.c.d:port/path" (an address, not a name): 1 and its parts */
int eb_upnp_split_url(const char *url, uint32_t *ip, uint16_t *port, char *path, int cap);
/* from the router's description (location: where it came from): the
 * control URL and service type of its WANIPConnection or WANPPPConnection */
int eb_upnp_control(const char *xml, int n, const char *location, char *url, int ucap, char *service, int scap);
/* a complete HTTP request: GET of path; a SOAP call of action with body
 * arguments (already as XML) to path on host:port */
int eb_upnp_get(char *out, int cap, uint32_t ip, uint16_t port, const char *path);
int eb_upnp_soap(char *out, int cap, uint32_t ip, uint16_t port, const char *path,
                 const char *service, const char *action, const char *args);
/* the arguments of AddPortMapping / DeletePortMapping / GetSpecificPortMappingEntry */
int eb_upnp_add_args(char *out, int cap, uint16_t port, uint32_t client, unsigned lease, const char *what);
int eb_upnp_delete_args(char *out, int cap, uint16_t port);
int eb_upnp_entry_args(char *out, int cap, uint16_t port);
/* an HTTP answer: its status (200...), 0 if it isn't one yet; a SOAP
 * fault's errorCode (0 none); a value between <tag> and </tag> */
int eb_upnp_status(const char *resp, int n);
int eb_upnp_fault(const char *resp, int n);
int eb_upnp_value(const char *resp, int n, const char *tag, char *out, int cap);

#endif
