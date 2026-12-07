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

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define APP "fs:/vol/external01/wiiu/apps/earthbound-enhanced"
static FILE *lf;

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

static void try_module(const char *name)
{
    OSDynLoad_Module m = NULL;
    OSDynLoad_Error e = OSDynLoad_Acquire(name, &m);
    say("Acquire(\"%s\") -> %d", name, (int)e);
    if (e != OS_DYNLOAD_OK || !m) return;
    int (*add)(int, int) = NULL;
    int *val = NULL;
    OSDynLoad_Error e1 = OSDynLoad_FindExport(m, OS_DYNLOAD_EXPORT_FUNC, "spike_add", (void **)&add);
    OSDynLoad_Error e2 = OSDynLoad_FindExport(m, OS_DYNLOAD_EXPORT_DATA, "spike_value", (void **)&val);
    say("  exports: func %d, data %d", (int)e1, (int)e2);
    if (add) say("  spike_add(1,2) = %d (expect 1003)", add(1, 2));
    if (val) say("  spike_value = %d (expect 4242)", *val);
    OSDynLoad_Release(m);
}

static int copy_file(const char *from, const char *to)
{
    FILE *a = fopen(from, "rb"), *b = a ? fopen(to, "wb") : NULL;
    if (!a || !b) { if (a) fclose(a); return -1; }
    static char buf[65536];
    size_t n;
    int ok = 0;
    while ((n = fread(buf, 1, sizeof buf, a)) > 0) if (fwrite(buf, 1, n, b) != n) { ok = -1; break; }
    fclose(a);
    if (fclose(b) != 0) ok = -1;
    return ok;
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

    /* 2. RPL modules from the SD card and from the app bundle */
    say("2. loading a module:");
    try_module(APP "/ebspike.rpl");
    try_module("/vol/external01/wiiu/apps/earthbound-enhanced/ebspike.rpl");
    try_module("ebspike");

    /* 3. can a running app replace its own .wuhb? */
    say("3. replacing this app's own file:");
    const char *self = APP "/ebspiketest.wuhb";
    int c = copy_file(self, APP "/ebspiketest.tmp");
    say("  copy self -> tmp: %d", c);
    int r1 = rename(self, APP "/ebspiketest.bak");
    say("  rename self -> bak: %d", r1);
    int r2 = rename(APP "/ebspiketest.tmp", self);
    say("  rename tmp -> self: %d", r2);
    int r3 = remove(APP "/ebspiketest.bak");
    say("  remove bak: %d", r3);
    if (r1 != 0) remove(APP "/ebspiketest.tmp");

    /* 4. run code from ordinary memory (last: may crash the app) */
    say("4. running code from normal memory (may freeze; that is a result too)...");
    uint32_t *code = MEMAllocFromDefaultHeapEx(64, 64);
    if (code) {
        code[0] = 0x3860002A;   /* li r3, 42 */
        code[1] = 0x4E800020;   /* blr */
        DCFlushRange(code, 64);
        ICInvalidateRange(code, 64);
        int (*fn)(void) = (int (*)(void))code;
        int v = fn();
        say("  result %d (expect 42): normal memory CAN run code", v);
        MEMFreeToDefaultHeap(code);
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
