# Campaign underwater optics and Scout instrumentation

This is presentation, not bathymetry, pressure simulation, or new terrain.
The renderer samples the actual camera medium using the campaign's water
query. For a loaded coastal column with verified water immediately below
the sea plane, observer depth below that plane chooses the scattering and
extinction coefficients. Enclosed/unknown water receives a neutral profile.
The transition is continuous from bright shallow turquoise toward dark blue
with a violet bias. Unobstructed depth band availability still depends on
the existing world.

A shared OpenGL 3.3 helper applies per-channel Beer–Lambert transmission
using the eye-to-fragment distance (attenuation red > green > blue), adds
the remaining medium radiance, and converges to the same clear color at
the finite fog horizon. Above-water reflections, shadow paths and save
formats are unchanged. This is a homogeneous optical approximation within
each view, not volumetric ray marching.

Lantern Gardens contribute gently pulsed colored spill to nearby seabed
through spare existing light slots. A scale-relative grid provides stable,
bounded marine snow (one batch shared with existing bubbles; at most
18 flecks; detail Standard or higher). Camera light makes the nearest
flecks more visible. Snow's center must be in actual water; no terrain
queries are used to change things, request streaming or force water.
Scout reads actual hull depth below the sea datum, heading and speed,
and has a smoothed waterborne hull tone based on actual motion. Neither
the visuals nor mixer write navigation state or save data.

## Checks

- `tests/ocean-optics-test.cpp`: continuous depth response; spectral
  transmission vs. distance; cell-contained, periodic nine-tier snow;
  bounded hull audio attack/release and dry bypass.
- `tests/ocean-optics-render.cpp`: actual OpenGL normal/deep-water captures,
  distance attenuation and clear-color continuity at the render horizon.
- `tests/campaign-water-polish-test.cpp` and
  `tests/campaign-water-sensory-test.cpp`: existing movement, current,
  Scout and nine-tier cue parity.
- `--verify-world-threads` and `--campaign-sub-play-test`: native
  acceptance on a clean test profile with the known-digest packaged rows.
