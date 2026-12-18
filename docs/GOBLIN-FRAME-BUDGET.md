# Goblin citadel frame budget

Run an installed or locally built copy without opening your campaign:

```sh
./scale-frontier --benchmark-goblins --benchmark-preset standard
./scale-frontier --benchmark-goblins --benchmark-preset pace120
```

On Windows replace `./scale-frontier` with `!Scale.exe`. The in-game preset is Graphics > 5 PACE 120. It sets an upper limit, reduces rendering load, and disables VSync (which can cause tearing); it does not change game physics. Benchmark presets never change saved settings.
The test builds a fixed citadel scene in memory, warms the renderer, and
measures 240 frames. It runs the real guard simulation and renderer. It
never loads or writes a campaign. The measurement waits for rendering to finish,
but doesn't include display presentation, player input or terrain streaming
during travel. Only the guard update and rendering of the scene are measured.

Use the same renderer, resolution scale and graphics preset for comparisons.
The 120 FPS limit is **8.333 ms per frame**. Compare p95/p99 frame times and
the number of frames inside that budget, not just mean FPS. The NPC p95 shows
the share spent on guard simulation; the guard submission count verifies the
scene actually drew guards. A headless software run proves the diagnostic works,
not what the laptop or graphics card can sustain.
