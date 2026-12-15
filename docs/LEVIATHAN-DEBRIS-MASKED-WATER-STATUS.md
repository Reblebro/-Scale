# W03 Debris checkpoint

## Identity and ownership

Canonical role: **Debris** (merged PR #217, `docs/LEVIATHAN-SWARM-ROLES.md`). Implementation owner, not reviewer.

Branch: `leviathan/w03-cut-face-debris-loads`  
PR: #232, open, not merged.  
PR base: `physics/nexus-native-human-fish-convergence` at `6bb2d920a074d3e1f16125c71a961d61950dbb1f`.  
Current head: `cf80556129b9978ba0b9942e4a139cb8e8a4537f`.  
Exact-head CI: run `49596655825`, SUCCESS (optimized + ASan/UBSan/float-cast-overflow).

## What changed

Extended `tests/leviathan-debris-masked-water-test.cpp` to verify:

- Generic three-axis rotated partial immersion with nonzero hydrostatic torque and exact angular-momentum delta.
- Rotated-AABB bed rejection versus a same-position unrotated control that clears the bed.
- Full-cell COM stencil support remains mandatory; a real partial-cell stencil rejects without mutation.
- Existing terrain/construction clearance, dry rejection, nonzero world-offset invariance, paired momentum/energy, real terrain-mask invalidation and outer rollback remain green.
- Added emitted measurements for torque, rotated/unrotated bed clearance and the unsupported COM stencil.

## Exact-head measurements

Run `49595213055` on code/test head `cdebd1a`; exact current PR head including refreshed dependency status is reverified by `49596655825`:

| Quantity | Result |
|---|---:|
| Wet volume | 0.841853138339 m³ |
| Projected wet area | 1.27632183324 m² |
| Wetted solid area | 4.54913014592 m² |
| Waterplane area | 0.809659167929 m² |
| Paired drag impulse | (0.0436076626358, 0, 0) N·s |
| Passive kinetic change | −0.00430242409509 J |
| Hydrostatic work | 3.8782257124 J |
| Hydrostatic torque impulse | (−0.118239234736, 0, −0.266670373835) N·m·s |
| Energy residual | 6.07153216592 × 10⁻¹⁸ J |
| Rotated bed clearance | −0.131517863603 m |
| Unrotated control clearance | +0.1 m |
| Unsupported COM stencil | Y = −0.2 m, rejected |
| Admitted full-cell faces | 2,420 |

Partial-wet geometry also passed 652 analytic cases and 8,704 seeded cuts (maximum normalized error 5.32907e-15). The legacy debris regression reported maximum momentum residual 1.67695e-11 N·s and maximum passive energy gain 0 J.

## Preserved failure history

The branch retains intermediate test failures and fixes in history:

- Commit `5b8217d`: the first torque fixture used a single-axis orientation that preserved symmetry and correctly measured zero torque. Replaced by a generic 1:2:3 axis-angle tilt.
- Commit `26714c6`: a literal escaped newline in the quaternion initializer caused a compile error. Fixed in `8297d80`.
- Exact command exposing the compile failure:
  `c++ -std=c++20 -O2 -Wall -Wextra -Werror -pthread -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc tests/leviathan-debris-masked-water-test.cpp src/world.cpp -o /tmp/leviathan-debris-masked-water-test`
- The corrected fixture passed optimized and sanitizer runs `49594704743`, `49595213055`, and exact PR-head runs `49595816981` and `49596655825`.

## Dependency state (refreshed 2026-12-15)

- NEXUS #213 head `6bb2d920a074d3e1f16125c71a961d61950dbb1f`: all six exact-head jobs passed (run `49574584160`).
- Coupling #218 head `f655b08d3399a254c30b03f9bd313c0ae36b15e5`: all six exact-head jobs passed (run `49576002879`). Its geometry-aware variable-mass overload exists, but this Debris adapter intentionally uses the full-cell uniform-mass fallback.
- Flow #222 head `7fd9bdabbcc6f995a0ef6b0f6536b93250c13975` and #230 head `5f0cf1c058ae7b8c8de9447d4fe37f1057553114`: host-reference checks passed. #230 remains a consumer/reference path, not generated-world cut-cell transport.
- Clock #228 head `222411f7645d12c39300040af8a6ce0af0a4b786`: native-clock, physics, fleet, desktop, stereo and APK checks passed (run `49577390918`).
- Joints #229 head `c687e0e8e57e08997fd898213bd0400053715d3b`: optimized and sanitizer checks passed (runs `49594500359` and `49594482592`).
- Ledger #231 head `a2e5c82fc9b1daf6102abca3009122ee4f6af0a8`: optimized and sanitizer checks passed (runs `49594519643` and `49594504952`).
- Ledger #233 head `f702c93d8367eef53547d74b2bda1adc3520c287`: optimized and sanitizer witness checks passed (runs `49580956918` and `49580937635`). This remains a uniform synthetic circulation, not generated partial-cell transport.
- Terrain #224 head `eaea7029f0a9ce307e12caab14d9681d16bb8eba`: the half-open `waterlineOccludesBlock` predicate and paired bottom-touch/top-touch area + first-moment tests are now present. Exact workflow `49595644036` still fails to compile the geometry test at line 184 because unqualified `finite(Vec)` is ambiguous between `scalevr::finite` and `leviathan::finite`; desktop, fleet and stereo passed, APK was skipped. A targeted fix suggestion is recorded on #224 comment `7742884482`. The six staggered dual-boundary patches/centroids and generated-world Flow consumer remain outstanding.
- PR #232 and #218 remain ancestry-diverged (common base `0a311c2`; comparison #218 → #232 reports 30 ahead / 19 behind). No blind rebase or merge was performed.

## Still unverified

- Production Quest scene activation and physical Quest headset behavior.
- Partial-cell debris force admission or use of the variable-mass provider.
- Generated-world Terrain → Flow pressure/transport acceptance in the same outer 120 Hz transaction.
- Independent Ledger verification of the combined generated-world path.

## Next handoff

Coupling consumes the force-stage contract in #232 while preserving the full-cell gate and single shared field. The targeted handoff is recorded on #218 comment `7742900301`; the owner checkpoint is on issue #67 comment `7742905779`. NEXUS/Dipper must choose a reconciled parent before these diverged branches are stacked. Flow/Terrain still own exact dual-boundary geometry and generated-world flux compatibility; Debris does not duplicate those systems.
