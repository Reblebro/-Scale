# !Scale v0.8.6: experimental renderer selection and updater polish

## What actually renders

- Native OpenGL 3.3 remains the production game renderer on Linux and Windows.
- Linux can request `--renderer vulkan` or select **Rendering API > Vulkan via Zink (restart)** in the graphics menu. This attempts the Mesa **Zink OpenGL-to-Vulkan translation driver**, so the game's OpenGL calls are executed through Vulkan when the actual GL renderer reports Zink. **It is not a native Vulkan render pipeline.**
- If Zink is unavailable or initialization fails, the game falls back to the normal OpenGL renderer. It also resets a failed saved backend preference so the next launch does not loop.
- Windows Direct3D 11/12 and native Vulkan are named in the CLI interface but **intentionally refuse to start** with a clear error, rather than pretending to render through those APIs. The Windows graphics menu remains on OpenGL.
- Backend selection is persisted in `SCALE_GRAPHICS 3` settings, with support for reading legacy `SCALE_GRAPHICS 1/2` settings. Switching backends takes a restart.
- `--list-renderers` describes support without opening a graphics window; `--rtx-capabilities` retains hardware extension probing only.

## Updater polish

- Both Linux and Windows `--skip-update` launcher options now also disable in-game menu update checks via `SCALE_DISABLE_UPDATE_CHECKS=1`; previously it suppressed only the launcher background check and menu checks could still start a download.
- Original `v0.7.20` stable release and GitHub latest are unchanged. No prerelease auto-enrollment.

## What is not yet implemented

- Native Vulkan pipeline/swapchain/GLSL-to-SPIR-V port, Direct3D 11/12 render pipeline, hardware RTX ray tracing, DLSS/NGX/Streamline initialization, or motion-vector output.
- Switching to Zink alone cannot enable DLSS or RTX in the existing OpenGL architecture; Vulkan translation is only a compatibility/driver experiment.
- Windows runtime validation is still required, and successful Zink rendering requires actual Linux hardware/driver validation.

## Manual test

`./scale-frontier --list-renderers`

`./scale-frontier --renderer vulkan --windowed`

`./scale-frontier --renderer opengl --windowed`

`./Play-!Scale.sh --skip-update`

Vulkan/Zink should be considered successful only if the log explicitly says **OpenGL 3.3 through Mesa Zink**; otherwise the game falls back to native OpenGL. The rendering menu choice only takes effect on next restart.
