# Quest 2 Lab 5: profiling frame stalls

The native lab logs a `VR_TIMING` summary for every 180 completed OpenXR
frame calls. Use on-device Logcat with the `ScaleQuest` tag.

- `submitted`, `runtime_skip`, `invalid_views`, and `image_wait` separate
  complete stereo submissions from the three reasons the app didn't draw.
- `submit_wall_*_ms` measures wall time from after `xrWaitFrame` through
  `xrEndFrame` on submitted frames. It includes image waits, but excludes
  frame pacing in `xrWaitFrame` and the later save enqueue. It is not CPU
  utilization. `submit_over_budget` compares each measurement with that
  frame's own positive predicted period, not the final period in the log.
- `stereo_gpu_*_ms` is sampled GLES eye rendering, not compositor time or
  whole-frame GPU utilization. Values are meaningful only when
  `gpu_samples` is nonzero. Timing is optional and requires advertised
  `GL_EXT_disjoint_timer_query`, the necessary entry points, and a working
  time-elapsed counter. The app samples every fourth stereo draw. Four
  slots bound pending work; a busy slot never waits, and disjoint or stale
  readings on focus loss are ignored.

- `terrain_dirty_entries` counts the previous per-cell updates, including
  repeated cell IDs. `terrain_uploads` counts the merged GL calls. Only
  adjacent dirty cells are batched, so unchanged cells aren't uploaded. A
  single interior terrain edit changes four cells in two span uploads;
  geometry, collision, structures, and initial mesh allocation are unchanged.

The log counts work done by the app. It cannot measure displayed FPS,
compositor reprojection, or sustained thermal performance. Confirm these
on a physical Quest 2. No quality, gameplay, save-format, or refresh-rate
changes.

[Khronos timer-query specification](https://registry.khronos.org/OpenGL/extensions/EXT/EXT_disjoint_timer_query.txt)
