# !Scale release channel policy

- **GitHub Latest is the default public channel.** Publish each tested Windows + Linux build as a new stable semantic-version GitHub Release (`--latest`, not `--prerelease`), after both platform release gates pass.
- Never overwrite an existing tagged release's executable or assets. The new stable tag becomes Latest; old verified versions remain available for rollback and historical checks.
- Normal double-click `scale-frontier` / `!Scale.exe` launches delegate to their platform's `Play-!Scale` updater-aware launcher automatically. The standalone Steam-library installers use the same entrypoints.
- Both launchers check `/releases/latest` in the background on launch, stage a SHA-256 verified package while gameplay continues, and activate only at the next safe launch. In-game menu checks also discover stable versions without replacing a running executable.
- The default is **auto-update ON**. An explicit `--skip-update` or `SCALE_DISABLE_UPDATE_CHECKS=1` is an opt-out. The game respects Steam-managed installs (Steam updates those); it never writes to Steam app manifests or player save data.
- Never accept prereleases or drafts through the stable client, and never release source-only or single-platform packages as Latest. Windows/ Linux full package gates, update rollback, and complete world assets remain mandatory.
- Native DX11/DX12 full-game rendering, RTX and DLSS are not yet implemented; those experimental previews are not advertised as native gameplay renderers.

- **Explicit preview/tester opt-in:** prerelease ZIPs must be packaged with `--channel preview` for Linux and `-Channel preview` for Windows builds. Their manifest selects the GitHub published releases catalog and allows newer prereleases. Ordinary installations remain stable-only and do not change channels automatically.
- **First-install guarantee:** generated `world/row-*.bin` data is a game asset, not a save. Actual player saves and profile directories are forbidden in packaged distributions. Existing saved worlds stay in their per-user folder and are never deleted during updates.
- **Safe menu promotion:** a staged and verified update can trigger one bounded restart from the world-free main menu through the launcher. No running world or open save is replaced.

## Player-updatable release gate

Before announcing a release, rehearse the upgrade from an installed copy of the
previous public build on native Linux and Windows. Verify that the in-game update
is discoverable, the verified payload is staged without interrupting gameplay,
and a safe restart launches the new version into gameplay. Verify save bytes and
the recovery path on a failed startup. Record the baseline version, tag, asset
hash, platform, and outcomes. A successful build or downloadable CI artifact is
not this proof. Announce preview builds only when players already opted into the
preview channel can update into them in-game.

Prefer a terrain-reuse package when the published baseline and candidate world
hashes agree; still provide a complete first-install package. When the compact
asset depends on missing or incomplete local terrain rows, the updated client
selects the full verified asset for that same release before any payload
transfer. It keeps separate resume caches and never falls back because an
archive failed its checksum. Never advertise a smaller update as a live result
before testing the exact payload.

`tools/rehearse_linux_update.py` isolates the real shipped Linux launchers and
packages in a temporary installation. Run it with `--baseline`,
`--baseline-sha256`, `--candidate`, and `--candidate-sha256`. This checks local
delivery, staging, relaunch, rendering, and save preservation. Run it again with
`--failure-first` to exercise the real launcher rollback and quarantine on an
early graphics startup failure. Run with `--menu-restart` (requires a C compiler)
to prove the real Linux world picker discovers the fixture and relaunches once
without touching saves. These are local transport fixtures, not a live feed test.
Windows CI rehearses the shipped updater with exact cached candidate bytes and
fixture metadata, including the real world picker, clean relaunch, preserved
save bytes, and separate rollback proof. Neither fixture changes or verifies
live release delivery.

A candidate must be newer than the installed executable for every cohort in
scope. A publicly downloadable preview can report the next numeric version
even when its GitHub tag has a suffix. After the v0.8.26 desktop preview,
rehearse v0.8.27 against both stable v0.8.25 and that actual preview bootstrap.
Do not reissue a same-version package and call it an in-game update.
