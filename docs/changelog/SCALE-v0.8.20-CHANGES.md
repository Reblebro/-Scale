# !Scale v0.8.20 | DualSense touchpad gestures

New PlayStation DualSense / DualShock touch-surface input:
- Swipe one finger **up/down** for **noon/midnight**.
- Swipe one finger **left/right** for previous/next available build material.
- Swipe two fingers **up/down** to open the **map** / toggle **flashlight**.
- Drag two fingers **left/right** to scrub a modern world's solar clock in 30-minute increments. A full-width drag spans 12 in-game hours; reversing the drag reverses the clock.
- **Physical touchpad click** toggles the day/night phase on release.
- The Xbox **L3+R3** day/night shortcut remains unchanged.

Input robustness:
- Normalized-distance thresholds, diagonal rejection, one-shot gesture recognition.
- Distinct click and gesture handling; clicks cannot double-activate a swipe.
- Menus, inventory, unfocused windows, reconnections and multi-finger transitions cancel ongoing gestures.
- No accidental touchpad shortcuts on devices exposing only virtual Xbox input.

Versioned stable-only auto-updates, the original face-button layouts, saves and mouse/keyboard support are unchanged.

Release requires both Linux and Windows binary builds, self-tests, installer verification and SHA-256 release checks. Requires SDL2 2.0.14+ and touchpad events exposed by the controller driver. Physical DualSense testing remains necessary for hardware certification.
