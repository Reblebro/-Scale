# !Scale v0.8.9: Renderer resilience and Vulkan groundwork

This release is a **source-only development update** based on v0.8.8. It preserves previous UI, save, and stable-only auto-update behavior.

## OpenGL framebuffer recovery

- Separates requested graphics quality from the effective, session-local render target. Offscreen framebuffer failures no longer reset the player's saved 3D resolution, antialiasing, bloom, ambient occlusion, or tone mapping.
- Detects failed color/depth allocation and switches that frame to the default OpenGL framebuffer. Retains the original settings and remembers the failing combination so the game does not retry the same GPU allocation every frame.
- Changes in window size or relevant settings permit a new attempt. The fallback is deliberately reversible without modifying the graphics config file.
- Reads `GL_MAX_TEXTURE_SIZE`, `GL_MAX_RENDERBUFFER_SIZE`, and `GL_MAX_SAMPLES`. Computes the 3D render target with a preserved aspect ratio. Hardware limits cap the *effective* resolution only; the requested percent remains saved.
- Bounds multisample surface allocations to 40 million sample-pixels, preserves FXAA fallback, and caches MSAA failures separately. Post FX and FXAA only operate when their targets were created successfully.
- Checks OpenGL allocation errors as well as framebuffer completeness when recreating targets. Emits a diagnostic once per blocked target configuration rather than continuously.
- Displays a graphics-menu status when post FX is bypassed or effective render resolution is constrained by hardware.

## Vulkan discovery

- Vulkan capability discovery now checks both graphics queue families and `VK_KHR_swapchain`, rather than relying on ray-tracing extension names alone.
- Reports optional dynamic-rendering and synchronization2 extension presence, and distinguishes raster prerequisites from RTX extension candidacy.
- Handles truncated device/extension enumeration without misreporting a complete failure; prints a Vulkan instance-creation error code and a useful message when no compatible driver/ICD exists.
- New `--graphics-report` produces a source-only/hardware diagnostic without requiring the large game asset bundle. This is a *probe*, not a Vulkan renderer.

## Backend status and limits

- OpenGL 3.3 remains the implemented scene renderer. Linux Vulkan/Zink remains an experimental translation of OpenGL into Vulkan, with OpenGL fallback. DX11 and DX12 remain selectable preferences and hardware probes, **not** native scene renderers.
- The changes do not implement hardware RTX, NVIDIA DLSS, native Vulkan/D3D command recording, or Vulkan swapchain presentation. Those require significant additional renderer engineering and actual hardware testing.
- The v0.7.20 stable GitHub release is not changed or replaced. Keep v0.8.9 as a prerelease if publishing.

## Verification

- `tests/render-target-policy-smoke.cpp`: aspect-preserving GPU limits, MSAA budget, cached failure, and immutable selection.
- `tests/vulkan-prerequisites-smoke.cpp`: queue/swapchain checks and RTX extension classification.
- `tests/test_rendering_resilience.py`: integration contract checks plus portable C++ smoke builds.
- Existing Python updater, UI and backend contract suite retained.
- Linux full C++ build and graphics diagnostic CLI verified. **Not verified**: injected real-world GPU allocation failure, native Windows runtime, Linux Zink rendering, native Vulkan/D3D scene output, and FPS changes on physical graphics hardware.
