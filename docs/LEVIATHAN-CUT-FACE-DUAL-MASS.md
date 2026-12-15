# Leviathan W02 | Cut-face dual mass and aperture contract

## Purpose

CutFaceGeometry is the canonical terrain-to-fluid geometry adapter for W10's existing staggered FaceSample. It replaces the uniform rho*h^3 inertial mass for a face velocity DOF with the exact fluid mass in that DOF's dual control volume.

It is an impulse-coupling input, not a complete cut-cell fluid solver.

## Geometric definition

For the positive outgoing face of component a in cell i:

- Face plane is the positive cell boundary on axis a.
- Dual control volume is the union of the half-cell immediately behind and the half-cell immediately ahead of that plane, with full cell width on the two transverse axes.
- dualVolume[a][i] is the sum of the exact water volumes in those two half-boxes, intersected with the canonical piecewise-linear LabWorld roof, fixed water surface, wet footprint, and authored blockBox construction.
- dualMass[a][i] = density * dualVolume[a][i].
- apertureArea[a][i] is the common exact cross-sectional water area on the shared face plane. The left-half high-face trace and right-half low-face trace must agree within 1e-10*h^2.
- apertureFraction is area divided by h^2. Lateral pool boundaries are classified separately and are not admitted as internal exchange faces. A positive-area horizontal free-surface face is retained as a distinct boundary; this header does not supply its atmospheric pressure condition.

## W10 consumption

W10 retains ownership of interpolation, impulse direction, rigid-body response, and accounting. It continues to generate the existing eight face IDs and weights using sampleFaces. The new overloads accept a mass provider with:

- matchesField(water) to reject stale or mismatched field metadata.
- inverseMass(sample) to calculate sum(weight^2 / dualMass) per velocity component, rejecting any contributing zero-mass, closed, or lateral-boundary face. Weights are never renormalized.
- faceMass(axis, id) for the transpose deposition deltaVelocity = -impulse[axis] * weight / faceMass.

FaceCoupling::point(..., solidMask, geometry) uses the same W10 impulse kernel and measures the kinetic-energy change using the same variable face masses. Uniform full-water geometry reduces exactly to the original rho*h^3 behavior.

## Cache validity

matches(world, footprint, water, offset) binds the geometry to:

- Exact field origin, cell size, density and world offset.
- Exact water footprint and free-surface height.
- LabWorld object identity, `LabWorld::loadGeneration`, and only terrain pages intersecting the water grid. A different world object is rejected even if its epoch arrays happen to match; distant edits outside the local grid remain cache hits.

Any in-domain terrain edit or world reload invalidates the cached geometry, even if the saved bytes are restored. Edits confined to unwatched distant pages do not invalidate this local geometry. Rebuild before the next accepted tick. No silent remap or use of stale face masses.

## Verified limits

The test fixture confirms:

- Analytical flat bed, sloped bed, free-surface and bed-face cases.
- Construction subtraction and shared-face trace continuity.
- Stale geometry rejection after in-domain edits and reload, unrelated-page cache hits, plus cross-world cache rejection when two worlds have identical epoch counters but different bed heights.
- W10 sample weights paired with exact variable dual masses.
- Per-axis dual-volume partition: the sum of all positive-face dual volumes along X, Y, and Z independently equals the same canonical wet volume when the local field contains the complete water region.
- `zeroVolumeCells()` marks exactly zero-volume cells; partial cells remain distinct and are not promoted to full solids.
- One-point and two-palm momentum and kinetic-energy accounting.
- The actual seeded Quest pool contains 89.6459027327 m^3 of water.

At the native 1.5 m patch spacing, the sampled region has 36 positive-volume partial cells and no complete eight-face W10 point stencil. A 0.75 m patch covering the same pool retains the same total water volume, has 288 positive-volume cells (188 partial), 3,844 supported W10 stencils, and 700 tested two-palm terrain-clear poses.

The 0.75 m geometry build initially measured 23.93 ms optimized / 94.23 ms under ASan in one host run. A volume-only half-cell intersection path now reuses the already-measured full-cell shared-face traces, reducing the corresponding build to 11.02 ms optimized / 43.02 ms under ASan in a subsequent run (about 54% lower in those runs). These are one-shot host measurements, not a Quest 2 performance guarantee. This is a one-time/cacheable setup cost, not a per-tick measurement. The geometry cache is valid only while the source `LabWorld` object identity, field metadata, water footprint, world offset, load generation and all terrain page generations remain unchanged. Rebuild off the critical tick path after entry or edits.

This resolution comparison is a host-side compatibility experiment, not authorization to change the Quest runtime grid. W06 must select the runtime resolution and W01/Dipper must integrate the accepted tick transaction.

The seeded dual-palm exchange test applies 0.01 N·s at each hand. Combined body-plus-fluid momentum residual was 3.47e-18 N·s and the measured energy residual was 0 J. This validates the W10 point-impulse kernel with variable dual masses; it does not validate transport or the complete tracked-swimmer tick.

## Not yet implemented

- Variable-aperture pressure divergence/gradient and cut-cell pressure projection.
- Aperture-weighted conservative transport and small-cell stability.
- Free-surface atmospheric pressure boundary condition.
- Moving cut-geometry remap, fluid volume conservation during actor motion, or world edits during a live tick.
- Native Quest gameplay activation or headset certification.

No pressure or transport claim is made from the impulse-only verification.
