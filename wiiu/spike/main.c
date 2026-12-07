/* Module loading test (feasibility spike for the engine / game-code split).
 * Finds out, on real hardware, which ways of running separately built code
 * work under Aroma. Results go to the screen and to
 * SD:/wiiu/apps/earthbound-enhanced/logs/spike.log */
#include <coreinit/cache.h>
#include <coreinit/codegen.h>
#include <coreinit/dynload.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <whb/log.h>
#include <whb/log_console.h>
#include <whb/proc.h>
#include <coreinit/core.h>
#include "modload.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define APP "fs:/vol/external01/wiiu/apps/earthbound-enhanced"
static FILE *lf;
int host_value = 100;
static void say(const char *fmt, ...);
void host_say(const char *msg, int value) { say("  [module] %s %d", msg, value); }

static void say(const char *fmt, ...)
{
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    WHBLogPrint(b);
    WHBLogConsoleDraw();
    if (lf) { fprintf(lf, "%s\n", b); fflush(lf); }
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    WHBProcInit();
    WHBLogConsoleInit();
    lf = fopen(APP "/logs/spike.log", "w");
    say("EarthBound Enhanced - module loading test");
    say("");

    /* 1. codegen area (executable memory for generated code) */
    void *cg = NULL; uint32_t cgsize = 0;
    OSGetCodegenVirtAddrRange(&cg, &cgsize);
    say("1. codegen area: %p, %u bytes", cg, (unsigned)cgsize);

    say("   codegen core %d, this thread on core %d", (int)OSGetCodegenCore(), (int)OSGetCoreId());

    /* 2. our own loader: a separately built module, loaded into the codegen
     *    area and run (this is how the game code would be loaded) */
    say("2. own module loader:");
    FILE *f = fopen(APP "/testmod.elf", "rb");
    if (!f) {
        say("  testmod.elf not found");
    } else {
        fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
        static uint8_t elfbuf[256 * 1024];
        size_t got = (n > 0 && n <= (long)sizeof elfbuf) ? fread(elfbuf, 1, (size_t)n, f) : 0;
        fclose(f);
        static const modsym_t host[] = { { "host_say", (void *)host_say }, { "host_value", (void *)&host_value } };
        module_t m;
        if (modload(elfbuf, got, host, 2, &m) != 0) {
            say("  load FAILED: %s", modload_error());
        } else {
            say("  loaded: code %u bytes at %p, data %u bytes, %d relocations", (unsigned)m.code_size, m.code,
                (unsigned)m.data_size, m.nrel);
            int (*run)(int) = (int (*)(int))modload_find(&m, "testmod_run");
            int *counter = (int *)modload_find(&m, "counter");
            say("  calling testmod_run(5) on core %d...", (int)OSGetCoreId());
            int r = run ? run(5) : -1;
            say("  result %d (expect 12054), counter %d (expect 12), host_value %d (expect 101)",
                r, counter ? *counter : -1, host_value);
            say("  %s", r == 12054 && host_value == 101 ? "MODULE LOADING WORKS" : "module result wrong");
        }
    }

    /* 3. can a running app write into its own .wuhb in place? (writes the
     *    first byte back unchanged) */
    say("3. writing to this app's own file in place:");
    FILE *self = fopen(APP "/ebspiketest.wuhb", "r+b");
    if (!self) say("  open for update: FAILED");
    else {
        int ch = fgetc(self);
        fseek(self, 0, SEEK_SET);
        int w = fputc(ch, self);
        int c = fclose(self);
        say("  open ok, write %s, close %d", w == ch ? "ok" : "FAILED", c);
    }
    say("");
    say("Done. Press HOME to exit. (Log: logs/spike.log)");
    if (lf) fclose(lf);
    lf = NULL;
    while (WHBProcIsRunning()) { WHBLogConsoleDraw(); OSSleepTicks(OSMillisecondsToTicks(100)); }
    WHBLogConsoleFree();
    WHBProcShutdown();
    return 0;
}
