# !Scale v0.8.22 prerelease | Passive DualSense gyroscope

This is a **technical preview**, not an automatic stable update.

## What is included

- SDL2 2.0.14+ discovery of `SDL_SENSOR_GYRO` on supported controllers.
- Opt-in sensor activation while !Scale is focused, automatic deactivation
  when unfocused, and cleanup when the controller disconnects.
- Passive sample of X/Y/Z angular velocity (pitch/yaw/roll), in radians/second.
- Detection of unsupported controllers, failed enable/read operations,
  and non-finite sensor values; invalid readings are discarded.
- A non-interactive status indicator in Settings:
  `Gyro: SAMPLING (unmapped)`, `Gyro: FOUND (unmapped)`, or
  `Gyro: NOT DETECTED`.
- The DualSense touchpad event reliability/menu-gesture improvements from PR #9.
- Gamepad fallback: Xbox and virtual Xbox profiles retain their prior bindings.

## Explicitly not implemented

Gyro has **no game controls yet**. It cannot move the player, alter the
camera or rifle aim, trigger actions, navigate menus, or fire weapons.
Sensor samples are only available to the controller subsystem for future
experimentation. No orientation integration, calibration UI, accelerometer,
haptics, or adaptive triggers are implemented in this preview.

Hardware gyro accessibility depends on SDL's active gamepad driver. Steam Input
emulating an Xbox controller may conceal gyroscope reporting. Tests run with
simulated SDL inputs; physical DualSense USB/Bluetooth behavior is not yet
certified.

## Safety and release channel

GitHub tag: `v0.8.22`, flagged **prerelease** with Latest=false.
Stable channel remains `v0.8.21`. The normal auto-updater uses GitHub's
stable Latest endpoint and will not roll out this preview automatically.

Linux and Windows preview ZIPs and SHA256SUMS are built and published only
if both platform verification jobs succeed. Steam installers are intentionally
omitted because their scripts install the stable release channel.
