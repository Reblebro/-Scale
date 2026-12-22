# Close-up forest geometry and readable height HUD

Base: draft PR #259, exact remote commit `322a7c6dfac3c728f87800522e6a2d0f434ac29e`. No release or world save changes.

## Geometry diagnosis
Two independent real game captures isolate the horizontal root collar. Rendering the same tree with only canopy self-shadow disabled did not erase the shelf. Rendering constant bark pigment and disabling its derivative-based normal relief likewise exposed the same straight edge and triangular facets. This is not primarily a UV seam or shadow-map artifact.

High and Ultra now relax the near-ground continuous pure-timber dual vertices against face-connected neighbors, blending their normals with a bounded (0.28 m maximum) corner displacement, and subdivide root faces along symmetric curved edges (0.16 m maximum edge correction). Shared world-space stencil halos keep both positions and normals identical across tile boundaries. The original voxel matter, edited cuts, root supports, and roof/collision queries remain authoritative. Low and Standard keep their original streams. The CPU collar fixture passes 452 → 1,718 owned triangles, split-tile identity, bounded mining and 679 connected natural trees.

## Leaf cards and grass
High keeps the previous leaf stream; Ultra is an explicitly separate, adjustable Foliage density level. Ultra erodes one exposed cell from the *visual* opaque leaf core and replaces exterior surfaces with deterministic crossed/folded card clusters, retaining broad openings. The selected canopy geometry and cards cast shadows, with tier and near-tip membership in the cache key. One cached rich variant per chunk and the existing rebuild budget remain in use. When a user changes quality, the base shell is drawn until the exact new visual mesh is available. No changes to editable leaf matter or collision.

The Ultra CPU fixture has 354 newly exposed timber rays. The High canopy-only stream independently matched the preceding commit byte-for-byte; the combined root changes intentionally modify its near-ground timber.

High/Ultra grasses now have 2–4 cm wide blades, tapering to less than half that width at the knee. Each root samples its own supported roof facet and embeds 3.6 cm along that normal. Darker stem pigment helps the base meet the soil. A missing or changed neighbor falls back to a supported tuft anchor rather than floating. The repeated narrow blades still use four triangles each; per-tile budgets, deterministic placement, wet exclusion and trail clearance are preserved.

## HUD and verification
The height text sits on a small translucent dark-teal field badge. It keeps the same native-resolution text and position, with no extra settings or overlays. The actual native renderer fixture passed 134/137 bright glyph pixels in dark/bright scenes, respectively; measured bright backing RGB 29/33/35, conservative opaque-glyph luminance contrast above 9:1. Added a new image validation gate to all twelve real 1280x720 art captures, checking both dark plate and bright text; the existing known night-crust gate remains.

The previous Windows art run (51094245910) compiled and passed earlier gameplay, immersion, and 4K capture gates, but timed out at the twelve-scene art matrix. No installed-update test result was produced on that runner. The art-only warmup now draws at smaller framebuffers with the same number of streaming rounds, and still takes two full native 1280x720 frames at each preset. Windows retains stdout/stderr on timeout, prints each completed frame, and has a bounded eight-minute art-only timeout on its software-rendered runner. No image proof or gameplay checks are skipped.
