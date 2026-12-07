/* Shared bits of the hand-over test (main app + helper). */
#include <coreinit/time.h>
#include <coreinit/thread.h>
#include <whb/log.h>
#include <whb/log_console.h>
#include <whb/proc.h>
#include <rpxloader/rpxloader.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define SD        "fs:/vol/external01/"
#define APP_DIR   "wiiu/apps/eb-handover-test"
#define APP_WUHB  APP_DIR "/eb-handover-test.wuhb"
#define HELPER    APP_DIR "/update/helper.rpx"
#define LOG       SD APP_DIR "/handover-test.log"
#define MARK      SD APP_DIR "/update/stage.txt"

static void say(const char *fmt, ...)
{
    char m[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m, sizeof m, fmt, ap);
    va_end(ap);
    char line[300];
    snprintf(line, sizeof line, "[%8llu ms] %s", (unsigned long long)OSTicksToMilliseconds(OSGetSystemTime()), m);
    WHBLogPrint(line);
    WHBLogConsoleDraw();
    FILE *f = fopen(LOG, "a");
    if (f) { fputs(line, f); fputc('\n', f); fclose(f); }
}

static int exists(const char *p) { struct stat st; return stat(p, &st) == 0; }

/* rename there and back: 1 if the file can be replaced right now */
static int can_replace(const char *p)
{
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s.old", p);
    if (rename(p, tmp) != 0) return 0;
    if (rename(tmp, p) != 0) { say("!! could not rename back: %s is now %s", p, tmp); return 1; }
    return 1;
}

static void stay_until_exit(int seconds_then_menu)
{
    /* keep ProcUI happy until the system closes us */
    OSTime t0 = OSGetSystemTime();
    while (WHBProcIsRunning()) {
        WHBLogConsoleDraw();
        OSSleepTicks(OSMillisecondsToTicks(16));
        if (seconds_then_menu && OSTicksToMilliseconds(OSGetSystemTime() - t0) > (OSTime)seconds_then_menu * 1000) {
            seconds_then_menu = 0;
            WHBProcStopRunning();
        }
    }
}
