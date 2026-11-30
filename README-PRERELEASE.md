# !Scale v0.8.22 | Stable Latest release

!Scale v0.8.22 is a stable-release update candidate. It will be published as a new **GitHub Latest stable** release only when both Linux and Windows CI build, installer and archive checks succeed.

## Auto-updates are on by default

- Double-clicking `!Scale.exe` on Windows or `scale-frontier` on Linux now automatically enters the platform's updater-aware `Play-!Scale` launcher.
- The normal game launcher checks GitHub Releases `/releases/latest` in the background each launch and at the menu. It never blocks gameplay on downloads or swaps an executable while a game is running.
- Validated downloaded updates activate on the following launch, with rollback/quarantine on early startup failure. Local saves are not replaced.
- Updates remain explicitly disabled by `--skip-update` when using a `Play-!Scale` launcher or `SCALE_DISABLE_UPDATE_CHECKS=1`, and the Steam-owned game environment is respected.
- `--version`, `--self-test`, `--check-install`, and other command-line diagnostics execute without update delegation.

## Release policy

This version is a **new stable tag** and replaces the value of GitHub Latest when published. Earlier tags and assets are not modified, and no prerelease is created. Complete Linux and Windows ZIPs and SHA-256-verified assets are mandatory for stable publication.

Experimental DX11/DX12 geometry previews are separate from the OpenGL full-game renderer.

## Gameplay and performance
- Sprint is press-to-activate, releases automatically after neutral movement, never toggles off from repeated sprint presses.
- Separate, saved joystick aiming sensitivity in the Settings home panel.
- Modern-world terrain uses directional asynchronous prefetch with fewer archived bytes read, while forts construct nearby-first with cached geometry.
- North has an interactable home-block console to buy rounds and rifle modifications.
- Rifle starts with a 12-round magazine; the retired pistol item ID is preserved for safe migration.
- The predator now withstands many more rifle hits than before.

## Xbox and PlayStation 5 controller support

See [the dual-controller layout](CONTROLLER-LAYOUT.md). PS5 DualSense supports one-finger day/night and material swipes, two-finger map/flashlight shortcuts and smooth half-hour time scrubbing; touchpad click still toggles the day/night phase. Xbox continues using L3+R3; both controllers retain the same jump, weapon, reload/crafting, scale, flashlight and map controls.


## v0.8.22 Gyroscope technical prerelease

This **prerelease is not the stable update channel**. It includes the earlier
DualSense touchpad gesture reliability branch and adds passive gyroscope
sensor discovery and X/Y/Z angular-rate sampling (radians per second).
Settings reports sensor availability and sampling status.

No gyro data drives gameplay, navigation, camera, aim, firing or movement.
Users can decide future mappings after hardware testing. The stable updater
continues to resolve the last validated stable GitHub Latest release.
