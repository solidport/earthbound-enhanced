/* EarthBound Enhanced launcher (Wii U).
 *
 * This small app is what the Wii U Menu starts. It holds the system
 * libraries (SDL, C library, wut) and loads two modules from the SD card
 * into the codegen area:
 *
 *   modules/engine.elf   menus, graphics, sound, widescreen, online...
 *                        Published in GitHub Releases; the updater replaces it.
 *   modules/game.elf     EarthBound's own code, translated from your ROM on
 *                        your PC by the patcher. Never published.
 *
 * Then it hands over to the engine. Because the launcher itself almost never
 * changes, updates do not need to replace the running .wuhb (which the Wii U
 * does not allow).
 */
#include "modload.h"
#include "crash.h"
#include "eb_game.h"

#include <SDL.h>     /* main -> SDL_main, as the Wii U SDL port expects */

#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <whb/log.h>
#include <whb/log_console.h>
#include <whb/proc.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define APP_DIR    "fs:/vol/external01/wiiu/apps/earthbound-enhanced"
#define MODULE_DIR APP_DIR "/modules"

extern const modsym_t eb_host_syms[];     /* generated: everything the modules may call */
extern const int eb_host_sym_count;

#include "launcher_version.h"

static uint8_t *read_all(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    uint8_t *b = (n > 0) ? malloc((size_t)n) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    *len = b ? (size_t)n : 0;
    return b;
}

/* Something is missing or does not fit: explain on screen until HOME. */
static int fail(const char *what, const char *detail, const char *fix)
{
    WHBProcInit();
    WHBLogConsoleInit();
    WHBLogPrint("EarthBound Enhanced");
    WHBLogPrint("");
    WHBLogPrintf("Can't start: %s", what);
    if (detail && *detail) WHBLogPrintf("  (%s)", detail);
    WHBLogPrint("");
    WHBLogPrint(fix);
    WHBLogPrint("");
    WHBLogPrint("Press HOME to return to the Wii U Menu.");
    FILE *lf = fopen(APP_DIR "/logs/launcher.log", "w");
    if (lf) { fprintf(lf, "launcher: %s (%s)\n", what, detail ? detail : ""); fclose(lf); }
    while (WHBProcIsRunning()) { WHBLogConsoleDraw(); OSSleepTicks(OSMillisecondsToTicks(100)); }
    WHBLogConsoleFree();
    WHBProcShutdown();
    return 1;
}

static int file_exists(const char *p)
{
    FILE *f = fopen(p, "rb");
    if (f) fclose(f);
    return f != NULL;
}

int main(int argc, char **argv)
{
    size_t elen = 0, glen = 0;
    /* an update that was interrupted half way: put the previous engine back */
    if (!file_exists(MODULE_DIR "/engine.elf") && file_exists(MODULE_DIR "/engine.old"))
        rename(MODULE_DIR "/engine.old", MODULE_DIR "/engine.elf");
    uint8_t *engine_elf = read_all(MODULE_DIR "/engine.elf", &elen);
    if (!engine_elf)
        return fail("the engine is missing", MODULE_DIR "/engine.elf",
                    "Run the EarthBound Enhanced patcher on your PC again.");
    uint8_t *game_elf = read_all(MODULE_DIR "/game.elf", &glen);
    if (!game_elf)
        return fail("the game code is missing", MODULE_DIR "/game.elf",
                    "Run the patcher on your PC with your EarthBound ROM.");

    static module_t engine, game;
    if (modload(engine_elf, elen, eb_host_syms, eb_host_sym_count, NULL, 0, &engine) != 0) {
        /* a freshly installed engine that does not load: go back to the last one */
        char why[160];
        snprintf(why, sizeof why, "%s", modload_error());
        size_t olen = 0;
        uint8_t *old = read_all(MODULE_DIR "/engine.old", &olen);
        if (!old || modload(old, olen, eb_host_syms, eb_host_sym_count, NULL, 0, &engine) != 0)
            return fail("the engine could not be loaded", why,
                        "This launcher may be too old for this engine: run the patcher on your PC.");
        remove(MODULE_DIR "/engine.elf");
        rename(MODULE_DIR "/engine.old", MODULE_DIR "/engine.elf");
        FILE *lf = fopen(APP_DIR "/logs/launcher.log", "w");
        if (lf) { fprintf(lf, "launcher: new engine failed (%s); restored the previous one\n", why); fclose(lf); }
    }
    const module_t *deps[] = { &engine };
    if (modload(game_elf, glen, eb_host_syms, eb_host_sym_count, deps, 1, &game) != 0)
        return fail("the game code could not be loaded", modload_error(),
                    "Rebuild it: run the patcher on your PC with your ROM.");

    const eb_game_t *desc = (const eb_game_t *)modload_find(&game, "eb_game");
    const uint32_t *engine_abi = (const uint32_t *)modload_find(&engine, "eb_engine_abi");
    const eb_game_t **slot = (const eb_game_t **)modload_find(&engine, "g_game");
    int (*engine_main)(int, char **) = (int (*)(int, char **))modload_find(&engine, "eb_engine_main");
    int *launcher_version = (int *)modload_find(&engine, "eb_launcher_version");
    if (!desc || desc->magic != EB_GAME_MAGIC || !engine_abi || !slot || !engine_main)
        return fail("the modules are incomplete", "missing entry points",
                    "Run the patcher on your PC again.");
    if (desc->abi != *engine_abi) {
        char d[64];
        snprintf(d, sizeof d, "engine %08X, game code %08X", (unsigned)*engine_abi, (unsigned)desc->abi);
        return fail("the game code was built for a different engine version", d,
                    "Rebuild the game code: run the patcher on your PC (the new version needs it).");
    }
    crash_install(&engine, &game);
    *slot = desc;
    if (launcher_version) *launcher_version = EB_LAUNCHER_VERSION;
    return engine_main(argc, argv);
}
