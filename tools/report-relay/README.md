# Problem-report relay

The game can send its log to the developer when the player turns on
**Enhanced Options > Advanced > Send problem reports** (off by default), or
picks **Send a report now**. The game never contains a GitHub key, so it
posts to this small relay, which files the report as a GitHub issue (or adds
it to the open issue for the same problem).

## Set up (once, about 10 minutes, free)

1. **GitHub token.** GitHub > Settings > Developer settings > Fine-grained
   tokens > Generate. Repository access: only `earthbound-enhanced`.
   Permissions: **Issues: Read and write**. Nothing else.
2. **Label.** In the repository, create the label `auto-report`.
3. **Worker.** In Cloudflare (free plan) > Workers > Create > "Hello World",
   replace the code with `worker.js`, deploy. Under Settings > Variables add:
   - `GITHUB_TOKEN` (as a secret): the token from step 1
   - `REPO`: `solidport/earthbound-enhanced`
4. **Tell the game.** In the repository: Settings > Secrets and variables >
   Actions > Variables > New variable `REPORT_URL` = the worker's address
   (e.g. `https://eb-reports.<you>.workers.dev`). The next release's version
   files include it, and the game picks it up when it checks for updates.

## What is sent

Version, platform, launcher version, whether it was a crash, and the end of
the log (at most 48 KB). Logs contain the game's own messages (screens,
settings, controller names, timings); no account names or console IDs.

The relay accepts one report per address per minute and at most 160 KB.
