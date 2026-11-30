# !Scale v0.8.23 | Contextual DualSense technical prerelease

This branch is a **technical prerelease only**. It is not promoted to GitHub Latest and the normal stable game updater will not install it. Stable remains v0.8.21 until a separate validated stable promotion.

This preview builds on the tested v0.8.22 passive gyro/touchpad event branch and adds four optional interactions:
- Touchpad hold (380 ms) for the contextual six-action wheel, choosing with a finger slide. Keyboard T or a held Xbox/PS Create-View button opens the same wheel; mouse, arrow keys, and sticks can select.
- Opt-in gyro precision aim only while the rifle is aimed down sights, with adjustable sensitivity, motion deadzone, and smoothing. The right stick and mouse keep working.
- Opt-in gyro inspection for rifle and selected material previews, with right stick, arrow keys and mouse-drag alternatives. K opens inspection directly.
- North's existing armory terminal accepts touchpad positioning/click confirmation without losing mouse, D-pad or keyboard access.

The input contexts cancel conflicting actions, preserve existing quick touchpad swipes, and leave special controller hardware optional. Gyro aim and gyro inspection are disabled by default. Gyro changes and preference values can be saved and loaded with the world.

**Future reservation:** optional gyro aircraft control is planned only after vehicles exist; it is not implemented or activated by this release.

The preview must pass native controller and gyro tests, full game builds and self-tests, Linux/Windows ZIP verification and SHA-256 hashing before being published as `v0.8.23` with `--prerelease --latest=false`.

Physical DualSense Bluetooth/USB behavior is not certified by automated simulations. Steam Input or a virtual Xbox driver may hide actual gyro/touchpad events.

The normal launcher fetches GitHub's stable `/releases/latest`; this preview is deliberately excluded.
