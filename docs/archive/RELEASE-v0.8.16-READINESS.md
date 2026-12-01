# !Scale v0.8.16: stable-release candidate and Steam installers

The user has approved stable promotion **when the release can actually update a Windows and Linux player safely**. These files are prepared, but this source snapshot is *not* itself a playable ZIP or a published GitHub Release.

## Implemented

- Windows installer: double-click `Install-Scale-to-Steam.cmd` to use native PowerShell. No Python requirement. Downloads **Latest stable** only, verifies the GitHub SHA-256, checks complete ZIP contents, detects Steam libraries and existing managed games, stages and validates the binary before switching the install, and backs up prior standalone installations when `-Replace` is used.
- Linux installer: `Install-Scale-to-Steam.sh` calls `steam_installer.py` (Python 3 standard library). No arguments selects Latest stable. Exact archive checks, Steam discovery, version/installation validation and backups are built in. `--archive <zip>` installs an already-downloaded complete release; `--steam-library <root>` overrides discovery.
- Both installers install in `steamapps/common/!Scale` in the selected Steam library. They **do not add an owned Steam game, Steam shortcut, or modify Steam app manifests**. They refuse to overwrite directories Steam itself manages. Players use `Play-!Scale.sh` or `Play-!Scale.cmd` to get automatic stable-release checks on launch.
- Both installers preserve the old standalone install as a backup on explicit replacement; they never modify per-user save files.
- `src/scale-version.hpp` and Windows build identity changed to `0.8.16`.

## Important blockers to a genuine Latest stable release

1. Create the full Linux binary archive with authentic assets and all 128 world terrain rows; pass `release_gate.py` and a real in-game play session. The source ZIP does not contain these heavy assets.
2. Compile and run **Windows x64** on a Windows host with MSVC/SDL2. Verify `--version`, `--check-install`, `--self-test`, gameplay launch, saving, loading, menu navigation, and updater activation/rollback. Source/static tests are insufficient.
3. Inspect the **actual installed v0.7.20 launchers**, not merely its Git tag, to confirm asset naming, version detection, and update eligibility. A new Latest release will affect all installed stable players, not just a guinea pig.
4. Use a GitHub action/API with Release creation and asset upload. The current connected GitHub actions expose Git commit/branch operations but do **not** expose GitHub Release creation or binary-asset upload. Committing files does not change Latest.
5. Publish *both* Windows/Linux full ZIPs under the correct `v0.8.16` tag with correct `sha256:` asset digests and `prerelease=false`. Do not publish a new Latest containing only source code or a partial set of platforms.

## Notes

- Installing a standalone game in Steam's `common` folder does not make it appear in the Steam library automatically.
- The DirectX 11/12 paths remain separate native previews; Windows gameplay still uses OpenGL. Those experimental renderers are not to be advertised as fully working in the stable release.
- Steam-managed installations should be updated through Steam, not replaced by this standalone installer.
- Existing `v0.7.20` players using the launchers receive stable versions from `/releases/latest` and should ignore prereleases, but a live cross-version test is still required.
