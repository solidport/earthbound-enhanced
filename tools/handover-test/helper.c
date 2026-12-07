/* Hand-over test helper: started by the main test app from its update/
 * folder. Checks that the main app's .wuhb can be replaced now that it is
 * closed, then opens the main app again. */
#include "common.h"

int main(void)
{
    WHBProcInit();
    WHBLogConsoleInit();
    say("== helper started");
    FILE *m = fopen(MARK, "r");
    unsigned long long launched = 0;
    if (m) { if (fscanf(m, "launching %llu", &launched) != 1) launched = 0; fclose(m); }
    if (launched) say("C. hand-over took %llu ms", (unsigned long long)OSTicksToMilliseconds(OSGetSystemTime()) - launched);
    say("C. replace the main app's .wuhb while it is closed: %s", can_replace(SD APP_WUHB) ? "POSSIBLE" : "blocked");
    FILE *w = fopen(MARK, "w");
    if (w) { fprintf(w, "helper-done %llu\n", (unsigned long long)OSTicksToMilliseconds(OSGetSystemTime())); fclose(w); }
    RPXLoaderStatus st = RPXLoader_InitLibrary();
    if (st == RPX_LOADER_RESULT_SUCCESS) {
        st = RPXLoader_LaunchHomebrew(APP_WUHB);
        say("C. opening the main app again: %s", RPXLoader_GetStatusStr(st));
    } else say("helper: RPXLoader_InitLibrary failed: %s", RPXLoader_GetStatusStr(st));
    stay_until_exit(0);
    RPXLoader_DeInitLibrary();
    WHBLogConsoleFree();
    WHBProcShutdown();
    return 0;
}
