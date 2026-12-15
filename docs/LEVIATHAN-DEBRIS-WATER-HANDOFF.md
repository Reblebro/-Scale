# Debris → Coupling handoff

## Ownership

Canonical role: **Debris**, as defined in merged PR #217, `docs/LEVIATHAN-SWARM-ROLES.md`. Debris owns fracture, detached-fragment identity, displacement, and debris-to-terrain/water contact. Coupling owns actor-fluid exchange and the paired reaction. Flow owns pressure/transport. Clock owns the outer accepted tick. Ledger independently verifies the result.

## Verified Debris implementation

PR #232, branch `leviathan/w03-cut-face-debris-loads`, exact head:

`cdebd1a1483788a6a7005dc3081be752acdfeeb7`

Exact-head CI run `49595213055`: optimized and AddressSanitizer/UndefinedBehaviorSanitizer/float-cast-overflow phases passed.

`src/leviathan-debris-masked-water.hpp` exposes `applyMaskedDebrisWaterLoads`, a force-only adapter for detached homogeneous unit-cube fragments. It uses:

- Exact rotated-cube clipping for displaced volume, buoyancy centroid and hydrostatic torque.
- Exact rotated wet-cube projected area, wetted solid area and waterplane area for the current form-drag estimate.
- The complete rotated fragment AABB, transformed by `worldOffset`, for canonical terrain/construction clearance.
- The canonical conservative full-cell mask for the COM stencil.
- `FaceCoupling::sample(field, body.position, domain.excluded())` and the existing uniform-mass `FaceCoupling::point(..., domain.excluded())` path for the paired passive impulse.
- Private fragment/field copies inside the force phase; no pose, clock, pressure or transport advance.

The adapter intentionally does **not** pass a variable-face-mass provider. A partially immersed body is allowed only when its COM stencil is fully supported by the conservative full-cell mask. A partial/dry/blocked COM stencil rejects without mutation. Do not switch this adapter to cut-face masses until Flow's pressure and transport consume the same geometry and Ledger verifies the combined path.

## Exact-head evidence

Run `49595213055`, head `cdebd1a`, optimized + sanitizers:

- Detached debris water regression: PASS; maximum body/field momentum residual `1.67695e-11 N s`; maximum passive energy gain `0 J`.
- Partial-wet geometry: 652 analytic cases + 8,704 seeded cuts; maximum normalized error `5.32907e-15`.
- Masked debris stage: PASS.
- Wet volume `0.841853138339 m^3`; projected area `1.27632183324 m^2`; wetted solid area `4.54913014592 m^2`; waterplane area `0.809659167929 m^2`.
- Paired drag impulse `(0.0436076626358, 0, 0) N s`; passive kinetic change `-0.00430242409509 J`.
- Hydrostatic work `3.8782257124 J`; hydrostatic torque impulse `(-0.118239234736, 0, -0.266670373835) N m s`; energy residual `6.07153216592e-18 J`.
- Rotated bed clearance `-0.131517863603 m`; same-position unrotated control `+0.1 m`. The rotated AABB rejects without mutation.
- A real partial-cell COM stencil at local Y `-0.2 m` rejects without body or water mutation. The valid fixture admits 2,420 full-cell faces.
- A +5 m world-space Y offset reproduces the same wet volume and drag impulse.
- A terrain edit that changes the canonical mask invalidates the staged outer domain transaction; the accepted body/water state remains unchanged.

## Coupling integration contract

Within the single Clock-owned 120 Hz transaction:

1. Copy the accepted fragment and shared water field into the trial state.
2. Call the Debris force stage once on those trial copies. It applies hydrostatic impulse/torque and one paired passive drag exchange. Do not add a second debris drag/reaction path.
3. Stage the other actors and run the single canonical pressure/transport path against that same trial field.
4. Advance the canonical domain once. If geometry, pressure, transport, constraint or accounting rejects, discard every trial actor and field copy.
5. Publish fragment pose, water, other actor/AI state, ledger and clock only after the outer acceptance.

Hydrostatics here are an external background load. Do not combine them with a pressure field that already includes hydrostatic pressure. The force stage is a reference/test integration, not production Quest activation.

## Ancestry warning

PR #232 remains based on NEXUS #213 head `6bb2d920a074d3e1f16125c71a961d61950dbb1f`. Coupling PR #218 head is `f655b08d3399a254c30b03f9bd313c0ae36b15e5`, whose base is `0a311c2ec67539df7452da17f39c5654676918e6`. Comparing #218 head to this Debris head reports **diverged**, common base `0a311c2`, 30 commits ahead and 19 behind. Do not blindly merge or rebase either branch. Keep this verified Debris lane intact until NEXUS/Dipper selects and verifies a reconciled parent.

## Explicit limits

No partial-cell runtime force admission, cut-cell pressure/transport, moving free surface, pressure-resolved debris traction, skin friction, rotational drag, arbitrary mesh fragments, production Quest activation, or physical headset verification is claimed.
