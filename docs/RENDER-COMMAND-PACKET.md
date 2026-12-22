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
| HUD | Terminal, packed native-pixel triangles in submission order with font/material selector and alpha | DirectX PSOs, blending, raster equivalence |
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

## Replay HUD resources (Phase 3)

Proof retains the actual `font.gray` (256 × 180) and `menu.gray` (384 ×
204) R8 bytes at the render bootstrap upload. A HudPass shares that immutable
atlas pair across frames; ordinary startup still does not allocate a retained
copy. Attach the proof retention scope **before constructing the Renderer**
as well as before constructing the game, otherwise the archive honestly
reports the HUD as omitted.

The little-endian `SCDXRP03` archive retains the v2 scene header and draw
layout, then appends a u32 vertex count. Zero means no HUD payload. A nonzero
count is followed by tightly packed 36-byte native-pixel vertices in submission
order and the two fixed-dimension R8 atlas payloads, glyph first. The reader
validates exact overall byte counts before allocating scene or HUD arrays,
checks the HUD count ceiling and triangle grouping, then validates coordinates,
UV, tint, and uniform per-triangle selector. v1 and v2 remain readable with an
absent HUD payload. No text or external font paths are required for replay.

`dx-hud.hpp` supplies the shared DX input layout, output-pixel constants, and
HLSL entrypoints for all four real HUD selectors (solid ink, game text, menu
text, vellum). A native backend still has to upload both atlases, bind the
linear-clamp sampler and straight-alpha PSO, and submit the pass after any
offscreen composite/resolve. Archive retention and native GL proof do not by
themselves prove a DX overlay.

## CPU-only campaign submissions

`Renderer(renderpacket::PacketOnly, assets, optionalTargetCaps)` constructs
an owned recorder and a thread-local CPU mesh upload scope. Construct the
Game after the Renderer and destroy the Game first; never run a parallel
OpenGL renderer's mesh uploads on the same thread inside that scope. Mesh
objects retain logical geometry, exact indices, and local culling bounds,
with all three GL object names left zero. The constructor reads the same
real HUD data from disk but does not call SDL or look up a GL procedure.

The regular Game draw methods use the same frustum, cut decisions and
pass order to create a sealed packet available via `lastRecordedFrame()`.
Requested caps feed the common target policy, so size/sample results are
plans, not allocation/presentation observations. Both shadow pass queues
are represented as planned commands and reuse can depend on a prior
packet's shadow revision; none are evidence of rendered depth. North's
GL-only procedural texture remains a recorded font fallback in this mode.
Settling has no device work, and asking for a screenshot fails explicitly.

The Linux campaign fixture uses genuine seeded world assets with no SDL
initialization, no display server, no GL context, and aborts if either a
GL context creation or a GL procedure lookup is attempted. It writes a
portable replay and receipt only in its evidence folder. Native DirectX
execution, shader ports, and visual parity are separate gates.
