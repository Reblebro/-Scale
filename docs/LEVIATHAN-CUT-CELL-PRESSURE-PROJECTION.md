# Variable-Aperture Cut-Cell Pressure Projection

**Status:** Standalone fixed-geometry pressure component implemented. Not yet connected to the live Quest tick.  
**Parent integration:** NEXUS native human, autonomous fish and terrain-safe palm transaction.  
**Primary role:** Flow, aligned with the unnumbered role contract proposed in PR #217.  
**Geometry authority:** Terrain publishes W02 CutFaceGeometry.  
**Downstream dependency:** Coupling consumes the same apertures and face masses; Clock owns the outer accepted tick; Ledger independently verifies conservation and rollback.  
**Next Flow dependency:** Terrain must expose the six clipped boundary patches of each staggered dual control volume, including area and preferably area centroid. Flow can then build conservative momentum transport using the same dual volumes and face masses.

## What is implemented

The new source header, src/leviathan-cut-cell-pressure.hpp, adds CutCellPressure, a matrix-free finite-volume pressure projection over the existing staggered positive-face velocity layout.

For every supported internal face between fluid cells i and j, it uses:

- V_i = geometry.cellVolume[i] for cell divergence.
- A_f = geometry.apertureArea[axis][face] for the actual shared-plane opening.
- m_f = geometry.dualMass[axis][face] for the face degree of freedom.
- Vdual_f = geometry.dualVolume[axis][face], checked against m_f / rho.

The face conductance is c_f = A_f * A_f / m_f. The pressure-impulse system is:

    K lambda = q
    q_i = sum_f(s_if * A_f * u_f)
    K = B * M_face^-1 * B^T

Each face contributes c_f * (lambda_i - lambda_j) to cell i and the opposite contribution to cell j. The corrected velocity is:

    u_f' = u_f - (A_f / m_f) * (lambda_i - lambda_j)

Lambda is the time-integrated pressure multiplier, so the projection equation does not need a separate dt factor. The equivalent pressure is lambda / dt.

The solver uses Jacobi-preconditioned conjugate gradients on the symmetric face-graph Laplacian. It pins one pressure value per connected fluid component, so disconnected wet regions do not share an arbitrary gauge. It checks component compatibility, recomputes divergence from the candidate, verifies that cut-face kinetic energy does not increase, and changes the water field only after every check passes.

The production overload revalidates CutFaceGeometry::matches(world, footprint, water, offset) both before solving and immediately before commit. A terrain-page or field-generation change during the solve rejects the candidate without changing water velocity.

## Explicit boundary contract

This first solver is a closed-domain, fixed-geometry projection.

- A face is active only if it has positive aperture and dual mass, positive-volume fluid support on both sides, and is not a lateral wall.
- Dry, unsupported, lateral-wall, and local-patch boundary faces must already have exactly zero normal velocity. A nonzero constrained velocity rejects the complete operation.
- A positive free-surface trace adjacent to a zero-volume cell is currently treated as a no-normal-flux boundary. This is a rigid-lid/fixed-surface condition, not an atmospheric dynamic free surface.
- The reported boundaryReaction is the aggregate momentum difference momentumBefore - momentumAfter. It is not a spatial wall-traction distribution.

The component does not yet implement advection, viscosity, moving geometry, free-surface advancement, small-cell flux redistribution, actor coupling, or the outer Quest transaction. The existing CanonicalWetDomain still uses the binary full-cell SolidWater and MaskedTransport path. Do not switch partial-cell human, palm, fish or vehicle forces to this solver alone.

## Local verification

The deterministic host suite covers:

- An analytic unequal-volume, partial-aperture, unequal-dual-mass pair.
- A manufactured pressure-gradient chain with variable areas and masses.
- Two disconnected pressure components with independent gauges.
- Cell-volume fractions of 100%, 10%, 1%, and 0.1%.
- An irregular 5 x 5 x 5 3D graph with 300 open faces and variable cell volumes, apertures and dual masses.
- Fail-closed constrained flux, invalid geometry, and stale-generation rollback.

The irregular graph converged in 80 iterations with a measured maximum post-projection divergence of 1.44524e-9 s^-1 at a 2e-9 s^-1 tolerance.

The local host run passed with -O2 -Wall -Wextra -Werror, and the same deterministic suite passed AddressSanitizer, UndefinedBehaviorSanitizer and float-cast-overflow checks. The geometry-contract test instantiates the production CutFaceGeometry API and generation-checked overload using a synthetic cut-face fixture. A separate terrain-world test calls measureCutFaceGeometry on the generated LabWorld fixture and runs 16 pressure projections over its actual partial-cell geometry. CI reported 864 wet cells, 288 partial cells, 528 partial faces, 2,304 active pressure faces, one connected component, 95 iterations, maximum post-projection divergence 6.74087e-9 s^-1, host p50 1.2588 ms and host p95 1.28618 ms. These are generated-world host results, not physical-world measurements or Quest headset timings.

## Required next work

- Coordinate with Terrain to expose the six clipped boundary areas (and preferably area centroids) of each staggered dual control volume. The primal shared-face aperture alone does not define the dual-volume transport boundaries.
- Implement conservative upwind momentum fluxes over those dual boundaries using the exact same dual volumes and masses.
- Define separate, tested rigid-lid and dynamic atmospheric free-surface modes.
- Add a conservative small-cell strategy instead of discarding low-volume cells.
- Reconcile moving-terrain geometry changes with the outer actor-plus-fluid rollback.
- Integrate one pressure/transport advance into the existing native Quest tick only after the shared ledger is complete.
- Measure full geometry, pressure, transport and complete-tick p50/p95 on the Quest device.

This component is a pressure-operator milestone, not a physics superiority score increase, release authorization, or physical Quest certification.
