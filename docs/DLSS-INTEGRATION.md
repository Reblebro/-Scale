# DLSS Super Resolution: v0.8.1-alpha.1 engine contract

**Status: not yet operational.** !Scale still renders its 3D game and HUD with OpenGL 3.3. No Steam or Windows user should be told that DLSS or hardware RTX is running.

## Implemented in this alpha development pass

- `src/dlss-integration.hpp`: typed frame input/resource identifiers, output and input extents, pipeline capability gates, explicit failure reasons, camera-cut reset metadata, delta time, and deterministic 32-phase Halton jitter.
- `--dlss-readiness`: honest runtime report of the blocker instead of a fake toggle.
- `tests/dlss-contract-smoke.cpp`: exercises disabled OpenGL state, Vulkan/NGX gates, complete resource requirements, invalid timing, and jitter determinism.

## Work required for actual NVIDIA DLSS on RTX 4060/5060

1. Implement Vulkan 1.1+ rendering for both Windows and Linux (swapchain, geometry, depth, HDR color and postprocessing). The current OpenGL 3.3 pipeline cannot pass ordinary GL texture handles to NVIDIA Streamline Vulkan interop.
2. Render *accurate* camera and dynamic-object motion vectors, plus jittered projections before the UI. Moving goblins and `"god."` must contribute valid velocity, including animation and sub-voxel scaling transitions.
3. Tag the HUD-less source color, depth, motion, exposure (or auto-exposure), jitter, reset and final output images through NVIDIA Streamline. Reset temporal history for portal transitions, scale jumps, world changes and camera cuts.
4. Integrate native NVIDIA NGX/Streamline libraries with legal distribution, initialization, result/error propagation, RTX feature availability, runtime driver checks and a graceful non-DLSS fallback.
5. Validate real-device output on Windows RTX 5060 and Linux RTX 4060 with static/moving scenes, fine-scale geometry, motion and frame-time testing. Only then expose 'DLSS Quality/Balanced/Performance' as operable settings.

NVIDIA references:
- https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS.md
- https://github.com/nvpro-samples/vk_streamline

Do not package unpublished SDK binaries or change the stable release until Windows tester readiness is confirmed.
