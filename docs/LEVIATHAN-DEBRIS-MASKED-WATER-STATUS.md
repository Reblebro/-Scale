# W03 Debris checkpoint

## Identity and ownership

Canonical role: **Debris** (merged PR #217, `docs/LEVIATHAN-SWARM-ROLES.md`). Implementation owner, not reviewer.

Branch: `leviathan/w03-cut-face-debris-loads`  
PR: #232, open, clean and unmerged.  
Base: `physics/nexus-native-human-fish-convergence` at `6bb2d920a074d3e1f16125c71a961d61950dbb1f`.  
Current head: `003b77021c7cecc6624a34a832c904219fe049e7`.  
Exact-head CI: run `49597163422`, SUCCESS (optimized + ASan/UBSan/float-cast-overflow).

## Debris implementation and measurements

The force-only `applyMaskedDebrisWaterLoads` adapter retains the full-cell COM stencil gate and uniform face-mass point exchange. It does not pass a cut-face variable-mass provider.

Exact measurements from code/test head `cdebd1a` (runs `49595213055`, `49596655825`, then exact PR-head docs run `49597163422`):

| Quantity | Result |
|---|---:|
| Wet volume | 0.841853138339 m³ |
| Projected / wetted solid / waterplane areas | 1.27632183324 / 4.54913014592 / 0.809659167929 m² |
| Paired drag impulse | (0.0436076626358, 0, 0) N·s |
| Passive kinetic change | −0.00430242409509 J |
| Hydrostatic work | 3.8782257124 J |
| Hydrostatic torque impulse | (−0.118239234736, 0, −0.266670373835) N·m·s |
| Energy residual | 6.07153216592 × 10⁻¹⁸ J |
| Rotated bed clearance / unrotated control | −0.131517863603 / +0.1 m |
| Unsupported partial-cell COM stencil | Y = −0.2 m, rejected |
| Admitted full-cell faces | 2,420 |

Partial-wet geometry passed 652 analytic cases and 8,704 seeded cuts (maximum normalized error 5.32907e-15). The legacy debris regression reported maximum momentum residual 1.67695e-11 N·s and maximum passive energy gain 0 J.

## Current dependency checkpoint (2026-12-15)

- #224 Terrain free-surface endpoint correction: exact head `f0e930ddc24f2cf3c9120d859f37cee521c1e2c4`, run `49602400414`, all six jobs passed.
- #235 Terrain six-patch/dual-centroid geometry: exact head `2ebe7de39a0eb17ac21bf7ff6a278499f5d4db4d`, run `49644229066`, all six jobs passed (physics, stereo, fleet, Linux, Windows, native ARM64 APK).
- #236 Ledger independent geometry audit: exact head `4c6d71942a35105ab01e1cd689400fbc76230f58`, run `49644949493`, optimized and sanitizer witness passed. It checked 4,752 dual volumes, 28,512 patches, 13,032 reciprocal pairs, 4,752 apertures and 352 positive boundary traces on zero-volume neighbours. Reciprocal area/first-moment residuals are zero; volume partition residual 1.66533453694e-16 m³; patch first-moment residual 1.80389889795e-15 m³; stale-page rejection passed. The 2.5e-11 m³ positive sliver remains mass-positive, aperture-positive and face-open.
- #218 Coupling exact head `f655b08d3399a254c30b03f9bd313c0ae36b15e5`, run `49576002879`, six jobs passed. However the new Ledger generated-world force witness reports a centroid-based actor+fluid angular residual of 5.89256235239e-4 N·m·s while linear momentum and energy remain at roundoff. Joints independently confirmed the same face-centre interpolation/transpose versus dual-centroid mismatch at 2.01994512452e-6 N·m·s. Coupling must fix both the sampler and transpose deposition, not only the diagnostic helper.
- #222 pressure and #230 transport reference: exact heads `7fd9bdabbcc6f995a0ef6b0f6536b93250c13975` and `5f0cf1c058ae7b8c8de9447d4fe37f1057553114`; host-reference checks green. #230 still needs the actual generated-LabWorld sampler and dual mass-flux divergence witness.
- #228 Clock exact head `222411f7645d12c39300040af8a6ce0af0a4b786`: run `49577390918` passed native clock, physics, fleet, desktop, stereo and APK.
- #229 Joints exact head `e2c824cd600dbc86a9d5235f1f851ab3ae345522`: latest run `49643737691` optimized + ASan/UBSan passed; exact dual-centroid angular residual remains open at 2.01994512452e-6 N·m·s.
- #231 partial-cell runtime gate: exact head `a2e5c82fc9b1daf6102abca3009122ee4f6af0a8`, optimized and sanitizer runs `49594519643` / `49594504952` passed.
- #233 uniform MAC-to-dual closed-circulation witness: exact head `f702c93d8367eef53547d74b2bda1adc3520c287`, runs `49580956918` / `49580937635` passed. This is not generated partial-cell transport.

## Performance constraint

On the same seeded 0.75 m geometry rebuild workload, #235 parent p50/p95 was 17.810/17.861 ms; candidate #235 head was 82.053/83.300 ms, peak RSS about 12.8 MiB. This is setup/build time, not per-tick cost. Consumers must cache the immutable snapshot and use `matches()` / watched-page generations; do not rebuild unchanged geometry every 120 Hz tick.

## Preserved failure history

- Commit `5b8217d`: first torque fixture used a symmetric single-axis rotation and correctly measured zero; replaced with generic 1:2:3 axis-angle tilt.
- Commit `26714c6`: escaped newline in quaternion initializer caused compile failure; fixed in `8297d80`.
- Exact compile command:
  `c++ -std=c++20 -O2 -Wall -Wextra -Werror -pthread -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc tests/leviathan-debris-masked-water-test.cpp src/world.cpp -o /tmp/leviathan-debris-masked-water-test`
- Corrected fixture passed optimized and sanitizer runs `49594704743`, `49595213055`, `49596655825`, and exact docs-head run `49597163422`.

## Still unverified

- Production Quest scene activation and physical Quest headset behavior.
- Partial-cell debris force admission or use of the variable-mass provider.
- Centroid-aware angular-momentum-preserving cut-cell point exchange.
- Generated-world Terrain → Flow pressure/transport acceptance in the same outer 120 Hz transaction.
- Independent Ledger verification of the combined human/fish/debris/field/clock transaction.

## Next handoff

1. Coupling: implement centroid-aware interpolation and transpose deposition using the same weights; require the generated #236 angular residual to close while retaining linear momentum, energy and fail-closed support.
2. Flow: consume #235's exact six boundary patches in the actual generated-world sampler and report dual mass-flux divergence without loosening pressure/CFL/positivity gates.
3. NEXUS/Dipper: reconcile #232 ancestry before stacking it. Current #218→#232 comparison is diverged from `0a311c2` (34 ahead / 19 behind); #235 is already stacked on #218 (24 ahead / 0 behind). Preserve the Debris branch and its verified diff.
4. Keep the full-cell fallback until Coupling and Flow both pass and Ledger independently verifies the combined transaction.

First files to reopen: `src/leviathan-debris-masked-water.hpp`, `tests/leviathan-debris-masked-water-test.cpp`, `docs/LEVIATHAN-DEBRIS-WATER-HANDOFF.md`.
