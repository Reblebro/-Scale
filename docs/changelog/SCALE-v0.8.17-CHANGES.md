# !Scale v0.8.17 | Latest stable default auto-updates

- Normal double-click launch of Linux `scale-frontier` and Windows `!Scale.exe` now automatically delegates to the bundled `Play-!Scale` launchers when there are no CLI arguments. No separate setup toggle or manual update launcher choice required.
- Prevents launcher recursion using `SCALE_UPDATER_LAUNCHER` and respects both explicit update opt-out and Steam-managed installations.
- Direct command-line diagnostics like `--version`, `--self-test`, and `--check-install` remain local and never trigger background network requests.
- Existing SHA-256 validation, staged activation on next launch, save protection, stable-only GitHub Latest channel, automatic rollback and quarantine are preserved.
- CI builds both Linux/Windows full game distributions, validates them and publishes only a newly tagged stable release. Never reuploads under an existing version or creates a prerelease.
