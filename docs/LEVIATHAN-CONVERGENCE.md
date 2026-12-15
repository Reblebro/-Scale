# Leviathan / Continuum convergence ledger (Nexus W01)
Owner-dispatched physics only; issue #67. No stable publication or graphics expansion.
Base: 8641c5ce919920fab8f29ab4a3a8210f2ef746ae; exact native Lab10 run 49448516179 (physics, stereo, APK success).
Main b29c2cb0c0464c457bea64551a5c72c1e2833e7c remains separate. Local John/MainJohn work and physical devices unavailable.
## Ancestry inventory vs Lab10
| Branch | Merge base | Ahead/behind | Decision |
|---|---|---:|---|
| john/leviathan-physics | 65d34d6 | 0/6 | inherited |
| john/leviathan-quest-swimming | 6b99302 | 0/2 | inherited plus verified build fix |
| john/leviathan-solid-water | 65d34d6 | 2/6 | W07/W10 reconcile boundary; not merged |
| john/leviathan-distributed-wake | 7dda960 | 4/8 | clock extracted from d9991cbe2081af28eed69d460dc773bb205f359a; hull/flow/drag pending W07/W08/W11 |
| john/leviathan-sub-roll-verified | 7dda960 | 3/8 | roll fixture, pending W11 |
| john/leviathan-surface-coupling | f121d26 | 2/9 | pressure/force overlap pending W10 |
| john/leviathan-coupled-wake | 7dda960 | 2/8 | shared encounter pending W07/W11 |
| john/leviathan-wake-replay | 7dda960 | 2/8 | failed historic CI, compare verified successor |
| john/leviathan-sub-roll | 7dda960 | 3/8 | failed historic CI, verified sibling preferred |
| john/quest2-chunk-local-lab8 | c634cec | 2/10 | W02 adapt quest.cpp, vr-world/chunk worker; no overwrite |
| john/quest2-terrain-streaming | 217b067 | 1/14 | W02 compare unique terrain-streaming changes |
| john/quest2-world-streaming | c634cec | 0/10 | inherited |
| john/quest2-chunk-local-snapshots | c634cec | 2/10 | failed historic CI, compare Lab8 |
| john/quest2-background-save | 3e11195 | 0/23 | inherited |
| john/quest2-frame-reliability | d0e964a | 0/28 | inherited |

Compare metadata inspected for all; detailed file-level reconciliation still pending outside W01 timing. No sibling branch wholesale merged.
## Interface registry and work queue
| Owner | Existing implementation / current contract | Work status |
|---|---|---|
| W01 | leviathan-clock.hpp: integer 120 Hz, callback once per tick, six cap, explicit discard; leviathan-swim3d.hpp RigidSwimBody (SI, world angular momentum, XYZW body-to-world, +Y up/-Z forward) | N1 partial; N2 clock implemented pending CI, body/constraint registry incomplete |
| W02 | vr-stream.hpp, vr-world.hpp, vr-chunk-worker.hpp | H1 reconcile Lab8, collision independent of mesh |
| W03 | world/material/edit representation | T1 material ownership and support fixture |
| W04 | creature intent separate from body commit | C1 behavior/capability |
| W05 | leviathan-swim-contact.hpp and contact-rig | R1 contact convention and consumer |
| W06 | leviathan-quest-swim.hpp and quest.cpp | I1 tracking/propulsion, W01 owns timing only |
| W07 | leviathan-flow.hpp periodic projection/transport | F1 reconcile flow and boundary |
| W08 | leviathan-physics.hpp species and bounded tail actuator | A1 anatomy assumptions/limits |
| W09 | contact-rig and existing Swim3D limbs | V1 reusable physical constraints |
| W10 | leviathan-swim-contact.hpp distributed immersion, pointImpulse | G1 ownership and reaction |
| W11 | verified roll sibling, Quest native | P1 hull adapter, native build |
| W12 | existing host/Quest tests | S1 independent reference and exact candidate |

Assignments recorded, not evidence of workers executing. Review W01 clock by W06/W12, native caller by W11. Callback receives committed tick index and fixed seconds. Tracked sample interpolation uses physical nanoseconds; tracking invalid/gap or exit discards elapsed/fraction rather than integrating stale motion. Existing suspension resets momentum (comfort exception, not closed-system conservation). Clock telemetry counts whole discarded ticks and fractional units separately; no hidden catch-up. No rendering changes. One shared clock implementation available to future encounter adapter, not yet a shared water scene.

## Gate record
LEVIATHAN-A partial: existing point impulse regression and new clock contract pending exact candidate CI; joint/contact integration open.
LEVIATHAN-B open: multiple models, no common accepted coupled water domain.
LEVIATHAN-C partial: Lab10 native APK verified; new clock actual tracked caller pending exact build; physical headset untested.
LEVIATHAN-D open: no integrated swimmer/creature/hull scene.
CONTINUUM-A/B open: Lab8 not yet adapted, offscreen physical residency and dynamic save migrations unverified.
CONVERGENCE open: no independent W12/Dipper final acceptance.
Next: collect exact CI, integrate compatible body/contact/constraint and shared water sibling with owning workers, independently reproduce. No graphics, stable release, or paid expenditure.

## Integration batch 1: exact frozen parent provenance
Previous green 4562e31ceeaa9a2e110acd06db35c99f7af3f113, run 49457400921 physics/stereo/ARM64 passed. Candidate assembly uses exact selected blobs and the W05 swept witness inserted into W01's integer-clock test. One cumulative CI; no stable release. Individual CI does not transfer automatically to the assembled tree.

| Lane | Exact source | Verified individual run |
|---|---|---|
| W01 midpoint | 0dfd261c46a29dc3f91a7efed1d04719c06d8a34 | 49457721575 |
| W05 swept | 619005d6b17c495544444fbe9e23957cbb2e376b | 49457358470 |
| W05 impulse | a4283cc9328d4dd199a3e398b6bdeb8400a13fd2 | 49457615334 |
| W06 | 8f4faaec0b08c1c351334f39fe3a311cbbf60d05 | 49457542324 |
| W07 | 76dfc6c45a07a486c84c19aaf94a0a970f41bb01 | 49457560035 |
| W09 | 182049ce28c519b21b4a7a28ff17398587917e30 | 49457724745 |
| W11 | 7e0ccb4571ebf72a989321bf448425831b8bdf0d | 49457498696 |
| W08 | 8bf30978944051844409f5c0682d42c4e8f8d21c | 49457364383 |
| W08 shared witness | 09d8517703d9210b2c595b427b2b22b7c07f441e | 49457642625 |
| W12 | ae9a82eb48d5bb21137b8cac06dd961ede4e7897 | 49457500148 |

W01 actual C++ and sanitizer run 49457721575: asymmetric torque-free 10 s rotor worst relative energy drift .47181460901 -> .000120076857204 at 120Hz; .0000186728772967 at 240Hz. Semi-implicit free fall error 0.08175/0.040875m; paired point impulse P=0, L=3.10862446895e-15. W06 run 49457542324 host/stereo/ARM64 passed; recorded pulse-hold mismatch .0584461504666m -> 4.83160178538e-11m. W05 real Quest swept construction callback and independent contact impulse contract integrated. W09 anchor/alignment/stop/actuation present, actual consumer pending. W07 exact pressure predecessor independently reproduced by W12; stricter periodic solver and independent tests now in cumulative tree. W08 and W11 exact headless tail/hull mechanism and shared-water control witness included, not native pilot/creature caller. W02 #79 still separate due overlapping native callsites; W03 #77 support/debris adapter and W04 #75 observed-water intent pending consumer integration; W10 body-field rollback and displacement review and Dipper #80 domain relocation pending. Pose rejection is not a complete coupled rollback; periodic field not ocean/free surface. No shared native swimmer/creature/hull scene yet. Last green rollback 4562e31ceeaa9a2e110acd06db35c99f7af3f113. Independent review and final SOQA pending. No graphics, publication, or paid work.

## Integration batch 2
Last known green 6920bbb17f28cbe2c9ef146fc80f489d476c8b9b exact run 49458110133 physics/stereo/APK SUCCESS, artifact 16842300977 archive digest c1c40af4ae896ce42b29d3337e502301926d491ed9e7bc696926447021b61d78. Exact cumulative W8 wake: off/disconnected 0, source-on 2.90599603725e-6 m/s; P residual 5.11274356957e-10 N s, divergence 9.99463132674e-9 s^-1. W12 416 reference checks + 22 advanced-water checks pass. Periodic water p99 .269423 ms hosted, not device timing.

| Lane | Exact source | Individual run |
|---|---|---|
| W02 H1 | 5b55ab6fe9087f0225a6a364566a9995f2aeb763 | 49457688223 |
| W02 H2 | 837aef1d047b1020a5781b6f651dea03e5db9b29 | 49457790960 |
| W03 T1–T4 | aaeda3c54fbff6aa1ae8a56700bd8c254de041c8 | 49457804656 |
| W04 C1–C2 | 040ff142612f2c4e58ddf3615e1247ded1549235 | 49457483467 |
| W04 C3–C4 | 26a2ebe1903a1462bbbf25b038e12078f3451241 | 49457943609 |
| W05 CCD | 04f6ed2f372899e32fdb62a7ea82fcb2c0f086e5 | 49457882252 |
| Dipper patch transfer | c3eb3875076dcdcea1b7d98b5147a0dcd8306f4a | 49457706925 |

Reconciled H1/H2 native quest.cpp with W05 exact construction callback; all other selected implementation blobs exact. W04 retains separately tested behavior witness; duplicate W08 files excluded. W02 finite lab has all collision pages resident; requests are not active physics pages yet. W03 structural adapter remains isolated from live world saves, no dynamic fragment migration. W04 actual PointTail intent + autonomous witness, no native creature caller. W05 sphere CCD single pair; Dipper cell-centred water shift is NOT a staggered pressure/solid-mask remap. W10 #84 dynamic fixed-mask coupled pressure has no observed exact branch CI yet and is not merged; independent verification needed. Cumulative rerun necessary; no stable publication or graphics.
## Integration batch 3: shared water transaction and actual force phases
Last green 5e1dd5944819f0ac6d12efe6189568c3808bbf77 exact 49459636222 all jobs SUCCESS (artifact 16841927052 wrapper digest 9c4e485c225a62ea2830cf1aff84e935451deda187bed055f7c603cf26a21a0a). W04 autonomous cumulative 3.24108037502e-6 m/s receiver peak, P residual 5.99192374199e-10 Ns, divergence 9.99841034173e-9. W03 material/mass residual zero. W05 4000 seeded sphere TOIs max relative error 8.92698e-16. 
- W01 47625b1d17994d068df5ecf4445842c022c7db29, run 49459905134 optimized and sanitizer SUCCESS; initial 49459800215 failed receiver threshold, revised two-second downstream geometry retained same threshold. 240 ticks each 72/90/120 identical states, unpowered receiver 7.3051080529e-9 m/s vs idle 0, swimmer 0.272783712608 m/s, piloted hull 0.350530987761 m/s, horizontal P residual <=1.93275149823e-12 Ns, divergence <=9.98775687259e-9 s^-1. Atomic forced pressure rejection leaves all body/field state unchanged and no clock tick accepted. Small response is numerical causal witness, not gameplay-scale wake certification.
- W06 b19386144f57764c288d6ffefe9189e2472948bf, run 49459802625 PASS. Exact applyTrackedWaterLoads function retained (one force implementation) with W01 validity/transaction wrapper; native tracked timing and collision preserved. W06 independent shared-human test included. 
- W11 0e1fac09ef33555329c0ab4b2de71c8a9bb98df6, run 49459703741 Linux/Windows PASS. Exact force-stage and standalone transactional wrapper plus sphere-plane hull witness. LivingWaterScene uses applyForces then single advance inside its own trial, no duplicate force/copy. Scene step private; only advance increments accepted clock.
- W10 exact 96c36fa636f067065b22382d958f22981890a744 header and tests verified in independent b9d6e44f6dfcfef141c02fd904e9014a943bb4fd / 49459971760 PASS incl sanitizers against W07 cumulative field. Fixed occupancy, translation only, free-face momentum accounting. 120 repeated compatible projections zero kick; common translation field error 3.33067e-16 m/s. Not moving mask or runtime. 
- W02 H3 324af04cc803b2843267a5dffc065bf0828ea77c / 49459678500 PASS, two exact planner/witness blobs only; conservative cell-centered patch relocation, no pressure-grid remap.
Pending: W12 #96 independent test currently invokes legacy human.tick (legacy diffusion) plus WaterFlow.advance; do not merge as a shared single-field production witness without replacing legacy diffusion with accepted force phase and re-verifying. W07 #91 masked transport depends on newer W10 solidMask API; W10 #98 remap, W05 #93, W09 #90, W08 #95 dynamic tail (large timestep error for reef), W03 #97/#100, W04 #99 remain isolated pending next compatible batch. No native shared encounter activation, no graphics or stable publication. Exact cumulative verification required.