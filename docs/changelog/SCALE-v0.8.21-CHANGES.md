# !Scale v0.8.21 | Fluid movement, faster streaming, North armory

## Sprint and controller
- Keyboard Control / gamepad L3 now arms sprint with one press. Repeated presses never switch it off. Releasing the movement stick/keys cancels after 140 ms to ignore analog jitter.
- Settings adds an independent, saved joystick look sensitivity slider, from 35% to 300%; mouse speed remains separate.
- All DualSense surface swipes and original Xbox mappings from v0.8.20 are retained.

## World and fort performance
- Modern seeded procedural tiles skip reading and copying archived terrain which is immediately replaced; old worlds still use the archived data normally.
- Three bounded asynchronous terrain jobs prefetch near the direction of travel, instead of scanning tiles in an arbitrary fixed order. Chunk meshes still obey the existing per-frame rebuild budget.
- Goblin territories build the nearest village first. Fine-scale village anchor and road-curve computations are cached across budgeted build slices. The 850-microsecond per-frame fort budget stays enforced.
- These changes are an optimization strategy, not a guaranteed zero-stutter promise. They require gameplay profiling on the user's laptop.

## Rifle, North and predator
- God health rises from 200 to 1800, meaning three rifle impacts cannot make him disappear. Legacy health saves migrate with a versioned health record.
- Starter pulse rifle loads up to 12 real pulse rounds. Semi-auto firing remains one shot per click.
- The pulse pistol is retired: no recipe, loot roll, equip action, view model, or HUD. Its reserved item ID persists for save compatibility, with former pistol ownership converted into a rifle.
- North's home block has a rendered glowing terminal monitor. Interact to buy +4 magazine capacity (3 tiers), +25 damage (4 tiers), unlock full-auto, or purchase 12 rounds. Every purchase consumes iron/copper/quartz inventory and modifications persist in world saves.
- The original rifle still holds 12 rounds; fully upgraded magazine holds 24.

## Delivery
- Linux and Windows release builds, native game self-tests, Steam install archives, stable-only updater compatibility, and checksums are required to publish v0.8.21 as Latest.
- A main-menu update check only stages the downloaded release. Activation occurs on the next update-aware game launch, not when entering another world in the same process.
- Steam Input can virtualize a DualSense as Xbox and suppress actual touchpad finger events.
