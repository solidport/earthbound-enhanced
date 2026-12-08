/* See selfupdate.h. */
#include "selfupdate.h"
#include "platform.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define APP_DIR      EB_DATA_ROOT
#define LAUNCHER     APP_DIR "/earthbound-enhanced.wuhb"
#define UPDATE_DIR   APP_DIR "/update"
#define NEW_LAUNCHER UPDATE_DIR "/earthbound-enhanced.wuhb.new"
#define OLD_LAUNCHER UPDATE_DIR "/earthbound-enhanced.wuhb.old"
#define SD_RELATIVE  "wiiu/apps/earthbound-enhanced/earthbound-enhanced.wuhb"   /* as Aroma's loader wants it */

int zip_extract_file(const char *zip, const char *name, const char *dest);   /* updater.c */

#ifdef __WIIU__
/* launcher 5 and later give the engine the system's dynamic linker */
extern int OSDynLoad_Acquire(const char *name, void **module) __attribute__((weak));
extern int OSDynLoad_FindExport(void *module, int is_data, const char *name, void **addr) __attribute__((weak));

static int (*rl_version)(uint32_t *);
static int (*rl_unmount)(void);
static int (*rl_launch)(const char *);
static int looked;

static void lookup(void)
{
    if (looked) return;
    looked = 1;
    void *m = NULL;
    if (!OSDynLoad_Acquire || !OSDynLoad_FindExport || OSDynLoad_Acquire("homebrew_rpx_loader", &m) != 0 || !m) {
        eb_log("launcher update: Aroma's homebrew loader not reachable (launcher 5+ needed)");
        return;
    }
    OSDynLoad_FindExport(m, 0, "RL_GetVersion", (void **)&rl_version);
    OSDynLoad_FindExport(m, 0, "RL_UnmountCurrentRunningBundle", (void **)&rl_unmount);
    OSDynLoad_FindExport(m, 0, "RL_LaunchHomebrew", (void **)&rl_launch);
    uint32_t v = 0;
    if (rl_version) rl_version(&v);
    if (v < 1) rl_unmount = NULL, rl_launch = NULL;
    eb_log("launcher update: homebrew loader API %u%s", (unsigned)v, rl_unmount && rl_launch ? "" : " (not usable)");
}

int lu_available(void) { lookup(); return rl_unmount && rl_launch; }
#else
int lu_available(void) { return 0; }
#endif

static int exists(const char *p) { struct stat st; return stat(p, &st) == 0; }

int lu_pending(void) { return exists(NEW_LAUNCHER); }

int lu_stage_from_zip(const char *zip, const char *path_in_zip)
{
#ifdef _WIN32
    _mkdir(UPDATE_DIR);
#else
    mkdir(UPDATE_DIR, 0777);
#endif
    remove(NEW_LAUNCHER);
    if (zip_extract_file(zip, path_in_zip, NEW_LAUNCHER) != 0) { eb_log("launcher update: not in the download"); return -1; }
    eb_log("launcher update: new launcher ready; it is put in place when the game closes");
    return 0;
}

int lu_relaunch(void)
{
#ifdef __WIIU__
    if (!lu_available()) return 0;
    int r = rl_launch(SD_RELATIVE);
    eb_log("launcher update: opening the app again: %s", r == 0 ? "OK" : "failed");
    return r == 0;
#else
    return 0;
#endif
}

int lu_apply(int relaunch)
{
#ifdef __WIIU__
    if (!lu_pending() || !lu_available()) return relaunch ? lu_relaunch() : 0;
    int r = rl_unmount();
    if (r != 0) { eb_log("launcher update: unmount failed (%d); kept for next time", r); return relaunch ? lu_relaunch() : 0; }
    remove(OLD_LAUNCHER);
    if (rename(LAUNCHER, OLD_LAUNCHER) != 0) { eb_log("launcher update: couldn't move the old launcher; kept for next time"); return relaunch ? lu_relaunch() : 0; }
    if (rename(NEW_LAUNCHER, LAUNCHER) != 0) {
        rename(OLD_LAUNCHER, LAUNCHER);              /* put the old one back */
        eb_log("launcher update: couldn't put the new launcher in place; the old one is kept");
        return relaunch ? lu_relaunch() : 0;
    }
    eb_log("launcher update: new launcher installed");
    return relaunch ? lu_relaunch() : 0;
#else
    (void)relaunch;
    return 0;
#endif
}

void lu_cleanup(void)
{
    /* a swap interrupted between its two renames: put a launcher back */
    if (!exists(LAUNCHER) && exists(OLD_LAUNCHER)) rename(OLD_LAUNCHER, LAUNCHER);
    if (exists(OLD_LAUNCHER)) remove(OLD_LAUNCHER);
}
