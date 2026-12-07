/* Crash screen: instead of a frozen picture, a crash shows where it
 * happened (which module and offset) so it can be reported and fixed. */
#include "crash.h"

#include <coreinit/context.h>
#include <coreinit/core.h>
#include <coreinit/debug.h>
#include <coreinit/exception.h>
#include <coreinit/thread.h>

#include <stdio.h>
#include <string.h>

static const module_t *mods[2];
static const char *mod_names[2] = { "engine", "game" };
static char msg[1024];

static int where(uint32_t a, char *out, size_t cap)
{
    for (int i = 0; i < 2; i++) {
        const module_t *m = mods[i];
        if (!m || !m->code) continue;
        uint32_t base = (uint32_t)m->code;
        if (a >= base && a < base + m->code_size) return snprintf(out, cap, "%s+%06X", mod_names[i], (unsigned)(a - base));
    }
    return snprintf(out, cap, "%08X", (unsigned)a);
}

static void report(const char *kind, OSContext *c)
{
    char pc[32], lr[32];
    where(c->srr0, pc, sizeof pc);
    where(c->lr, lr, sizeof lr);
    OSThread *t = OSGetCurrentThread();
    const char *tn = t ? OSGetThreadName(t) : NULL;
    snprintf(msg, sizeof msg,
             "EarthBound Enhanced crashed (%s).\n\n"
             "at %s   called from %s\n"
             "address %08X   thread %s   core %u\n\n"
             "Please take a photo of this screen and report it.\n"
             "Hold the POWER button to turn the console off.",
             kind, pc, lr, (unsigned)c->dar, tn ? tn : "?", (unsigned)OSGetCoreId());
    OSFatal(msg);
}

static BOOL on_dsi(OSContext *c)     { report("bad memory access", c); return FALSE; }
static BOOL on_isi(OSContext *c)     { report("bad code address", c); return FALSE; }
static BOOL on_program(OSContext *c) { report("illegal instruction", c); return FALSE; }

/* Remove the handlers when the game ends: they point into this app, which
 * the system unloads, and must not be called while the console shuts down. */
void crash_uninstall(void)
{
    OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_DSI, NULL);
    OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_ISI, NULL);
    OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_PROGRAM, NULL);
    mods[0] = mods[1] = NULL;
}

void crash_install(const module_t *engine, const module_t *game)
{
    mods[0] = engine;
    mods[1] = game;
    OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_DSI, on_dsi);
    OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_ISI, on_isi);
    OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_PROGRAM, on_program);
}
