# Campaign GPU frame budget: real viewpoints and comparison gates

This review follows the eight-phase sprint at `dfca2406`. It does not publish
a player update or alter installed saves. All timings below use the native
OpenGL renderer and a disposable profile on the ThinkPad's Intel UHD 620.

## Why the old numbers needed more context

The earlier 1080p benchmark placed the player at the Shore receiver's exact
world origin. A native frame capture exposes the receiver mesh in the near
view, consuming a large share of the actor draw interval. It was a real GPU
measurement, but not a useful open-world viewpoint, and cannot be compared
as if it were the same scene as this run.

The new benchmark chooses a dry approach away from landmark centers.
It sweeps the actual player hull to physical terrain support at each tier,
then checks hull overlap, eye water state and nearby line of sight at three
headings. If no valid pose exists it fails, rather than silently render a
bad view. The old origin remains opt-in as `legacy` for reproducibility.
These are deterministic steady-render tests, not a live combat or physics
performance guarantee.

## Native benchmark commands

Run from a temporary copy of the packaged game and set a disposable XDG
profile (or equivalent test data directory). On Linux:

```sh
mkdir -p ./benchmark-captures
SCALE_HORIZON_PROFILE=1 SCALE_CAMPAIGN_GPU_TIMERS=1 \
SCALE_CAMPAIGN_BENCHMARK_POSE=land \
SCALE_CAMPAIGN_CAPTURE_DIR=./benchmark-captures SDL_AUDIODRIVER=dummy \
./scale-frontier --no-save --world ./world --benchmark-campaign \
  --benchmark-preset standard --render-scale 100 | tee land.log
```

Use `coast` for the offshore heading and `legacy` for the historical camera.
The benchmark requires a real 1920×1080 drawable, fixed seed and FXAA.
Each tier has 90 warm-up and 300 measured frames. The optional captures are
read back **after** timing, so screenshot I/O is not charged to frame time.
Optional GPU timestamps bracket existing phase boundaries without reading
queries until after the existing batch drain. Drivers without a usable
timestamp counter report that the optional instrumentation is unavailable.
An incomplete, unordered or nonmonotonic timestamp batch is reported invalid.
The normal game never creates these benchmark queries.

`gpu_stream` is elapsed GPU command-stream time, not isolated shader
execution cycles; CPU submission gaps can show up in the intervals. CPU
phase bins still include implicit waits, and the completed FPS includes
presentation and batch completion.

Compare equal numbers of logs using the same pose and settings:

```sh
python3 tools/compare_campaign_benchmarks.py \
  --baseline before.log --candidate after.log \
  --baseline-images before-frames --candidate-images after-frames \
  --max-regression 2 --min-improvement 1
```

The comparator rejects mismatched renderer, seed, pose, physical camera anchors, reported
graphics settings, incomplete frame counts, failed fences, invalid or mixed
GPU instrumentation and nonfinite timing values. It reports medians of
per-run statistics; any tier's mean or p95 outside the permitted regression
budget fails. The optional improvement threshold requires a real mean gain in
at least one tier, and optional PPM checks require exact RGB content at all
three tiers. Without captures it explicitly reports that parity was not
checked. The capture comparison is limited to those measured views, not a
proof of pixel equivalence at every possible world state.

## Experiments and selection

First, a shader experiment elided exact zero-weight material octave samples,
zero-fade surface normal work and filtered-out capillary waves. All three
legacy camera captures were byte-identical, but mean frame-time change on the
three tiers was -0.28%, +0.15% and +0.03%; tiny-scale p95 rose 2.53%.
The shader changes were reverted. This patch does not reduce water bands,
material detail, shadow samples, resolution or antialiasing.

Next, stable nearest-first **color** submission of the already-resident tiles
let hardware depth reject some occluded fragments earlier. Shadow-map
submission, streaming, chunk rebuild order, geometry, collision and the order
of individual material layers within each tile remained unchanged. Six native
1920×1080 comparison captures (three land, three coast) were byte-identical.

The unconditional sort passed two reversed-order coastal pairs, but failed
the predeclared 2% maximum p95 regression gate for the full-size inland
camera across three paired runs. A second experiment narrowed it to shrunk seeded campaign views and
full-size dry sea-facing views. The repeated inland pair still failed the
2% p95 gate at tier 2, so the final policy is restricted to the measured
dry sea-facing workload at every zoom. It requires a loaded, actual water
cell below the sea plane ahead of the camera; no new tile is generated to
determine the draw order. Inland, legacy and untested underwater views
retain the old order. Equal-distance
tiles retain their original order, and the fixed-size insertion sort creates
no dynamic allocations or additional rendering pass.

### Unconditional experiment (not the selected draft policy)

| Pose / tier | Baseline mean ms | Sort mean ms | Baseline p95 ms | Sort p95 ms | Baseline FPS | Sort FPS |
|---|---:|---:|---:|---:|---:|---:|
| Land 0 | 21.202 | 21.298 | 22.547 | 23.287 | 47.00 | 46.79 |
| Land 2 | 17.893 | 17.544 | 20.010 | 18.317 | 55.69 | 56.79 |
| Land 5 | 13.508 | 13.267 | 14.950 | 14.254 | 73.69 | 75.08 |
| Coast 0 | 15.617 | 14.540 | 17.449 | 15.510 | 63.77 | 68.49 |
| Coast 2 | 15.369 | 14.973 | 17.451 | 16.676 | 64.81 | 66.54 |
| Coast 5 | 11.677 | 11.469 | 12.468 | 12.211 | 85.30 | 86.86 |

These are medians of the measured run statistics (3 land pairs and 2 coast
pairs). Coast 0 GPU terrain mean fell from 8.379 to 7.289 ms while the sky
interval remained practically unchanged, consistent with less occluded terrain
shading. Land 0 p95 increased 3.28%, so the unconditional experiment was
rejected even though its mean difference was small.

### Second qualification experiment (rejected inland sorting)

The exact same coastal scenario passed the 2% gate at all three sizes.
The full-size inland guard was selected for all 300 frames and its median
p95 overhead was 0.79%, but sorting inland at tier 2 still produced a 3.16%
p95 overhead in the two later paired runs. There was no reliable inland
mean-time gain. The first micro capture also varied in **one RGB channel
by 1/255** (one pixel of 2,073,600); a second native run was byte-identical
to both fresh and original baseline captures. This discrepancy is recorded,
not hidden or used as an excuse to loosen the image gate. The final
sea-facing-only policy leaves the inland color submission order unchanged.

## Final dry-sea-only policy

Final candidate native executable SHA-256:
`c3c6a962744eee5a71fa47f7662f90192b756a53a4a2c40c09cf9f1062282ad0`.
The instrumented no-sort baseline SHA-256:
`186028b5f09251de281a79cba8b2a64b04442c057f65bdc5327015c5f38586d3`.
The baseline comparator uses the same corrected physical anchor and timestamp
instrumentation. Only the color-submission policy differs in gameplay.

| Pose / tier | Baseline mean ms | Final mean ms | Baseline p95 ms | Final p95 ms | Baseline FPS | Final FPS | Near-first frames |
|---|---:|---:|---:|---:|---:|---:|---:|
| Land 0 | 21.202 | 21.261 | 22.497 | 23.061 | 47.00 | 46.87 | 0/300 |
| Land 2 | 18.188 | 17.632 | 20.010 | 19.622 | 54.78 | 56.51 | 0/300 |
| Land 5 | 13.508 | 13.332 | 14.950 | 14.171 | 73.69 | 74.71 | 0/300 |
| Coast 0 | 15.601 | 14.586 | 17.413 | 16.416 | 63.85 | 68.25 | 300/300 |
| Coast 2 | 15.412 | 14.807 | 17.519 | 15.497 | 64.63 | 67.25 | 300/300 |
| Coast 5 | 11.708 | 11.508 | 12.554 | 12.122 | 85.09 | 86.56 | 300/300 |

Final coast gate: **PASS** (mean decreases 6.51%, 3.93%, 1.71%;
p95 decreases 5.72%, 11.54%, 3.44%; all three 1080p RGB captures byte-identical).
The terrain GPU command-stream means are 8.381→7.378 ms, 9.567→8.988 ms,
7.103→6.899 ms respectively. All 900 measured frames selected the intended
coastal ordering and had zero fence creation failures, waits timed out,
or fallback drains.

Final land strict comparison: **FAIL** (the unchanged-order full-size
p95 varies +2.51% in this run, and at tier 5 one RGB channel at one pixel
varies by 1/255, at the same byte offset as the earlier intermittent
capture). Full-size and tier 2 RGB frames are byte-identical, and the
previous repeated candidate capture at tier 5 was also exact. Crucially
near-first was selected for **zero** land frames at every tier; the
candidate deliberately does not reorder this workload. We do not claim
strict zero measured regression or universally bit-identical imagery.
No graphics approximation is retained. Across the two final views the
observed native throughput is approximately 47–87 FPS, not 120 FPS.

The individual measurements, including unsuccessful experiments, are in
[the raw evidence](CAMPAIGN-GPU-FRAME-BUDGET-EVIDENCE.txt).

## Native acceptance

The exact final Linux game built with C++20, `-O2 -Wall -Wextra -Wpedantic`.
All **285 Python tests** passed; the focused native terrain-order/budget test
passed with `-Wall -Wextra -Werror`. The actual game's `--check-install`
found the font and all 128 terrain rows. In a separate no-save profile the
native `--verify-world-threads` run passed the shore waterline, Keeper Trail,
Cedar Refuge, personal waypoint, Survey Atlas, close chart, Lantern Gardens,
tide-pool discoveries, Keel Survey, workshop, main/optional routes and
save/reload receipt checks. Linux/Windows hosted acceptance is required on
the new exact review commit; these local results do not establish Windows
runtime performance, a physical Quest result, or a public player update.
