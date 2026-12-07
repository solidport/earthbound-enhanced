/* Bumped whenever the launcher changes in a way engines depend on (new
 * system functions in its symbol table, new loader features). Published in
 * the release manifest as "min_launcher" so the updater can tell whether a
 * new engine needs a new launcher first. */
#define EB_LAUNCHER_VERSION 6   /* 2: HTTPS (curl), engine.old fallback
                                   3: network thread in the launcher (eb_net_*), crash screen
                                   4: eb_net_post (HTTP POST), SYSRelaunchTitle and
                                      SYSLaunchMenu (Restart and update, Exit)
                                   5: OSDynLoad_* so engines can reach any system
                                      function themselves: launcher updates should
                                      rarely be needed again
                                   6: game.elf optional: self-building engines make the game
                                      code from the ROM (eb_codegen_place) */
/* The oldest launcher the current engine still runs on. New launcher
 * functions are used through weak symbols, so older launchers keep working
 * with those features reduced. Published as "min_launcher". */
#define EB_MIN_LAUNCHER 3
