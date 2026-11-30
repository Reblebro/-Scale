# !Scale gamepad controls | Xbox and PS5 DualSense (v0.8.22)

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

One-finger swipes also navigate menus (up/down/left/right), and a physical touchpad click confirms the highlighted menu option. SDL2 touchpad events are processed individually, including swipes completed between rendered frames. Events from other attached gamepads are ignored.

The **touchpad click** on DualSense is SDL2's button 20 (`SDL_CONTROLLER_BUTTON_TOUCHPAD`). It responds to release as a physical click; finger gestures are separate and never double-trigger. Xbox reports no touchpad button, retaining its separate L3+R3 shortcut. The PS button remains system-reserved; no attempt is made to capture the PlayStation Home button.

**Platform note:** Steam Input configured to present a virtual Xbox/XInput pad may not forward the DualSense's physical touchpad click to SDL2. All ordinary gameplay buttons still work; special touchpad support requires the click to be passed through as SDL2 gamepad button 20. USB and Bluetooth physical controller behavior hasn't been certified on a real DualSense yet. Touch gestures are supported with dead zones, directional checks, menu/focus cancellation and safe reconnects. Adaptive trigger resistance, haptic feedback, gyro aiming and the built-in speaker are not implemented.

### Gyroscope groundwork (v0.8.22 prerelease)
When a controller reports SDL2's gyroscope sensor, !Scale enables and samples its
X/Y/Z angular-rate readings (pitch/yaw/roll) in radians per second, and
disables reporting while the game is unfocused or the controller disconnects.
Non-finite or failed readings are discarded. Settings shows whether a gyro is
detected and sampling. **Gyro readings are intentionally unmapped**: they cannot
aim, move, fire, control menus, or trigger any in-game action. The implementation
leaves room to choose a future behavior after testing the hardware. Steam Input
or a virtual Xbox profile may conceal the sensor from SDL2.
