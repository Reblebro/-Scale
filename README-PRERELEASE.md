# !Scale v0.8.16 | Stable release candidate, automatic Steam-library installers

This is source-only; not yet GitHub Latest. Windows runtime, full assets, and cross-version live-update test must pass before public stable promotion. See RELEASE-v0.8.16-READINESS.md.

# !Scale v0.8.15 | Release candidate, stability gates and update rehearsal

This pass adds strict release-package verification and a local end-to-end Linux
updater rehearsal. It blocks publication when an executable does not report the
GitHub tag, required assets/world rows are missing, or a ZIP contains unsafe
members. The portable gate runs on Windows without importing Linux-only tools.

**This is source code, not a playable published prerelease.** The real Linux
and Windows release assets, Windows runtime validation, published GitHub
prerelease and live v0.7.20 update test are still outstanding. Stable v0.7.20
must continue to ignore v0.8.x prereleases.

See `SCALE-v0.8.15-CHANGES.md` for details and release blockers.

---

# !Scale v0.8.14 | View-aware OpenGL rendering and subtle socket glow

### New in v0.8.14

Precomputed local mesh bounds now allow the working OpenGL gameplay renderer to skip conservative off-camera color draws before shader, uniform, and draw submission. This leaves world simulation, collision, chunk streaming, cached shadows, first-person equipment, and save data unchanged. Geometry that intersects the frustum remains eligible to render. Invalid bounds disable CPU rejection rather than risk missing scenery. Animated god body uploads are now skipped when his full hit-test envelope is outside the camera; his AI and shadow pass continue normally.

The "god." eyes now have a restrained, neutral-white illumination inside the iris, preserving the dark pupil, deep eye sockets, and actual depth occlusion. There are no new glow sprites or external billboards.

**Limits:** CPU frustum rejection is not GPU occlusion culling; objects *behind other objects* may still be submitted. This is a source-only development snapshot, not a published GitHub prerelease. Runtime FPS and exact appearance on a physical GPU remain unverified.

See `SCALE-v0.8.14-CHANGES.md` for test details.

---

# !Scale v0.8.13 | Shared scene packets, frustum culling, and DirectX diagnostics

### New in v0.8.13

Both native Windows DirectX previews now consume **the same multi-object scene packet list**. Each draw packet includes verified indexed-geometry ranges and a finite world-space bounding box; the CPU conservatively rejects draw ranges entirely outside the camera's DirectX clip volume. Objects crossing the near/far planes remain visible. This does not introduce a new game-world renderer or remove the OpenGL fallback.

`--dx-scene-report` runs on Linux or Windows **without a GPU, display, or bundled world assets**. It validates the shared CPU geometry and reports source/unique vertices, GPU geometry bytes, visible/culled draw packets, and triangle counts for several animated camera positions. The Windows prerelease builder runs this check before optional DX11/DX12 WARP rendering validation. New tests exercise valid/invalid packet ranges, culling, clipping, malformed vertices and native submission hooks.

**Not yet verified:** Native Windows SDK compilation, real DirectX GPU drawing, full terrain/creature/HUD parity, performance improvement, DLSS/RTX. No GPU speedup is claimed based solely on culling tests. This source snapshot is not a published GitHub prerelease or a playable binary bundle.

See `SCALE-v0.8.13-CHANGES.md` and `docs/RENDERER-BACKEND-STATUS.md`.

---

# Previous v0.8.12: DX11/DX12 indexed meshes and GPU textures

### New in v0.8.12

DX11 and DX12 now share an indexed-mesh contract that preserves !Scale vertex UVs, normals, colors and material seams without sending every repeated triangle vertex to the GPU. The native previews draw indexed meshes. DX12 static vertex/index buffers now live in GPU-local DEFAULT memory instead of an UPLOAD heap, with fence-protected initial copies. Both native previews now sample a procedural RGBA8 texture atlas in HLSL; DX11 binds a shader-resource view and sampler, while DX12 binds an SRV descriptor heap and static sampler. The new portable texture-upload helper handles padded row pitches and rejects buffer overruns.

**This still only renders an isolated native Windows preview, not the playable game through DirectX.** This development source is not a published GitHub prerelease. Native Windows SDK compilation and GPU execution remain unverified. The preview atlas is not !Scale's gameplay material atlas.

See `SCALE-v0.8.12-CHANGES.md` for this update and its tested and untested boundaries.

### Previously added in v0.8.11

Both native Windows DirectX previews now share the same perspective camera, clip-depth calculations, lighting/fog constants and CPU `View` structure used by !Scale's existing OpenGL renderer. DX11 uploads a new view/light block every frame, while DX12 owns a separate 256-byte-aligned constant buffer for each in-flight swapchain image and waits for its fence before updating it. The preview camera orbits a larger scene built through actual `Geometry` functions, rather than sending vertices straight to clip space. DX11 also matches DX12's two-sided rasterizer behavior. Preview window minimization suspends drawing. Existing GL gameplay, updater and save formats are unchanged.

**This is still a development source archive, not a playable prerelease.** DirectX gameplay, Windows compilation, physical GPU presentation, DLSS and hardware RTX have not been verified/implemented.


This is a **source-only development snapshot**, not a playable game ZIP and not a published GitHub Release. It preserves the existing OpenGL 3.3 renderer, the updater hardening from v0.8.2-v0.8.6, and the optional Linux Vulkan-through-Zink path.

## What you can use now

- Pause menu: all visible commands remain clickable. In a normal named world, a single **Main Menu** action replaces both previous Save-and-exit buttons. The save still happens automatically before returning to world selection. The home screen now includes a mouse-clickable **Desktop** button. Direct-save games without a world-picker retain a Desktop exit in their pause menu.
- Settings menu: mouse controls for sensitivity, render scale, Keybinds, Graphics, MEOW, back; click a keybind to start capturing a replacement. Graphics row arrows, preset options, reset, back and scrolling work with a mouse. Keybind lists scroll with the wheel.
- Graphics menu includes **OpenGL, Vulkan, DirectX 11, DirectX 12**. The requested choice is saved separately from the **active** renderer, with a visual label. Older graphics preferences (schemas 1-3) still load, while schema 4 stores all four selections. Graphics presets never overwrite API selection.
- On Linux, Vulkan requests still attempt Mesa Zink, with OpenGL fallback if unsupported. On Windows, native Vulkan is an explicitly labeled future backend and the game falls back to OpenGL. D3D11 and D3D12 selections run the existing OpenGL renderer while their native scene passes are developed. On Windows, `--list-renderers` now attempts a real D3D11/D3D12 hardware-device probe when Windows SDK headers are available. Probes are not renderers.
- **Previously, in v0.8.9:** GPU texture and renderbuffer limits are checked before offscreen allocation; if a framebuffer fails, the game renders directly for that configuration without overwriting saved quality. MSAA failures use the existing FXAA fallback. Vulkan reports graphics queue and swapchain prerequisites. `--graphics-report` runs without the full asset bundle.
- Auto-updater and stable-only channels remain unchanged. The Windows release-builder identity check is updated to 0.8.13; its existing manual recovery launcher is retained.

**NOT YET:** native Vulkan scene renderer, D3D11 scene renderer, D3D12 scene renderer, DLSS, hardware ray tracing, validated Windows runtime operation. Saving `DirectX 12` as the preferred API does *not* make the game use DirectX 12 yet. No SDK binaries or drivers are bundled.

## Previously in v0.8.10: native DirectX drawing previews

Both DX11 and DX12 now have native Windows preview renderers: real DXGI swapchains, HLSL shaders, depth buffers, and actual GPU-submitted !Scale-generated geometry. DX12 includes frame fences and explicit resource barriers. `--dx-preview d3d11|d3d12` exercises these paths and `--dx-warp` opts into CPU-based validation. A Windows compiler and runtime are needed before native functionality can be confirmed. The main game still uses OpenGL even when a DirectX backend is selected. See `SCALE-v0.8.10-CHANGES.md`.

## Verification

- Full Linux game source compiles and links; `--version`, `--list-renderers`, `--graphics-report` run without game assets.
- Python suite includes GPU-target failure-policy and Vulkan-prerequisite smoke tests.
- The older save and menu behavior is preserved without editing the stable updater.
- **Not hardware-tested:** actual GPU framebuffer failure, Vulkan/Zink rendering, native Windows runtime, Direct3D preview drawing, DLSS, hardware ray tracing.

### Release channel

Publish only as GitHub `prerelease=true`, `make_latest=false`. `v0.7.20` remains Latest stable. Never publish this source-only ZIP as a complete playable update asset; release packages require binaries and complete game assets.

## Renderer integration references

See `SCALE-v0.8.13-CHANGES.md` for the current update and `SCALE-v0.8.10-CHANGES.md` for the original native preview, plus `docs/RENDERER-BACKEND-STATUS.md` for the rendering implementation boundaries.

### Shared DirectX frame tests (v0.8.11)

`g++ -std=c++20 -O0 -Wall -Wextra -Wpedantic tests/dx-frame-smoke.cpp -o dx-frame-smoke && ./dx-frame-smoke` tests matrix orientation, perspective clipping/depth, invalid view handling and 256-byte constant-buffer alignment without Windows. Source-only contract checks additionally cover DX11 and DX12 bindings and the fence-before-write requirement.
