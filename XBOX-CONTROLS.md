# !Scale v0.8.18 Xbox controller overhaul

| Xbox input | Gameplay |
|---|---|
| Left stick / Right stick | Move / Look |
| A | Jump, fly up |
| B | Interact, or ascend in smaller realms |
| X | Reload equipped rifle (12-round magazine, 0.85-second reload); otherwise open crafting menu (crafting requires a suitable station) |
| Y | Equip, cycle, holster weapons |
| LB / RB | Grow / Shrink |
| LT / RT | Aim / Fire when armed, Place or interact / Mine when unarmed |
| L3 / R3 | Sprint / Crouch |
| View | Inventory |
| Menu (Start) | Pause |
| D-pad Up / Down | Map / Flashlight |
| D-pad Left / Right | Previous / next owned material |
| Press L3 and R3 together | Skip day/night |

Menus: A confirm; B back; D-pad navigate; View close inventory.

The pulse rifle has a 12-shot magazine. Reload draws from actual pulse-round inventory, consumes no extra rounds, and does not modify existing save formats. Magazine count is saved in an optional `rifleloaded` field. Keyboard and mouse controls are unchanged.

This version must pass both Linux and Windows release validation to publish as a *new Latest stable* release, not a prerelease.

Keyboard and mouse: **R reloads the equipped rifle**, and retains its existing machine-control function while not carrying the rifle.
