# Desktop render command packet

The packet is a proof/consumer seam, not a change of renderer. It records
the OpenGL desktop renderer's **accepted submissions**, not replayed game
events or a synthetic scene. Ordinary play uses no command recorder or
retained mesh payload. It does not alter graphics preferences, saves,
simulation, frame submission order, or existing visibility decisions.

## Live boundary

On the desktop render thread, create a `renderpacket::RetainGeometry`
scope before constructing game assets or uploading any proof mesh. Attach a
caller-owned `renderpacket::Recorder` to the Renderer between frames;
detach before destroying it. Ordinary OpenGL does not request that scope.
The scope is thread-local, nestable, and independent of requesting a frame:
it retains CPU data for bootstrap and inter-frame uploads too.

After `finishHud()`, `Renderer::lastRecordedFrame()` and
`Recorder::frame()` borrow the last sealed frame; do not keep a borrowed
pointer over a later finish. `Recorder::take()` transfers ownership.
`renderpacket::Consumer::submit()` consumes this portable packet without a
GL handle. Finishing the next frame replaces the last one. A mesh re-upload,
clear, or move cannot mutate a submitted geometry revision. For same-count
indexed reuploads, the packet reports the already installed indices, just
as GL uses, not unsubmitted replacement index values.

An unretained resident mesh is counted in `missingGeometry`, never silently
replaced. A canopy `Reuse` identifies the pass location, projection and
revision; `requiresCachedCanopy` is a dependency, not proof of depth
contents. A consumer must fail if it needs a cached shadow it did not build.
`complete` means *the submission list was sealed*, not every GPU resource
or pipeline exists in a new backend. Do not publish a packet as a self-
contained replay if these dependencies are unresolved. Retention copies
CPU data intentionally in proof mode and is not enabled by default.

## Parity inventory

| Pass | Captured from the actual GL route | Not claimed by Phase 2 |
| --- | --- | --- |
| Scene | Exact View basis, near/far/FOV, double origin/pose, fog override, lamps/weather/water/ground-contact inputs, actual accepted cut and culling draw, original packed normal/UV/material tags, exact streaming/indexed topology, per-draw depth/cull/alpha state | HLSL world/actor/leaf/material shaders, upload of atlas/geology texels or a DirectX pixel match |
| Sky | Ordered draw and pass depth state, View sky/camera/celestial/weather inputs | GLSL sky port, atmosphere and texture parity |
| Canopy / creature | Begin, ordered real casters, exact pose and light projection, End; canopy cache reuse identified explicitly | Existing cached depth texels or native DirectX shadow shading |
| Post | Whether GL actually composites; target/output dimensions, resolve/sample count, effective AA/settings, log-depth selector | DirectX resolve, tone/FX parity, shader ports |
| HUD | Terminal, packed native-pixel triangles in submission order with font/material selector and alpha | Font/menu atlas bytes, shader parity |
| Depth | Draw flags, existing origin/cut data and view log-depth selector | Shader-level DX depth/precision equivalence |

No GL object IDs, file paths, app telemetry, or save state are carried by
the neutral packet. Phase-3 assets and backend-specific pipeline work must
make their own missing-resource decisions. Initial cull/compare are queried
only when recording since those states survive `start()`; later state is
tracked through actual Renderer state transitions.

The fixture runs normal and recorded frames through the same actual OpenGL
3.3 renderer and compares their framebuffer bytes. It also checks clipped
or rejected submissions, post/HUD ordering, streamed snapshot lifetime,
same-count indexed topology, and actual shadow begin/end/cache passes. It
does not render a DirectX backend on Linux.
