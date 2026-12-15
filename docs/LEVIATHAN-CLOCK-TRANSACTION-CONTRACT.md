# LEVIATHAN Clock and Accepted-Tick Contract

**Role owner:** Clock  
**Simulation rate:** 120 Hz  
**Presentation rates:** Variable; the renderer does not own physics time  
**Runtime boundary:** `TrackedSwimmer::frame` -> `OceanClock` -> `TrackedSwimmer::tick`  
**Status:** Current native Quest timing and transaction contract. This document does not claim that the standalone cut-cell pressure component is already wired into the live Quest tick.

## 1. One clock owns physical time

`OceanClock` is the only scheduler for the native swimmer's fixed physics ticks.

- `OceanClock::Dt` is exactly the shared `Step` of 1/120 second.
- `OceanClock::MaxCatchUp` is six ticks.
- Frame timestamps are monotonic nanoseconds. The clock accumulates integer time units; do not introduce a second floating-point accumulator in a solver, actor, water field, or worker.
- `TrackedSwimmer::frame` owns render-time accumulation, tracking-sample interpolation, measured palm sweep, and the call into the fixed tick.
- A 72, 90, or 120 Hz display changes how many fixed ticks a frame may contain. It must not change the physical tick rate or cause a subsystem to advance independently.

A system may have an internal iteration count (for example, pressure-solver iterations), but those iterations are work inside one accepted physics tick. They are not simulation ticks.

## 2. The accepted tick is the transaction boundary

The shared native path stages the coupled state before publishing it:

- human rigid body and articulated swimmer state;
- local water field;
- autonomous animal state;
- autonomy memory and route/decision state;
- palm admission and terrain-generation checks;
- momentum, energy, work, and actuator accounting;
- pressure and transport results.

The trial state must pass all required geometry, support, finite-value, conservation, energy, and solver checks before it is committed. A rejected trial must not publish any of its candidate body, water, animal, memory, or work changes.

The clock itself advances only after the tick callback reports a successful commit. The geometry/domain object may refresh non-physical cache bookkeeping, but it must not become a second owner of accepted actor state or simulation time.

## 3. Tick decisions have distinct meanings

| Decision | Tick counted? | Remaining due ticks | Meaning |
| --- | --- | --- | --- |
| `Commit` | Yes | Continue | This complete physics transaction was accepted. |
| `CommitStop` | Yes | Discard | This tick was accepted, but the frame must stop advancing (for example, a water-region exit). |
| `Reject` | No | Discard | The candidate transaction failed. Preserve earlier accepted ticks, publish none of the rejected tick, and stop the frame. |

When a frame rejects:

1. The already accepted prefix remains committed.
2. The rejected tick is not counted as accepted.
3. All remaining due ticks in that frame are recorded as discarded.
4. The fractional remainder is discarded by the frame owner.
5. Pending palm sweep is cleared so rejected motion cannot be replayed.
6. The latest tracking sample becomes the new baseline for the next frame.

Do not roll back a previously accepted tick just because a later tick in the same render frame fails. Do not partially commit a rejected tick to keep the clock moving.

## 4. Tracking gaps are not strokes

The native frame path fails closed on missing tracking, non-positive time, or an excessive frame gap.

- A tracking or focus interruption clears previous hand samples and pending sweep.
- A missing or invalid palm discards the positive elapsed interval exactly once and increments the dropped-interval count; no partial-hand tick is run.
- Focus loss accounts the full interval since the last valid frame in the discarded-time ledger before suspending the swimmer.
- A frame gap over 50 ms is discarded rather than converted into catch-up swimming.
- The body is stopped deliberately when tracking is suspended.
- Reappearing hands establish a fresh baseline. Their displacement from before the interruption must never be replayed as a stroke.
- The next valid fixed tick may resume from the new baseline.

The current acceptance witness verifies a 60 ms gap: seven whole ticks and 200,000,000 fractional units are discarded, no stale sweep is replayed, and the next valid frame matches a clean resumed reference.

## 5. Handoff rules for Flow and Coupling

The standalone cut-cell pressure projection is not yet the live Quest pressure/transport implementation. When Flow and Coupling are integrated, they must obey the same outer transaction:

- **Terrain** supplies one generation-checked cut-cell geometry snapshot, including cell volumes, shared-face apertures, and dual masses.
- **Coupling** applies body/face impulses and reactions to staged body and water candidates using that geometry and its variable masses.
- **Flow** solves pressure and advances conservative transport only on the staged water candidate. Solver iterations do not advance the simulation clock.
- **Ledger** checks the complete candidate's momentum, energy, and conservation invariants before the outer commit.
- **Clock** invokes the complete candidate once per fixed tick and publishes it only after every required stage accepts.

A stale terrain generation, unsupported face, invalid aperture or mass, constrained boundary flux, non-convergent solve, non-finite candidate, or failed accounting check must reject the outer tick. No stage may publish a partial field or body update and then ask a later stage to repair it.

## 6. Non-overlapping role boundaries

The twelve roles remain distinct and unnumbered:

- **Clock:** fixed-time scheduling, accepted-prefix behavior, rollback, and recovery.
- **Terrain:** canonical geometry, cut-cell measures, and generation tracking.
- **Debris:** detached-solid state and its terrain/water displacement.
- **Reef:** autonomous aquatic behavior and route decisions.
- **Contact:** collision, support, and contact reactions.
- **Stroke:** tracked human input and palm kinematics.
- **Coupling:** exchange of momentum and energy between bodies and water.
- **Buoyancy:** displaced volume, hydrostatics, and restoring forces.
- **Joints:** articulated constraints and joint reactions.
- **Flow:** pressure projection and conservative water transport.
- **Hull:** rigid hull dynamics and hull-specific hydrodynamics.
- **Ledger:** independent conservation, energy, and fail-closed verification.

A role may review another role's interface or provide a test, but it must not silently fork that role's implementation. Shared changes are integrated against the newest verified NEXUS checkpoint, not against a stale worker-local snapshot.

## 7. Clock acceptance evidence

The native clock witness exercises the real `TrackedSwimmer::frame` path and verifies:

- 120 accepted physics ticks at 72, 90, and 120 presentation Hz, with accepted state equivalent within a `1e-7` numeric tolerance for nanosecond timestamp quantization;
- a three-tick frame in which the first tick commits and the next rejects, preserving the accepted prefix while discarding the rejected tick and remaining due tick;
- an explicit `CommitStop` decision that counts the current tick as accepted, discards remaining due ticks, and leaves the fractional remainder for the region-transition owner to discard;
- a valid recovery frame that matches a clean reference with the same discarded-time history;
- a 60 ms tracking gap and a 60 ms focus-loss interval that both account seven whole ticks plus 200,000,000 fractional units as discarded, clear stale palm motion, and match a clean reacquisition reference.

These are deterministic host checks. They are not a claim of physical Quest headset validation or of live cut-cell pressure/transport integration.
