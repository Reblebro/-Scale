# !Scale DualSense / DualShock controller input

The PlayStation controllers use SDL2's standard game-controller mappings. The game
handles physical face buttons through the same action layer as Xbox controllers.

| PlayStation input | Action |
| --- | --- |
| Left stick / Right stick | Move / Look |
| Cross | Jump / fly upward; confirm menu selection |
| Circle | Interact / ascend; back out of a menu |
| Square | Reload the equipped pulse rifle; otherwise open crafting |
| Triangle | Equip, change, or holster weapon |
| L1 / R1 | Grow / Shrink |
| L2 / R2 | Aim / Fire while armed; place/interact / mine while unarmed |
| L3 / R3 | Sprint / Crouch |
| Create / Share | Inventory |
| Options | Pause / menu |
| D-pad Up / Down | Map / Flashlight in gameplay; menu navigation |
| D-pad Left / Right | Previous / next material in gameplay; menu navigation |
| Touchpad **click** | Skip to next day/night phase in active gameplay |
| L3 + R3 together | Alternative day/night shortcut |

Touchpad click requires SDL2 2.0.14+ and a controller/mapping that exposes
`SDL_CONTROLLER_BUTTON_TOUCHPAD` (index 20). It is a **click**, not a swipe or
touch-surface gesture. Unsupported controllers return an unpressed button,
preserving their existing behavior.

The shortcut is ignored when the game lacks focus, is on the world picker,
or is navigating menus. Steam Input remapping and individual controller drivers
can change the presented device layout. Input support does not by itself
guarantee Bluetooth, haptics, adaptive triggers, touch gestures, or lightbar support.

The Xbox layout remains unchanged; see [XBOX-CONTROLS.md](XBOX-CONTROLS.md).
