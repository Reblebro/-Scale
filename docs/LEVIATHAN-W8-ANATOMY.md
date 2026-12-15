# W08 A1/A2 parameter and coupling ledger
Base: Lab10 8641c5ce919920fab8f29ab4a3a8210f2ef746ae. Original species values are engineering assumptions, not measured species. SI, right-handed Y-up, forward local -Z. Positive tail bend gives positive Y angular impulse; W04 must convert legacy heading convention, not overwrite orientation.

| Quantity | Reef | Leviathan |
|---|---:|---:|
| Length m | 0.8 | 40 |
| Mass kg | 8 | 180000 |
| Volume m³ (mass/1025) | 0.007804878 | 175.609756 |
| Body reference area m² | 0.06 | 31 |
| Body drag coefficient | 0.42 | 0.55 |
| Tail reference area m² | 0.025 | 14 |
| Tail lever m | 0.27 | 10 |
| Joint amplitude rad | 0.43 | 0.38 |
| Beat Hz | 2.1 | 0.23 |
| Max prescribed joint rate rad/s | 6 | 0.7 |
| Legacy kinematic yaw rate rad/s (not used by PointTail) | 1.8 | 0.12 |
| External positive-work cap W | 24 | 180000 |
| Axial thrust coefficient | 0.65 | 0.70 |

Single rigid torso uses equal-volume uniform ellipsoid inertia: a=L/2, b²=3V/(4πa), Iy=Ix=m(a²+b²)/5, Iz=2mb²/5. All mass and volume belong to the existing Body, no added tail mass. One prescribed zero-inertial hinge is an explicit approximation; W09 dynamic joint not yet consumed. Body uses existing spherical immersion proxy, centered hydrostatics and drag. Tail uses the original coefficient thrust mapped from exact chord velocity and actual offset via Lab4 pointImpulse, which samples shared LocalWater and deposits equal/opposite impulse including rotational effective mass. Steering bias changes the moment arm, never sets orientation directly. The work cap bounds external combined body/fluid kinetic-energy increase, not biological metabolism or internal hinge work. Passive drag is center-applied; rotational damping, dynamic joint limits, resolved fin lift, surface-wet area, distributed drag and contact are not integrated. No claim of species maximum turn rate or realism. No changes to legacy swimmer, existing terrestrial rig, graphics, or Quest path. W04/W09/W10 review required before adoption; W01 owns scheduler. Shared-water host fixture is a local coarse sampling experiment, not propagating ocean wake or playable encounter.
