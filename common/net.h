/* HTTPS downloads for the updater (and later, online play lobbies).
 *
 * One transfer at a time, on a thread owned by the platform layer (on Wii U
 * the launcher), so the engine never runs network code itself: it starts a
 * transfer and polls it once a frame.
 *
 * On Wii U this lives in the launcher because threads there get a large
 * stack (TLS needs it) and run from normal app memory, not the codegen
 * area the engine is loaded into. */
#ifndef EB_NET_H
#define EB_NET_H

#include <stddef.h>

enum { EB_NET_IDLE = 0, EB_NET_BUSY = 1, EB_NET_DONE = 2, EB_NET_FAILED = 3 };

typedef struct {
    int state;               /* EB_NET_* */
    int progress;            /* 0..100 when the size is known */
    long http_code;
    size_t bytes;            /* received so far */
    const char *data;        /* memory transfers: the body, NUL-terminated */
    char error[96];
} eb_net_info_t;

#define EB_NET_MEM_MAX 65536 /* largest body a memory transfer keeps */

/* Fetch url into the file at path, or into memory when path is NULL.
 * ca_file is a PEM bundle of trusted certificates. Returns 0 if started,
 * -1 if a transfer is already running or the thread could not start. */
int  eb_net_begin(const char *url, const char *path, const char *ca_file, const char *user_agent);
/* POST body (copied) to url, reply kept in memory. Launcher 4 and later. */
int  eb_net_post(const char *url, const char *body, size_t len, const char *content_type,
                 const char *ca_file, const char *user_agent);
/* Close everything down (the launcher, when the app exits). */
void eb_net_shutdown(void);
/* Current state; when DONE or FAILED the result stays until the next begin. */
void eb_net_poll(eb_net_info_t *out);

#endif
