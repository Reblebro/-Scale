# Rendering backend status and integration seams

Current source: v0.8.28 candidate (experimental renderer work). This document separates backend *requests*, actual scene rendering, runtime hardware probing, and features that have not been implemented.

| Choice in Graphics settings | Actual drawing path | Next integration boundary |
| --- | --- | --- |
| OpenGL 3.3 | OpenGL 3.3 GL commands, framebuffer and GLSL shaders in `render.cpp` | Preserve existing results while extracting frame-resource interfaces |
| Vulkan | On supported Linux Mesa drivers, GL through Zink; otherwise OpenGL | Native SDL Vulkan surface, GPU/queue selection, swapchain, command recording |
| DirectX 11 | OpenGL fallback; Windows device availability probe | `IDXGISwapChain` + D3D11 resources and shaders replacing GL-only draw operations |
| DirectX 12 | OpenGL fallback; Windows device availability probe | DXGI swapchain, resource barriers, descriptors, command queues, shaders |

Important code boundaries:

1. `main.cpp`: parses requested API and creates the corresponding **actual** GL/Zink GL context; records requested and active selections separately. Add a native backend only when it can draw the entire frame.
2. `render.hpp` / `render.cpp`: owns meshes, GL shader programs, framebuffers, postprocessing, textures, and HUD. The backend-specific resource ownership and command recording must be extracted from here before native Vulkan or D3D can draw the scene.
3. `render-target-policy.hpp`: portable, testable logic for render target size, limits, MSAA and failure quarantine. Use the same requested/effective separation in future native backends.
4. `vulkan-capabilities.hpp` / `native-backend-probe.hpp`: diagnostic hardware checks only. Vulkan graphics queues and swapchain extension presence are necessary but not sufficient: surface/present-family support, feature negotiation and resource creation are untested.
5. `dlss-integration.hpp`: temporal frame-resource contract only. Device-specific resources, motion vectors, history, SDK initialization and actual DLSS dispatch remain unimplemented.

Hard safety boundaries: do not relabel an OpenGL frame as DirectX, Vulkan-native, RTX, or DLSS; do not overwrite a user's graphics settings after a transient GPU failure; do not destroy a valid GL fallback before an alternative can present a complete playable frame.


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

The new optional [render command packet](RENDER-COMMAND-PACKET.md) records actual accepted GL submissions with immutable retained geometry, exact per-draw poses and clipping, light and weather state, shadow pass provenance, post and HUD. Ordinary gameplay retains no proof mesh payload. The capture is a portable engine-side interface for a native backend, **not** a native backend switch.

| Pass | OpenGL 3.3 live | DirectX 12 live | Portable packet status |
| --- | --- | --- | --- |
| Voxel/roof terrain and mining cuts | Yes | Not ported | Real accepted cuts, poses, indices, material and terrain tags |
| Water/waves/caustics | Yes | Not ported | Geometry and water/weather View fields |
| Atmosphere and sky | Yes | Not ported | Pass and complete View sky/celestial state |
| Trees, roots, grass and litter | Yes | Not ported | Real caster/scene geometry and tags; GLSL wind and foliage not ported |
| Trail glass and transparent objects | Yes | Not ported | Ordered straight-alpha draws, depth write state |
| Fractal vaults and creatures | Yes | Not ported | Exact camera-relative pose basis, material tags, lights |
| Post / supersampling / AO | Yes | Not ported | Actual target dimensions, MSAA resolve, settings |
| Native-pixel HUD | Yes | Not ported | Exact packed terminal screen triangles, font selector |
| DLSS / temporal reconstruction | Not active | Not active | Contract only; no SDK dispatch or motion-vector resources |
| Native preview DX11/DX12 | Separate Windows test | Separate Windows test | Prior WARP preview verified in existing hosted gate; not gameplay parity |

Run `--no-save --verify-fractal PREFIX --render-packet-proof` in an isolated profile to collect actual per-capture command receipts. It is deliberately not possible to request recording in an ordinary saved-world session. All published save schemas and release feeds stay unchanged.
