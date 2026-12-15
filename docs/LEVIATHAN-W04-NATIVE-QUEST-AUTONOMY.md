# W04 native Quest autonomous reef creature

## Purpose

This increment moves the W04 behavior stage from its canonical host reef witness into the actual Quest 2 tracked-swimmer path. It adds one articulated ReefFish to the existing `TrackedSwimmer` shared-water scene. The fish is optional at the API boundary and enabled by the native Quest app only after the shared water domain and a valid spawn are admitted.

This is not a second water simulation, clock, or pressure solver.

## One accepted physics transaction

For every accepted 120 Hz shared-scene tick:

1. Copy the accepted human body and optional articulated fish; copy the existing `LocalWater` field.
2. Apply the tracked human's palm loads to the copied field through W10 `FaceCoupling`.
3. Stage W04 behavior from the fish's measured COM velocity and mass-weighted torso/tail staggered-face current. `DynamicWetRouteSensor` queries W03 canonical terrain clearance and W07/W10 face support.
4. Apply fish motor, thrust, and passive drag through `SharedFaceTailLoads`, which delegates both powered and passive exchanges to the same masked face coupling. No collocated or unmasked fluid impulse is introduced.
5. Check the articulated torso and tail swept segment bounds against canonical terrain and validate face support at the actual force application points: torso center, tail center, and distal fin. The route preview is not the collision authority.
6. Advance the existing `CanonicalWetDomain` exactly once. This is the same W07 stationary pressure and W10 masked transport transaction already used by the human swimmer.
7. Check combined field + human + fish linear momentum and kinetic energy. The ledger includes terrain wall impulse, human hydrostatic impulse/work, fish hydrostatic impulse/work, fish motor/thrust work, and the bounded hinge solver's numerical correction allowance.
8. Only after the complete scene transaction succeeds, publish the human, fish, field, and staged behavior memory. Settle AI energy using measured motor plus thrust work; refund unused reserved allowance. Rejected ticks publish none of those trial states.

`DynamicTailReport` now reports the actual hydrostatic momentum impulse and kinetic-energy change so the outer shared transaction can account for the articulated animal without guessing.

## Spawn and route admission

The native app enables the feature with `enableSharedTerrainWater(world, area, true)`. Before the domain is published, the spawn search checks candidate positions inside the admitted patch. It accepts only a position whose complete conservative segment bounds are clear of terrain and whose actual force points have valid staggered face stencils. It then sets a short straight-ahead waypoint.

The route sensor uses the same world-space terrain footprint and the shared field's existing face mask. Six bisection refinements bound route-preview uncertainty to about 1.95 cm over its 1.25 m native query range. Exact terrain generation changes still invalidate the shared domain; route preview never authorizes an otherwise unsupported physics tick.

The full-body support check uses conservative swept segment AABBs for terrain clearance and tests face support at the actual load application points. It deliberately does not require fluid stencils at every corner of an orientation-independent bounding sphere: those fictitious force points would reject valid shallow-water placements. The actual force stencils remain fail-closed.

## Energy and actuator policy

The initial behavior energy store is 96 J. The reserved allowance is not charged as actual consumption. On an accepted tick:

- actual motor work and actual coupled thrust work are measured separately;
- their sum must fit the pre-tick reservation;
- unused reservation is refunded only after the outer scene transaction commits;
- passive drag is coupled to the same water field with zero positive-work budget;
- the current qualified gait is straight only. A heading request more than 0.25 rad from the measured course is deferred, and its allowance is refunded. No turn actuator is claimed.

## Rendering and diagnostics

Two low-poly segment meshes are generated once during `initWater`: a tapered torso and a tail with a caudal fin. They are drawn using the actual torso and tail poses, so the visible tail articulation follows the physical joint rather than an animation-only approximation. No new mesh asset is downloaded.

Native diagnostics report autonomy accepted/rejected ticks, deferred turns, position, motor/thrust work, refunded energy, route query/cell counts, and total canonical-domain advance time. The APK verification step checks that the ARM64 native library contains the autonomous-creature and route-diagnostic strings.

## Host witness

The native Quest-path witness executes 240 accepted 120 Hz ticks (2 simulated seconds) with the same shared scene clock and field:

| Measurement | Result |
|---|---:|
| Accepted autonomy ticks | 240 |
| Shared-domain / scene-clock ticks | 240 / 240 |
| Autonomous fish travel | 0.214917841107 m |
| Actual motor work | 0.106755697704 J |
| Actual thrust work | 0.202033645424 J |
| Total measured actuator work | 0.308789343128 J |
| Reserved allowance | 25.9873263066 J |
| Refunded allowance | 25.6785369634 J |
| Remaining behavior energy | 95.6912106569 J |
| Behavior decisions | 20 |
| Route probes / terrain cells inspected | 3,832 / 22,992 |
| Host peak process memory | 5,264 KiB |
| Host process elapsed time | 0.30 s |

The witness also runs two 10-second lateral waypoint maneuvers using the actual articulated hinge: +X turns the torso +0.7349 rad and moves the fish +0.0559 m laterally; -X turns it -0.7758 rad and moves it -0.1169 m. Both have zero rejected ticks and zero deferred turns. These are bounded course-steering witnesses, not a full obstacle-course acceptance.

The witness also verifies:
- no state or energy-memory change during tracking loss and reconnection;
- a canonical terrain edit changes the admitted mask and rejects the next tick;
- geometry invalidation leaves fish pose, human pose, water field, and full behavior memory uncommitted;
- the existing W07 shared-water regressions continue to pass;
- AddressSanitizer, UndefinedBehaviorSanitizer, and float-cast-overflow checks pass.

These are host measurements, not Quest 2 device benchmarks.

## Explicit limitations

- One ReefFish actor only; no entity registry, multi-creature scheduling, or handoff.
- One ReefFish actor only; no entity registry, multi-creature scheduling, or handoff.
- The DynamicTail hinge now turns in both directions for clear lateral waypoints. Full obstacle-avoidance course acceptance, moving-terrain remap, and multi-entity interactions remain unverified.
- No moving-terrain remap.
- The human tracking frame still gates shared scene ticks; loss clears the human hand samples and does not synthesize a stroke.
- No physical Quest 2 runtime test or on-device thermal/frame-time profile has been performed.
- This PR is dependent on W07 #199 and Dipper's QuestLab12 #197. It is a draft engineering increment, not a stable-release or merge authorization.
