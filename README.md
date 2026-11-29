# !Scale

**v0.7.20 stable** | Windows x64 & Linux x86-64 | Single-player exploration, building, shrinking and survival

Shrink through the layers of an eerie living world, explore procedurally generated goblin territories, build machines, and encounter North and **"god."** The game runs locally; **playing and saving require no internet connection**.

**[Download the latest stable release](https://github.com/Reblebro/-Scale/releases/latest)** · **[Release history](https://github.com/Reblebro/-Scale/releases)**

## Run the game

| Windows | Linux |
|---|---|
| Unzip the full Windows x64 release, then launch `Play-!Scale.cmd` | Unzip the full Linux x64 release, then launch `Play-!Scale.sh` |
| Requires a graphics driver with **OpenGL 3.3** | Requires **SDL2** and an **OpenGL 3.3** driver |
| Local campaign saves: `%LOCALAPPDATA%\scale-frontier` | Local campaign saves: standard XDG app-state location |

Keep the **entire** extracted folder together, including `assets/`, `world/`, and `updater/`. On Linux, the `scale-frontier` executable can also run directly. No login or online service is required to play.

## Suggested 60 FPS target configurations

These are **planning targets, not verified benchmark results**. Actual average FPS varies with world, rendering scale, resolution, driver and microscopic settlement generation. The 60+ FPS targets must be verified on real machines before any minimum/recommended guarantee.

| | Entry target: 1080p / Low | Higher-detail target: 1440p / High |
|---|---|---|
| CPU | Ryzen 5 3600 / Core i5-10400 | Ryzen 7 5700 / Core i7-10700 |
| GPU | GTX 1660 Super / RX 6600 | RTX 4060 / RTX 5060 |
| RAM | 16 GB | 16 GB |
| Storage | At least 2 GB free (SSD preferred) | At least 2 GB free (SSD preferred) |
| Display target | 1920×1080, 60 FPS goal | 2560×1440, 60 FPS goal |
| Suggested tuning | Low preset, 70–100% internal rendering | High preset, tune resolution scaling if needed |

**Graphics reality:** v0.7.20 uses OpenGL. It has resolution scaling, antialiasing, lighting and graphics presets; **native NVIDIA DLSS and hardware RTX ray tracing are not implemented** yet. Vulkan GPU diagnostics are capability checks, not a Vulkan game renderer.

## What’s in v0.7.20

- Multiple persistent local worlds, separate saves and seeds; shrink from the surface to microscopic scales.
- Goblin factions with fortified surface citadels, outposts, guards and internal dirt roads.
- North, the stalking **"god."**, hidden realms, procedurally generated forests, mining, crafting and machinery.
- Adjustable render resolution, graphics presets, mouse/controller/keybind support, and FPS display.
- **Stable-only GitHub auto-updates** via the supplied launchers: validate and download in the background, then switch to the new executable **at a later launch**, never in a live campaign. Prereleases and drafts are ignored. Updates quietly skip while offline, and the installed game still starts.

## Controls and diagnostics

`WASD` move · Mouse look · Mouse wheel shrink/grow · `Tab` inventory · `Esc` pause/settings · `F3` FPS · `F7` rendering scale · `F11` fullscreen. Controls are configurable in Settings.

For a quick integrity test use `!Scale.exe --check-install` on Windows or `./scale-frontier --check-install` on Linux; `--self-test` runs game-model checks. Developers can use `build.sh` (Linux, C++20 and SDL2), or `Build-Windows.ps1` from a Visual Studio x64 developer prompt.

**Updates and offline safety:** The game does not need internet to start or load saves. Launcher downloads use stable published GitHub Releases, SHA-256 verification, staged folders and retained previous versions. If the network or download fails, the current working game continues.
