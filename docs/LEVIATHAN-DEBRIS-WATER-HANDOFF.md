# W03 debris-water handoff

## Ownership

W03 owns detached-fragment identity, fragment geometry, fracture/displacement, terrain clearance, and the debris-side force stage. It does not own the water clock, pressure solver, transport solver, or the global conservation ledger.

## Current safe path

`leviathan-debris-masked-water.hpp` is a force-only reference adapter on the verified NEXUS #213 parent. It uses:

- W03 rotated-cube volume and wet-surface geometry.
- W03 terrain clearance over the complete rotated fragment AABB.
- W03's existing material and mass identity checks.
- W07/W10's existing `FaceCoupling` on the canonical conservative full-cell mask.
- W01's outer transaction ownership, retained by the caller.
- W12-style momentum and energy closure in the regression.

It does not depend on the currently unverified cut-face mass branch. Partial body immersion is exact, but the fluid exchange stencil remains conservative and full-cell.

## Cross-role integration contract

- **Clock:** call the force stage inside the existing accepted tick. Do not add a debris-owned clock or pose advance.
- **Terrain:** retain world/page generation checks and conservative fragment clearance. A terrain change after staging must reject the whole outer trial.
- **Flow:** own pressure and conservative transport. Do not interpret this adapter as cut-cell pressure or fluid displacement.
- **Coupling:** keep one shared field and one paired impulse. Do not add a second drag/reaction path.
- **Ledger:** account the external hydrostatic impulse/work separately from the passive body-field exchange.
- **Debris:** preserve fragment identity and commit the body only after the shared field accepts.

## Next upgrade gate

Once the cut-face mass integration, weighted pressure projection, and conservative cut-cell transport all pass together on the same current NEXUS base, W03 can add a geometry-aware mass-provider overload. That follow-up must reuse the same face IDs and weights, exclude closed apertures, and remain a force-only stage. No partial-cell runtime activation is justified before the pressure and transport operators consume the same geometry.

## Non-goals

No new solver, no second water domain, no duplicate actor drag, no skin-friction coefficient, no rotational drag, no arbitrary-mesh fragments, no dynamic free surface, and no production gameplay activation are claimed by this handoff.
