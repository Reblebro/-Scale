# v0.7.20 release candidate: cumulative source and safe updater handoff

Original PR: https://github.com/Reblebro/-Scale/pull/1
Head: 4bf03941984ef64429d37681ae497696fd86ff0d

## v0.7.20 release candidate (NOT a public binary release)

Includes the verified cumulative source patcher and release notes for !Scale v0.7.20. The patcher embeds the complete updated source payload and preserves unknown local edits rather than blindly overwriting them.

### Safe automatic-update contract
- Consume only stable, published GitHub Releases, excluding drafts and prereleases.
- Stage and validate downloads while the current game runs.
- Activate the updated executable at the next normal launch, with save snapshots and previous-version rollback.
- Avoid forced restarts or copying active saves.

### Pending release blockers
- Build and run a native Windows x64 executable.
- Verify PowerShell launcher, staged activation, rollback, offline startup, and interrupted downloads on Windows.
- Create and validate a correctly named Windows ZIP asset and SHA-256 digests.

**Do not mark this release candidate as production-ready or publish a non-prerelease GitHub Release until the Windows checks pass.** No Release assets or GitHub Releases were created by this PR.
