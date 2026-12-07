#include "log.h"
#include "version.h"

#include <coreinit/time.h>
#include <whb/log.h>
#include <whb/log_cafe.h>
#include <whb/log_udp.h>

#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>

static FILE *log_file;
static OSTime start_ticks;

void eb_log_init(void)
{
    WHBLogCafeInit();
    WHBLogUdpInit();
    start_ticks = OSGetTime();

    mkdir("fs:/vol/external01/wiiu", 0777);
    mkdir("fs:/vol/external01/wiiu/apps", 0777);
    mkdir(EB_SD_ROOT, 0777);
    mkdir(EB_SD_ROOT "/logs", 0777);
    remove(EB_SD_ROOT "/logs/previous.log");
    rename(EB_SD_ROOT "/logs/latest.log", EB_SD_ROOT "/logs/previous.log");
    log_file = fopen(EB_SD_ROOT "/logs/latest.log", "w");

    eb_log("EarthBound Enhanced %s (built " __DATE__ " " __TIME__ ")", EB_VERSION_STRING);
    if (!log_file) eb_log("WARNING: could not open SD log file; is the SD card write-locked?");
}

void eb_log(const char *fmt, ...)
{
    char msg[512], line[560];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

    unsigned long long ms = (unsigned long long)OSTicksToMilliseconds(OSGetTime() - start_ticks);
    snprintf(line, sizeof line, "[%7llu.%03llu] %s", ms / 1000, ms % 1000, msg);

    WHBLogPrint(line);
    if (log_file) {
        fputs(line, log_file);
        fputc('\n', log_file);
        fflush(log_file);   /* keep the log useful even if we crash */
    }
}

void eb_log_shutdown(void)
{
    eb_log("shutting down");
    if (log_file) { fclose(log_file); log_file = NULL; }
    WHBLogUdpDeinit();
    WHBLogCafeDeinit();
}
