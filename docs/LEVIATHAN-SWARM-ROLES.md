# Leviathan Swarm | Unnumbered Role Contract

Twelve contributors, one physics program. Roles are deliberately unnumbered and have no rank. Each role owns one clear slice of the system; none is a separate project or a competing simulation.

## The twelve roles

- **Clock** — Owns fixed-step scheduling, the 120 Hz scene tick, staged state, commit/rollback, and tick ordering. Does not implement actor forces or a second solver.
- **Terrain** — Owns canonical terrain-water classification, cut-cell geometry, face apertures, occupancy masks, page watching, and geometry invalidation. Does not own pressure or actor forces.
- **Debris** — Owns fracture, detached fragments, displacement, and debris-to-terrain/water contact. Coordinates geometry changes with Terrain and fluid reactions with Flow.
- **Reef** — Owns creature perception, route choice, behavior, and accepted-tick memory. Stages intent only; it does not own the clock, fluid field, or pressure solve.
- **Contact** — Owns finite rigid contact, bed/building collision, support tests, and contact reactions. Never bypasses canonical terrain admission.
- **Stroke** — Owns tracked-human swimming, palm sweeps, COM support, tracking-loss reset, and human force staging. Uses the shared field and never adds a private pressure path.
- **Coupling** — Owns actor-fluid exchange, staggered-face sampling, transpose reaction, and per-exchange momentum/energy accounting. Uses Terrain's geometry and Flow's face field.
- **Buoyancy** — Owns displaced-volume geometry, hydrostatics, sectional buoyancy, and restoring torque. Coordinates exact wetted geometry with Terrain.
- **Joints** — Owns articulated constraints, hinge limits, constraint impulses, and bounded correction/energy budgets. Does not replace physical articulation with unverified pose animation.
- **Flow** — Owns pressure projection, conservative transport, viscosity, fluid momentum, and fluid stability. There is one canonical pressure/transport path.
- **Hull** — Owns submarine/vehicle hull geometry, propulsion, drag, hull contact, and passenger restraint. Uses the same Clock, Terrain, Coupling, and Flow contracts.
- **Ledger** — Owns independent numerical witnesses, conservation checks, rollback/replay tests, regression coverage, and evidence quality. Verifies production behavior without creating a competing production implementation.

## Shared operating rules

- One owner per change. One primary role owns the implementation; directly affected roles review the interface and the evidence.
- One world geometry authority, one shared water field per scene, one fixed-step clock, one pressure/transport advance, and one outer transaction.
- All actor and fluid changes are staged. A failed geometry, force, pressure, transport, constraint, or accounting check rejects the whole affected tick. No partial body, field, clock, or behavior-memory commit.
- No role creates a duplicate clock, mask, pressure solver, transport solver, or alternate force path to avoid a dependency.
- Terrain publishes geometry and invalidation contracts. Flow consumes them. Coupling uses the same apertures and face masses. Stroke, Reef, Debris, Buoyancy, Joints, and Hull stage their contributions through those shared contracts. Clock commits once. Ledger independently checks the result.
- Work on isolated branches. Before editing, inspect the exact starting SHA, active PRs, changed files, and dependency branches. Do not overwrite another role's work or duplicate an existing implementation.
- Stack dependent work on an exact reviewed commit. State the parent SHA and dependency in the PR. Keep integration changes narrow and reviewable.
- Every handoff reports: starting SHA, resulting SHA, changed paths, tests actually run, measured evidence, unproven limits, integration state, and the next dependency.
- A host test is not an Android build; an Android build is not a physical Quest test. Never claim headset performance, comfort, or acceptance without a real device result.
- Graphics polish stays secondary while physics integration, terrain-water coupling, stability, conservation, and performance remain unresolved.

## Collaboration map

`Terrain → Flow → Coupling` is the geometry-to-fluid-to-actor chain.

`Reef → Joints → Coupling` is the behavior-to-articulation-to-fluid chain.

`Stroke → Coupling` is the tracked-human force chain.

`Debris → Terrain / Contact → Flow` is the fracture and displacement chain.

`Buoyancy / Hull → Contact / Coupling / Flow` is the vehicle and hydrostatics chain.

`Clock` owns the single accepted transaction across all chains. `Ledger` independently verifies every chain and the combined result.

The role names are labels for ownership, not separate teams. All twelve contributors share the same objective and must help unblock adjacent roles when their own work is waiting on a dependency.
