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

## Leviathan Physics Lab 1
- Visual target from Owner's four reference images: oppressive blue-black depth, huge anatomically coherent aquatic animals, illuminated small submersible/diver beside immense mouths and bodies, sparse light, large rocky environments. Graphics are intentionally deferred.
- Independent, renderer-free SI-unit reduced-order physics prototype: bounded 12³ velocity grid with trilinear sampling and conservative impulses, hydrostatic pressure, spherical displacement proxy, buoyancy, relative quadratic drag, energy-limited powered impulse, momentum-conserving diffusion. 120 Hz fixed step; no rendering dependency.
- Two distinct anatomy parameter sets: small reef fish and 40 m leviathan. Tail amplitude, joint angular velocity, beat frequency, yaw actuator authority and power are bounded. A propulsion coefficient maps lateral tail speed to forward impulse and deposits the opposite impulse in the local water. Submersible thrust uses the same coupling.
- This is not a free-surface or incompressible fluid solver. No advection, pressure projection, multi-body skeletal constraints, collision, full six-axis hull dynamics, species AI, streamed water pages, or integration into the Quest gameplay loop yet. The pressure is analytical hydrostatic pressure, not solved cell pressure. The tail model is an approximation, not resolved fin hydrodynamics. Reference parameters are initial test values, not measured real species. No graphics or desktop changes.
- Verification: deterministic host regression and sanitizer runs. A physical headset CPU budget and the next nested water patch integration remain unverified. The independent test branch can be merged after validation without changing world saves.

## Leviathan Physics Lab 2: circulation and pressure projection
- Renderer-independent periodic 12^3 water test patch. Compatible discrete divergence and pressure gradient; conjugate-gradient Poisson solve with bounded iterations and a divergence/energy acceptance check. The pressure impulse is a dynamic correction, distinct from analytical hydrostatic pressure.
- Conservative first-order donor-cell momentum transport and existing diffusion; CFL rejection and transactional velocity updates. Regression checks include uniform current preservation, divergence reduction, momentum conservation, and motion transmitted from one body through water to another.
- This is a periodic test domain, not an ocean boundary condition. Cell components act as outgoing face fluxes for the projection, but Lab 1's body sampling is still collocated and approximate. No free surface, solid boundary projection, open boundaries, local adaptive patches, full articulated fish, or Quest runtime integration. All graphics remain unchanged. The sibling surface-coupling branch remains separate and is not overwritten.


### Fixed-tick encounter harness
`leviathan-world-step.hpp` drives the shared local patch at exactly 120 ticks a second. It consumes integer elapsed time once per frame, supplies previous/current poses for interpolation without advancing either eye, and caps catch-up at six ticks per update. A stall reports dropped whole ticks rather than leaving a runaway backlog. The CPU harness compares 72/90/120 Hz replay schedules and checks that a moving leviathan can nudge an unpowered sub through the same water. It also exercises the pressure/transport solver with the coupled bodies. This is a physics lab, not a Quest gameplay integration or a headset frame-rate measurement.
