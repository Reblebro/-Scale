# Native Cut-Cell Pressure and Transport Acceptance Contract

**Scope:** W02 cut-cell geometry + W10 pressure/transport + W07 canonical domain + W06 human loads  
**Runtime target:** native Quest shared-water field, fixed 120 Hz tick  
**Current verified baseline:** h = 0.30 m, LocalWater 12³, 400 admitted full cells  
**Status:** NEXUS engineering contract. Standalone rigid-lid and bounded evolving-surface witnesses exist; the Quest runtime remains full-cell.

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


## 7. Standalone witnesses

`src/leviathan-cut-cell-flow.hpp` contains the isolated pressure, transport and
actor experiments. The geometry snapshot derives both primal intersections and
face-dual intersections from the existing exact W02 wet-box measure, records the
six raw traces, and keeps actual free-surface area distinct from lateral and
numerical boundaries. Snapshot identity includes world, page generations, load
generation, footprint, transformed lattice, density and cell mass. There is no
cross-edit geometry cache; stale actor transactions reject without remapping.
Like the existing lab fixtures, the experiment assumes a single owning thread
for the world and physics state.

The original pressure solve uses the symmetric volume-scaled matrix and a rigid
lid. A moving atmospheric-pressure request to that original API still rejects
atomically because a velocity field alone cannot carry an interface. The
separate evolving-surface API described below owns its explicit alpha field.
The rigid-lid transport witness uses fixed geometric
volumes, donor material-mass flux on primal faces, and momentum on the same
face duals and masses as pressure. It uses a symmetric shear exchange on fully
supported dual stencils, conserving opposing torques, with bounded local
substeps and whole-step rejection. It is not a free-surface or variable-density
Euler solver.

The actor witness uses reduced-order passive exchanges, not the shipping
locomotion, propulsion or contact model. It certifies complete staggered
stencils for wet human sections and the swept palm center envelope, keeps
unsupported loads out of the force model, and puts human, palm, fish and hull
loads through one fixed-tick ledger. That test runs 400 fully supported
four-section poses generated on the actual native geometry; it does not claim to
replay the original off-branch W06 poses. Pressure impulse and torque against
the rigid domain are booked separately from internal actor/transport exchange.

Build the tests with C++20 and run
`leviathan-cut-cell-pressure-test`, `leviathan-cut-cell-transport-test` and
`leviathan-cut-cell-actor-test`. These are host witnesses, not headset timing,
live Quest integration, or release certification.


## 8. Evolving-surface laboratory

`FreeSurface::advance` is a separate one-fluid, height-function VOF reference.
It takes an immutable **open-capacity** geometry with air above the liquid,
not the earlier wet-volume inventory clipped to a prescribed surface. Each
state value `alpha_i` holds `V_liquid / V_open_capacity`; a completely flooded
solid-cut bed cell is still `alpha=1`. `measureOpenCapacity` uses the original
W02 intersections with a ceiling above the lattice to preserve that separation.

The perturbation pressure is zero (atmospheric gauge) at the upward liquid-air
interface of an open column. A ghost link ends at the reconstructed interface;
its pressure and gravity forces use the same aperture, effective dual mass,
and representative heights, exactly balancing a discrete hydrostatic
pressure head to solver tolerance. Bed, lateral walls, and the numerical shell
have zero normal flux. The projector applies the same volume-weighted
symmetric transformation as the rigid-lid operator and checks divergence
after the face update.

The interface advects through equal-and-opposite horizontal volume fluxes
from the projected velocity. Vertical redistribution reconstructs the
column bottom-up from that conserved sum, without replacing tiny cut-cell
capacities with a minimum empty volume. The original conservative face
momentum transport runs on the wet/wet subset with those same dynamic
apertures and masses. Its advected momenta are carried into the changed
wet dual masses before a second pressure correction on the new interface.
No live state, momentum, pressure, or tick commits when geometry changes,
a CFL/residual/positivity/conservation check fails, or advancing the
height-function would erase a loaded face.

This deliberately does **not** model overturned surfaces, spray, capillary
breakup, overhang-connected pools, or horizontal advance into wholly dry
columns. A closed vertical aperture within an open column or a previously
submerged-domain capacity is rejected. The geometry still uses exact cut
volumes and apertures, but the moving interface treats each usable cut
volume as an equivalent prismatic fill. It is a host laboratory, not
production water, full three-dimensional interface reconstruction, or a
Quest timing claim.

`leviathan-cut-cell-free-surface-test` checks the analytical hydrostatic
head, a 240-tick standing slosh on a solid-cut tank with a continuum timing
comparison, and head closure and stale-load rejection on native h=.30 m W02
geometry. It verifies mode separation, hard CFL/pressure-budget rejection,
and unchanged invalid inputs. The Linux workflow sanitizes this and the
original pressure/transport/actor/geometry witnesses; Windows reserves
32 MiB of test stack. The Quest and campaign still use their existing paths.
