# !Scale v0.8.3 | Update Reliability (development prerelease candidate)

**NOT a GitHub Release yet.** Keep v0.7.20 marked Latest (stable). When publishing
this development build, set `prerelease=true` and `make_latest=false`.

## Why this update exists

The v0.7.20 GitHub release advertises stable-only background staging, and the
native launchers can check GitHub. However, the v0.7.20 tagged `src/main.cpp`
does not contain the `checkStableReleasesAtMenu` trigger present in the newer
development source. Shipped v0.7.20 menu-trigger behavior must **not** be
claimed as verified based on its release description. This development snapshot
includes menu-triggered checking and user-visible menu feedback; it cannot
retroactively change an already-shipped stable executable.

## v0.8.3 changes relative to v0.8.2

- **Resumable release transfers on Linux/Windows:** durable per-version
  `.scale-updates/download-vX.Y.Z.part` and HTTP Range handling. A matching
  206 Content-Range appends; servers returning 200 cause a safe full restart.
  Complete files are checked against the GitHub asset's SHA-256 and expected
  length before ZIP extraction. Corrupt completed downloads are discarded.
- **Bounded download attempts:** three transfer attempts, socket timeouts and
  a transfer time budget. Interrupted bytes remain for later retries.
- **Persistent network backoff:** after API/download failures, avoid repeatedly
  retrying the same failing request whenever the menu reopens. Backoff starts
  at 30 seconds, doubles on consecutive failures, caps at 30 minutes and
  honors GitHub HTTP Retry-After up to one day. Explicit force checks bypass
  retry backoff.
- **Linux rollback parity:** a next-launch activation records its previous
  executable, and the launcher reverts a new version after a nonzero exit in
  under 30 seconds. Rollback only targets the version actually launched,
  preserves old installations and saves, quarantines the failed version and
  never restarts the game automatically.
- **Windows transfer update:** bounded streamed HTTP download, resume and
  checksum validation replace the old all-or-nothing `WebClient.DownloadFile`.
  Windows already had startup rollback; it remains intact.
- **Main-menu visibility:** status from the updater is written atomically to
  `.scale-updates/status.txt` and shown in the world-selection footer. Messages
  include checking, downloading, verifying, ready-to-restart, installed,
  offline, failed, or up-to-date. Menu and pause-screen version text now comes
  from `scaleversion::Current` instead of the hardcoded `v0.7.20`.
- **Stricter release selection:** stable checks still use `/releases/latest` and
  explicitly reject drafts and prereleases. Asset URLs must also match the
  exact release tag and asset name. Dev builds without an alpha suffix cannot
  be silently downgraded by an older stable update, even without a manifest. No gameplay replacement, save
  backup, or automatic restart occurs in the background.

## Boundaries

- **No GitHub prerelease has been uploaded or published from this snapshot.**
  This source ZIP and incremental patch are not executable installers.
- Linux C++20 compilation/link: passed with Clang at `-O0`, output `!Scale 0.8.3`.
- Python updater/menu tests: 43 passed, including interrupted transfers, HTTP
  Range safety, GitHub 429 Retry-After, and real shell-launch rollback.
- PowerShell runtime behavior: source-reviewed but untested (no Windows runtime
  here). No claim of a verified Windows executable.
- Full game startup, assets, world data, FPS and save-file migration: not
  retested; this source-only archive does not include the 1 GiB terrain rows.
- Existing v0.8.2 tree/scale enhancements are preserved without modification.

## Expected stable channel behavior

| GitHub release | Flag | Listed by `/releases/latest` for stable updater |
|---|---|---|
| v0.7.20 | stable | Yes, currently |
| v0.8.3 | prerelease | No |
| future approved stable | stable | Yes when published as Latest |

The updater does **not** auto-install new development prereleases. Even a
`v0.8.3` asset with an otherwise matching name is excluded when GitHub's
`prerelease` flag is set.
