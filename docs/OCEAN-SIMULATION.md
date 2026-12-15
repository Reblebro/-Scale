# !Scale | future ocean simulation contract
Owner direction: one continuous world (structures and biomes, no alternate dimensions), enormous oceans, piloted submersibles, giant aquatic creatures with species-specific physically constrained behavior.

## Three independent budgets
- Render interest: stereo visibility, obstruction proofs, local surface tessellation, distant water and creature LOD. Hidden geometry is evicted or never generated.
- Simulation interest: local player/submersible, active creatures and their anticipated movement volumes. An unseen animal can keep its surrounding water/collision field active without requiring the camera to draw it. Remote inactive animals retain compact persistent state and advance with coarser simulation where appropriate.
- Persistence: seed plus edits, creature identity/position/behavior state, vehicle state and world events. No dependence on mesh residency.

## Water and locomotion
Use a continuous field for velocity, pressure, density, buoyancy and currents with nested resolution. Near vehicles, fins, tails and collision boundaries, use bounded finer fluid cells or particles coupled to body motion; away from them use a cheaper field or analytic currents. Maintain equal/opposite momentum exchange and account for displaced water. Render mesh samples the water state; a mesh vertex is not a physical molecule. Do not allocate one mesh per atom. A litre contains roughly 3.3e25 water molecules, each with three atoms. That target is computationally impossible on the headset and inappropriate even for a desktop ocean.

## Creatures
Species-specific anatomy, joint limits, propulsion patterns, sensory inputs, decision state and energy budget. AI chooses intentions (feed, flee, cruise, investigate); physics constrains feasible movements; hydrodynamics supplies drag, lift and propulsion. No magical position changes or universal swimming gait. Use hierarchical skeletons with procedural muscles, fin waves, deformation, and scalable bone/vertex LOD. Millions of individually simulated bones per fish are not a realistic Quest target; dense deformation can visually approximate the detail with far fewer active joints. Use coarse proxies outside simulation interest and preserve identity/state.
Start with measured single-creature buoyancy/propulsion validation and submersible local water, not a full ocean. No ocean, fish AI or fluid implementation in Lab 8; these are design constraints for future work.
