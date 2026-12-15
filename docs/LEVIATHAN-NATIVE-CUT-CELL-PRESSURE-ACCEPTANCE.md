# Native Cut-Cell Pressure and Transport Acceptance Contract

**Scope:** W02 cut-cell geometry + W10 pressure/transport + W07 canonical domain + W06 human loads  
**Runtime target:** native Quest shared-water field, fixed 120 Hz tick  
**Current verified baseline:** h = 0.30 m, LocalWater 12³, 400 admitted full cells  
**Status:** W02 cut-cell geometry and a standalone variable-aperture pressure component are implemented; production Quest pressure/transport integration remains pending.

## 0. Current implementation status

A standalone fixed-geometry pressure component now exists in src/leviathan-cut-cell-pressure.hpp. It consumes cell volumes, shared-face apertures and face dual masses from CutFaceGeometry, solves a symmetric graph-Laplacian pressure-impulse system, supports disconnected fluid components, and rejects nonzero constrained-face flux. Its production overload checks world identity, watched terrain-page generations, footprint and field metadata before solving and immediately before commit.

The component has deterministic host tests for an unequal-volume analytic pair, variable-area and variable-mass chains, disconnected components, 0.1% cell-volume fixtures, an irregular 3D graph, energy monotonicity, and fail-closed stale-geometry rollback. A separate compile/run test instantiates the actual CutFaceGeometry API. A terrain-world test also calls measureCutFaceGeometry on the generated LabWorld fixture and runs 16 pressure projections over its partial-cell geometry: 864 wet cells, 288 partial cells, 528 partial faces, 2,304 active faces, one component, 95 iterations, maximum post-projection divergence 6.74087e-9 s^-1, host p50 1.2588 ms and p95 1.28618 ms. These are host results, not physical Quest headset measurements.

The component is deliberately not wired into CanonicalWetDomain or the native Quest tick. It currently imposes no-normal-flux conditions on every closed face, including a fixed free surface. It does not provide conservative cut-cell transport, a dynamic atmospheric free surface, small-cell flux redistribution, moving-terrain remap, or actor coupling. The existing binary full-cell pressure/transport path remains the only accepted runtime path.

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

The current runtime solver therefore retains 59.508% of the exact water volume inside its own local lattice. The new standalone pressure component does not change this runtime result because it is not yet connected to CanonicalWetDomain or the Quest tick. The remaining loss consists of 2.596819 m³ in partial cells and 4.752 m³ in the artificial outer shell. These are different problems: cut-cell operators address the former; the latter requires an explicit local-domain boundary/halo policy.

W06's independent native section audit adds a gameplay requirement: the current full-cell W10 stencil has no pose with complete support for all wet HumanVolume drag sections. W02's cut-face reference supports 400 four-section poses with measured momentum and energy residuals near floating-point noise. Those partial-cell impulses cannot yet be committed by W07/W10: current masked transport returns Boundary and advances zero seconds.

Do not enable partial-cell forces before pressure and transport consume the same geometry and masses.

## 2. One canonical geometry provider

For every field generation, W02 `CutFaceGeometry` is the sole geometry authority:

- Cell fluid volume: `V_i = cellVolume[i]`.
- Component face open area: `A_{i,a} = apertureArea[a][i]`.
- Component face dual volume: `V^dual_{i,a} = dualVolume[a][i]`.
- Component face inertial mass: `m_{i,a} = dualMass[a][i] = rho * V^dual_{i,a}`.
- Lateral pool-wall classification: `lateralBoundary[a][i]`.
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

The standalone component multiplies through by cell volume and solves the equivalent symmetric face-graph system K = B * M_face^-1 * B^T with pressure impulse lambda = dt * p. It uses one pinned gauge per connected fluid component and Euclidean conjugate gradients on K, not on the nonsymmetric unweighted form of L. This is a fixed-geometry component, not a dynamic free-surface boundary implementation.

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
- All dual masses are finite and nonnegative.
- Zero aperture implies zero normal exchange.
- Positive free-surface aperture remains separately classified from lateral wall aperture.
- Cache invalidation covers local terrain page changes, load/decode, field transform, footprint, lattice, density and mass.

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
