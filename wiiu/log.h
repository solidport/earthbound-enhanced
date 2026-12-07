#ifndef EB_WIIU_LOG_H
#define EB_WIIU_LOG_H

/* Debug logging for testers:
 *  - SD card: sd:/wiiu/apps/earthbound-enhanced/logs/latest.log (previous run -> previous.log)
 *  - UDP broadcast on port 4405 (read with wiiload's udplogserver or `nc -ul 4405`)
 *  - Cafe OS system log (visible with Aroma's logging module)
 */
void eb_log_init(void);
void eb_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void eb_log_shutdown(void);

#define EB_SD_ROOT "fs:/vol/external01/wiiu/apps/earthbound-enhanced"

#endif
