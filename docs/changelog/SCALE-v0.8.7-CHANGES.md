# !Scale v0.8.7: renderer selection foundation + mouse menus

## Findings fixed

1. `settingsClick()` only opened Settings from the pause menu and handled a few submenu actions. Pause actions Resume, camp, quit, fullscreen, world selection were inaccessible by mouse. Fullscreen is now handed to the SDL window controller rather than attempted from Game.
2. Wheel input was sent to game-world scroll while paused; it now navigates graphics/keybind lists. Other in-game panels keep their previous wheel behavior.
3. Render selection was restricted to OpenGL and Linux Zink. Direct3D 11/12 option names existed in the CLI but failed before initialization. All four requests now persist, without lying about the active API. The Linux Zink fallback preserves the requested option for later driver changes.
4. Windows prerelease packaging checked for `!Scale 0.8.5` even when preparing newer code. Identity now checks for 0.8.7. The packaging script also required `Recover-!Scale.cmd`, which was missing from the previous source snapshot; the recovery launcher has been restored.
5. Graphics settings schema 4 supports OpenGL (0), Vulkan (1), D3D11 (2), D3D12 (3). Version 1-3 settings load without changing existing values. Source keeps prior GL shaders and game rendering intact.

## Runtime implementation status

| User selection | Linux | Windows |
| --- | --- | --- |
| OpenGL | Actual OpenGL 3.3 scene renderer | Actual OpenGL 3.3 scene renderer |
| Vulkan | OpenGL through Mesa Zink, if supported, else OpenGL fallback | OpenGL fallback; native renderer not yet ported |
| DirectX 11 | OpenGL fallback; D3D11 unavailable on Linux | OpenGL fallback; can probe D3D11 hardware device, no DX11 scene drawing yet |
| DirectX 12 | OpenGL fallback; D3D12 unavailable on Linux | OpenGL fallback; can probe D3D12 hardware device, no DX12 scene drawing yet |

This is a **phased integration**, not four finished graphics engines. Hardware ray tracing, native ray-query pipelines, acceleration structures, DLSS/NGX integration and reliable motion vectors remain future work.

## Test evidence

- 70/70 Python tests (updater tests carried forward, backend selection, mouse input connection contracts).
- C++ menu mouse target smoke covers all pause commands and Settings entry points at three display sizes.
- C++ graphics preferences smoke covers all backends and graphics schemas v1-v4, including preset isolation.
- Full Linux debug-compatible game links and `--version` shows `!Scale 0.8.7`.
- Native Windows compilation and driver tests **not performed**. Complete game-asset integration tests **not performed** (source snapshot contains no `assets/` or terrain rows).

## Retention approach

Keep the working OpenGL rendering path while implementing native Vulkan, Direct3D 11 and Direct3D 12 draw pipelines piece by piece, sharing scene data and graphics preference files. Never present fallback rendering as native support. Avoid regressions to stable update handling and saved worlds.
