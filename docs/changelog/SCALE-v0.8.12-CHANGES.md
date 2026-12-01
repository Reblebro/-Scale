# !Scale v0.8.12 | Shared native DirectX geometry and texture pipeline

**Development-source snapshot.** Not a GitHub release, not a Windows validated build, and not a complete DirectX game renderer. The existing OpenGL gameplay renderer and stable-only auto-updater are unchanged.

## Implementation

1. **Shared indexed geometry.** `dxbridge::index()` welds identical complete vertex attributes from actual !Scale `Geometry` meshes using exact float-bit keys, while retaining triangle order, normal/hard-edge seams, UV islands, material IDs, and vertex colors. Empty, malformed or non-finite input triangles remain rejected by `dxbridge::pack()`; 32-bit index-size limits are checked.
2. **Real indexed DirectX submissions.** Native D3D11 now owns immutable vertex and index buffers, binds a `DXGI_FORMAT_R32_UINT` index stream and calls `DrawIndexed`. Native D3D12 owns GPU-local vertex and index buffers and calls `DrawIndexedInstanced` using a D3D12 index-buffer view.
3. **GPU-local DX12 static geometry.** Static meshes are now created in default heaps. An upload-heap staging pair copies them with `CopyBufferRegion`, transitions them to vertex/index consumption states, and waits for a fence before releasing the staging allocations. Constant buffers intentionally remain upload resources (one per swapchain backbuffer, as before).
4. **Actual material sampling on both previews.** Added a compact 128x128 procedural RGBA8 4x4 tile atlas. Native DX11 creates a texture, shader resource view and sampler. Native DX12 creates a GPU-local RGBA8 texture, stages it using the adapter-provided texture footprint, transitions to pixel-shader resource state, creates a shader-visible SRV heap and binds a descriptor table plus static sampler. Both previews compile and use a shared HLSL texture-sampling pixel shader.
5. **Portable row-pitch validation.** The `dxupload::copyRgbaRows()` helper handles padded texture rows, rejects undersized buffers/strides and protects future non-square material textures from accidental out-of-bounds copies.
6. **Build identity.** The Linux game and Windows release-builder identities advance to `0.8.12`. The Windows prerelease builder retains the optional explicit DX11/DX12 WARP smoke tests with `-RunDirectXValidation`.

## Tests performed

- `99` Python unittest cases, `1` existing skip (98 executed/passed), including geometry preservation, native source bindings, GPU upload/fence ordering, atlas determinism and pitched-row-copy tests.
- Compiled and executed C++ indexed-geometry, atlas and row-pitch smoke tests on Linux.
- Compiled and linked Linux game source at development optimization; `--version`, `--list-renderers`, and unsupported Windows-preview handling checked.
- Source ZIP and incremental patch compared against original `v0.8.11` source (archive verification recorded separately).

## Critical limitations

- No Windows SDK build or DX11/DX12 GPU runtime execution was possible here. The shader, descriptors, DXGI device/loss behavior and upload path **must** be validated in Windows x64 before claiming runtime reliability.
- The native Windows paths remain geometry previews. !Scale's full world renderer, world streaming, animated creature meshes, atmosphere, shadows, HUD, post-processing, ray tracing and DLSS are **not** yet ported to native DirectX.
- The procedural material atlas is a **preview texture** demonstrating a GPU upload and sampling path. It does not replace the real game's material atlas or imply its assets have been ported.
- No changes were made to `v0.7.20` stable or to the stable-only updater. Never publish a source ZIP as a complete playable update asset.
