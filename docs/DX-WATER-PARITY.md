# DirectX captured water inputs

The ordinary OpenGL world and DX replay now share `waterframe::capture` for
camera-relative wave phases. Keep the neutral View and graphics detail as
the source of truth: wave phase is reduced in double before upload; the
six organic bands (and their three domain shears) use actual captured
weather drift; the three simpler bands retain the same low-quality
weights and capillary waves use both interpolated, frequency-capped
octaves. The 1200-second phase period and original coast eligibility
are unchanged. The weather rows contain the actual mist density, eye
height, horizon travel, cloud cover and advected XY / solar terms.
It is not a new physical water surface, wake, reflection or collision.

SCDXRP07 preserves the existing v5 scene/field/HUD layout, then stores the
v6 shadow payload length (zero permitted in v7), any validated shadow bytes,
and ten water float4 rows. A v7 replay may contain no shadow descriptors.
Older v1–v6 data stays readable and continues its original unproven water
fallback when exact inputs were not captured. Sources record water rows
when water, coastal optics or active weather need them. The extra 160 bytes
fit the preexisting alignment tail of the 768-byte replay frame CBV; the
base 256-byte prefix and DX11 layout are unchanged.

In the native DX12 pixel path, exact captured inputs gate the new surface
shader. It reproduces the tagged shallow-bed hint and shore-only filigree,
Fresnel and daytime glint, the captured lunar color/direction,
and actual signed lamp positions/ranges/tint for dusk specular. The
ordinary source mist slab is shared with the sky and advects along the
same captured phases. Geometrically marked internal -64 water faces are
discarded only underwater in Ultra surface quality; other faces retain
the underwater angular window and Beer–Lambert column transmission.
Projected caustics only reach coastal receiver-tagged non-wood/non-leaf
geometry inside the source depth and solar ranges; they use real surface
derivatives, exact sun tilt and the same captured wave field. When native
shadow inputs are available the projected light honors their visibility.

The CPU source/archives and assembled HLSL shader compile are independent
evidence, not a Windows framebuffer comparison. Exact source-surface and
water-column features do not imply screen-space reflected scenery, fluid
motion, or full atmospheric/shadow-tinted volumetric equivalence. The
water fog path uses the shared density slab and its solar tint; additional
canopy shafts remain part of the separate atmospheric receiver path.
