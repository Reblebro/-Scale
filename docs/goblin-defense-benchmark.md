# Goblin defense frame budget

Use a native desktop build with the game's world assets. This is a disposable,
seeded citadel scenario; it does not load or write campaign progress.

```sh
./scale-frontier --no-save --benchmark-goblin-defense --render-scale 75
./scale-frontier --no-save --benchmark-goblins --render-scale 75
```

Use `scale-frontier.exe` in PowerShell on Windows. Note the GPU, graphics
preset, render scale, and driver for each run. To reproduce a Linux software
smoke run, set `SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy
LIBGL_ALWAYS_SOFTWARE=1` and add `--software`. Software results are not GPU
performance predictions.

The defense case places the Witness in real terrain on a visible approach and
simulates the completed alarm. Its measured frames must include at least 60
with a submitted guard whose brace state is at least half raised. It does not
replace the native occlusion, neutral-visitor, and recovery checks in
`--verify-goblin-ai`. The patrol case measures a different camera position and
encounter; subtracting its times does not isolate the cost of bracing.

The 240 measured frames follow 60 warm-up frames, at a 120 Hz simulation step.
The frame budget is 8.333 ms. The report splits NPC update, draw submission
(including any synchronous driver work), and the explicit wait for rendering
to finish. These are CPU wall-clock percentiles, not GPU timer queries, and
independent percentiles should not be added. This is not a full gameplay or
display/presentation performance benchmark.
