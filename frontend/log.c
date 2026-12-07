/* Debug log: file in logs/ (latest.log, previous.log) on every platform,
 * plus UDP (port 4405) and the Cafe OS log on Wii U, stdout on PC. */
#include "platform.h"
#include "version.h"

#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>

#ifdef __WIIU__
#include <coreinit/time.h>
#include <whb/log.h>
#include <whb/log_cafe.h>
#include <whb/log_udp.h>
static OSTime start_ticks;
#else
static clock_t start_clock;
#endif

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#define MKDIR(p) mkdir((p), 0777)
#endif

static FILE *log_file;

void eb_log_init(void)
{
#ifdef __WIIU__
    WHBLogCafeInit();
    WHBLogUdpInit();
    start_ticks = OSGetTime();
    MKDIR("fs:/vol/external01/wiiu");
    MKDIR("fs:/vol/external01/wiiu/apps");
#else
    start_clock = clock();
#endif
    MKDIR(EB_DATA_ROOT);
    MKDIR(EB_LOG_DIR);
    MKDIR(EB_SAVE_DIR);
    remove(EB_LOG_DIR "/previous.log");
    rename(EB_LOG_DIR "/latest.log", EB_LOG_DIR "/previous.log");
    log_file = fopen(EB_LOG_DIR "/latest.log", "w");
    eb_log("EarthBound Enhanced %s (built " __DATE__ " " __TIME__ ")", EB_VERSION_STRING);
    if (!log_file) eb_log("WARNING: could not open log file; is the SD card write-locked?");
}

void eb_log(const char *fmt, ...)
{
    char msg[512], line[560];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

#ifdef __WIIU__
    unsigned long long ms = (unsigned long long)OSTicksToMilliseconds(OSGetTime() - start_ticks);
#else
    unsigned long long ms = (unsigned long long)((clock() - start_clock) * 1000 / CLOCKS_PER_SEC);
#endif
    snprintf(line, sizeof line, "[%7llu.%03llu] %s", ms / 1000, ms % 1000, msg);

#ifdef __WIIU__
    WHBLogPrint(line);
#else
    puts(line);
#endif
    if (log_file) {
        fputs(line, log_file);
        fputc('\n', log_file);
        fflush(log_file);
    }
}

void eb_log_shutdown(void)
{
    eb_log("shutting down");
    if (log_file) { fclose(log_file); log_file = NULL; }
#ifdef __WIIU__
    WHBLogUdpDeinit();
    WHBLogCafeDeinit();
#endif
}
