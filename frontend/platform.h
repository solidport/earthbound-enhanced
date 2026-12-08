/* Small per-platform layer: data paths and logging. */
#ifndef EB_PLATFORM_H
#define EB_PLATFORM_H

#ifdef __WIIU__
#define EB_DATA_ROOT "fs:/vol/external01/wiiu/apps/earthbound-enhanced"
#define EB_OLD_DATA_ROOT "fs:/vol/external01/wiiu/apps/earthbound-wiiu"   /* before 0.4.4 */
#else
#define EB_DATA_ROOT "."   /* PC: folder the game is run from */
#endif

#define EB_ROM_FILE  EB_DATA_ROOT "/rom/earthbound.sfc"
#define EB_SAVE_DIR  EB_DATA_ROOT "/saves"
#define EB_SRAM_FILE EB_SAVE_DIR "/earthbound.srm"
#define EB_LOG_DIR   EB_DATA_ROOT "/logs"
#define EB_SETTINGS_FILE EB_DATA_ROOT "/settings.ini"

#include <stddef.h>

/* Logging. Lines are kept in memory from the start;
 * once the settings are known, eb_log_start_file decides whether they are
 * also written to logs/latest.log on the SD card / disk.
 * Retention: each session's log is at most 1 MB, and the logs folder is kept
 * under 4 MB by deleting the oldest session logs. */
#define EB_LOG_SESSION_MAX (1024 * 1024)
#define EB_LOG_FOLDER_MAX  (4 * 1024 * 1024)
#define EB_LOG_MEMORY      (64 * 1024)

void eb_log_init(void);
void eb_log_start_file(int save);          /* after settings load */
void eb_log_set_saving(int save);          /* the menu toggle */
void eb_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void eb_log_shutdown(void);
/* Off the game's thread: once hooks are set, lines meant for the log file
 * are queued and eb_log_write_pending (called by a background thread, and at
 * shutdown) writes them, so a slow SD card never holds up a frame.
 * lock/unlock(0) guard the queue, lock/unlock(1) the file. */
void eb_log_set_async(void (*lock)(int which), void (*unlock)(int which));
void eb_log_write_pending(void);
/* the last EB_LOG_MEMORY bytes of this session's log */
const char *eb_log_memory(size_t *len);
/* The previous session's log if it ended without shutting down cleanly
 * (crash or power off); NULL otherwise. Valid after eb_log_start_file. */
const char *eb_log_unclean_previous(void);

#endif
