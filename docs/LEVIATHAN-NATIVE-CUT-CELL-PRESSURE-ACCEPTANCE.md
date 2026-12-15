# Native Cut-Cell Pressure and Transport Acceptance Contract

**Scope:** W02 cut-cell geometry + W10 pressure/transport + W07 canonical domain + W06 human loads  
**Runtime target:** native Quest shared-water field, fixed 120 Hz tick  
**Current verified baseline:** h = 0.30 m, LocalWater 12³, 400 admitted full cells  
**Status:** NEXUS engineering contract; no cut-cell solver implementation is claimed here.

## 1. Why this is the next blocker

The exact W02 geometry inventory on the actual native h=0.30 m field reports:

| Quantity | Verified value |
|---|---:|
| Exact water volume inside the local lattice | 18.1488190644 m³ |
| Full-cell volume | 15.5520000000 m³ |
| Partial-cell volume | 2.59681906438 m³ |
| Current full-cell domain volume | 10.8000000000 m³ |
| Water omitted by the current binary mask | 7.34881906438 m³ |
| Fully wet cells | 576 |
| Partial cells | 288 |
| Zero-volume cells | 864 |
| Fully wet outer-shell cells excluded | 176 |
| Fully wet interior cells excluded | 0 |

The current solver therefore retains 59.508% of the exact water volume inside its own local lattice. The remaining loss consists of 2.596819 m³ in partial cells and 4.752 m³ in the artificial outer shell. These are different problems: cut-cell operators address the former; the latter requires an explicit local-domain boundary/halo policy.

W06's independent native section audit adds a gameplay requirement: the current full-cell W10 stencil has no pose with complete support for all wet HumanVolume drag sections. W02's cut-face reference supports 400 four-section poses with measured momentum and energy residuals near floating-point noise. Those partial-cell impulses cannot yet be committed by W07/W10: current masked transport returns Boundary and advances zero seconds.

Do not enable partial-cell forces before pressure and transport consume the same geometry and masses.

## 2. One canonical geometry provider

For every field generation, W02 `CutFaceGeometry` is the sole geometry authority:

- Cell fluid volume: `V_i = cellVolume[i]`.
- Component face open area: `A_{i,a} = apertureArea[a][i]`.
- Component face dual volume: `V^dual_{i,a} = dualVolume[a][i]`.
- Component face inertial mass: `m_{i,a} = dualMass[a][i] = rho * V^dual_{i,a}`.
- Lateral pool-wall classification: `lateralBoundary[a][i]`.
- Per-cell atmospheric interface area and world-space area centroid: `freeSurfaceArea[i]` and `freeSurfaceCentroid[i]`. The interface belongs to exactly one vertical cell, using `cell.lo.y < surface <= cell.hi.y`; a grid-aligned surface is owned by the lower fluid cell.
- MAC stored-momentum location: `dualVolumeCentroid[velocityAxis][faceIndex]`, derived from the exact first moment of the two half-cell wet volumes.
- MAC transport boundary patches: `dualBoundaryArea[velocityAxis][normalAxis][side][faceIndex]` and `dualBoundaryCentroid`, composed from the exact six face measures of those same two half-cells. The centroids are world-space area centroids.
- Primal pressure-aperture location: `apertureCentroid[axis][faceIndex]`. This is deliberately distinct from both the dual-volume state centroid and the dual-boundary transport centroids.
- Zero-area patch contract: area is exactly zero and its centroid is exactly `Vec{}`; consumers must not substitute a cell centre, face centre, or another centroid. Positive-area centroids must lie within their clipped patch.
- Dual-volume centroid contract: every strictly positive, numerically resolved dual volume, however small, has a finite world-space centroid derived from its first moment and validated inside the dual box. Only exact zero volume uses `Vec{}`; `volumeTolerance` is not a minimum-mass discard threshold.
- Canonical water lattice: every full- or half-cell world coordinate is computed as `fma(latticeIndex, cellSize, water.origin) + worldOffset`. Adjacent cells share bit-identical planes across translated world offsets; no ULP-scale snap is applied to positive water thickness. The 5e-15 m positive-slab regression must retain its mass and centroid.
- Construction occlusion: a box fully contained in one construction block has an exact zero measure. For partial intersections, the x/z footprint is partitioned into unblocked rectangles plus the block footprint; the unblocked rectangles integrate the original water layer and the block footprint integrates only above the block top. No large-volume subtraction, minimum-volume cutoff or post-subtraction epsilon snap is used.
- Waterline/block ownership is exact and half-open: touching the block bottom is dry; touching its top is submerged; any representable positive intersection is retained. One-ULP-above-bottom and one-ULP-above-top regressions protect both endpoints.
- Dual-volume zero policy: only volumes at or below `64*epsilon*h^3` are normalized to zero mass and zero centroid; larger positive volumes retain their physical mass and centroid, even below the former `1e-10*h^3` tolerance. Machine-zero normalization does not erase positive dual-boundary patches.
- Aperture/patch zero policy: only areas at or below `64*epsilon*h^2` use the zero-area centroid sentinel. The wider `1e-10*h^2` bound is reserved for reciprocal/shared-measure comparisons, never for discarding a resolved positive aperture.
- Geometry identity: world identity, relevant terrain page generations, load generation, water footprint, transform, lattice origin, cell size, density and cell mass.

A partial cell with positive volume is fluid. It must not be coerced to a fully solid cell merely because the legacy pressure/transport path cannot yet represent it.

A face is an internal exchange degree of freedom only when its shared-plane aperture is positive, its dual mass is positive, it has valid fluid support on both sides, and it is not classified as a lateral wall. No renormalization across missing or closed face samples is permitted.

## 3. Pressure projection mathematics

For a fluid cell (i) with volume (V_i > 0), define finite-volume divergence from open staggered faces:

```
D_i(u) = (1 / V_i) * sum_f(s_if * A_f * u_f)
```

where `s_if` is +1 for outward and -1 for inward orientation. Closed terrain/construction faces and sealed outer-shell faces have zero normal flux. A face between cells (i) and (j) is counted once geometrically and contributes equal/opposite volume flux.

For an internal open face (f=(i,j)), the pressure impulse and velocity correction are:

```
J_f       = -dt * A_f * (p_j - p_i)
delta_u_f = J_f / m_f
          = -dt * A_f * (p_j - p_i) / (rho * Vdual_f)
```

The resulting cell operator is the weighted finite-volume form of:

```
L = D * M_face^-1 * D^T
L_ii += dt * A_f^2 / (m_f * V_i)
L_ij -= dt * A_f^2 / (m_f * V_i)
L_ji -= dt * A_f^2 / (m_f * V_j)
L_jj += dt * A_f^2 / (m_f * V_j)
```

This operator is symmetric in the cell-volume inner product:

```
<p, L q>_V = sum_i(V_i * p_i * (L q)_i)
```

If the implementation uses ordinary Euclidean conjugate gradient, it must apply the symmetric transform `sqrt(V) * L * inverse_sqrt(V)`. It must not feed the nonsymmetric unweighted matrix to ordinary CG.

For a pressure boundary with prescribed atmospheric pressure, the boundary value and kinematic condition must be declared together. A fixed water surface is not automatically a dynamic free surface: if the surface is held fixed, normal volume flux must be constrained consistently (rigid-lid/kinematic condition) and the pressure gauge treated accordingly. If the surface is dynamic, atmospheric pressure is the pressure boundary and the interface must be advanced conservatively. Do not silently use p=0 while allowing water to disappear through a geometrically fixed surface.

Lateral pool walls, bed and construction faces are no-flux boundaries. The artificial numerical shell is not a physical wall and must be explicitly distinguished from actual terrain.

## 4. Conservative transport requirements

Pressure and transport must consume the same `V_i`, `A_f`, `Vdual_f`, `m_f` and face-open classification.

For each open face:

- Volume flux is `Q_f = A_f * u_f`.
- Mass flux is `rho * Q_f`.
- Momentum transfer must be equal/opposite across the two adjacent fluid control volumes.
- Face-centered momentum updates must use the same dual masses used by pressure and actor-fluid impulses.
- A positivity-preserving limiter may bound outgoing mass, but may not delete residual partial-cell volume or renormalize across a blocked face.
- Small cut cells require an explicit conservative treatment: merged control volumes, conservative flux redistribution, or a demonstrated stable local substep. A hard minimum-volume discard is not acceptable.

Geometry edits must either be conservatively remapped or invalidate and reject the complete outer actor+fluid tick. No actor, pressure, transport, clock or behavior-memory state may partially commit.

## 5. Mandatory acceptance witnesses

### A. Geometry

- Reproduce W02 exact cell volumes and six face apertures.
- Shared-face traces from neighboring cells agree within geometric tolerance.
- The six staggered dual-volume patches have reciprocal shared area and first moments; composing the two half-cell measures matches a whole-dual-box measurement.
- Dual-volume, dual-boundary and primal-aperture centroids remain distinct, world-space first-moment products; zero-area patches use the zero-vector sentinel.
- Construction occlusion uses half-open waterline ownership: a block bottom exactly at the free surface removes no interface area, while a block top exactly at the surface still occludes its horizontal footprint; the interior crossing case remains covered.
- All dual masses are finite and nonnegative.
- Zero aperture implies zero normal exchange.
- Positive free-surface area and its area centroid remain separately classified from lateral wall apertures; the sum of per-cell area and first moments matches a whole-grid measurement without grid-plane double counting.
- Cache invalidation covers local terrain page changes, load/decode, field transform, footprint, lattice, density and mass.
- Precision regressions cover a representable 5e-15 m free-surface slab, an exactly block-covered dual volume, and a partially occluded dual volume below the former `1e-10*h^3` cutoff with positive mass, in-box centroid and open aperture.

### B. Operator

- Weighted symmetry test: `abs(<p,Lq>_V - <q,Lp>_V)` within the stated numerical tolerance.
- Positive-semidefinite energy test on closed domains; pressure projection does not create kinetic energy beyond solver tolerance.
- A two-cell analytic case with unequal cell volumes, partial aperture and unequal dual mass must match the closed-form impulse.
- Internal pressure impulse is equal/opposite; wall reaction is separately measured.
- Free-surface and rigid-lid boundary modes have distinct tests and explicit kinematic semantics.

### C. Transport

- Closed-domain mass, linear momentum and angular momentum are conserved to measured numerical residuals.
- Partial-cell volume is retained after every accepted tick.
- No flux crosses a zero-aperture or wall face.
- Small-cell tests sweep volume fractions down to 1%, 0.1% and the smallest geometry the solver claims to support.
- CFL rejection/substepping is atomic and deterministic.

### D. Actor coupling

- W06's 400 four-section supported poses are a reference target for cut-face human drag.
- Every wet HumanVolume section used by the drag model must have a complete supported face stencil or be explicitly excluded from that force model.
- W11 swept palms must use the same face masses and apertures as pressure/transport; a near-surface palm cannot be admitted merely because its wet volume is positive.
- Fish, human, submarine and vehicle loads must stage against the same field and face geometry, then share one pressure/transport advance and one outer ledger.

### E. Native performance and stability

- Benchmark the exact h=0.30 m native geometry, not only a flat synthetic tank.
- Report mean and p95 pressure, transport, geometry and complete tick times; report memory and iteration counts.
- Target the fixed 8.333 ms tick budget on the actual Quest device; host timings are not device certification.
- Run native host tests plus ASan, UBSan and float-cast-overflow.
- Package the ARM64 build and verify diagnostic strings.
- Physical Quest headset validation remains a separate acceptance requirement.

## 6. Release and benchmark policy

The physics superiority index remains 450/1000 until comparative, reproducible evidence exists for all eight benchmark games. A faster pressure solve on one host fixture is a performance improvement, not proof of overall physics superiority.

No stable release is authorized by this contract. The existing binary full-cell solver remains the only accepted runtime pressure/transport path until the cut-cell operator passes the coupled witnesses above.
