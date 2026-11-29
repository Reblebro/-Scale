# !Scale v0.8.10 | Native DX11/DX12 GPU pipeline milestone

**Development source, not a playable prerelease.** Keep GitHub `v0.7.20` as the current stable Latest release; if publishing v0.8.10, use GitHub `prerelease=true` and `make_latest=false`. Do not advertise this snapshot as an auto-update game ZIP.

## What actually changed

* Added `src/dx-native.cpp` / `src/dx-native.hpp` with **genuine Windows DX11 and DX12 rendering preview paths**. Both create DXGI flip-model swapchains, compile HLSL vertex/pixel shaders, upload vertex data, use hardware depth buffers, issue GPU draws, handle window resizing/minimization, and present frames. The preview requires Windows and the Windows SDK.
* **DX11:** device and immediate context, immutable vertex buffer, HLSL shaders, input layout, depth texture/depth state, render target, viewport and Draw call, Present, resize, device-removal diagnostics.
* **DX12:** device and direct command queue, root signature, graphics pipeline state, descriptor heaps and backbuffers, D32 depth buffer, upload vertex resource, two frame allocators, command list submission, PRESENT/RENDER_TARGET transitions, per-backbuffer fences and bounded waits, Present, resize and device-removal diagnostics.
* Added `src/dx-geometry-bridge.hpp` to map existing !Scale CPU `Geometry` triangles into a shared DX11/12 vertex stream, preserving position, normals, UV coordinates, material index and per-vertex shade. Invalid or incomplete triangles are rejected rather than submitted to the GPU. The native preview now generates actual `Geometry::box`, `Geometry::tube`, and `Geometry::stone` meshes.
* Adapter enumeration checks DX11 or DX12 feature support for every hardware adapter and prefers a compatible GPU with more dedicated VRAM. Software WARP is opt-in only (`--dx-warp`).
* New CLI `--dx-preview d3d11|d3d12` uses **native** DirectX rendering, without loading world files. `--dx-frames N` limits its duration and `--dx-hidden` supports build-environment smoke testing. `Build-Windows.ps1 -RunDirectXValidation` optionally runs both WARP native previews and fails the package build if they fail.
* Both requested backend preferences remain saved in the existing Graphics menu, without pretending that the main scene is running in DirectX.

## Important boundary

The ***full game*** still uses the original OpenGL renderer, even when DX11 or DX12 is selected in Graphics. Its world shader suite, texture atlases, animation/ray effects, canopy shadow maps, sky, post-process, UI, glyphs and screenshots have **not** yet been ported to D3D. The new native preview is a concrete, separate GPU geometry pipeline intended to be expanded into an eventual alternative scene renderer. RTX ray tracing and NVIDIA DLSS are not implemented. Calling this complete or perfect would be incorrect.

## Validation

* Linux compile/link and CLI diagnostic smoke check.
* Python updater/menu/backend regression suite, with additional DX native-source structural tests.
* Portable C++ surface/fence and native vertex bridge smoke tests.
* **Not verified:** Windows MSVC build, DX11/12 physical GPU frames, WARP tests, full renderer parity, performance, screenshots, GPU reset/recovery on actual hardware.

### Windows native preview (only on an MSVC-compiled binary)

```
!Scale.exe --dx-preview d3d11 --dx-frames 180
!Scale.exe --dx-preview d3d12 --dx-frames 180
!Scale.exe --dx-preview d3d11 --dx-warp --dx-hidden --dx-frames 6
!Scale.exe --dx-preview d3d12 --dx-warp --dx-hidden --dx-frames 6
```

This is an intentionally isolated preview so an unsupported device cannot corrupt world saves or prevent the existing OpenGL renderer from launching.
