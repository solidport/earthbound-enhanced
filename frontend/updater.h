/* In-game updater: checks GitHub Releases for a newer engine for this
 * platform, downloads it, verifies it and installs it for the next start.
 * The game code (built from your ROM) is never downloaded or replaced. */
#ifndef EB_UPDATER_H
#define EB_UPDATER_H

#include <stdint.h>

typedef enum {
    UPD_IDLE,          /* nothing checked yet */
    UPD_UNAVAILABLE,   /* this build has no network support */
    UPD_CHECKING,
    UPD_UP_TO_DATE,
    UPD_AVAILABLE,     /* newer engine, fits this game code and launcher */
    UPD_NEEDS_REBUILD, /* newer version needs the game code rebuilt on the PC */
    UPD_NEEDS_LAUNCHER,/* newer version needs a newer launcher (PC patcher) */
    UPD_DOWNLOADING,
    UPD_INSTALLED,     /* restart to finish */
    UPD_ERROR
} upd_state_t;

typedef struct {
    volatile int state;            /* upd_state_t */
    volatile int progress;         /* 0..100 while downloading */
    char latest[32];               /* newest version available */
    char message[96];              /* short status / error text */
} upd_status_t;

/* launcher version running (0 = built into the game, PC) and the newest one
 * published (0 until checked) */
int upd_launcher_version(void);
int upd_latest_launcher(void);
void upd_init(const char *current_version, uint32_t game_abi, int launcher_version);
void upd_check(void);              /* starts a background check */
void upd_install(void);            /* starts download + install (state must be AVAILABLE) */
void upd_tick(void);              /* call once a frame: advances checks and installs */
const upd_status_t *upd_status(void);
/* a newer launcher exists (only installable from the release ZIP or the PC) */
int upd_newer_launcher(void);
const char *upd_status_text(void); /* one line for the menu */

#endif
