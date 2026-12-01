# !Scale v0.8.5 | Auto-update failure containment

This is a **source-only developer snapshot**, not a GitHub Release and not a standalone playable Linux/Windows download. It is based on `v0.8.4`. No graphics-backend or rendering implementation was changed.

## Newly found failure paths and fixes

1. **Reinstall loop after a known-bad release crashes.** In v0.8.4 `--force-update` bypassed the blocked release tag, so a manual forced check could restage the exact release whose first launch had just failed. Both Linux and Windows now refuse that tag even for forced checks. `--force` bypasses check cooldowns, not failure quarantine. A publisher should fix a broken release under a *new* tag.
2. **Windows two-launcher activation race.** `Get-Process` alone is not an atomic game-session guard: two launcher processes can both see no running game. The Windows launcher now takes a named per-installation OS mutex before it promotes a staged build and holds it through the game and startup confirmation. A second concurrent Windows launcher refuses to run. The game-running process check remains a defense for independently launched binaries.
3. **Stale cached release after a tag's asset was silently replaced.** Newly verified versions carry a `.scale-asset-origin.json` receipt containing the exact tag, asset name, size, and SHA-256 digest. If a cached version has a receipt that does not match the *currently advertised* GitHub asset, staging refuses it instead of silently activating old files. Old caches without a receipt remain backward compatible, with less provenance assurance. Both platforms record/check receipts.
4. **Power-loss state inconsistency on Linux.** Pending tag, previous version, one-time rollback receipt, and active pointer are now written using an fsynced temporary file, atomic rename, and directory sync when supported. Unsupported directory fsync on some virtual/network filesystems degrades gracefully while preserving atomic rename and file sync.
5. **Stale completely downloaded but mismatched `.part` file on Linux.** A fully cached ZIP with the wrong advertised hash is discarded and refetched immediately rather than causing a failure/backoff cycle.
6. **Cached-directory path guard.** Reject a cached version path or manifest that has become a symlink, rather than following it during validation.
7. **Accurate threat model.** SHA-256 published by GitHub protects against accidental download corruption and mismatched cached assets. It is *not* an independent publisher signature; compromised GitHub credentials can still sign off on a malicious upload. Avoid calling digest-verified assets "signed".

## Preserved behavior

- Stable-channel discovery uses GitHub `/repos/Reblebro/-Scale/releases/latest`, rejects prereleases and drafts, and never downgrades a newer installed/development build.
- Main-menu discovery is background-only; activation remains next-launch through the bundled launcher. No forced restart or save wipe.
- The existing download resume, backoff, ZIP path checks, preactivation validation, save backups, and one-time rollback safeguards remain.
- Renderer/backend selection is explicitly deferred to a subsequent update.

## Verification

- **62/62 Python updater and connection tests pass** (local synthetic release fixtures, no real GitHub download).
- **Linux Clang C++20 compilation and linking pass**; `--version` emits `!Scale 0.8.5`.
- Linux shell syntax and Python syntax pass; v0.8.5 source and v0.8.4-to-v0.8.5 patch are verified against a clean extracted prior snapshot.
- **Windows PowerShell script is modified and source-reviewed, not executed.** Neither a Windows native build nor a real Windows double-launch test ran here.
- Real game-world play, actual staged GitHub release update, sudden physical power-loss testing, and GitHub publication were not performed.

## Critical limitations

The already-published stable `v0.7.20` cannot gain the newer main-menu updater dispatch just because v0.8.5 development source exists. A separately built and published stable update is required for existing stable players. The source snapshot is not published as a prerelease unless explicitly created on GitHub with `prerelease=true` and `make_latest=false`.
