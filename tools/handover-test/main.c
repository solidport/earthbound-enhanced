/* EarthBound Enhanced: hand-over test (development only).
 *
 * Checks, on a real Wii U, the steps the automatic launcher update needs:
 *   A. can the running .wuhb be replaced? (expected: no)
 *   B. can it be replaced after RPXLoader_UnmountCurrentRunningBundle()?
 *   C. can we open a helper .rpx from our update/ folder, can the helper
 *      replace our .wuhb (we are closed then), and can it open us again?
 * Results are shown on screen and written to handover-test.log. */
#include "common.h"

int main(void)
{
    WHBProcInit();
    WHBLogConsoleInit();
    FILE *m = fopen(MARK, "r");
    char stage[32] = "";
    if (m) { if (!fgets(stage, sizeof stage, m)) stage[0] = 0; fclose(m); }

    RPXLoaderStatus st = RPXLoader_InitLibrary();
    if (st != RPX_LOADER_RESULT_SUCCESS) {
        say("RPXLoader_InitLibrary failed: %s", RPXLoader_GetStatusStr(st));
        stay_until_exit(0);
        WHBLogConsoleFree();
        WHBProcShutdown();
        return 0;
    }
    uint32_t ver = 0;
    RPXLoader_GetVersion(&ver);

    if (!strncmp(stage, "helper-done", 11)) {
        /* step C came back */
        say("== back in the main app after the helper (stage: %s)", stage);
        char path[256] = "";
        if (RPXLoader_GetPathOfRunningExecutable(path, sizeof path) == RPX_LOADER_RESULT_SUCCESS) say("running from: %s", path);
        remove(MARK);
        say("deleting the helper now that it is not running: %s", remove(SD HELPER) == 0 ? "OK" : "FAILED");
        say("== TEST COMPLETE. Take a photo, then press HOME to close.");
        say("(put update/helper.rpx back from the ZIP to run it again)");
        stay_until_exit(0);
        RPXLoader_DeInitLibrary();
        WHBLogConsoleFree();
        WHBProcShutdown();
        return 0;
    }

    remove(LOG);
    say("== EarthBound Enhanced hand-over test (RPXLoader API %u)", (unsigned)ver);
    char path[256] = "";
    if (RPXLoader_GetPathOfRunningExecutable(path, sizeof path) == RPX_LOADER_RESULT_SUCCESS) say("running from: %s", path);
    say("A. replace our running .wuhb: %s", can_replace(SD APP_WUHB) ? "POSSIBLE" : "blocked (expected)");
    st = RPXLoader_UnmountCurrentRunningBundle();
    say("B. unmount our bundle: %s", RPXLoader_GetStatusStr(st));
    say("B. replace our .wuhb after unmounting: %s", can_replace(SD APP_WUHB) ? "POSSIBLE" : "blocked");
    if (!exists(SD HELPER)) {
        say("C. skipped: %s is missing (unzip the test ZIP again)", HELPER);
        stay_until_exit(0);
    } else {
        FILE *w = fopen(MARK, "w");
        if (w) { fprintf(w, "launching %llu\n", (unsigned long long)OSTicksToMilliseconds(OSGetSystemTime())); fclose(w); }
        say("C. opening the helper: %s", HELPER);
        st = RPXLoader_LaunchHomebrew(HELPER);
        say("C. launch request: %s (closing now)", RPXLoader_GetStatusStr(st));
        stay_until_exit(st == RPX_LOADER_RESULT_SUCCESS ? 0 : 0);
    }
    RPXLoader_DeInitLibrary();
    WHBLogConsoleFree();
    WHBProcShutdown();
    return 0;
}
