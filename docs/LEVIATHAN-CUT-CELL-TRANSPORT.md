# Cut-Cell Dual-Volume Momentum Transport

**Primary role:** Flow, aligned with the unnumbered role contract in PR #217.  
**Geometry owner:** Terrain.  
**Independent verification:** Ledger.  
**Stack:** Draft Flow transport work on top of pressure projection PR #222.

## Operator

The new header, src/leviathan-cut-cell-transport.hpp, implements first-order conservative momentum transport over staggered dual control volumes. It is a generic consumer of a geometry interface that Terrain has been asked to publish:

    dualBoundaryArea[component][normalAxis][side][faceIndex]

The three indices identify the velocity component whose dual volume is being transported, the normal axis of one of its six boundary patches, and the negative/positive side. Each active internal patch must have matching area on the two adjacent dual volumes.

A caller-supplied sampler returns an optional global positive-axis advecting velocity for that shared patch. Both sides of an internal patch must agree. The new MacDualBoundarySampler uses a world-space dual-boundary area centroid, subtracts the geometry waterToWorld translation, and trilinearly interpolates the matching MAC velocity component. Inactive or out-of-range stencil DOFs contribute zero. Specialized callers can still supply their own sampler.

For an internal dual edge, the mass and momentum fluxes are:

    F_mass = rho * A_dual * v_normal
    F_momentum = F_mass * u_upwind

The update applies the same momentum flux with opposite signs to the two adjacent dual volumes:

    P_i' = P_i - dt * F_momentum
    P_j' = P_j + dt * F_momentum
    u_i' = P_i' / m_i

This makes internal momentum exchange conservative by construction. The donor-cell upwind choice is dissipative when the dual-grid advecting field is divergence-free. The operator therefore checks the mass-flux divergence of every dual volume, verifies local CFL <= 0.45, checks momentum conservation and kinetic-energy non-increase, and commits only after all checks pass.

Nonzero flux through an external or unsupported dual boundary is rejected. The production overload revalidates the geometry's world/page stamp before and immediately before commit, so a stale snapshot cannot partially update water velocity.

## Current geometry dependency

The current CutFaceGeometry implementation provides primal apertures, dual volumes and dual masses, but it does not yet publish all six boundary patches of every staggered dual control volume. The transport header is deliberately generic and is not instantiated against the production CutFaceGeometry type yet.

Terrain has been asked to derive the patches from the left/right half-cell WetMeasure results already created for each primal face:
- Along the velocity-component axis, use the outer face of the left half-cell and the outer face of the right half-cell.
- Along either transverse axis, sum the corresponding side-face areas of the left and right half-cells.
- Preserve the same wet-footprint, terrain-cut and page-generation authority as the existing dual volume.

Once Terrain exposes this data, Flow will add the production MAC sampler and a generated-world integration test. The geometry contract should include area centroids where practical.

## Fixed-domain contract

This reference operator assumes fixed dual masses and a divergence-free dual-grid advecting field. If the per-dual-volume mass-flux divergence exceeds the supplied tolerance, it rejects the whole operation. It also rejects invalid or mismatched shared patches, missing/non-finite sampler results, nonzero external boundary flux, excessive CFL, momentum drift, energy increase and stale geometry.

It does not update fluid volume, move the free surface, model atmospheric outflow, remap moving terrain, or participate in the live Quest transaction. It is not connected to the production runtime and must not be used as a replacement for the existing full-cell transport path.

## Synthetic verification

The deterministic host suite covers:
- A four-dual-volume circulation with zero net mass-flux divergence.
- Exact internal momentum conservation and upwind kinetic-energy dissipation.
- A second circulation with variable dual masses and boundary areas.
- CFL rejection, external boundary-flux rejection, shared-patch mismatch, non-divergence-free advection and stale-geometry rollback.

The local optimized build passed with -O2 -Wall -Wextra -Werror. The same tests passed AddressSanitizer, UndefinedBehaviorSanitizer and float-cast-overflow checks. These are synthetic dual-grid fixtures, not terrain-world or Quest measurements.

## Required next work

- Terrain publishes dualBoundaryArea and area centroids from the half-cell measurements.
- Flow implements the production normal-velocity sampler over the shared MAC field.
- Ledger independently checks flux conservation, divergence, energy and rollback against a separate oracle.
- Flow runs the transport operator on generated terrain geometry, then pairs it with pressure in one fixed tick.
- Clock and Coupling integrate the complete pressure/transport result into the accepted actor-fluid transaction only after both operators pass.
