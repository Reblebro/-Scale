# !Scale v0.7.20 — stable release candidate, not publicly published

Date: 2026-11-28
Repository: https://github.com/Reblebro/-Scale

## Version and release policy

- `v0.7.20` is the stable version specifically approved by the project owner. The files in this package are release **candidates** until Windows runtime and native build validation finish.
- Future incremental development builds should use semantic prerelease tags such as `v0.8.1-alpha.1`, `v0.8.2-alpha.1`, etc., with GitHub's `prerelease` flag enabled; never publish another stable version without explicit owner approval.
- The automatic updater queries GitHub's `GET /repos/Reblebro/-Scale/releases/latest` endpoint and explicitly rejects `draft: true` and `prerelease: true`. It never updates to random branch commits or prereleases.
- A public release requires a Windows x64 ZIP attached as `!Scale-v0.7.20-Windows-x64.zip`. An optional validated small update ZIP is `!Scale-v0.7.20-Windows-x64-update.zip`.

## Behavior on the player's Windows computer

- Players start from `Play-!Scale.cmd`; invoking `!Scale.exe` directly bypasses the updater. The first upgrade from an older bootstrap depends on that bootstrap's launcher behavior.
- Startup uses the already selected, working game immediately. A separate PowerShell worker checks GitHub stable releases (no more than once an hour unless forced) and downloads a ZIP into isolated staging while the game is running.
- The worker checks the GitHub asset's declared size, SHA-256 digest, archive paths/types, matching internal version manifest, required fonts and 128 terrain rows, and the new executable's `--check-install` and `--version` checks.
- Downloads and validation must NOT replace the running game executable, change the current version pointer, copy active saves, or force a restart. The previous executable is retained.
- A newly staged version is only selected at the next natural launch, before a game world is opened. At that point the launcher verifies again and takes a save snapshot before atomically switching versions. If another !Scale process is running, no activation occurs.
- On a quick startup failure, it rolls back to the prior version and marks the failed release blocked. `Recover-!Scale.cmd` permits explicit rollback after later failures. No automatic relaunch or restart loop.
- Offline start, bad download, unsupported ZIP, update timeout, or failed validation leave the old executable usable.
- Steam-managed installs are skipped to avoid interfering with Steam's own update process.

## Validation performed

- Actual optimized Linux 0.7.20 executable built and linked; `--version`, `--check-install`, and `--self-test` pass.
- The Python updater has 24 passing automated tests, covering stable-only filtering, staged downloads, checksum/version rejections, snapshot-on-activation, rollback protection, offline behavior, and other failure modes.
- A real compiled Linux `-update.zip` package was staged and activated in a local end-to-end fixture; its previous binary was retained.
- The cumulative source patcher successfully installs source into the known earlier revision and is idempotent (38/38 managed source files after reapplication).
- Built Linux full and small-update ZIPs are development artifacts; they are NOT yet a public GitHub Release.

## Outstanding Windows release gates

1. Build `!Scale.exe` with `Build-Windows.ps1` from the included complete C++ source on Windows using Visual Studio C++ x64 and Python 3. The script checks the executable's identity, required world and font assets, and model/terrain self-tests.
2. Validate Windows PowerShell 5.1 launcher, background worker, full/small-asset install, offline mode, prior-version recovery, and running-game non-interruption on a Windows test environment.
3. Only then publish `v0.7.20` as a *non-prerelease* GitHub Release with the Windows ZIP asset(s) and matching SHA-256 digests.
4. The test player must launch the *updater-enabled launcher*. The old standalone executable cannot acquire updater capability retroactively.

## Important boundaries

- Actual RTX hardware ray tracing and NVIDIA DLSS are **not implemented** in this OpenGL game. Earlier S18 work supports device reporting and graphics profiling only.
- Live hot replacement of C++ code within an already running process is **not** available; the download is restartless but code activation waits for the next user-initiated launch.
- This package does not modify your GitHub release settings or publish assets. The test player's Windows system has not been remotely accessed.

## Repository source package

This ZIP includes all current `src/*.cpp` and `src/*.hpp` files from the 0.7.20 source tree, Windows/Linux launchers, updater, release packaging scripts, and tests, but not the >1 GiB terrain files. The full Linux candidate game ZIP carries the terrain assets.

The standalone cumulative patcher is also included. Its source compatibility checks intentionally reject unknown edits rather than overwriting them.