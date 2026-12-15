# !Scale | Quest 2 native target: Lab 5
Baseline Lifebloom 0.8.26 candidate; desktop versions remain untouched.
Standalone ARM64 GLES3 OpenXR prototype, no PC streaming. Uses the existing deterministic world-height function with a bounded 64x64 surface adapter, not the full voxel world.

## Colossus Arena
- The prototype opens in the arena: a moving walker framed by a ruined aqueduct and an ember moon. Right trigger fires an energy pulse; left trigger previews or performs a teleport.
- A shrinks and B grows. Scale runs from 1/8× to 4×. Become small (1/2× or below) to unseal the lower cyan vent, then grow (2× or above) to open the amber crown. Two hits per seal; the four lights above the walker show progress. Terrain and sandbox blocks can stop a shot.
- An orange ground ring warns before a strike. Teleport outside it; three green lights above the right hand show remaining integrity. Pull the right trigger after losing to restart. Cleared walkers return for another wave.
- Press the left stick to switch between the shooter and the original sandbox. The sandbox still caps size at 1× and uses the original private terrain save. Arena progress is session-only.
- One animation/update and one small dynamic geometry upload per rendered stereo frame, shared by both eyes. Neither attacks nor size changes use artificial camera shake. Headset comfort, visuals, and frame rate still need physical verification.

## Sandbox and shared controls
- Physical head tracking and Touch aim markers; right stick snap-turn. The right controller must be tracked, and its stick must settle inside a wide neutral zone for 100 ms before each turn. A turn requires a strong horizontal input held for 55 ms; short spikes and diagonal input are ignored. Tracking or focus loss clears the pending turn.
- Left trigger: squeeze lightly to preview a valid landing spot as a cyan ring, then squeeze fully to teleport. No smooth locomotion; blocks and steep surfaces rejected as landing targets.
- Right trigger: excavate a quarter-unit terrain vertex step; right grip: fill with earned material.
- Left X: place a block using right controller aim; left Y: remove a targeted block. Four material units per block, up to four blocks per column. Recovered material is conserved. Edits near the player or under structures are rejected.
- Right A/B: shrink/grow through 1, 1/2, 1/4, 1/8 body scale. Shared scaled headset and controller positions, scale-adjusted near plane, original compositor poses, no artificial animated camera movement.
- Haptic acknowledgment of edits; resources logged. No full inventory UI yet.
- App-private versioned world save, validated before use, atomic replacement, delayed save and focus-loss flush. Unreadable original saves are left untouched. Debug builds across CI runners may have different signing keys; do not uninstall a build containing valued saves without backing them up.
- Only altered terrain cells are uploaded, geometry shared between eyes, one world action per frame. Structures rebuild only when changed.

## Verification limits
Host stereo, terrain, selection, rig and world tests plus Android compile and ARM64 ELF checks gate the debug APK. No measured headset FPS or physical compatibility yet. No full collision system, streamed voxel excavation, desktop enemies/art/materials, full construction, campaign, or desktop save compatibility. The surface adapter cannot be mistaken for the complete desktop game. Physical room-scale safety remains the headset runtime boundary; use a clear area.
72 Hz baseline (13.89ms), 90 Hz preferred (11.11ms). CPU submission logging excludes wait-frame and does not measure GPU/display FPS. No forced blur or camera shake. Additional service expenditure $0.

## Lab 6: resident world streaming
- Quest runtime uses the lazy world option: no complete CPU terrain or structure vertex array. The original saved height edits, blocks and resource inventory remain authoritative and retain their existing on-disk format. Only nearby 8x8-cell render chunks own GLES buffers. CPU mesh scratch is discarded after upload; ray tests reconstruct only intersected cell rows from saved state. Structures are reconstructed per chunk.
- Load radius 16 world units in sandbox, 24 in arena, expanded with body scale/reach up to 56. A warm eight-unit retention ring prevents churn when crossing edges. Both eyes share one residency update after input; distant chunks release VAOs/VBOs, not saved data. Fog fades near the radius; distant decorative arena skyline remains separate. Normal head turns never evict chunks. Larger scales may keep the full bounded map resident.
- Edits invalidate nearby chunk geometry only. Structures currently refresh per resident chunk on a construction change. Loads are synchronous and bounded by the 64x64 lab map: no claim of stutter-free streaming on hardware. Next larger-world work needs asynchronous chunk generation, explicit upload budgets, LOD and independent actor streaming.
- Tests verify lazy/eager mesh and ray parity, reload after eviction, save conservation, structures and giant-scale residency. VR_STREAM logs resident count, loads and evictions. Physical FPS remains unverified.

## Lab 7: asynchronous chunk generation
- One CPU worker builds the nearest missing chunk from an immutable copy of the bounded world's authoritative arrays. It never touches GLES or the live world. One in-flight request and one completed result at most; polling is nonblocking. The render thread uploads at most one newly generated background chunk per submitted stereo frame. New edits invalidate stale worker results. Resident edits update their affected terrain chunks and only the affected structure chunk.
- Startup and emergency physical movement keep a two-unit near field available synchronously. Teleport requires a resident two-unit landing neighborhood and a destination inside the visible range. Fog contracts to the nearest missing chunk during loading, then expands as the worker completes. The warm retention ring remains independent of head direction. The arena and background-save logic remain intact.
- VR_STREAM includes asynchronous loads, stale results, urgent loads and effective visible radius. The small bounded map still uses synchronous near-field and edit uploads; no claim of stutter-free performance. Full-world data streaming and distant LOD remain separate work. JohnDOT's sibling terrain-streaming branch has additional backdrop generation that is not merged here; this checkpoint does not replace that work.

## Lab 8: visibility-driven residency
- Both eyes use padded frustum tests on complete chunk bounds (including construction). Conservative occlusion uses a single convex blocker covering every target corner from each interested eye, with inset margins; terrain blockers use conservative lower bounds of the continuous height field and are only used for eyes above terrain. Only resident blockers are considered and witnesses are retained. Uncertain or partially visible chunks are never classified as fully hidden. Bounded nearest 48 blockers, refreshed geometry cache on edits. This is not pixel-perfect occlusion, arbitrary cave/portal visibility, or a guarantee that every hidden surface is removed.
- Proven hidden chunks evict unless required by a nearby player, active actor, landing prefetch or witness. Offscreen chunks have a 0.65-second grace period for fast head turns. Only visible or explicitly pinned chunks get requested; the async result must still be wanted and match current world generation. The arena walker pins an eight-unit neighborhood independently of the view. Entity-pinned chunks need not be rendered. Authoritative save and collision data remain independent of mesh residency. VR_VISIBILITY records counts. Fog uses visible missing chunks, not invisible ones. Lab 8 does not yet implement fully general NPC simulation streaming or physical FPS validation.

## Lab 9: experimental tracked swimming
See docs/OCEAN-SIMULATION.md Lab 9 for the same-world sandbox pool, controller strokes, fixed tick and verification limits. Arena and desktop remain unchanged.
