/* Bumped whenever the launcher changes in a way engines depend on (new
 * system functions in its symbol table, new loader features). Published in
 * the release manifest as "min_launcher" so the updater can tell whether a
 * new engine needs a new launcher first. */
#define EB_LAUNCHER_VERSION 3   /* 2: HTTPS (curl), engine.old fallback
                                   3: network thread in the launcher (eb_net_*), crash screen */
