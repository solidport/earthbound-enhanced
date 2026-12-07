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

void eb_log_init(void);
void eb_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void eb_log_shutdown(void);

#endif
