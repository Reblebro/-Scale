# Overnight world-depth review

Base is the verified seven-phase candidate (hosted `63ba482`), not main or a published update. All changes remain presentation-only unless explicitly identified as optional gameplay additions. Release feeds and existing save/voxel/roof authority are unchanged.

## Phase 1: thin foliage and amber subsurface response

Both OpenGL 3.3 and native SM5 HLSL use one literal scalar optical function from `thin-material-scatter.hpp`: wrap diffuse at the terminator, thickness attenuation over an angle-dependent optical path, and view-dependent backlighting. Leaf, fern, grass/straw tags and two-sided geometry admit the response, with thinner outer sprigs; opaque soil/wood are excluded. Amber masonry and tagged altar sap facets use a distinct warm attenuation profile. Actual sun, trail/field lamps, sap emitters and roof crack pools drive the lighting. No post-process bloom masquerades as scattering, no added geometry or collision changes, and Low retains the previous path. Thickness is an authored reflectance-derived proxy: not a measured volumetric BSSRDF or ray-traced transmission.

Regression controls exercise 68,921 finite bounded scalar samples, the real GL foliage backlighting and old exact Low fractal-material controls. Native GL A/B fixtures draw actual tree mesh, fern fronds, amber material and altar crystals through the unchanged render entry point; their accepted draw packets are byte-identical across the shader-only changes. Native D3D12 WARP replays consume those same packets. Distinguish these authored fixtures from in-world captures and software renderer results from physical RTX measurements.

## Phase 2: tilted granite and feathered coastal surf

The macro host material now uses an integer world-space bedding normal (6,13,-3), roughly 27 degrees from horizontal, intersected by two imperfect, nearly vertical joint fields. Fractures interrupt bedding bands rather than wrapping the boulder into concentric rings. The same filtered fields drive weathering and moss in GL and SM5. Geometry, owner IDs and Low render remain exact.

Connected natural shore taper geometry keeps its existing surface and collision; only the UV contact signal is feathered over a bounded shallow bank distance. Asymmetric capillary crests and two independent foam fields soften the optical boundary against a depth-dependent bank tint and reduce reflective contribution near the shore. This is an opaque water material's optical coverage approximation, not an actual transparent blend; the dry world, submerged collision and deep water are unchanged.

Native GL macro-host and shore fixture controls passed, including original vertices/IDs, byte-identical Low rock and zero-contact seam, depth and caustics controls. The matched weathered boulder and feathered surf fixtures have normalized mean absolute RGB differences 0.004690 and 0.003383 respectively. World captures and exact native SM5 replay verification are separately recorded.
