# !Scale v0.8.13: Shared scene packet submission and diagnostics

## Changes

- Preserved all prior DX11/DX12 preview geometry, HLSL texture/lighting, GPU-local DX12 uploads, and the working OpenGL gameplay renderer.
- Added portable `dx-scene.hpp` packet builder: append separate `Geometry` objects; index each section without welding across material/visibility boundaries; retain per-section AABBs and validated uint32 draw ranges.
- Added conservative CPU frustum visibility using DirectX 0..1 clip conventions and the shared `View`/projection math. Only exclude a packet when all eight AABB corners lie beyond one clip plane. No promise of triangle-level occlusion.
- Both native preview paths now draw visible sections individually, preserving the same on-GPU static mesh and texture resources while camera movement changes draw decisions.
- Added a eight-part demonstration scene, including two intentionally off-camera sections and portable `--dx-scene-report` with independent CPU geometry/camera diagnostics.
- Added scene validation to the Windows prerelease build gate before optionally testing hardware or WARP rendering.
- Version and Windows package identity changed to 0.8.13. Stable-only updater, world saves, renderer preferences, and graphics presets unchanged.

## Verification boundary

Run `python3 -m unittest discover -s tests -p 'test_*.py'` and compile `tests/dx-scene-smoke.cpp` with C++20. The portable diagnostics should report 8 separate scene packets. A successful Linux game build verifies no Linux regression, **not** that D3D11/D3D12 ran on Windows. Renderer performance, native Windows shader compilation, and real game-world parity are unmeasured.

## Release policy

This is a locally packaged source development snapshot. If published later, set GitHub `prerelease=true`, `make_latest=false`. `v0.7.20` stable must remain unchanged; source-only ZIP must not be advertised as a playable game update.
