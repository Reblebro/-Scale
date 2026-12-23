# Rendering backend status and integration seams

Current source: v0.8.28 candidate (experimental renderer work). This document separates backend *requests*, actual scene rendering, runtime hardware probing, and features that have not been implemented.

| Choice in Graphics settings | Actual drawing path | Next integration boundary |
| --- | --- | --- |
| OpenGL 3.3 | OpenGL 3.3 GL commands, framebuffer and GLSL shaders in `render.cpp` | Preserve existing results while extracting frame-resource interfaces |
| Vulkan | On supported Linux Mesa drivers, GL through Zink; otherwise OpenGL | Native SDL Vulkan surface, GPU/queue selection, swapchain, command recording |
| DirectX 11 | OpenGL fallback; Windows device availability probe | `IDXGISwapChain` + D3D11 resources and shaders replacing GL-only draw operations |
| DirectX 12 | Experimental native Windows gameplay via CPU scene commands; OpenGL fallback on failed startup | Verify visual parity, GPU-specific performance and robust runtime recovery |

Important code boundaries:

1. `main.cpp`: parses requested API, opens the actual selected backend, and keeps requested and active selections separate. Windows DX12 first proves a disposable campaign presentation before opening a player save; otherwise the existing GL startup is used.
2. `render.hpp` / `render.cpp`: owns authoritative scene submission and the established GL renderer. An explicit packet-only renderer feeds the native DX12 surface without initializing GL; native Vulkan and DX11 gameplay are still absent.
3. `render-target-policy.hpp`: portable, testable logic for render target size, limits, MSAA and failure quarantine. Use the same requested/effective separation in future native backends.
4. `vulkan-capabilities.hpp` / `native-backend-probe.hpp`: diagnostic hardware checks only. Vulkan graphics queues and swapchain extension presence are necessary but not sufficient: surface/present-family support, feature negotiation and resource creation are untested.
5. `dlss-integration.hpp`, `dx-native.cpp` and the optional Streamline adapter: actual camera/geometry motion buffers, temporal history and deterministic TSU are implemented. The typed authenticated vendor SDK dispatch is compiled optionally; physical RTX DLSS evaluation remains unverified.

Hard safety boundaries: do not relabel an OpenGL frame as DirectX, Vulkan-native, RTX, or DLSS; do not overwrite a user's graphics settings after a transient GPU failure; do not destroy a valid GL fallback before an alternative can present a complete playable frame.


## Current feature-branch parity matrix (supersedes dated milestones below)

| Pass / option | OpenGL 3.3 | Native Windows DX12 | Verification limit |
| --- | --- | --- | --- |
| Terrain, mining and roof cuts | Live authoritative | Same accepted scene geometry, original terrain tags and cuts | Physical world authority remains CPU; native image difference measured |
| Ocean and underwater | Live six-wave chop, shoreline optics | Native six-wave chop, absorption, caustics, wet lighting; actual SSR optional | No offscreen reflections promised; software budget may disable SSR |
| Sky, clouds, stars and split planet | Live | Native scene/weather shaders, mist and shafts | Matched captures, not bitwise equality |
| Foliage, trees, roots, lanterns | Live | Native accepted meshes, wind, local lamps, caster textures, alpha state | Forest lighting still differs; cache residency explicitly reported |
| Recursive vaults and fauna | Live, collision and save/reload | Real accepted geometry, 44 µm geology, authored lights | Native replay is a distinct rendering witness; complete campaign parity not claimed |
| Render scale, 4K, MSAA and post | Live | Native HDR target, nearest-depth resolve, bloom, FXAA, color grading | WARP 4K 1x under adapter budget; separate native 4x MSAA verification |
| Native-resolution HUD | Live | Real glyph atlas and accepted HUD packets | Native readback verified |
| Colored bounce / SSR | Existing GL lighting | 144 tiled lists, actual color/depth/normal-linked SSR | Verified native software A/B, not ray tracing |
| Temporal upscaling | Existing GL path | Halton/motion/reactive/depth, real TSU and optional SDK dispatch | Native WARP TSU proven; proprietary DLSS inactive in tested runs |
| API selection | Default on Linux/portable | Experimental Windows live, verified startup fallback before opening saves | Runtime device-loss recovery and real RTX not yet verified |
| Quest PC / standalone | Independent mock and Android GLES lab | Independent optional OpenXR D3D12 lab | Native WARP stereo and ARM64 debug APK only; no physical runtime |

See [the temporal implementation](dx12-temporal-and-streamline.md), [the Quest lab](openxr-fractal-lab.md), and [phase-seven verification](PHASE7-VERIFICATION.md) for precise evidence and hardware acceptance steps. The historical milestones below retain their original limitations and source hashes.

## Native DirectX proof-of-render (v0.8.10)

`--dx-preview d3d11` and `--dx-preview d3d12` on Windows now execute separate native HLSL/DXGI triangle-mesh pipelines. Both use a shared conversion from !Scale `Geometry` triangles to a Windows GPU input buffer; this is real DirectX **preview** drawing, not gameplay. The game’s `Renderer` and `Mesh` still use OpenGL. No DirectX frame is used in the normal game loop. Source-only verification on Linux does not establish Windows runtime readiness. See `SCALE-v0.8.10-CHANGES.md` for test commands and remaining work.

## v0.8.11: DirectX world-camera integration seam

Both native previews now consume a shared `dxframe::FrameConstants` GPU block derived from the existing `View` class. The block carries an actual perspective camera using the same focal-length convention as the OpenGL world shader, a DirectX 0..1 clip depth, world-position lighting, sun direction, fog and sky color. Native DX11 uses a dynamic constant buffer and DX12 uses one 256-byte-aligned upload block per swapchain backbuffer, written only after its GPU fence completes. The preview meshes remain generated through `Geometry` and `dxbridge::pack`. The camera is animated in the preview window only, not in the player's game.

This milestone **does not** port the main renderer's texture atlases, materials, complex shadows, HUD, effects, world streaming or entity animation. The normal !Scale game loop still uses OpenGL. No Windows SDK compilation or GPU execution was possible in the Linux validation environment; preview runtime support remains unverified.

## v0.8.12: Native DirectX indexed geometry and texture upload

Both Windows native previews now use one portable `dxbridge::IndexedResult` with stable 32-bit indices and exact vertex-attribute preservation. DX11 uses immutable vertex/index buffers and HLSL texture SRVs; DX12 uploads static vertex/index buffers and a procedural RGBA8 preview texture into GPU-local DEFAULT heaps with copy commands, barriers, and a completion fence. Its shader-visible material SRV heap and static sampler are bound alongside the existing frame constant buffer.

DX12 texture uploads use `GetCopyableFootprints` and a tested row-pitch-aware copy helper. The procedural atlas is **not** the gameplay atlas. Main-game renderer still stays OpenGL. No Windows SDK or runtime verification has been completed. DLSS/RTX remain unavailable.

## v0.8.13: Shared scene packet and conservative culling path

`dx-scene.hpp` can prepare independent world-space `Geometry` sections as verified indexed draw packets, preserving their normals, UVs, material IDs, and vertex colors. Both Windows native previews use the same camera-to-clip-volume visibility routine before issuing `DrawIndexed`/`DrawIndexedInstanced`. Packets crossing the frustum planes remain submitted conservatively; only entire packets outside one clip plane are culled. The packed GPU vertex/index stream stays stable while the visible packet list changes per frame.

`dx-preview-scene.hpp` builds the shared 6-part test scene. `--dx-scene-report` inspects the geometry, byte counts, and visibility on any platform without graphics initialization. This is a stepping stone toward world chunk/LOD submission, not yet integration with streamed terrain or normal gameplay. Windows compilation/GPU runtime still needs testing.

## v0.8.28 feature branch — real desktop command boundary

The new optional [render command packet](RENDER-COMMAND-PACKET.md) records actual accepted GL submissions with immutable retained geometry, exact per-draw poses and clipping, light and weather state, shadow pass provenance, post and HUD. Ordinary OpenGL gameplay retains no proof mesh payload. Native DX12 consumes the same command boundary directly in memory; file archive replay remains a separate diagnostic.

| Pass | OpenGL 3.3 live | DirectX 12 live | Portable packet status |
| --- | --- | --- | --- |
| Voxel/roof terrain and mining cuts | Yes | Native scene geometry/cuts, geology and actual replay verified | Real accepted cuts, poses, indices, material and terrain tags |
| Water/waves/caustics | Yes | v7 actual coast and reef readbacks verified; SSR remains a later phase | Geometry and water/weather View fields |
| Atmosphere and sky | Yes | v7 actual clouds, night sky, mist and shafts verified; measured differences remain | Pass and complete View sky/celestial state |
| Trees, roots, grass and litter | Yes | v7 actual wind, tree/actor shadow atlas and receivers verified; forest differs in light | Real caster/scene geometry, tags, cache keys and wind |
| Trail glass and transparent objects | Yes | Per-command native alpha/depth/cull path; exact art parity pending | Ordered straight-alpha draws, depth write state |
| Fractal vaults and creatures | Yes | Native vault 44 μm original geology and real cave light verified, matched nested witness | Exact camera-relative pose basis, material tags, lights |
| Post / supersampling / AO | Yes | Real R32 depth, 4× MSAA at 2560×1440; 4K on WARP 1× under budget | Actual target dimensions, MSAA resolve, settings |
| Native-pixel HUD | Yes | v4 native actual glyph-atlas HUD and post readback proven | Exact packed terminal screen triangles, font selector |
| DLSS / temporal reconstruction | Not active | Not active | Contract only; no SDK dispatch or motion-vector resources |
| Native preview DX11/DX12 | Separate Windows test | Separate Windows test | Prior WARP preview verified in existing hosted gate; not gameplay parity |

Run `--no-save --verify-fractal PREFIX --render-packet-proof` in an isolated profile to collect actual per-capture command receipts. It is deliberately not possible to request recording in an ordinary saved-world session. All published save schemas and release feeds stay unchanged.

### Native DX12 captured-scene replay (development only)

The archive reader and `--dx-preview d3d12 --dx-replay ARCHIVE --dx-capture OUTPUT.ppm --dx-warp --dx-hidden --dx-frames 2` now replay actual accepted scene geometry and per-packet owner bounds. The archive carries the exact camera-relative geometry, matrix basis and depth range; nested replay uses logarithmic fragment depth when the captured view requires it.

A disposable native Windows Server 2025 WARP guest executed the actual replay implementation from local commit `088d208ebe285e683e5d94528d98527f3d208be0`, cross-linked with the cached official Windows SDK using clang (not a native MSVC build). D3DCompile compiled both SM5 shader entries with warnings treated as errors after correcting an initial X4000 at the early water return. Both 1280x720 archives produced fenced RGB readbacks and two successful DXGI presents each:

| Real captured scene | Submitted packets | Triangles | Sampled RGB colors |
|---|---:|---:|---:|
| Waymark nested chamber, 1.46 mm | 38 | 170,766 | 726 |
| Coastal boulder, 1.50 m | 29 | 199,003 | 1,077 |

The screenshots verify visible geometry placement and fail-closed native HLSL compilation, **not image parity**. Comparing to GL shows missing local illumination, finer geological texture, HUD and post effects. The macro archive also omits the sky and cached canopy shadow. Alpha/depth/cull replay, full live world streaming, render-scale targets, DX12 gameplay activation, DLSS and physical RTX/Quest tests remain outstanding. Normal gameplay still uses the existing GL fallback. No published feed or save format changed.

### Explicit native live prototype (development only)

Source `79cd9e8a53fa7e34c7b16d946565370b9c6e3d65` was cross-compiled as a complete x64 Windows game using the cached official Windows SDK and the project's checksum-verified SDL2 2.32.10 vendor SDK (Clang/MSVC ABI, not native MSVC). A disposable Windows Server 2025 WARP VM ran `--dx-live-smoke --dx-live-warp --no-save --dx-live-capture ...` successfully: three actual moving campaign frames submitted through the CPU-only game packet producer and native DX12, no GL context and no player save, strict SM5 world/sky/HUD compiler passes, fenced 960×540 backbuffer readback and process exit 0. The readback had 5,613 sampled RGB colors. It shows real game objects and HUD but cold-start terrain has not yet finished streaming, and material, shadow and visual parity are incomplete.

The earlier v4 replay timed out at the original 10-second fence watchdog in the constrained software-only VM. With an explicitly bounded 120-second WARP-only diagnostic wait (hardware remains 10 seconds), native replay source `4297882ff817eaf61a8c98046fd5bcb118cc9d2b` compiled and presented both real 1280×720 archives, two successful presents each. Waymark nested readback sampled 5,150 RGB colors, coastal boulder 2,473; actual glyph HUD, procedural geology, local authored lights, and bounded real scene depth/post path are in the readbacks. This is not identical to OpenGL art, and the current scene's cached canopy shadow was omitted. No FPS claim.

### Current local v7 implementation and verification boundary

The experimental Windows gameplay selection now attempts a real **no-save startup campaign render** before opening a player save. If the DX12 adapter, feature, shader, resource, or first presentation fails, startup falls back to OpenGL 3.3 with the requested graphics setting retained. This new startup path is not yet hardware-verified, and runtime device-loss recovery is not claimed as lossless. Linux remains OpenGL by default. The explicit no-save WARP smoke remains a separate diagnostic.

The v7 pipeline implements captured lamps, original 38-slice material array, true native color and depth MSAA resolve, real D32 canopy and creature maps, stable micro-grain and terrain relief, actual bounded scene-only wind displacement, exact admitted shoreline/wave/capillary fields, underwater internal-face handling, lunar/specular/caustic lighting, and cloud/planet/mist/shaft shaders. Old archive versions remain readable; cached shadow reuse without a native resident producer is explicitly omitted.

Native Windows D3DCompile on the isolated guest initially failed strict FXC X3078 (repeated loop identifier); the repaired v7 vertex and pixel source then exposed signed integer arithmetic X3556 and terrain definite-assignment X4000. On exact local `35504334d77d474681820761134da47032608d46`, all four actual assembled world/sky shader entries passed, warnings as errors (VSMain 2,964 bytes, PSReplay 154,740 bytes, skyVS 756 bytes, skyPS 58,908 bytes). The new `--dx-shader-check` runs all 11 exact production entries on Windows and is wired into the existing build gate. This proves native compilation, not GPU frame parity. Native WARP pixel/PSO and real hardware testing of the new pipeline remains pending. No published feed or save format changed.


### Fresh v7 native validation (source `847e9b30e8577a0ec3e2a9aabdd5a5412e7b1bf4`)

- A complete native Linux OpenGL build and 300 Python regressions passed. Fresh same-camera land, forest shafts, night, submerged reef, and 4K target captures used actual canopy caster geometry. The 3840×2160 OpenGL Ultra target used 4× MSAA and resolved to a native 1920×1080 HUD. Fractal entrance, collision, exit, and isolated save/reload tests passed at all three sites.
- All 17 Windows game translation units cross-compiled with the cached official Windows SDK and pinned SDL2 using the Clang MSVC ABI (not native cl.exe). In an isolated Windows Server 2025 guest, strict native FXC compiled 11/11 production shader entries. The native WARP game smoke produced three real moving campaign frames with actual D32 maps and a fenced backbuffer capture. Total wall-clock time for the three-frame smoke, including CPU work, waiting, and readback, was 55,690.1 ms; this is not a real GPU FPS benchmark.
- Fresh same-scene WARP replay presented nested chamber, coastal land, forest, night, and underwater reef twice each. The fresh 4K WARP test exceeded the 120 s diagnostic fence bound and was rejected; an earlier historical v5 archive had passed 4K on WARP but did not contain fresh v7 shadow state. Treat these as separate results, not a complete parity claim.
- A visible ordinary Windows DX12 selection reached real gameplay and exited cleanly, but the lab adapter was the Microsoft Basic Render Driver despite its missing DXGI software flag. The test therefore established the game path, not hardware acceleration or automatic GL fallback. This requires explicit software adapter rejection and separate fallback verification.
- Physical RTX capability/performance and OpenXR headset behavior remain unverified. Neither DLSS nor motion blur is active. Stable release and real user saves are unaffected.

### Revised native material parity and fallback evidence

Exact `608b771aabc46c12fa444ce584538c0502cb18d3` (integrated runtime source equivalent through `e626e88`) compiled all 11 strict native shader entries and replayed six fresh captured views, 12 successful presents. The 4K WARP witness used a genuine 3840×2160 HDR scene resolved to 1920×1080, 1,382,705 scene triangles and 1,420,428 D32 canopy caster triangles with zero omitted submissions. Explicit large software replay has a finite 300-second watchdog; hardware remains 10 seconds. The reef witness used 2560×1440 to 1280×720, 4× MSAA with real nearest-sample depth resolve and 1,407,613 casters. The separate exact `bf7a0617af55953bbc2e5a196c11177856dc5381` (integrated `1cb899b`) rejected the enumerated but unflagged Microsoft Basic Render Driver for normal native selection, rendered a visible OpenGL fallback before any real save was opened (diagnostic Mesa in the isolated VM), and exited zero. The explicit WARP game smoke produced three actual moving frames in 37,951.4 ms total including CPU work, GPU waiting and readback; this is not physical hardware performance.

The final two visual repairs at `d8f3e150a6588a08c0e726e73705ea31c951550b` switch the Ultra vault and weathered macro host from heuristic pigment to the original five-scale GL geology volume, authored material colors, relief, fissure and moss. Actual Windows D3DCompile 11/11 strict entries passed (PSReplay 174,824 bytes). Twice-presented matched 1.46 mm Waymark and 1.50 m boulder scenes, each 2560×1440, 4× MSAA to 1280×720 with nearest-sample depth; the boulder included 1,228,795 genuine D32 caster triangles. The screenshots confirm original fine grain is present, not a flat surrogate.

| Same-view actual raster sample | RGB mean absolute difference (0–255) | Local luma gradient correlation |
| --- | ---: | ---: |
| 1.46 mm nested Waymark (final texture) | 0.21 | 0.991 |
| Macro coastal boulder (final texture) | 3.14 | 0.864 |
| Coast (608b771) | 1.56 | 0.975 |
| Forest (608b771) | 13.08 | 0.804 |
| Night (608b771) | 0.99 | 0.942 |
| Reef (608b771) | 0.68 | 0.940 |
| 4K Ultra (608b771, GL 4× vs WARP 1×) | 11.59 | 0.710 |

These are sampled interior raster differences without brightness registration or artificial pass thresholds, not bitwise equivalence. Forest shadows and 4K edge sampling still differ; unported material variants remain explicitly reported. Physical RTX graphics, hardware MSVC build acceptance, runtime device-loss migration, SSR/colored bounce, DLSS and OpenXR are not established by these WARP diagnostics. No stable feed or normal save was altered.

### Phase 4 — native tiled colored lighting and screen-space reflection

The DX12-only renderer builds 144 conservative screen-tile bitmasks from actual captured field lamps (including short-lived pulse lighting), gates, relic/sap/crack sources and up to five actual emissive Lamp geometry groups. Lighting is capped, camera-relative and deterministically rebuilt per accepted frame; Low leaves the existing path alone. Colored bounce is a bounded local indirect lobe, not ray-traced global illumination. The optional SSR MRT stores the actual water wave normal or damp stone normal and material weight; nearest covered depth and its matching normal resolve together under MSAA. SSR samples real scene color and depth, refines the first crossing, rejects self/edge/depth-discontinuity misses and uses only actual clear-depth sky texels. On Low, unsupported allocations or insufficient adapter budget, the original shading remains. The extra MRT cannot force a reduction in existing render resolution or MSAA.

Actual Windows WARP source `88a478af5524f24eee6272dfc6a6800baafe20dd`: strict native FXC 13/13 production entries (including PSReplayMrt, postPS, resolveDepthSurfacePS) and five actual replay presents. A/B switches are diagnostic replay-only and never affect ordinary gameplay. Nested Waymark bounce OFF/ON (same 2560×1440 scene, 4× MSAA, 1280×720 output) changed 641,786 of 663,552 interior pixels, mean RGB absolute difference 13.53; visible cyan spill spreads from the authored relic. Coastal SSR OFF/ON (same 1280×720 scene and same bounce light) changed 218,969 interior pixels, mean RGB difference 1.29; changes occurred within the lower water/shoreline region, with actual scene normal mask/depth/color. The reef readback passed at 4× MSAA with 1,407,613 real D32 caster triangles; its source positions were out of the visible tile set in that exact camera, and SSR was disabled because the extra native allocation exceeded the software budget. A separate, physically reachable luminous garden and lower-size Ultra shoreline proof will validate those features with visible sources and the combined MSAA normal/depth resolve. The first native FXC attempt caught two definite-assignment warnings, fixed with a single initialized return before the successful strict compile. No GPU-hardware FPS or debug-layer validation claim.

The additional physically valid shoreline/garden capture source `ff40fc2fd261dbcb38fe265e5a2bf6a36dae891b` generated actual no-save OpenGL archives at a 1920×1080 Ultra scene, 4× MSAA, 960×540 output. Native replay using the previously strict-tested `88a478a` runtime presented all four extra A/B frames successfully. East shoreline SSR active with real nearest-sample R32 depth plus corresponding normal mask; 857,334 captured D32 caster triangles, no omitted shadow submissions. 50,034 interior pixels changed between SSR off/on, mean RGB difference 0.65 (subtle water-region change; no claim of an offscreen object reflection). The reachable underwater Glass Bells garden had one actually admitted visible colored source across all 144 tiles; 231,690 interior pixels changed, mean RGB difference 2.72, green/cyan strongest. Its 907,384 captured D32 casters and native 4× readback passed. The actual A/B screenshots show localized spill and no obvious broad screen smear; we did not enable the DX debug layer or test physical RTX hardware.
