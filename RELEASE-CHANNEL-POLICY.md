# !Scale release channel policy

- **GitHub Latest is the default public channel.** Publish each tested Windows + Linux build as a new stable semantic-version GitHub Release (`--latest`, not `--prerelease`), after both platform release gates pass.
- Never overwrite an existing tagged release's executable or assets. The new stable tag becomes Latest; old verified versions remain available for rollback and historical checks.
- Normal double-click `scale-frontier` / `!Scale.exe` launches delegate to their platform's `Play-!Scale` updater-aware launcher automatically. The standalone Steam-library installers use the same entrypoints.
- Both launchers check `/releases/latest` in the background on launch, stage a SHA-256 verified package while gameplay continues, and activate only at the next safe launch. In-game menu checks also discover stable versions without replacing a running executable.
- The default is **auto-update ON**. An explicit `--skip-update` or `SCALE_DISABLE_UPDATE_CHECKS=1` is an opt-out. The game respects Steam-managed installs (Steam updates those); it never writes to Steam app manifests or player save data.
- Never accept prereleases or drafts through the stable client, and never release source-only or single-platform packages as Latest. Windows/ Linux full package gates, update rollback, and complete world assets remain mandatory.
- Native DX11/DX12 full-game rendering, RTX and DLSS are not yet implemented; those experimental previews are not advertised as native gameplay renderers.
