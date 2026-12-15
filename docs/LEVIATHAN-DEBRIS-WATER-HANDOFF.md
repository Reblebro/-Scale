# Debris → Coupling handoff

## Ownership

Canonical role: **Debris**, as defined in merged PR #217, `docs/LEVIATHAN-SWARM-ROLES.md`. Debris owns fracture, detached-fragment identity, displacement, and debris-to-terrain/water contact. Coupling owns actor-fluid exchange and the paired reaction. Flow owns pressure/transport. Clock owns the outer accepted tick. Ledger independently verifies the result.

## Verified Debris implementation

PR #232, branch `leviathan/w03-cut-face-debris-loads`, current exact head:

`003b77021c7cecc6624a34a832c904219fe049e7`

Exact-head CI run `49597163422`: optimized and AddressSanitizer/UndefinedBehaviorSanitizer/float-cast-overflow phases passed. PR remains open, clean and unmerged.

`src/leviathan-debris-masked-water.hpp` exposes `applyMaskedDebrisWaterLoads`, a force-only adapter for detached homogeneous unit-cube fragments. It uses:

- Exact rotated-cube clipping for displaced volume, buoyancy centroid and hydrostatic torque.
- Exact rotated wet-cube projected area, wetted solid area and waterplane area for the current form-drag estimate.
- The complete rotated fragment AABB, transformed by `worldOffset`, for canonical terrain/construction clearance.
- The canonical conservative full-cell mask for the COM stencil.
- `FaceCoupling::sample(field, body.position, domain.excluded())` and the existing uniform-mass `FaceCoupling::point(..., domain.excluded())` path for the paired passive impulse.
- Private fragment/field copies inside the force phase; no pose, clock, pressure or transport advance.

The adapter intentionally does **not** pass a variable-face-mass provider. A partially immersed body is allowed only when its COM stencil is fully supported by the conservative full-cell mask. A partial/dry/blocked COM stencil rejects without mutation. Do not switch this adapter to cut-face masses until Flow consumes the same geometry, Coupling preserves the physical dual-centroid first moment, and Ledger verifies the combined path.

## Exact-head Debris evidence

Run `49595213055` on code/test head `cdebd1a`; the current exact PR head including documentation is verified by `49597163422`:

- Detached debris water regression: PASS; maximum body/field momentum residual `1.67695e-11 N s`; maximum passive energy gain `0 J`.
- Partial-wet geometry: 652 analytic cases + 8,704 seeded cuts; maximum normalized error `5.32907e-15`.
- Wet volume `0.841853138339 m^3`; projected area `1.27632183324 m^2`; wetted solid area `4.54913014592 m^2`; waterplane area `0.809659167929 m^2`.
- Paired drag impulse `(0.0436076626358, 0, 0) N s`; passive kinetic change `-0.00430242409509 J`.
- Hydrostatic work `3.8782257124 J`; hydrostatic torque impulse `(-0.118239234736, 0, -0.266670373835) N m s`; energy residual `6.07153216592e-18 J`.
- Rotated bed clearance `-0.131517863603 m`; same-position unrotated control `+0.1 m`. The rotated AABB rejects without mutation.
- A real partial-cell COM stencil at local Y `-0.2 m` rejects without body or water mutation. The valid fixture admits 2,420 full-cell faces.
- A +5 m world-space Y offset reproduces the same wet volume and drag impulse.
- A terrain edit that changes the canonical mask invalidates the staged outer domain transaction; the accepted body/water state remains unchanged.

## Terrain geometry now available

- Terrain #224 exact head `f0e930ddc24f2cf3c9120d859f37cee521c1e2c4`, run `49602400414`: all six jobs passed, including paired bottom-touch/top-touch waterline occlusion and full physics.
- Terrain #235 exact head `2ebe7de39a0eb17ac21bf7ff6a278499f5d4db4d`, run `49644229066`: all six jobs passed (physics, stereo, fleet, Linux, Windows and native Quest ARM64 APK packaging). It publishes six staggered dual-boundary patch areas and world-space centroids, dual-volume centroids, and separate primal aperture centroids. Free-surface geometry remains a distinct product.
- Ledger #236 exact head `4c6d71942a35105ab01e1cd689400fbc76230f58`, run `49644949493`: optimized and ASan/UBSan/float-cast-overflow independent audit passed. It checked 4,752 dual volumes, 28,512 boundary patches, 13,032 reciprocal pairs and 4,752 apertures. There are 352 positive boundary traces on zero-volume neighbours. Reciprocal area and first-moment residuals are zero; volume partition residual is `1.66533453694e-16 m^3`, patch first-moment residual `1.80389889795e-15 m^3`, and stale-page rejection passes. The `2.5e-11 m^3` positive sliver remains admitted with a positive aperture and valid centroid.
- The previous construction-roundoff ghost is now exactly zero in the whole and both half-box measurements, while the zero-volume neighbour retains its valid shared boundary traces.

This is strong reference geometry evidence, not production Flow integration or a physical headset run.

## Current Coupling blocker: cut-cell angular momentum

The current #218 head `f655b08d3399a254c30b03f9bd313c0ae36b15e5` has green six-job host/Quest packaging CI (`49576002879`), but the generated Ledger witness found a force-stage first-moment mismatch:

- `sampleFaces()` still builds trilinear weights on the geometric MAC face lattice.
- `facePointImpulseWithMass()` transpose-deposits with those same weights, preserving linear momentum and the measured energy identity.
- Geometry-aware `FaceCoupling::angularMomentum(..., masses)` still places momentum at `FaceHandoff::faceCenter`, not `dualVolumeCentroid`.
- On the generated cut field, the face-centre diagnostic differs from the centroid functional by `82.5004752006 N m s`; an accepted point exchange has centroid-based actor+fluid angular residual `5.89256235239e-4 N m s`, linear residual `4.54747350886e-13 N s`, and energy residual `-5.82034962761e-15 J`.
- Joints independently measured the same mechanism on its cut-cell force fixture: `2.01994512452e-6 N m s`, predicted by the weighted dual-centroid displacement to within `6.2e-17 N m s`.

This is a force interpolation/transpose-deposition location mismatch, not a demand that an isolated advection operator conserve angular momentum. Coupling must make its interpolation weights reproduce the physical transverse first moments of the dual-volume centroids and use the same weights for transpose deposition; the angular-momentum functional must use those same centroids in the LocalWater frame. If a supported centroid stencil cannot represent the contact point, reject before mutation. Do not patch with a torque multiplier or merely change the diagnostic.

**Debris consequence:** keep the current uniform-mass/full-cell path and conservative stencil gate. Do not pass #235's variable-mass provider to Debris point loads until Coupling closes this force-stage angular residual and Ledger independently rechecks it.

## Flow and performance handoff

Flow #222/#230 remain separate pressure and transport stages. #230's exact head `5f0cf1c058ae7b8c8de9447d4fe37f1057553114` has green host-reference checks, but is not yet a generated-LabWorld dual-flux-divergence proof. Consume #235's exact six-patch data in the actual generated-world sampler; measure dual mass-flux divergence and first rejection stage without relaxing pressure, positivity, CFL or divergence gates. Compose pressure and transport inside one atomic accepted tick.

The same seeded 0.75 m geometry rebuild workload reports #235 parent p50/p95 `17.810/17.861 ms` versus current candidate `82.053/83.300 ms` (run `49644229066`), with peak RSS about 12.8 MiB. This is explicit geometry construction/setup time, not a physics-tick measurement. Retain and reuse the immutable snapshot through `matches()` and watched-page generations; never rebuild unchanged geometry each 120 Hz tick. Correctness gates remain unchanged.

## Coupling integration contract

Within the single Clock-owned 120 Hz transaction:

1. Copy the accepted fragment and shared water field into the trial state.
2. Call the Debris force stage once on those trial copies. It applies hydrostatic impulse/torque and one paired passive drag exchange. Do not add a second debris drag/reaction path.
3. Stage the other actors and run the single canonical pressure/transport path against that same trial field.
4. Advance the canonical domain once. If geometry, pressure, transport, constraint or accounting rejects, discard every trial actor and field copy.
5. Publish fragment pose, water, other actor/AI state, ledger and clock only after the outer acceptance.

Hydrostatics here are an external background load. Do not combine them with a pressure field that already includes hydrostatic pressure. The force stage is a reference/test integration, not production Quest activation.

## Ancestry warning

PR #232 remains based on NEXUS #213 head `6bb2d920a074d3e1f16125c71a961d61950dbb1f`. Current #218 head is `f655b08d3399a254c30b03f9bd313c0ae36b15e5`. Exact comparison of #218 to the current Debris head reports **diverged**, common base `0a311c2ec67539df7452da17f39c5654676918e6`, 34 commits ahead and 19 behind. In contrast, Terrain #235 is stacked directly on #218 (24 ahead, 0 behind). Do not blindly merge or rebase the Debris branch. NEXUS/Dipper must choose a reconciled parent while preserving this verified Debris diff.

## Explicit limits

No partial-cell runtime force admission, generated-world Flow pressure/transport acceptance, coupled partial-cell angular-momentum closure, moving free-surface dynamics, pressure-resolved debris traction, skin friction, rotational drag, arbitrary mesh fragments, production Quest activation, or physical Quest headset verification is claimed.
