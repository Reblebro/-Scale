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
| Touchpad **swipe up** | Set bright daytime (noon) |
| Touchpad **swipe down** | Set nighttime (midnight) |
| Touchpad **click** | Toggle day/night (on release) |
| L3 + R3 together | Alternative day/night shortcut |

Touchpad swipes use SDL2 2.0.14+'s touch-finger API. A one-finger vertical
movement of at least 28% of the pad selects the target time once per contact.
Diagonal movement, multi-touch, and small motions are ignored. Finger tracking
is reset by focus loss, opening menus, or reconnecting the controller. A click
is recognized on release, and clicking during a swipe does not double-trigger.
Touchpad click uses SDL_CONTROLLER_BUTTON_TOUCHPAD (index 20). Games or
controllers without a touch surface retain their other bindings.

The shortcut is ignored when the game lacks focus, is on the world picker,
or is navigating menus. Steam Input remapping and individual controller drivers
can change the presented device layout. Input support does not by itself
guarantee Bluetooth, haptics, adaptive triggers, touch gestures, or lightbar support.

The Xbox layout remains unchanged; see [XBOX-CONTROLS.md](XBOX-CONTROLS.md).
