# DX12 terrain material port

`dxfractal::TerrainMaterialHlsl` shares the existing 64³ R8 geology at
`t2/s2`. It implements GL's physical terrain layers, including sightline-driven
bark/root grain, foliage pigment with authored tint, folded rock/ore beds,
turf-to-cut-bank transitions, and signed path edge wear. Ultra adds bounded
chips/clover/rut detail near the player. Surface relief alters fragment
normals, not geometry, shadow maps, collision or world saves.

- Define `DX_FRACTAL_SHARED_GEOLOGY` and declare the volume/sampler before the
  header's HLSL. The shaders may use forward prototypes when appending the
  helper after the caller.
- Use `dxTerrainUsesGeology(int layer)` only with true captured terrain draw
  spans. Keep special material tags (e.g. weathered host) and authored
  geometry on their dedicated shading paths. Supply raw vertex RGB for tint;
  standard terrain branches use authored tint for leaves.
- Call `dxTerrainGeology(relative, whole, fine, ddxRelative, ddyRelative,
  unitNormal, tint, layer, uv, surfaceQuality, detailInvBody, albedo, normal,
  roughness)`. Caller obtains camera-relative derivatives before branching.
  Surface quality is the GL 0–3 material selector, not one of the nine player
  size tiers. The detail scale is inverse body metres, as on GL.
- Whole is the integer camera origin or its exact positive modulo **640000**
  reduction in CPU double. This common period is divisible by every terrain
  texture phase period and the existing 1024-cell vault hash. Fine is
  `camera - floor(camera)`; never derive it from an already rounded float.
  The sampler must repeat on all three axes.

Limits: this is terrain *material* source parity, not identical backend
lighting, shadow, near-microscopic microstructure, or mip bytes. Terrain
displacement, thin-leaf transmission, lighting/tone mapping, and camera
lod decisions remain separate. No native Windows graphics claim is made
by the portable test.

Test: compile/run `tests/dx-world-terrain-shader-test.cpp` with C++20, then pass
`emit` and compile its output as a fragment shader (e.g. `glslangValidator -D
-V -S frag -e main`). The default executable probes reproducible split phase
and base-R8 interpolation over a large signed origin range.
