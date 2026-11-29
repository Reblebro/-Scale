# Native ray-query and temporal prototype

Independent of normal OpenGL gameplay and the stable release. Optional Vulkan 1.2 executable enables the actual ray-query, acceleration-structure and buffer-address features, creates BLAS/TLAS, dispatches a GLSL compute shader and checks exact hit/miss readback. A software ICD pass is not NVIDIA RTX validation. Exit 77 means missing device capability; nonzero other than 77 is failure.

Linux build: install libvulkan-dev and glslang-tools; compile experiments/rtx/ray-query.cpp with C++20 and -lvulkan; compile ray-query.comp with glslangValidator --target-env vulkan1.2 -V. Pass the SPIR-V file to the executable. No SDK binaries bundled. Windows native Vulkan build and device execution remain unverified.

temporal-motion.hpp supplies a double-precision camera-relative reference for unjittered previous-minus-current render-pixel vectors and history resets for discontinuities. It supports independent previous/current object positions, not a complete motion-vector render attachment. NVIDIA Streamline/NGX is NOT initialized or dispatched. The next integration boundary is native scene submission, HDR/depth/velocity buffers and genuine SDK evaluation. Do not expose an active RTX or DLSS setting until end-to-end GPU evidence exists.

References: https://docs.vulkan.org/tutorial/latest/Building_a_Simple_Engine/Advanced_Topics/Ray_Query_Rendering.html and https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS.md .

The optional second shader renders a 320x180 diagnostic scene using primary ray queries and a secondary directional shadow query. Its readback must contain sky, lit floor, shadow floor, and wall pixels; successful execution saves a PPM. It is not the game's terrain/character renderer and does not supply DLSS textures. The first hit/miss proof runs before this image test.

## Experimental gameplay shadow composition

The opt-in Linux build in experiments/rtx/build-game.sh uses the existing OpenGL renderer and native Vulkan ray queries. SCALE_RT_SHADER must explicitly point to the compiled game-shadow.spv. Non-indexed opaque, unclipped draws are captured from GL buffers within a 600,000-vertex budget and converted to camera-relative coordinates. A 320x180 ray pass generates depth/shadow pairs; the existing postprocess blends shadow only when raster and ray depth agree. The HUD remains untouched. Only coarse scale (body >= .25) is supported in this first pass. The current CPU transfer, synchronous Vulkan waits, per-frame AS construction, incomplete occluders and no alpha-cutout handling are diagnostic limitations, not a performance-ready RTX feature. Default stable build does not enable the path. No DLSS dispatch yet. Research: NVIDIA gl_vk_raytrace_interop demonstrates replacing readback with external memory and semaphores; see https://github.com/nvpro-samples/gl_vk_raytrace_interop and https://github.com/KhronosGroup/OpenGL-Registry/blob/main/extensions/EXT/EXT_external_objects.txt .

## DLSS SDK call path

The optional ngx-vulkan-sr.hpp adapter directly calls the NVIDIA NGX Vulkan initialization, capability query, optimal render size, feature creation, evaluation, and shutdown APIs. CI compiles it against the pinned official SDK headers (9981c6350dc58c0ce21f024fd65e31e851c31689). No library or model is linked, redistributed or evaluated in CI. The caller still needs Vulkan feature-extension discovery, shared or native image allocation/layout ownership, normalized depth, jittered scene color and real dynamic-object motion-vector attachments. The existing OpenGL fallback is not routed through this adapter yet.

## RTX-first gameplay verification

Opt-in mesh uploads retain compact position data, including indexed geometry, under a 128 MiB CPU cache cap. This removes synchronous GL mesh readback. First-person weapon draws are excluded explicitly, and directional shadow capture is suppressed below the horizon. A new --preview-rt command renders a controlled fixture through the actual game Renderer, validates the resulting framebuffer change, and then draws the seeded modern world with the real game loop, reporting vertices, intersections, shadows and frame timings. CI uses software Vulkan and OpenGL; results do not establish RTX 4060/5060 performance. Per-frame AS reconstruction and mask transfer are still synchronous; shared external memory, acceleration structure caching, unsupported geometry and smaller-scale verification remain open.

A successful real-game CI gate now packages a Linux experimental overlay containing only the separate executable, compiled shader, and launcher. It is not a stable release and does not replace the normal executable or saves. The launcher uses a temporary session. Assets and terrain are inherited from an existing installation. The fixture comparison uses an identical offscreen render resolution for both variants, to isolate the effect of ray-shadow composition.
