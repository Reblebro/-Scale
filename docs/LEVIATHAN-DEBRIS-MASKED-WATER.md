# Leviathan W03: terrain-masked partial-wet debris loads

## Purpose

This increment connects detached homogeneous unit-cube fragments to the existing canonical terrain-water transaction. It closes the gap between W03's exact rotated partial-immersion geometry and the existing shared-field impulse exchange without introducing a second water solver.

## Force-stage contract

`applyMaskedDebrisWaterLoads` is a force-only adapter:

- It accepts only a valid, movable, full-volume unit-cube fragment whose mass matches its material law.
- It requires an initialized `CanonicalWetDomain` and a complete, admitted COM face stencil.
- It computes the fragment's rotated AABB and requires the whole box to remain inside the wet footprint, above the terrain bed, and clear of construction.
- The terrain-clearance gate deliberately permits the box to cross the free surface. W03's rotated-cube clipping supplies the actual displaced volume, buoyancy centroid, wet projected area, wetted solid area, and waterplane area.
- Hydrostatic buoyancy minus weight is reported as an external background impulse. Do not combine this adapter with a pressure field that already includes hydrostatic pressure.
- Form drag uses the existing fragment drag assumption and `FaceCoupling::point` with zero positive-work budget. The impulse is paired with the same shared field; no private water copy is advanced.
- The adapter stages the fragment and water field privately and publishes them only when this force phase succeeds. It never advances pose, clock, pressure, transport, AI, or save state.

## Outer transaction order

The scene owner remains responsible for the accepted tick:

1. Copy the accepted fragment and shared water field.
2. Apply this debris force stage to the trial copies.
3. Stage the other actor/contact loads against the same trial field.
4. Call `CanonicalWetDomain::advance` exactly once.
5. If geometry, pressure, transport, or accounting rejects, discard every trial copy.
6. Only after field acceptance, advance each body once and publish the shared tick.

A terrain edit can invalidate the domain after the debris force phase. That is why a successful force report is not itself permission to publish: the outer domain advance remains the final geometry and field-acceptance gate.

## Explicit limits

This is a conservative bridge, not the final cut-cell debris solver:

- The fluid impulse stencil still uses the canonical full-cell admission mask and uniform face mass.
- A partial-wet fragment is accepted only when its COM stencil is wholly supported by that conservative mask.
- Partial-cell face mass, cut-face pressure, conservative cut-cell transport, and dynamic free-surface motion are not enabled here.
- The body geometry is a homogeneous one-metre cube. Arbitrary meshes and compound fragments are rejected by scope.
- Drag is form drag only. No skin friction, rotational damping, resolved pressure traction, or new drag calibration is claimed.
- The horizontal free surface is static. Terrain and construction are read-only clearance geometry.

## Verification

`leviathan-debris-masked-water-test.cpp` checks partial immersion, exact projected and wetted geometry, paired momentum, passive kinetic-energy non-increase, hydrostatic work, force-only pose behavior, terrain rejection, dry-fragment rejection, successful canonical pressure/transport acceptance, and stale-generation rollback. The workflow also runs the existing W03 debris and partial-wet geometry regressions in optimized and sanitizer builds.
