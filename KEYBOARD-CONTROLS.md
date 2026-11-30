# !Scale keyboard and mouse controls (v0.8.24 development candidate)

This guide describes **new-installation defaults**, not an override for existing players. If an older `SCALE-CONTROLS-1/2/3` file exists, its mappings are preserved and upgraded when saved. Use the in-game **Settings → Controls & Button Mapping** page to inspect the actual bindings.

The Controls page has two tabs. **Keyboard + Mouse** captures a new key, mouse button, or wheel direction. **Gamepad** captures a newly pressed Xbox / DualSense button, bumper, stick click, D-pad direction, or trigger. Use Tab (or the on-screen tabs) to switch devices. Highlight an action, press Enter / A / Cross, then press the intended input; gamepad capture first waits for all held controls to be released. Press Escape or the physical Options/Menu button to cancel controller capture. If a binding is already used, assignments swap. Backspace restores defaults for the selected device only. Each device saves its mappings separately (existing `controls` and new `controls.gamepad` files).

The console Guide/PS Home button, physical Options/Menu button and DualSense touchpad click stay reserved for reliable system, pause/cancel and touch-gesture behavior. Analog stick direction/look axes and sensor gestures are not individually assignable in this version.

## Movement

| Action | Default |
|---|---|
| Move | W / A / S / D |
| Sprint (press to latch) | Left or Right Shift |
| Crouch | Left or Right Ctrl |
| Jump / fly up | Space |
| Fly down | Q |
| Toggle flight | V |
| Ascend realm | B |

Sprint remains the existing press-to-arm behavior and stops when movement ends. A saved layout from earlier builds can still use Ctrl to sprint and Shift to crouch.

## Exploring, building and fighting

| Action | Default |
|---|---|
| Mine / fire | Left mouse button |
| Interact / place / aim | Right mouse button |
| Sample material | Middle mouse button |
| Direct interact | E |
| Collect targeted material | I |
| Reload / operate a nearby machine | R |
| Equip / holster rifle | X |
| Rifle optic information | Z |
| Flashlight | F |
| Map | M |
| Inventory | Tab |
| Build palette | H |
| Camp workbench | C |
| Loot roll | G (fixed) |
| Grow / shrink | - / + |
| Grow / shrink by wheel | Mouse wheel down / up |
| Previous / next owned material | [ / ] |
| Material quick slots | 1 through 7 |
| Skip day/night | P |

## Menus and contextual actions

| Action | Default |
|---|---|
| Command wheel | T |
| Inspect held rifle or building material | K |
| Pause / close a menu / cancel a capture | Esc |
| Confirm a menu selection | Enter |
| Select / adjust menu settings | Arrow keys |
| Performance display | F3 |
| Cycle 3D render resolution | F7 |
| Toggle mouse capture behavior | F8 |
| Fullscreen | F11 |

The command wheel and object inspector can now be reassigned in Settings → Keybinds. Mouse wheel directions and available mouse buttons can also be bound, including thumb buttons that can open **and close** their assigned overlays. Assigned keyboard actions use the same logical meaning in gameplay, and the command-wheel and inspection viewers recognize their newly assigned keys when open. Holding an arrow key repeats menu navigation without repeating one-shot gameplay actions. Menu arrows, Escape, and Enter remain reliable fixed navigation keys.

**Binding a key already assigned elsewhere swaps the two assignments** rather than silently overriding a control. The loot roll key G is protected. Continuous actions such as moving, crouching, sprinting or aiming cannot be assigned to mouse-wheel impulses.

### Saved configuration compatibility

Version `SCALE-CONTROLS-4` appends the command-wheel and inspection mappings without changing any previously serialized slot positions. Older saved controls continue to load with their existing Ctrl/Shift preference. If an older custom layout already uses T or K for another action, the newly introduced wheel or inspection action receives a free fallback key (prefer F9 or F10) and the user's old assignment remains intact.

This is development-branch behavior, not yet a new stable release. Linux and Windows build validation and physical keyboard/controller checks remain release gates.
