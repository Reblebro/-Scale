# DualSense: reliable SDL2 touch events and touchpad menu controls

Original PR: https://github.com/Reblebro/-Scale/pull/9
Head: 9535d9bbc6adc13505a884812ee36c01d8a30be4

## Controller reliability
- Process SDL2 touchpad down/motion/up events so a complete swipe between rendered frames is not lost.
- Filter touchpad/button events by the active SDL joystick instance ID to avoid interference from other gamepads.
- Capture touchpad-click button up edges, including press/release inside one render frame, without double-triggering recognized swipes.
- Handle controller remap notifications as well as connection/removal.
- Add menu one-finger swipes to navigate up/down/left/right, with physical touchpad click to confirm. Gameplay gestures remain unchanged.
- Retain snapshot polling as fallback for SDL backends that expose touch state but not events.

## Tests
- Expanded native SDL stub with fast same-frame motion/release, button edges, menu scope, controller-instance filtering, focus/hotplug and Xbox fallback.
- Updated Python controller contract checks and controller documentation.

## Coordination
Independent controller-only patch based on stable v0.8.21; Seth.Main's fortress repair PR #7 remains untouched. Do not publish a release unless the full CI verifies and the work is integrated.
