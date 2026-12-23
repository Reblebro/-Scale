# !Scale v0.8.23 prerelease: Contextual DualSense controls

## Included now

**Command wheel**: Long-hold one finger on the touchpad for ~380 ms while exploring. Slide in one of six radial directions, then lift to select Inspect, Inventory, Map, Craft, Flashlight, or Materials. Quick swipes retain their earlier day/night and material actions. Xbox/PlayStation Create/View long-hold (420 ms), keyboard T, right stick, arrow keys and mouse provide alternatives. K opens the inspector directly.

**Gyro precision aiming**: Settings has an OFF-by-default Gyro Aim option and independent sensitivity. While ADS and holding a rifle, valid gyro angular-rate readings can make small adjustments to camera yaw/pitch. Mouse and right-stick aiming remain available, and the filter drops readings outside the allowed context.

**Object inspection**: Inspect the equipped rifle or currently selected build material in a rotatable 3D preview. Gyro rotation is an independent OFF-by-default toggle, with right-stick, mouse drag and arrow-key controls available regardless.

**North's touch terminal**: The existing North armory uses the touchpad as a selection cursor, with physical click to purchase. Mouse clicks, D-pad/keyboard and Enter keep the same functionality. Day/night gestures do not run inside the terminal.

**No aircraft controls yet**: Gyro-driven aeronautic controls are a future option only after !Scale has flyable aircraft. No vehicle mapping exists in this build.

## Testing and limits

This is a GitHub prerelease, not an automatic stable update. Linux and Windows native builds and regression tests are required before assets are published. Physical DualSense USB/Bluetooth behavior and Steam Input sensor forwarding still need hardware verification. The chosen inspector currently uses the existing rifle 3D model or a preview cube with the selected material texture; it is groundwork for richer item-specific models.

Versioned save settings remain compatible with old worlds; default gyro mode is disabled. Xbox/controller and keyboard actions are preserved.

Stable channel: `v0.8.21`. Preview tag: `v0.8.23`, `prerelease=true`, `Latest=false`.

## Advanced context (realism sprint)

The in-game Settings → DualSense advanced controls page enables adjustable,
timestamp-integrated Scout Sub yaw, roll and pitch trim, retains independent ADS
and inspection aim, and exposes gyro dead zone, vehicle sensitivity, roll
inversion, and touch sensitivity. Vehicle gyro starts Off; no input is retained
on focus loss, stale samples, exit, or context transition. All thrust still
passes the existing water/solid hull constraint. No motion blur is introduced.

Advanced gestures are optional: spread/pinch and two-finger vertical gestures
request existing scale tiers; on Keeper Map a two-finger drag pans and pinch
changes map scale, while a single directional flick moves between field tabs.
A centre click places the current personal waypoint (not a quest marker).
L3+R3 remains the time toggle. Disabling advanced gestures restores previous
touch bindings. The separate optional dualsense2 save line preserves old saves.
SDK and injected SDL event tests do not certify physical PS5 controller behavior.
