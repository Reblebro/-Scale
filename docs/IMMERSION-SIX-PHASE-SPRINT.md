# !Scale: six-phase immersion sprint

Base: `b634e52023947e51e25c74dc2369e33613c0a6d9` (verified
Windows/Linux review candidate). The requested priority is immersion,
voluntary exploration and quests, responsive fictional gameplay and visual
scalability, not hitting 120 FPS on a particular laptop. Reference games
inform design direction; this is not a graphics-quality or gameplay-parity
claim. No new release feed has been created. No actual player save or
installed game was opened, modified or rolled back.

## Reproducible native evidence harness

The native game can capture the same two real generated-world viewpoints at
five solar times, plus Low/Ultra, without entering the main save:

```sh
mkdir -p immersion-proof
SCALE_IMMERSION_CAPTURE_ONLY=1 SDL_AUDIODRIVER=dummy \
  ./scale-frontier --renderer opengl --no-save --world ./world \
  --preview-graphics "$PWD/immersion-proof/frame"
python3 tools/verify_immersion_captures.py immersion-proof/frame
```

On the verified default seed 62108432, the coast camera stands at an actual
collision-checked dry approach; terrain is streamed normally. The land view
is intentionally an aerial review camera over the real highlands. Actual
geometry and lighting render at 1280×720. No fake screenshot engine.
Validator checks the full 14-image matrix, correct framebuffer dimensions,
nonblank frames, solar variation and distinct Low/Ultra. It does not assert
visual quality or require bit-identical results across different GPU drivers.
Native baseline: all 14 valid; 288 Python tests after harness addition.

## 1. Living sky and atmosphere

- Two continuously animated, existing texture-noise-based cloud strata:
  stretched cirrus above soft cumulus banks, with sunlight-facing
  shading and rim light. Quality explicitly controls sampling; the lowest
  detail disables clouds. No additional textures, FBOs, render passes or
  motion blur.
- Warm horizon/aerial color, stars fading into daylight, a subtle night band
  and moon illumination aligned to the existing sky direction. Moonlight is
  soft unshadowed color/specular, not a second dynamic shadow map. Existing
  lore planet and asteroids remain.
- Actual native Intel OpenGL on the ThinkPad revealed a stretched cloud
  curtain near the projection horizon. The final fade starts above that
  clamped projection region and blends smoothly into haze.
- Dedicated native sky test: pass, repeatable day/night and moving cloud
  quality/wind loop at 960×540. All 14 actual campaign proof images passed
  the validator and changed from baseline. Eager OpenGL 3.3 shader
  compilation/linking covered both clipped/log-depth world variants.
  The full Python suite passed (288); independent cloud native C++ sweep
  passed 149/149 on the initial sky patch (96 Leviathan + 53 desktop;
  two historical external-baseline comparisons excluded). The tiny
  horizon-fade refinement was separately recompiled and rendered natively.

## 2. Sunlit shallows, deep-color water and Scout immersion

- Depth-conditioned clear water color and Beer–Lambert extinction applied to
  solid geometry and the water surface along the actual view distance.
  Depth-based scattering moves from turquoise to deep indigo; enclosed
  non-sea columns use neutral fallback. Fades continuously before the finite
  render horizon. This is optical shading, not a claim of a new full 3D
  free-surface solver, a new playable trench, or true optical ray tracing.
- Actual admitted Lantern Garden colonies add subtle color spill via the
  bounded existing local-light budget. Marine snow stays local, bounded,
  world-anchored and water-only, with scale and flashlight response.
- Scout HUD reports real depth below sea, heading and speed. Hull audio
  follows actual submerged velocity, and flashlight reach respects water
  conditions. No new saved physics state, collision geometry or movement.
- The sky's lunar and aerial-scatter paths survived the cumulative merge
  (render.cpp SHA256
  `47806122381c3514bb90cb8467ea48644b62e1eadd776b63731e0c692f211e51`).
- Integrated native Intel OpenGL optics test passed: measured red-channel
  attenuation 119→35 over 2.1→12 m, seam-safe horizon and depth-dependent
  scatter. Campaign-water-polish, ocean-optics math, and all nine
  scale-tier sensory tests passed, with unchanged movement trajectories.
  Full Python suite 288 passed. Actual native `--verify-world-threads`
  passed, including Echo Wreck, Lantern Gardens, waterline, existing
  quests and save/reload; `--campaign-sub-play-test` passed seeded
  controller boarding, actual hull/helm, guarded exit and save restoration.
  Original framebuffers captured. Audible playback on speakers and
  actual Windows/Quest hardware have not been assessed.

## 3. More responsive fictional first-person combat

- The in-game Pulse Rifle now blends between hip and aimed camera poses,
  retains readable synthetic sight alignment, presents confirmed-hit feedback,
  distinguishes impact materials, and uses bounded transient effects and
  sound cues. Existing game mechanics and accessibility options remain intact.
- 1,209,600 projected pose samples and 30/60/120 Hz recovery checks passed.
  Actual native Witness recoil verified the shared character mesh and recovery;
  the horror encounter gate checked 1,000,000 gameplay impact events and
  live hit, refund, obstruction, miss and flash expiration. The graphics menu
  also captured day, aiming and night presentations on the integrated build.
  Full Python suite: 288 passed. Audible listening was not performed.

## 4. A connected story, without mandatory quests

- A Light Inland connects five existing physical discoveries (signal, wreck,
  rubbing, keel plate and refuge) in a single optional narrative archive.
  The Dispatch page counts clues already found; the journal offers the next
  lead without pinning, teleporting, forcing acceptance or gating exploration.
- Two standalone camp requests reward actual tide-pool observations and
  physical iron/quartz inventory. Rewards are one-time transactions with
  persisted receipts; no new world terrain or forced tutorial.
- All 120 orders of the five outings passed, including the derived clue count;
  the wallet/stock guards, idempotent receipts, malformed-save parsing,
  mouse/controller targets and six drawable layouts passed. Python: 288 passed.
- Integrated real native `--verify-world-threads` passed, including the
  five physical leads, camp hand-in, both contracts, stock deduction, reload,
  and no alterations to the player's waypoint or terrain. The actual Dispatch
  screen was captured, with the main archive and both requests completed.

## 5. Meaningful graphics tiers

- Low and Pace 120 keep their previous render scale/cap and inexpensive
  surface path. High and Ultra provide near-field procedural turf/gravel
  detail with derivative-based fade to reduce shimmer, denser foliage and
  canopy light shafts. Higher-resolution canopy maps are budgeted by actual
  driver capability; allocation fails safely to a usable lower map or off.
- No mandatory graphics preset, no new global motion blur, no claim of
  matching an existing commercial AAA renderer. Actual performance depends
  on hardware and the chosen resolution.
- Integrated native Intel GPU fixtures passed the sky, water attenuation and
  graphics-options acceptance tests (Low/High/Ultra different actual
  framebuffers, settings persistence and unchanged restored defaults).
  All seven focused C++ tests compiled with warnings treated as errors and
  passed. Full Python suite: 288 passed.
- Actual generated coast and highland views were captured at dawn, noon,
  sunset, twilight and night, plus Low/Ultra. All fourteen valid 1280×720
  native framebuffer captures changed from the independently captured
  pre-sprint baseline; all five solar times and both presets differ.
  The normal native graphics-menu test also passed. These are actual
  game captures, not concept art or a new FPS benchmark.

## 6. Cumulative validation and packaging guardrails

- The independently reconstructed cumulative phase-five code passed all
  149 broad C++ regressions (96 Leviathan and 53 desktop, two external
  historical baselines excluded). The final renderer matched the independent
  test tree byte-for-byte. The parent additionally verified its refined
  dispatch clue-count logic across 120 orders and the actual native save
  cycle. The native self-test, campaign swimming and Scout model tests passed.
- Added the focused CPU checks, native graphics/sky/ocean fixtures, optional
  dispatch acceptance and a 14-frame native capture matrix to the existing
  Windows/Linux draft preview workflow. The workflow retains framebuffers
  and the already-present full/compact archive replay, update, restart and
  executable rollback gates. It does not publish a player-facing release.
- No claim of native Windows acceptance until the exact uploaded commit's
  hosted checks actually finish; no claim of 120 FPS on the ThinkPad or
  of parity with reference AAA titles. No live updater feed, stable release,
  installed player save, or default public download was changed.
- Final native `--play-test` also passed on the isolated ThinkPad profile:
  actual world edits, terrain persistence, progression/receipt migration,
  building, character encounters, Scout save/helm, and keyboard/controller
  goblin greeting, cancellation and trade. All 288 Python checks passed
  again after the workflow and documentation changes.

## Follow-up: real render-scale presets and marker isolation

- Explicitly choosing Low, Standard, High, Ultra or Pace 120 selects 70%,
  100%, 100%, 200% or 75% respectively. Manual 25–200% adjustments remain
  available and saved values load as written; no settings-schema migration
  or automatic preset reapplication on startup. Camera, frame pacing and
  requested rendering API preferences remain preserved by picture presets.
- The Graphics dashboard reports actual last-frame 3D scene dimensions and
  native HUD dimensions, with a truthful limit/fallback label. Four
  stratified samples reconstruct the supersampled image, and any FXAA
  contribution is blended without replacing the supersampled resolve.
- Scene textures respect the driver's texture-size limit plus an 8K
  (33,177,600-pixel) scene budget; the separate multisample path respects both
  renderbuffer limits and the existing 40M sample-pixel budget. A failed
  multisample allocation can keep the supersampled single-sample texture.
  A failed scene allocation is latched and falls back to native output,
  without rewriting the player's requested resolution.
- On actual Intel integrated OpenGL hardware, the 1920x1080 fixture
  queried real active color and depth attachment storage and GL viewport:
  Low 1344x756 (1 sample), High 1920x1080 (1 sample), Ultra 3840x2160
  (4 samples). All three resolved to native 1920x1080 HUD/output with no
  GL errors. The actual seeded game and Graphics menu independently
  verified these same dimensions and a manual 190% override.
- The small prior magenta square was a test-only HUD sentinel from
  `tests/graphics-options-smoke.cpp`, compiled into a separate fixture,
  absent from the production entry point. Independent pixel audit: 22
  old fixture captures had exactly 196 magenta pixels at (5,5)–(18,18);
  all 24 actual game captures had zero exact magenta pixels. Clean
  comparison captures now omit the sentinel; positive probe images
  still verify its native-resolution color. The capture validator
  rejects its contiguous 14x14 footprint, not arbitrary magenta art.
  All new actual 1080p game and clean 1080p fixture preset images contained
  zero exact magenta pixels; the three positive probes retained all 196.
- Native renderer stability, deliberate FBO allocation failure/repair,
  sky and ocean optical fixtures, 14-frame immersion matrix, and the
  normal generated-world Graphics menu acceptance passed. Both native
  hosted packages now have a 1080p preset gameplay acceptance gate,
  including 4K Ultra, manual scale override, and marker-free captures.
  Linux additionally runs the independent actual-attachment 4K fixture
  and allocation fault-injection regression. No RTX physical test or
  FPS guarantee; stable release feeds and live saves remain unchanged.
