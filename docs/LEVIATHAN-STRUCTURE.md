# Leviathan W03 structural reference (T1–T3)
Status: host verified, integration and independent review pending. Physics-only.
Base: Lab10 8641c5ce919920fab8f29ab4a3a8210f2ef746ae.
Tested code: ec8988f09ec827210dd62e37dba697d629e53747; run 49457440713, job 152245889496.
Actual production desktop World terrain representation and existing RigidSwimBody, not the Quest LabWorld column format. No gameplay caller, save schema, existing construction or renderer changed.

## Model and validity
- Existing Material IDs are authoritative. Densities, coefficients and uniaxial compressive strength are illustrative SI engineering assumptions, not empirical material calibration. No arbitrary gameplay HP conversion. Water density reuses SeaDensity.
- A root cell spans 1 m. MatterVolume / FullVolume = occupied cubic metres within a root. Tier k full-cell side is 4^-k metres. Physical mass uses density and volume, never the legacy FullBlock inventory quantity.
- Only homogeneous, player-owned architectural full root cubes enter this first graph. Six-face connectivity with explicitly supplied verified full static anchors, no load-bearing claim for uncertain/mixed neighbors. Unsupported components have no anchor and no uncertain boundary contact. A connected span with one anchor is retained; no claim of accurate cantilever, bending, buckling, shear, tensile or fracture stress. A pure vertical column on one anchor has base compression equal to weight divided by its 1 m² area.
- Inspect bounded region (<=4096 root cells, <=64 per axis) on the simulation owner thread; caller supplies collision readiness. Boundary-touching unsupported components defer. No global traversal. Detach one block per explicit call, at most 64 active fragments. Use current World revision, no render ownership. Recompute on each explicit call for this reference, not every tick.
- Fragment: original source cell, material, exact integer matter volume, shared RigidSwimBody SI mass/position/inertia. Shape is upright 1m cube; do NOT use Body spherical radius/submergence as cube geometry. At release velocity and spin are zero. No inventory grant. Reserve fragment storage before World::apply. The World API is not strong-exception-transactional; no live-save activation until W01/W10 agree on atomic static/dynamic ownership and migration.
- Host witness uses existing World::sweep and RigidSwimBody::advance with 120 Hz semi-implicit gravity, unrotated cubes, vertical motion, independent disjoint paths, inelastic floor. Not the new W05 rigid-contact solver, no arbitrary rotation, body-body collision, hydro pressure, or moving-state saves. Controlled test-only static settlement and World journal replay. Physical debris is not yet in Quest/desktop gameplay.

## Results
Exact native and ASan/UBSan run passed. Four timber cubes: 2200 kg, 21582 N gravity load; two-block stack: 10791 Pa base compression. Integer material residual 0; mass residual 0 kg. Floor error 1.0000000028e-7 m (2e-7 limit); rest speed 0 m/s; max continuous analytical free-fall position error 0.040875 m, matches expected discrete semi-implicit Euler bias. Discrete contact energy discrepancy 69.6519932624 J within the predeclared two-crossing-tick bound, not exact energy conservation. Peak RSS 4392 KiB; elapsed below /usr/bin/time's 0.01 s display resolution for this tiny host witness, not a gameplay performance claim. Test source includes exact tolerances.
Commands:
```sh
c++ -std=c++20 -O2 -Wall -Wextra -Werror -pthread -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc tests/leviathan-structure-test.cpp src/world.cpp -o /tmp/leviathan-structure
/usr/bin/time -v /tmp/leviathan-structure
c++ -std=c++20 -O1 -g -pthread -ffunction-sections -fdata-sections -Wl,--gc-sections -fsanitize=address,undefined -fno-omit-frame-pointer -Isrc tests/leviathan-structure-test.cpp src/world.cpp -o /tmp/leviathan-structure-sanitize
/tmp/leviathan-structure-sanitize
```
## Integration dependencies
W01 single tick/body identity and transaction; W05 cube shape/contact response; W02 occupancy/readiness and dynamic residency; W10 cube displacement and force ownership; W12 independent reproduction. Runtime saves with moving fragments, mixed tier release, nonvertical contact and strength-triggered failure remain open. Preserve historical player worlds; no automatic structural collapse yet. F2 for bounded graph and analytic reference; not F3/F4/F5 certification.
