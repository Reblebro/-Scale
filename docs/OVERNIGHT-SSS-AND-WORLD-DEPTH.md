# Overnight world-depth review

Base is the verified seven-phase candidate (hosted `63ba482`), not main or a published update. All changes remain presentation-only unless explicitly identified as optional gameplay additions. Release feeds and existing save/voxel/roof authority are unchanged.

## Phase 1: thin foliage and amber subsurface response

Both OpenGL 3.3 and native SM5 HLSL use one literal scalar optical function from `thin-material-scatter.hpp`: wrap diffuse at the terminator, thickness attenuation over an angle-dependent optical path, and view-dependent backlighting. Leaf, fern, grass/straw tags and two-sided geometry admit the response, with thinner outer sprigs; opaque soil/wood are excluded. Amber masonry and tagged altar sap facets use a distinct warm attenuation profile. Actual sun, trail/field lamps, sap emitters and roof crack pools drive the lighting. No post-process bloom masquerades as scattering, no added geometry or collision changes, and Low retains the previous path. Thickness is an authored reflectance-derived proxy: not a measured volumetric BSSRDF or ray-traced transmission.

Regression controls exercise 68,921 finite bounded scalar samples, the real GL foliage backlighting and old exact Low fractal-material controls. Native GL A/B fixtures draw actual tree mesh, fern fronds, amber material and altar crystals through the unchanged render entry point; their accepted draw packets are byte-identical across the shader-only changes. Native D3D12 WARP replays consume those same packets. Distinguish these authored fixtures from in-world captures and software renderer results from physical RTX measurements.

## Phase 2: tilted granite and feathered coastal surf

The macro host material now uses an integer world-space bedding normal (6,13,-3), roughly 27 degrees from horizontal, intersected by two imperfect, nearly vertical joint fields. Fractures interrupt bedding bands rather than wrapping the boulder into concentric rings. The same filtered fields drive weathering and moss in GL and SM5. Geometry, owner IDs and Low render remain exact.

Connected natural shore taper geometry keeps its existing surface and collision; only the UV contact signal is feathered over a bounded shallow bank distance. Asymmetric capillary crests and two independent foam fields soften the optical boundary against a depth-dependent bank tint and reduce reflective contribution near the shore. This is an opaque water material's optical coverage approximation, not an actual transparent blend; the dry world, submerged collision and deep water are unchanged.

Native GL macro-host and shore fixture controls passed, including original vertices/IDs, byte-identical Low rock and zero-contact seam, depth and caustics controls. The matched weathered boulder and feathered surf fixtures have normalized mean absolute RGB differences 0.004690 and 0.003383 respectively. World captures and exact native SM5 replay verification are separately recorded.

## Phase 3: close ground and silhouette polish

Standard now reuses the fine-band geology sample instead of making a second sand fetch, with additional bounded contrast in both pigment and relief. High keeps its existing three extra terrain bands and gets a small resolved-grain accent. Both shader paths fade details using sample footprint and world-space derivatives.

Standard defaults to lightweight edge antialiasing, High uses the same improved directional filter (two fewer dependent color taps, shorter search and center retention). The actual garment and outer leaf meshes are opaque geometric silhouettes rather than alpha-texture cutouts, so this uses raster edge filtering, not fictitious alpha-to-coverage. Low and PACE retain AA off and any existing saved AA selection is retained. The user can turn AA off or select hardware MSAA.

The authored GL fixture's Low RGB is byte-identical; Standard and High changed 195,420 and 158,000 pixels. Three alternating warm cloud software-renderer runs recorded median-of-medians in ms (before -> after): Low 30.368 -> 33.718, Standard 29.868 -> 32.207, High 53.245 -> 56.230. The unchanged Low control had a larger relative timing drift than either changed preset. This establishes no isolated slowdown beyond the observed control variation, not a proof of zero frame-time regression or a hardware benchmark. The Standard option remains user-overridable. Existing graphics-options, direct-path steady-state, presets, DX terrain phase and DX post policy checks passed.

## Phase 4: A Light Inland, expanded dispatches

Five new optional receipts are attached to the **existing** physically observed journals. Chapter I, The Hidden Road, joins all three miniature relics. Chapter II, Lanterns Below, joins the recovered Echo Wreck recorder, calibrated keel and two real Lantern Gardens. Rootheart Habitat studies the parent and nested Amber Seed relic; Echo Trench Chart uses the wreck and keel; Waystone Restoration uses the Waymark discovery and trades two copper blocks plus one quartz at the camp workshop. Independent discovery order is accepted; there is no forced acceptance, teleport, terrain mutation, or quest gate on ordinary play. Existing old A Light Inland, tide-pool and repair-stock receipts remain unchanged.

Both new chapter receipts calibrate a proximity-only Resonant Compass. It inspects only admitted, already-streamed miniature anchors and nearby unlogged underwater garden sites, with a bounded scan cadence; it does not override the map pin or reveal unexplored terrain. Physical relics and garden observations now provide in-world inscriptions and signal clues. An eight-card dispatch layout fits the existing field panel and retains keyboard/controller and pointer controls.

The optional receipt extension writes v1 for legacy-only masks and canonical v2 for new masks, with atomic stock/reward checks and checked migration. Unit tests cover 5,040 discovery permutations, 120 original itineraries, exactly-once payment, full wallets, stock aliasing/affordability, malformed records, and eight distinct panel targets on six drawable sizes. The native campaign verifier logs a second real underwater colony, then files and reloads the new ocean receipts; the real fractal verifier checks that all three physical relics satisfy the new land expedition evidence. The separate native goblin image proof also uses the real district and actual microscopic scale, not a guessed metre-high aim point.

## Phase 5: optional fictional Pulse Rifle modules

The Field Workshop now has six compact cards, including three optional earnable pulse modules. The Micro-Focus Optic smoothly enlarges the tiny-scale aim view without changing the camera-ray aim vector; Resonance Compensator shortens only visual recovery; Hydro-Capacitor shortens the fictional submerged automatic energy cycle and adds a denser bounded bubble trail. These are game-only mechanics, not real firearm engineering. Purchased modules can be stowed or refitted at the physical camp for no additional charge. Old saves start with every module off; the validated owned/enabled masks are independent of the older field-kit record.

Bubble wake follows the actual game-owned pulse segment and only draws at wet points, including underwater starts; no new targeting ray or collision/damage mechanic. An actual guard health threshold now emits a brief armor-stagger accent and hit confirmation. This is a visual cue from existing health, not independent armor durability. Existing default projection, visual recovery, and energy cycle remain exact without modules. New colored energy-cell meshes are in the same camera-relative display transform as the rifle.

The local module test covers purchase/toggle/no duplicate cost, disabled defaults, actual finite mesh, validated old/new records, 30/60/120 Hz visual recovery and deterministic bounded wet wake. Rifle art (13,628 body triangles), weapon pose (1,209,600 projected samples), pulse VFX and six-size panel tests passed. Native campaign witness verifies the three module purchases and free swaps and captures the workshop/first-person presentation.

## Phase 6: optional OpenXR comfort scaling and hand gestures

The native Quest lab and PC Link lab share one bounded geometric scale transition, with a preserved physical foot/head horizontal pivot, checked collision at each scale increment, and cancellation on tracking loss or an obstructed grow. Downward/upward right-stick gestures and the existing buttons request the next available scale tier. Optional XR_EXT_hand_tracking uses current tracked thumb/index tips, two-hand span changes, a neutral-release requirement after reacquisition, and clean tracker destruction; controllers remain the fallback and are required for other lab interactions. The Quest lab declares optional hand tracking using the documented Meta Native Android feature/permission (https://developers.meta.com/vr/documentation/native/android/mobile-hand-tracking/). It is still an experimental lab, not a headset-verified full campaign.

Both eye paths implement a center-preserving radial render overlay during actual scale changes (GLES3 and a blended SM5 D3D12 PSO). The tracked left wrist/controller has a three-tier meter/centimeter/millimeter gauge and a world north needle. The PC WARP proof writes the original distinct stereo targets and separate vignette targets, checking exact clear centers and genuinely darkened edge pixels. No comfort algorithm changes the existing desktop save or voxel authority.

All 23 Linux VR test programs built with strict own-source flags and passed; these include the two new comfort and optional hand-tracking mock regressions, five update cadences, actual admitted nested child, blocked growth, stale tracking rejection, wrist mesh and legacy stereo/collision tests. The PC lab's four assembled shader entries cross-compiled to validated SPIR-V. The Android lab's version is 0.8.26-questlab.13 (ARM64 only), and C++ warnings are treated as errors. Native MSVC/FXC/WARP and signed Android APK are separate hosted gates; these are not a physical headset claim.

## Phase 7: native renderer lighting and resolve parity

The D3D12 path now uses the same interpolated vertex light as GL for ordinary props; terrain and tagged vault/eye surfaces retain their material-normal diffuse response. Ultra's pre-relief root-collar receiver slope blend is encoded in an existing reserved archive tint lane (old archives remain readable, and an unknown old lane uses the existing Ultra shadow-quality witness). The High/Ultra cuticle/soil/cast-metal sheen uses the GL roughness basis, dominant actual lamp, daylight tint, and bounded Fresnel instead of applying a generic specular lobe to every terrain fragment. Actual thin-surface scatter remains shared. The DX-only tiled colored indirect term still works in all 144 tile lists and retains its full local underwater/amber contribution; it is reduced only under captured direct woodland sun, keeping stronger reflected color in shade. SSR remains independently enabled.

For pure MSAA requests at 2x spatial resolution, a constrained single-sample native target uses its four linear supersample taps instead of unnecessarily applying an additional edge filter; explicit hybrid FXAA requests or lower internal resolutions retain their prior fallback behavior. Requested settings and actual limited-MSAA status remain truthful. Tone curve, native HDR and actual MSAA where budget admits it remain unchanged.

Five assembled replay shader entries validated through SPIR-V; camera/frame ABI, native replay version compatibility and flag validation, signed geology phase, post target policy, tiled bounce, shadow caster/receiver, captured frames and temporal-motion tests passed. New Python metric tests distinguish exact match, offset, and invalid readback. A separate hosted Windows six-scene parity job reuses two exact native fractal replay pairs, captures four fresh actual GL weather packets, replays them in native WARP, validates real presents/readbacks, and writes all RGB MAE, luma and gradient correlations to metrics.json. It fails on worsened *both* previous target metrics for either forest or Ultra, not mere process exit. Previous metrics are context from a different content tree; a successful shader compile alone does not establish a measured improvement. Six-scene native WARP results remain a pending gate, not claimed hardware performance.

## Phase 8: independent regression and native evidence gates

The corrected phase-5–7 cumulative source restores the exact pre-existing
`fireCooldown=autoFireEnabled?0.15:0.0;` statement before applying the virtual
wet-pulse module. The compiled `game-expedition.o` is byte-identical to the
preceding equivalent expression, preserving default behavior while restoring the
legacy static regression contract. No player save, feed or release was modified.

The final local Linux production executable (SHA-256
`9065fbff4921d8d2548f3ed00b80b49cca88adf0ca58400d658df0338337a1b0`)
completed all 304 Python tests, including real-executable update tests with a
disposable installed layout. All 276 C++ source checks were enumerated: 275
native executable tests passed, plus one legacy syntax-only compile check.
Two historical tests initially could not find their tracked reference headers;
both were recompiled against `tests/fixtures` and passed. The regression runner
records per-invocation test/object hashes and requires complete current results,
so stale receipts and absent tests cannot silently pass.

Ten additional ASan/UBSan checks passed locally. LeakSanitizer could not inspect
threads in the cloud sandbox (ptrace restriction), not an assertion or leak
failure; the original blocked logs are retained, and the final hosted Linux job
runs all ten with leak detection explicitly enabled. All sixteen assembled
SM5-path shader entry points compiled into validated SPIR-V, and both GLES
comfort shaders validated. This supplements, not replaces, native Windows FXC
and WARP, which remain hosted gates. Real native OpenGL weather witnesses and
all three miniature hosts, including both tiers, physical exits, reload, and
optional dispatch evidence, passed on the exact executable. The water profile
recorded 600 completed frames over two scale tiers on Mesa llvmpipe with no
fence failures/timeouts or fallback drains; software timing is not a GPU claim.

A dedicated final workflow reproduces Phase 1's exact four-material Linux GL
A/B, compares actual byte-identical draw archives, and downloads the two already
verified Windows archives (exact run IDs and SHA-256 receipts) to replay the
same draw stream through native D3D12 WARP. Every frame must present and read back
successfully; the metrics tool checks the expected dimensions and a measurable
response, including the small sap subject. The local GL before/after changes
were 2,944 canopy pixels, 6,923 fern pixels, 17,979 amber pixels and 1,187 sap
pixels. This is an authored fixture, not a hardware or full-world benchmark.
All remaining sequential native hosted gates must pass before calling this
sprint complete. No forced quests, main merge, public release or feed changes.
