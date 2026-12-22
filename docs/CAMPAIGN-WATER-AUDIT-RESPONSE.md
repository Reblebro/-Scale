# Campaign water audit response

Base: `70a991c612ce770f731e1e09968136b416ebb0e2` (draft field-journal
branch; NOT the stable release).

## Findings resolved

- **Campaign water appearance:** the ordinary wave bands remain in world
  units; bounded capillary slope bands follow the player's scale octave.
  Each band is phase-continuous at the octave boundary, uses body-relative
  fragment derivatives to suppress undersampled waves, and has a capped
  temporal frequency (4/6 Hz). Detail Off disables the added bands.
- **Shallow bed color:** conservative full-cell water and solid-bed samples
  encode a shared corner proximity signal on the existing open surface
  mesh, without another render target or draw pass. Unknown, edited, or
  partially filled columns do not claim depth; distant proxy and fine
  edited shore geometry still need a dedicated depth representation.
  This is a tint, not refraction, transparency, or accurate bathymetry.
- **Night reflections:** existing bounded point-light data produces warm
  specular response on horizontal water at dusk/night. Daytime avoids
  the light loop. Underwater surface transmission remains separate from
  shore foam; it is not physical projected caustics.
- **Campaign currents:** bounded seeded curl eddies add circulation to the
  ambient horizontal field. They are analytic, not obstacle-resolved or a
  simulation of the Leviathan solver.
- **Shore exit:** the claimed unreachable climb did not reproduce when
  immersion is measured relative to body size, rather than holding the
  same absolute submerged position across size tiers. Native world
  collision checks now exercise all nine field tiers, including surfacing
  onto a sea-level bank, blocked deep-water approach, and tall cliff.
  Do not increase climb distance merely to satisfy the audit's assumed
  geometry.
- **Leviathan:** the fixed-mask pressure operator now cancels opposing
  solid faces per cell and per body axis before summing pressure. This
  removes a reproducible erroneous impulse on an extremely light body
  between opposing walls. The proposed diagonal Jacobi PCG was evaluated
  against the actual operator: 79/90 synthetic cases accepted vs 90/90
  for the existing unpreconditioned CG. It is not enabled. The corrected
  cancellation retains all 90 accepted cases and their iteration counts.
  Separate lab tests enforce exact opposing-wall impulse cancellation,
  high-speed/light-body acceptance and transactional rejection.
- **Fence pacing:** instrument actual wait time, creation failures, timeouts,
  and fallback drains in the optional HORIZON profiler. Do not remove
  safety synchronization based on a hypothetical stall. Disabled DoF/AO
  already early-out and motion blur remains disabled. The native shared
  water cut-cell/transport integration contract remains unchanged.

## Measurements and reproducible checks

`tests/shore-waterline-render.cpp` uses real GL rendering and asserts
exact open/tagged zero-strength seam and underwater parity, shallow tint,
point-lamp highlights, visible capillaries at 0.25, 0.0625 and 1/1024 body
scale, octave continuity, and bounded 120 Hz temporal pixel changes.

`tests/water-frame-profile.cpp` is Linux GL queue instrumentation, not a
gameplay FPS promise. Example:

```sh
c++ -std=c++20 -O2 -Isrc tests/water-frame-profile.cpp src/render.cpp \
  -Wl,--wrap=SDL_GL_GetProcAddress -Wl,-l:libSDL2-2.0.so.0 -o /tmp/water-profile
SDL_VIDEODRIVER=x11 /tmp/water-profile 100
SDL_VIDEODRIVER=x11 /tmp/water-profile 75
```

On the ThinkPad's actual Mesa Intel UHD 620 hardware, 1920x1080 output,
hidden X11 window, vsync off, 20 warm-up and 300 measured frames per body
size: final renderer produced 235/203 completed FPS at native scale
(normal/1:16) and 233/217 at 75% internal resolution. The respective p95
frame times were 5.28/5.07 and 5.44/4.81 ms. Each interval recorded 300
fence waits with ~2.2–2.7 ms **total**, zero timeout, failure, or fallback
drain. Earlier runs under different concurrent load varied materially
and the enhanced visuals incurred measurable GPU cost relative to the
parent. These are isolated surface results, not proof of 120 FPS in a
full world, on all graphics drivers, or at 4K. No sync removal or
unmeasured FPS claims.

Run the existing `--campaign-swim-test`, `--campaign-sub-test`, native
seeded `--verify-world-threads`, and the coupled-solid and campaign water
polish C++ fixtures. CI now runs the latter two fixtures on both Windows
and Linux; ordinary release gating and existing draft status remain.
