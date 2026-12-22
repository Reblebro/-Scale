# Eight-phase campaign and cut-cell sprint

Base: `899220a`. The Windows compiler's C2026 string literal limit was
independently repaired without changing the assembled GLSL bytes
(`54dd678`). This is a draft review branch, not an installed player
release. Existing save and update channels remain unchanged.

## 1. Full-scene frame budget

Run the shipping native game entry point in an isolated no-save profile:
```sh
SCALE_HORIZON_PROFILE=1 SDL_AUDIODRIVER=dummy ./scale-frontier \
  --no-save --world /path/to/verified/world \
  --benchmark-campaign --benchmark-preset standard --render-scale 100
```

The benchmark validates a real 1920×1080 drawable and uses seed 62108432,
a fixed seeded Shore Station anchor, the standard terrain/shadows/foliage
settings, FXAA, 90 warm-up frames and 300 measured frames at each
of zoom 0, 2 and 5. Hidden native X11, vsync disabled. Fixed animation
cadence, not a claim about the full simulation or input during combat.
The GPU submits and presents the real scene; the final completion drain
is included in average completed FPS. Phase bins are CPU submission and
wait intervals, **not GPU per-pass timing queries**. Waits may happen
inside any phase. The present/completion bin was the dominant cost,
while the two-frame fence was not the measured bottleneck.

After measuring the initial two-branch optimization, its tiny-scale
timing was variable and sometimes worse. It was replaced with a
single-loop canopy fast path only when every tap remains in the exact
unit-weight atlas interior, and conditional neutral color grading
(skipping identity math, not lowering quality). Border samples and
non-neutral effects use the original equations. Ten native reference
images were byte-identical in the selected alternative, including
foliage, shadowed leaves, scaled composition, grade and grain.

Final paired Intel UHD 620 measurements, selected alternative then
baseline (same executable harness and scene). Numbers are observed,
not guarantees; earlier runs were substantially slower under varying
concurrent load. No 120 FPS whole-game claim.

| Zoom | Baseline mean ms | Alternative mean ms | Baseline p95 ms | Alternative p95 ms | Baseline completed FPS | Alternative completed FPS |
|---:|---:|---:|---:|---:|---:|---:|
| 0 | 33.2667 | 33.1465 | 35.4407 | 35.2827 | 29.9561 | 30.0683 |
| 2 | 23.6232 | 22.9085 | 25.7525 | 24.9746 | 42.1906 | 43.5052 |
| 5 | 16.1173 | 15.5699 | 17.9026 | 17.7362 | 61.7882 | 63.9163 |

Per-phase mean / p95 milliseconds, baseline → selected alternative:

| Phase | Zoom 0 | Zoom 2 | Zoom 5 |
|---|---|---|---|
| simulation | 0.0010 / 0.0015 → 0.0012 / 0.0018 | 0.0012 / 0.0019 → 0.0013 / 0.0019 | 0.0014 / 0.0021 → 0.0017 / 0.0025 |
| setup | 0.0462 / 0.0636 → 0.0537 / 0.0777 | 0.0514 / 0.0647 → 0.0550 / 0.0724 | 0.0609 / 0.0791 → 0.0678 / 0.0883 |
| detail | 0.0007 / 0.0010 → 0.0007 / 0.0011 | 0.0028 / 0.0041 → 0.0031 / 0.0044 | 0.0047 / 0.0071 → 0.0051 / 0.0075 |
| chunks | 0.0433 / 0.0647 → 0.0501 / 0.0756 | 0.2062 / 0.0212 → 0.2431 / 0.0258 | 0.0156 / 0.0227 → 0.0179 / 0.0275 |
| shadows | 0.0024 / 0.0035 → 0.0029 / 0.0036 | 0.0033 / 0.0044 → 0.0036 / 0.0047 | 0.0001 / 0.0002 → 0.0001 / 0.0002 |
| terrain | 0.1992 / 0.3551 → 0.2533 / 0.3886 | 0.2402 / 0.3793 → 0.3084 / 0.4741 | 0.2026 / 0.2826 → 0.2842 / 0.4676 |
| actors | 0.1749 / 1.3047 → 0.2201 / 1.6084 | 0.0457 / 0.0762 → 0.0572 / 0.0906 | 0.0390 / 0.0539 → 0.0534 / 0.0978 |
| sky | 0.0218 / 0.0370 → 0.0291 / 0.0471 | 0.0193 / 0.0299 → 0.0255 / 0.0396 | 0.0181 / 0.0280 → 0.0253 / 0.0422 |
| hud_and_post | 0.2525 / 0.4331 → 0.3161 / 0.4769 | 0.3543 / 0.5783 → 0.4246 / 0.6841 | 0.3052 / 0.4343 → 0.4085 / 0.6933 |
| gpu_drain | 32.5244 / 34.7322 → 32.2188 / 34.5121 | 22.6985 / 24.9169 → 21.7862 / 23.9802 | 15.4693 / 16.6541 → 14.7055 / 16.7446 |
| gpu_fence_wait | 0.0084 / 0.0114 → 0.0094 / 0.0127 | 0.0095 / 0.0139 → 0.0100 / 0.0138 | 0.0110 / 0.0145 → 0.0123 / 0.0167 |
| gpu_fence_fallback | 0.0000 / 0.0000 → 0.0000 / 0.0000 | 0.0000 / 0.0000 → 0.0000 / 0.0000 | 0.0000 / 0.0000 → 0.0000 / 0.0000 |

All 1800 selected-pair frames were submitted, with zero observed fence
timeouts, failures, or fallback drains. The best tested scene still
exceeds the 8.33 ms target at every tier. GPU completion is the next
bottleneck, not a reason to remove fence safety.

## 2. Subsurface optics

Depth-attenuated animated caustic interference projects onto tagged
submerged terrain and verified reef stems. Adjacent actual water tags
wet bank receivers and a band up to 0.35 m above sea level; dry or deep
controls remain byte-identical. No extra render passes/framebuffers
or collision changes. GL 3.3 clipped/log-depth variants and shrunk
camera passed on Intel UHD 620 and Mesa software. Isolated 640×360 fixed
bed test, 128 interleaved GPU timer samples: reference mean 1.525 ms,
p95 6.411 ms, caustics mean 1.326 ms, p95 5.584 ms. No observed isolated
regression; not a guarantee for the whole scene. DX preview preserves
the integral material ID; the OpenGL cosmetic effects are not a native
DirectX shader parity claim.

## 3. Underwater sensory cues

Actual swept swim displacement emits bounded transient bubbles;
current moves them and invalid/dry particles are pruned. Scale-aware
ambient filtering and stroke audio are confined to the sensory layer,
not movement or saves. Nine-tier replay verified exact movement
trajectory parity, wet/blocked/idle gating and audio reset. No changes
to the campaign swimmer or sub trajectory.

## 4. Optional tide-pool discoveries

Three deterministic near-shore formations reward shrinking and
inspection. They are noncolliding decorations, hide if the supporting
water/terrain changes and add optional Atlas markers using an optional
save record (old saves still readable). 48 seeds, 144 anchors,
1296 actual World overlap/sweep combinations and log round-trips passed.

## 5–7. Standalone Leviathan witnesses

- The fresh W02 geometry snapshot measures actual cell/aperture and
  dual volumes. Native volume 18.1488190644 m³, 288 partial cells,
  2304 internal faces; weighted symmetric pressure solver and the
  analytic two-cell test pass. The rigid lid is explicit; a dynamic
  free surface rejects until an advancing interface exists.
- Conservative positive mass flux and shared-face momentum transport
  retain 10%, 1%, 0.1% cells with deterministic CFL substeps, no crossing
  closed apertures, and transactional failure rollback. Worst measured
  mass/linear/angular residuals 3.56e-15, 2.87e-17, 1.12e-16 respectively.
- Atomic 120 Hz actor/pressure/transport/pressure/pose witness accepted
  400 generated supported four-section native poses, excluded 990
  incomplete candidates, and accepted a mixed human/palm/fish/hull tick.
  Max linear and angular ledger residuals 5.69e-15 kg m/s and 1.64e-14
  kg m²/s. Stale decode and short solve rejects retain state. This is a
  newly generated pose fixture, **not a replay of the unavailable
  W06 pose list**. Pressure wall reaction is the opposite fluid impulse
  in this fixed-domain reference ledger, not a structural wall simulation.
- All three optimized binaries and all three ASan/UBSan +
  float-cast-overflow binaries passed (leak checking unavailable under
  the local ptrace environment). No Quest-device or live campaign
  integration is enabled. The existing canonical full-cell path stays
  in charge.

## 8. Cross-platform acceptance

The branch workflow runs the focused new standalone tests including
MSVC stack reservation and no-save laboratory builds, Linux sanitizers,
Python regressions, exact packaged native gameplay and both installed
update/rollback gates. The seeded native journal checks now require
terrain optics, Echo Wreck cue proof and Tide-pool Atlas save reload.
See the exact CI run for final Windows/Linux state. Quest ARM64 timing,
production DirectX feature parity and dynamic free-surface transport
are explicitly not certified by this reference sprint.

## Atomic phase commits

| Phase | Commit | Summary |
|---|---|---|
| 1 | `ae234f61eada` | Phase 1: profile three full-scene tiers and streamline neutral shader paths |
| 2 | `c84fdde68b78` | Light submerged coastal terrain and shade verified wet banks |
| 3 | `9949843f1e42` | Add scale-aware underwater acoustics and swept swim cues |
| 4 | `f610ae422ebb` | Place discoverable tide-pool marks in real coastal water |
| 5 | `184f523e6cf4` | Add standalone volume-weighted cut-cell pressure witness |
| 6 | `a66888c612cb` | Conserve cut-cell primal mass and staggered momentum in lab transport |
| 7 | `3424e89885f6` | Verify shared cut-cell actor loads in one atomic lab tick |
| 8 | This report’s commit | Cross-platform gates, paired profile refinement, DX material parity and integrated evidence |


## Integrated verification evidence

The exact locally built combined game passed the installed terrain-record
check (128 rows), campaign swim/sub checks, full self-test, and native
seeded Field Journal. The journal passed the Echo Wreck swept sensory
mesh proof, wet receiver faces, optional tide-pool interaction and
Atlas save reload, and pre-existing survey, scout and recovery checks.

Python suite: 277/277 with the compiled binary present (no skipped
tests); the additional raw-shader literal budget test passed separately.
Both Intel UHD 620 and Mesa software combined shader render checks
passed. The wetness/caustic proof affected 74,152/10,279 pixels on Intel;
software 74,130/10,282 pixels. Dry/deep and zero-contact controls were
byte-exact. The DX bridge retained the integer atlas index for fractional
coastal metadata; shared CPU scene report was unchanged (8 draw packets,
3678 unique vertices, 1699 triangles; 6/7/6 visible packets).

Separate GCC14 cloud validation of the integrated phase 1–7 tree
`3424e89` passed 149/149 distinct native C++ binaries, including
96 Leviathan and 53 campaign/VR-host/Atlas/terrain/DX CPU binaries,
and 5/5 sanitizer gates. Two historical comparison-only tests require
missing external headers (`aegis-baseline.hpp`, `baseline-solid-water.hpp`)
and are not counted as successes. Native headset hardware and production
Direct3D feature effects are outside that host's proof.

A second 900-frame pair compared the original renderer with the complete
initial integrated feature set under the same preset. The richer
scene adds measurable work; the isolated caustic test did not prove
zero whole-world cost.

| Zoom | Original mean/p95 ms | Integrated mean/p95 ms | Original / integrated completed FPS |
|---:|---:|---:|---:|
| 0 | 33.0886 / 35.4569 | 33.9614 / 36.4006 | 30.1208 / 29.3438 |
| 2 | 23.4402 / 30.4158 | 23.7810 / 25.6074 | 42.5255 / 41.9131 |
| 5 | 15.4008 / 17.2379 | 16.0539 / 18.0756 | 64.6766 / 62.0739 |

Zero fence timeouts, fence failures and fallback drains in these samples. The observed mean cost is about 1.5–4.2%, not a demonstrated zero-regression result.


## Follow-on: evolving-surface Leviathan lab

The follow-on adds a standalone `FreeSurface` entry point with an explicit
liquid fraction of the geometrically open cell capacity. It remains
disconnected from the runtime. See the
[cut-cell acceptance contract](LEVIATHAN-NATIVE-CUT-CELL-PRESSURE-ACCEPTANCE.md)
for the atmospheric gauge, conservative shared-face transport and fail-closed
limits. The original rigid-lid API and its canonical runtime contracts remain
unchanged, and no production water or physical headset certification is made.
