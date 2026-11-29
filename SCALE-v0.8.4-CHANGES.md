# !Scale v0.8.4 | Diamond-Tether GitHub Update Hardening

**Development source snapshot; not published to GitHub.** Build number: `0.8.4`. If a GitHub Release is subsequently created, set `prerelease=true` and `make_latest=false`. Leave the v0.7.20 stable release untouched.

## Connection audit

The intended pipeline is:

`Main menu (src/main.cpp) -> detached updater process -> official GitHub releases/latest -> stable-only release & exact platform asset -> HTTPS download -> SHA-256 validation -> safe ZIP extraction -> staged version -> next launcher start -> validation + save backup -> version-pointer activation -> short startup rollback window -> confirmed installation.`

Linux: `src/main.cpp` dispatches `updater/scale_update.py --menu-check`; the standalone launcher `Play-!Scale.sh` activates an already staged update before launch, then starts an independent release check. Windows: menu dispatches `updater/Scale-Updater.ps1 -BackgroundCheck -MenuCheck`; `Play-!Scale.cmd` delegates launch activation to the PowerShell script. Menu activity cannot activate or replace a running game.

The GitHub release *tag* v0.7.20's own `src/main.cpp` was checked: it does **not** contain the newer menu update dispatch. That shipped build's release description is **not** proof of menu-triggered checks; its launcher behavior is separate. The `v0.8.4` source *does* contain first-entry and menu-return dispatch. Neither this snapshot nor a future prerelease can retroactively patch the already downloaded v0.7.20 binary.

## Hardening relative to v0.8.3

1. **GitHub request budget:** successful main-menu checks now respect a 10-minute cooldown instead of a 30-second one. Ordinary launch checks retain the one-hour cooldown; force checks explicitly bypass both. Failed requests retain exponential backoff, rate-limit awareness, and atomic retry state.
2. **One-time rollback receipt on Linux and Windows:** new activations are marked unconfirmed before the active-version pointer changes. A quick unsuccessful launch may revert that exact unconfirmed version. Successful exit or running at least 30 seconds disarms the receipt. Later unrelated quick failures cannot silently downgrade a previously confirmed installation. Windows retains automatic recovery; Linux does not restart game automatically.
3. **Session locking on Linux:** the launcher takes an OS lock for one game session per installation. A second launcher refuses to start concurrently rather than racing through an activation and risking save backup during active writes. Direct CLI activation defers while the session lock is held. Background workers do not inherit the session lock. Read-only installs and systems without `flock` still launch the existing game but leave pending updates staged.
4. **Executable identity verification:** Linux now runs the staged game with `--version` and checks exact identity against the release manifest and tag after `--check-install`. Windows already did this.
5. **Bounded Windows verification:** the Windows executable's `--check-install` process now times out after 60 seconds instead of blocking indefinitely.
6. **Correct restart instruction:** the in-menu status now tells users to restart **via the launcher**, since opening the raw binary does not activate a staged update.
7. **Regression contracts:** added tests for both menu dispatch sites, official GitHub endpoint, stable-release-only selection, staging-only menu checks and release-package updater inclusion.

Preserved from v0.8.3: resumable Range downloads, HTTPS-only redirects, size/digest checks before extraction, archive path guards, OS file locks for updater transaction, save snapshots, staging and atomic active-pointer promotion, previous-version recovery, and status messages.

## Test evidence

- **54/54 Python tests passed**, with new failure-injection tests for mismatched executable versions, confirmation disarming rollback, stale-version confirmation rejection, menu API throttle, game-session locking and two simultaneous Linux launch attempts. Tests use local fake release metadata/bundles and do not install real GitHub assets.
- **Linux C++20 Clang build/link passed**, game `--version` prints `!Scale 0.8.4`.
- **POSIX launcher syntax check passed**, and the end-to-end fake-launch tests ran on Linux.
- **Windows PowerShell updated and source-reviewed only.** No Windows PowerShell runtime or Windows native build was available, so Windows execution remains **untested**.
- Full game startup with real assets/world, release upload, actual network download, performance, GPU and game save migrations were **not verified**.

## Remaining risks, deliberately not hidden

- No updater is literally unbreakable: GitHub downtime, missing files, failed disks, malware or compromised release credentials can still cause trouble. Digests obtained from GitHub protect against download corruption; they are **not an independent publisher signature**.
- The old `v0.7.20` binary cannot acquire new menu-dispatch functionality through this prerelease. Its bundled launcher must be used to receive stable updates, and that actual shipped launcher still needs an end-to-end installed-player verification.
- A developer ZIP is **not a playable Linux/Windows release**, and this snapshot is **not a GitHub prerelease yet**. Publication and Windows runtime testing remain separate tasks.
