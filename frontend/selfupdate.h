/* Automatic launcher updates (milestone M2C), built in, no plugin.
 *
 * Tested on a real Wii U (tools/handover-test): a running app can't replace
 * its own .wuhb, but after asking Aroma's homebrew loader to unmount it, it
 * can. So when an update brings a new launcher, the updater keeps it as
 * update/earthbound-enhanced.wuhb.new, and when the game closes (Exit, HOME,
 * Restart and update) the engine unmounts the running bundle, swaps the files
 * and, for Restart, opens the new launcher. Works from launcher 5 (which lets
 * the engine reach Aroma's loader); older launchers are told to copy it once. */
#ifndef EB_SELFUPDATE_H
#define EB_SELFUPDATE_H

int  lu_available(void);                     /* this console can swap the launcher itself */
int  lu_stage_from_zip(const char *zip, const char *path_in_zip);   /* 0: staged as .new */
int  lu_pending(void);                       /* a new launcher is waiting */
/* Swap it in now (the game is closing). relaunch: open the app again
 * afterwards. Returns 1 if a relaunch was started. */
int  lu_apply(int relaunch);
int  lu_relaunch(void);                      /* open the app again (no swap) */
void lu_cleanup(void);                       /* at start: remove what an earlier swap left */

#endif
