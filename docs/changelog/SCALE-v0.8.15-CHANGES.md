# !Scale v0.8.15 | Release-candidate stabilization

This source-only prerelease candidate focuses on **releasing safely**, not changing
normal gameplay or making unfinished graphics backends the default.

## Added

- `release_gate.py`: a fail-closed prepublication inspection of the exact Linux
  or Windows ZIP that would be uploaded to GitHub. It checks canonical release
  tags, matching archive manifests, required updater scripts, correct Linux or
  Windows executable names, essential fonts, Windows SDL2.dll, inherited-world
  format, and all 128 terrain rows for complete releases.
- ZIP security and integrity checks: case-insensitive duplicate paths, ZIP
  traversal and malformed paths, symlinks/devices, out-of-range archive size or
  entry counts, and a full decompression/CRC scan. Reports SHA-256 of the exact
  candidate archive for use in a release checksum manifest.
- Linux executable identity preflight: unpack executable and execute `--version`
  to catch tag/executable mismatches *before* publication. Also rehearse
  `--check-install` with correctly shaped temporary assets/world files.
- Windows portability: the release gate does not import Linux-only `fcntl`.
  Native Windows compilation, version execution and actual DXGI validation
  still require a Windows runner; the portable gate never claims they passed.
- `package_release.py` CLI now runs the gate by default and deletes output if
  verification fails. `--no-preflight` exists for test fixtures only and must
  never be used for publishing.
- 16 focused release-gate and compatibility tests. They simulate a stable
  updater seeing a prerelease, staged activation, rollback, quarantine, wrong
  executable versions, archive integrity faults, and Windows static gating.

## What has *not* changed

- Stable-channel GitHub URL: `/repos/Reblebro/-Scale/releases/latest`.
- No prerelease is eligible for v0.7.20 stable players without explicit new
  channel-selection support (which is not part of this update).
- Normal OpenGL gameplay, save locations, and the Windows DX preview paths.
- No asset or test fixture with placeholder terrain/fonts is publishable.

## Release blocking gates

1. Rebuild Linux x64 and Windows x64 packages with actual assets and terrain,
   and pass the release gate on both final ZIPs.
2. Verify Windows native executable version, installation check, and updater
   rollback/recovery on an actual Windows runner.
3. Check the exact v0.7.20 **distributed launchers** for update compatibility;
   the public v0.7.20 source tag does not itself contain the menu update trigger
   or `--version` command, so it cannot establish the behavior of installed
   binaries by itself.
4. A GitHub prerelease requires a tool with Create Release and asset-upload
   permissions. This environment's connected GitHub tool lacks both actions.

**Release intent:** v0.8.15 must be prerelease=true and make_latest=false.
Nothing in this snapshot is a published release, a verified full playable ZIP,
or a successful test of GitHub's live download endpoint.
