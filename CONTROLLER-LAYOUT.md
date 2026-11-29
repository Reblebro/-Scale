# !Scale gamepad controls | Xbox and PS5 DualSense (v0.8.19)

SDL2 maps the Xbox and DualSense face-button positions to the same game commands.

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

The **touchpad click** on DualSense is SDL2's button 20 (`SDL_CONTROLLER_BUTTON_TOUCHPAD`). It responds to a press edge, not a finger tap or swipe. Xbox reports no touchpad button, retaining its separate L3+R3 shortcut. The PS button remains system-reserved; no attempt is made to capture the PlayStation Home button.

**Platform note:** Steam Input configured to present a virtual Xbox/XInput pad may not forward the DualSense's physical touchpad click to SDL2. All ordinary gameplay buttons still work; special touchpad support requires the click to be passed through as SDL2 gamepad button 20. USB and Bluetooth physical controller behavior hasn't been certified on a real DualSense yet. Adaptive trigger resistance, haptic feedback, touch gestures, motion sensors, and the built-in speaker are not implemented.
