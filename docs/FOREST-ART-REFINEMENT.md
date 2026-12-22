# !Scale generated-world art refinement

Starting point: draft commit `75ab728acf264b15c28e17aa830ac8c03e85b0fa`
(the full Linux/Windows 4K and installed update/rollback gate passed in
run 51083778898). No release flags, versions, updater, player installs,
or original saves changed.

## Actual art (not a synthetic comparison scene)

The previous resolution comparison was a standalone renderer fixture with
simplified geometry. The new art matrix instead captures the real seeded
campaign: matching camera positions, exposure, weather time, and three
picture presets; the separate native menu capture proves allocations and
highlight states. Each 1280x720 art frame comes from the shipped renderer
and actual procedural terrain, not generated concept art.

The optical and visual changes are intentionally bounded:

- High/Ultra use an independent mesh of real, two-sided overlapping
  foliage fans and alternating folded leaf shoots. These break the close
  and middle-distance silhouette without changing the authoritative voxel
  shell, collision, generation seed, or Low/Standard mesh. New rich
  detail shares the existing per-frame mesh rebuild limit. The bark
  shader adds derivative-faded split bark pigment/normal relief at the
  highest surface detail. Root accents are short, connected, tapered
  ribs over verified actual ground. Taller provisional triangles
  looked like spikes and were replaced after inspecting native images.
  Changed terrain support invalidates cached rich skirts.
- Actual trail props have darker cast iron frame/cap, brass fasteners,
  seated chain links, smoked glazing lips, reflection details and a
  separate visible two-tone flame. High/Ultra add a genuine depth-tested,
  front-facing alpha-blended glass pass after the opaque scene and sky.
  Nearby glass batches are ordered far-to-near; front panes retain the
  wick and do not write scene depth. Low retains open glazing geometry
  without the extra transparent draw. This is tinted alpha glass, not
  ray-traced refraction. The existing bounded warm light follows the
  seeded wick with subtle stable-position flicker; it does not allocate
  additional light slots or change trail anchors.
- High/Ultra add deterministic 1 m candidate spacing (High checkerboard,
  Ultra all cells), broad varied tufts, wildflowers, pebbles and root
  litter. High placements are a deterministic subset of Ultra.
  A candidate emits at most 51 vertices; the additive per-tile cap is
  26,112 High and 52,224 Ultra. The enhanced draw uses the existing
  ground-cover chunk submission and rebuild queue, with 33 m/42 m
  admission; no enhanced mesh generation on Low or PACE. The original
  sparse ferns/shrubs remain unchanged there. Moderately sloped dry
  ground is eligible, and the curved trail verge favors grass rather
  than obstacles: exact emitted vertices are checked near the walking
  line. Wet, edited, obstructed or unsupported sites are excluded.
- Graphics now owns its modal HUD layer (the old gameplay size readout
  caused the clipped orange "1"). Buttons match actual preset-owned
  values, not just the last clicked button. A manual quality override
  clears the indicator. Picture presets preserve display pacing, FOV
  and rendering API; PACE 120 stops matching when its own FPS/VSync
  settings change.

## Verification

- Independent CPU mesh witness: Low tree shell/sprig bytes unchanged
  even when enhanced mesh generation is enabled, split-tile topology
  matches, 1,272 additional folded leaf triangles and 96 low root-rib
  triangles in the controlled test tree; unsupported skirts absent;
  679 generated connected trees and actual mining regression passed.
- Intel native foliage fixture rendered the real single two-sided
  mesh and verified 19,392 to 9,696 legacy sprig vertices without changing
  the comparison image; 1,360 extra triangles in the High tree fixture.
- Real lantern geometry witness tested three azimuths on Intel and
  offscreen Mesa: true blended glass changed approximately 79/166/84
  pixels on Intel, while 12/23/15 wick pixels remained visible and the
  warm ground response remained measurable. The original seeded post
  survives base excavation, deep undermining and ground restoration.
- Dense controlled ground fixture: 494 High sites / 16,482 vertices;
  993 Ultra sites / 33,624 vertices; stable shared placement,
  no submerged groundcover. Original Low/PACE layer unchanged.
- Actual native 1080p Graphics menu passed all Low/High/Ultra highlights,
  a 190% custom override with no stale active pill, actual 3840x2160
  Ultra allocation with four MSAA samples, and native output/HUD.
  The ordinary game menu path also exercised PACE 120, VSync override,
  keyboard and mouse navigation, and generated day/night trail imagery.
- Final graphics fixture validated real color/depth attachments, FBO
  completeness and GL errors across the standard, low and supersampled
  paths. Full Python suite 292 checks. Native world model and optional
  campaign stories/save receipts passed in the isolated test profile.
- The new Windows/Linux workflow retains real art/ground/preset proof
  screen captures, exercises the relevant CPU/GL checks and the existing
  exact packaged gameplay, update, restart, and executable rollback gates.
  Cross-platform claims require the current exact hosted run to finish.
  There is no claim of RTX speed, 120 FPS, or commercial AAA visual parity.

Final verge refinement: the winding-path fixture found 1,768 High and
3,434 Ultra verge vertices without any vertex entering the walking line.
The real 33 m tile-neighborhood proof measured 8,766 sparse, 33,798 High,
and 60,189 Ultra buffered ground vertices (3.86x and 6.87x sparse).
These are geometry counts, not GPU timings. The final actual 12-frame
art matrix passed: all three quality levels are distinct at each camera,
with no leaked fixture marker. Matched pre/post canopy Low is byte-exact;
High and Ultra each changed. The pre/post lantern light and opaque prop
change intentionally appears at all tiers; the new blended panes remain
High/Ultra-only. Final 1080p menu screenshots verified active Low,
High and Ultra pills and no active pill after the custom scale override.
The compiled source with final verge tuning passed all 292 Python tests;
the native story/save acceptance was run on the integrated source before
the last decorative-only verge tuning, and the final hosted workflow
will repeat it on the exact new commit.
