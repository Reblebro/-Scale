# Shore wash

The seeded coast has small moving foam lines where the ocean touches a sand
bank or rock. This is a visual layer only: swimming, currents, buoyancy, and
the authoritative water volumes are unchanged.

The near terrain mesher tags only exposed sea-plane water surfaces. It
samples the four columns touching each corner once per chunk build and
joins the same contact value across chunk edges, then returns to the existing
greedy mesh for open water. Dry holes do not create foam. Fine edits still
use the exact mesh, and distant proxy water is unchanged.

The OpenGL shader shades that contact band with the existing continuous water
phases. It softens fine foam at distance and in low light, skips foam from
below the surface, and doesn't need an extra render pass or texture. It is
not wave displacement, surf physics, or an FPS benchmark.

- The native Field Journal fixture visits the real seeded coast and captures
  `field-journal.ppm.shore-waterline.ppm`.
- The standalone test in `tests/shore-waterline-render.cpp` compares tagged
  water with the plain shader at the same camera/time. It checks seam and
  underwater pixel parity plus the clipped logarithmic-depth path.
