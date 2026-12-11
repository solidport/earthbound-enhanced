/* Bumped whenever the launcher changes in a way engines depend on (new
 * system functions in its symbol table, new loader features). Published in
 * the release manifest as "min_launcher" so the updater can tell whether a
 * new engine needs a new launcher first. */
#define EB_LAUNCHER_VERSION 11  /* 2: HTTPS (curl), engine.old fallback
                                   3: network thread in the launcher (eb_net_*), crash screen
                                   4: eb_net_post (HTTP POST), SYSRelaunchTitle and
                                      SYSLaunchMenu (Restart and update, Exit)
                                   5: OSDynLoad_* so engines can reach any system
                                      function themselves: launcher updates should
                                      rarely be needed again
                                   6: game.elf optional: self-building engines make the game
                                      code from the ROM (eb_codegen_place)
                                   7: cleans up when the app exits (crash handlers removed,
                                      network thread and libraries closed): fixes the console
                                      hanging at power-off
                                   8: HOME works on every controller on the error screen;
                                      first launcher installed by the game itself (M2C) 
                                   9: Home Menu icon and boot images (no code change)
                                   10: boot images without the ROM line (no code change)
                                   11: code copied in place is checked before copying it
                                       another way: in the Cemu emulator the engine and
                                       game code then run at full speed */
/* The oldest launcher the current engine still runs on. New launcher
 * functions are used through weak symbols, so older launchers keep working
 * with those features reduced. Published as "min_launcher". */
#define EB_MIN_LAUNCHER 3
