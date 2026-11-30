# !Scale gamepad controls | Xbox and PS5 DualSense (v0.8.23)

SDL2 maps the Xbox and DualSense face-button positions to the same game commands. Sprint (Control/L3) arms on a press and automatically disengages when movement stops. Repeated sprint presses while moving do not disable it. Joystick look sensitivity is independently adjustable in Settings.

| Gameplay | Xbox controller | PS5 DualSense |
|---|---|---|
| Jump / menu confirm | A | Cross (×) |
| Interact / menu back | B | Circle (○) |
| Reload rifle / crafting when no rifle equipped | X | Square (□) |
| Switch or holster weapon | Y | Triangle (△) |
| Fire / mine | RT | R2 |
| Aim / place | LT | L2 |
| Grow | LB | L1 |
| Shrink | RB | R1 |
| Walk and look | Left and right sticks | Left and right sticks |
| Sprint and crouch | L3 / R3 | L3 / R3 |
| Map and flashlight | D-pad ↑ / ↓ | D-pad ↑ / ↓ |
| Material selection | D-pad ← / → | D-pad ← / → |
| Inventory | View | Create |
| Pause | Menu | Options |
| Skip day/night | Click both sticks L3 + R3 | **Click the touchpad** (both sticks also work) |
| Set noon / midnight | Same L3+R3 toggle | **One-finger swipe up / down** |
| Previous / next material | D-pad left / right | **One-finger swipe left / right** |
| Open map / flashlight | D-pad up / down | **Two-finger swipe up / down** |
| Scrub time | Not applicable | **Two-finger horizontal drag** (30-minute steps, 12 hours across pad) |

**Menus on Xbox and DualSense:** The left stick now navigates menus, inventory-adjacent screens, the world picker, Settings, crafting, and North's armory in the same directions as the D-pad. Holding a direction gives a deliberate first movement followed by timed repeats (about 360 ms before the first repeat, then 120 ms). The D-pad takes priority over the left stick when both are used. Opening a menu while moving the stick requires a neutral release before navigating, preventing accidental selections. Focus loss resets menu repeat state. One-finger swipes also navigate menus (up/down/left/right), and a physical touchpad click confirms the highlighted menu option. SDL2 touchpad events are processed individually, including swipes completed between rendered frames. Events from other attached gamepads are ignored.

**Pause menu:** Press Options/Menu to pause, then use the left stick or D-pad to highlight Resume, Return to Camp, Settings, Fullscreen, or Main Menu/Desktop. Press Cross/A to activate the highlighted row, Circle/B to resume/back out. Existing keyboard shortcuts and mouse clicks remain available. Main Menu and Desktop still require a successful save; selecting them on a controller does not bypass this safety check.

### Remap controller buttons in Settings

Open **Settings → Controls & Button Mapping → Gamepad** (or switch tabs using Tab / Create / View). Select any gameplay action, press A/Cross, release the confirm button, then press the new physical controller button or trigger. The new mapping works in gameplay and menus immediately. If it is already assigned to a different action, the two buttons swap. The separate `controls.gamepad` file preserves remaps across restarts; keyboard remaps stay in their original file. Backspace resets **only the active tab**.

Options/Menu (Pause and emergency Cancel), the physical DualSense touchpad click (gesture handling), and the console Guide/PS Home button remain reserved. Sticks retain their analog movement/look jobs; their click-buttons L3/R3 are remappable. A failed/corrupt gamepad mapping loads safe defaults rather than trapping the player in a menu. Keyboard Escape always cancels a pending capture. USB/Bluetooth and Steam Input physical behavior still requires hardware testing.

**Settings and controller safety:** All ten Settings rows, including Keybinds, Graphics, and the Tuxedo Kitten button, are reachable with stick/D-pad navigation. Cross/A activates the selected row; Left/Right adjusts values. Controller directional/confirm presses are ignored while waiting to capture a keyboard/mouse binding, though Circle/B can cancel the capture. Existing physical button holds do not create new press events after alt-tab, menu transitions, or reconnection. A/Cross (Jump), triggers, crouch, and sprint held while leaving a menu cannot activate gameplay until released and pressed again, preventing an accidental jump when selecting Resume. Losing focus cancels any open radial command wheel rather than executing the highlighted action. B/Circle or Options/Menu Cancel also wins if pressed in the same frame as wheel release. An already-held Create/View button does not start a new long-hold command when focus returns.

The **touchpad click** on DualSense is SDL2's button 20 (`SDL_CONTROLLER_BUTTON_TOUCHPAD`). It responds to release as a physical click; finger gestures are separate and never double-trigger. Xbox reports no touchpad button, retaining its separate L3+R3 shortcut. The PS button remains system-reserved; no attempt is made to capture the PlayStation Home button.

**Platform note:** Steam Input configured to present a virtual Xbox/XInput pad may not forward the DualSense's physical touchpad click to SDL2. All ordinary gameplay buttons still work; special touchpad support requires the click to be passed through as SDL2 gamepad button 20. USB and Bluetooth physical controller behavior hasn't been certified on a real DualSense yet. Touch gestures are supported with dead zones, directional checks, menu/focus cancellation and safe reconnects. Adaptive trigger resistance, haptic feedback and the built-in speaker are not implemented. Optional gyro aiming and inspection are available in the v0.8.23 technical preview, disabled by default.

### Gyroscope groundwork (v0.8.23 prerelease)
When a controller reports SDL2's gyroscope sensor, !Scale enables and samples its
X/Y/Z angular-rate readings (pitch/yaw/roll) in radians per second, and
disables reporting while the game is unfocused or the controller disconnects.
Non-finite or failed readings are discarded. Settings shows whether a gyro is
detected and sampling. **The v0.8.22 version leaves gyro readings unmapped.** In the v0.8.23 preview, opt-in mappings are limited to aiming down sights and a separate object-inspection viewer. The implementation
leaves room to choose a future behavior after testing the hardware. Steam Input
or a virtual Xbox profile may conceal the sensor from SDL2.

### v0.8.23 contextual controls (technical preview)

| Activity | DualSense extra | Xbox, keyboard, mouse fallback |
|---|---|---|
| Exploring | Hold one finger still on touchpad for 380 ms, slide to command, release | Hold View/Create for 420 ms, select with right stick; T and arrow keys/mouse/Enter |
| Aiming with rifle | Enable gyro ADS aiming in Settings; tilt to fine-adjust view | Regular right stick / mouse |
| Inspecting an object | Enable gyro inspection in Settings; rotate controller to turn 3D preview | K or wheel to open; right stick, mouse drag, arrow keys |
| North's armory | Touch and move on pad to select shop row; click to purchase | Mouse, D-pad and Enter |
| Flying aircraft (future only) | No gyro aircraft behavior exists yet | Traditional flight controls when developed |

Quick swipe up/down still selects day/night; quick horizontal swipes still cycle materials. Long-hold is recognized only without significant finger travel and suppresses accidental click/day-night actions. The command wheel now starts with **no selected action**: slide to a command, then release to activate it. Releasing with the finger centered cancels without inspecting anything. Returning to the center clears a previous selection, including when movement and release occur in one frame. A second or third finger joining an open touchpad wheel cancels it instead of choosing an action from the changed touch centroid. Xbox right-stick, keyboard arrows, and mouse can still select actions; these inputs do not require a touchpad. Command wheel and inspection pause ordinary in-world controls while open. Individual gyro options default OFF.
