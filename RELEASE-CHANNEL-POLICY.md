# !Scale release channel policy

- `v0.7.20` is the currently published stable Latest until a newer full, tested Windows and Linux release is published.
- `v0.8.16` is an explicitly approved stable release **candidate**, not yet published. Approval to promote is conditional on both Windows and Linux full-asset builds, installation checks, genuine Windows gameplay validation, and end-to-end v0.7.20 update/rollback testing.
- `/releases/latest` remains the stable updater endpoint. Drafts and prereleases must never activate on stable clients.
- Experimental or source-only v0.8.x snapshots must not be published as Latest, even if they have a newer numeric version.
- Release packages must include matching executables, genuine world rows, assets, a launcher, updater, SHA-256 digests, and release manifest.
- Publishing the GitHub source branch does not create a Release or change the Latest badge.
- New standalone installers may place a fully verified release in an existing Steam library. They must not overwrite Steam-owned app directories and do not register an official Steam app.
