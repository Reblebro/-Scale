# !Scale v0.8.2 | Scale-calibration prerelease candidate

Status: **prepared for GitHub prerelease** (`prerelease=true`, `make_latest=false`); **NOT YET UPLOADED**. This is source only, not a stable/playable GitHub Release. Does not update the running player's installation. The menu-only stable update checker and next-launch activation policy are unchanged.

## Ground-level before / after

| Metric | prior alpha.1 | v0.8.2 |
| --- | ---: | ---: |
| Normal-sized surface vertical FOV, computed | 90.0° | 68.1° |
| Normal-sized surface horizontal FOV at 16:9, computed | 121.3° | 100.4° |
| Ground-level fern height | no new layer | 0.38–0.84 world units |
| Ground-level shrub height | no new layer | 0.85–1.40 world units |
| Seeded sample plant count per 32x32 synthetic forest tile | 0 from new layer | 34 |
| Mature tree generator height, spacing and canopy | unchanged | unchanged |
| Player collision, eye height, movement, shrink physics | unchanged | unchanged |
| Actual FPS impact | not measured | not measured |

The projection change corrects an especially misleading size cue: a 90° *vertical* camera made foreground objects look unusually far away and small. Normal-size surface play now uses a less distorted perspective; microscopic views retain the existing camera lens.

Decorative groundcover adds a missing middle scale between blades of grass and massive forest trees. Each plant is seeded in world coordinates, checks actual soil roof height, avoids steep or sculpted cells, leaves paths and the starting equipment area clear, and lives in the existing streamed chunk mesh. Disable via the existing Foliage setting. Groundcover is visual only: no new physics blockers, mining loot, world-save fields or independent draw passes.

## Verification

- Full Linux C++20 Clang `-O0` source compile/link: **PASS**. No terrain archive included, so this is not a playable bundle.
- `tests/world-scale-smoke.cpp`: **PASS**, real C++ geometry generation against a synthetic terrain roof, deterministic positions and heights, 34 rooted plants in one seeded sample.
- Existing Python updater suite: **27/27 PASS**.
- Live terrain gameplay / visual scene, FPS benchmark, native Windows build: **not tested**, since this uploaded source snapshot omits the large world dataset and no Windows runtime was present.
- DLSS native execution still **not implemented**; OpenGL remains the runtime backend.

## Files changed relative to the prior alpha.1 source

- `src/ground-detail.hpp` (new): grounded seeded foliage, surface lens constant.
- `src/game.cpp`: emit/draw foliage only in macro surface chunks at normal size and change normal-sized perspective.
- `src/game.hpp`: streamed foliage mesh.
- `src/main.cpp`: user-visible version strings now reference `scaleversion::Current` instead of a stale literal.
- `src/scale-version.hpp`: v0.8.2.
- `tests/world-scale-smoke.cpp` (new).
- `README-PRERELEASE.md` and this release note.
