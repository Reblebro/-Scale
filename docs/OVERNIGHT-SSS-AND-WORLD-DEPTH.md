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
