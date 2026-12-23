# Overnight world-depth review

Base is the verified seven-phase candidate (hosted `63ba482`), not main or a published update. All changes remain presentation-only unless explicitly identified as optional gameplay additions. Release feeds and existing save/voxel/roof authority are unchanged.

## Phase 1: thin foliage and amber subsurface response

Both OpenGL 3.3 and native SM5 HLSL use one literal scalar optical function from `thin-material-scatter.hpp`: wrap diffuse at the terminator, thickness attenuation over an angle-dependent optical path, and view-dependent backlighting. Leaf, fern, grass/straw tags and two-sided geometry admit the response, with thinner outer sprigs; opaque soil/wood are excluded. Amber masonry and tagged altar sap facets use a distinct warm attenuation profile. Actual sun, trail/field lamps, sap emitters and roof crack pools drive the lighting. No post-process bloom masquerades as scattering, no added geometry or collision changes, and Low retains the previous path. Thickness is an authored reflectance-derived proxy: not a measured volumetric BSSRDF or ray-traced transmission.

Regression controls exercise 68,921 finite bounded scalar samples, the real GL foliage backlighting and old exact Low fractal-material controls. Native GL A/B fixtures draw actual tree mesh, fern fronds, amber material and altar crystals through the unchanged render entry point; their accepted draw packets are byte-identical across the shader-only changes. Native D3D12 WARP replays consume those same packets. Distinguish these authored fixtures from in-world captures and software renderer results from physical RTX measurements.
