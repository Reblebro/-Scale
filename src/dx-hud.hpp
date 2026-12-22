#pragma once
// Native DX11/DX12 overlay recipe. Packed coordinates are output pixels,
// not render-target texels; preserve premultiplied state as NOT applicable
// here (source RGB is straight alpha, matching GL).
#include "render-command-packet.hpp"
#include <cstddef>
#include <type_traits>

namespace dxhud {
using Vertex=renderpacket::HudVertex;
using Atlases=renderpacket::HudAtlases;
static_assert(sizeof(Vertex)==36&&std::is_standard_layout_v<Vertex>&&std::is_trivially_copyable_v<Vertex>);
#if defined(__clang__)
static_assert(__builtin_offsetof(Vertex,x)==0&&__builtin_offsetof(Vertex,u)==8&&__builtin_offsetof(Vertex,r)==16&&__builtin_offsetof(Vertex,font)==32);
#else
static_assert(offsetof(Vertex,x)==0&&offsetof(Vertex,u)==8&&offsetof(Vertex,r)==16&&offsetof(Vertex,font)==32);
#endif
inline constexpr unsigned MaxVertices=600'000;
struct Batch {
    std::vector<Vertex> triangles;
    std::shared_ptr<const Atlases> atlases;
};
struct alignas(16) Constants {
    float outputWidth{},outputHeight{};
    float pad[2]{};
};
#if defined(__clang__)
static_assert(sizeof(Constants)==16&&__builtin_offsetof(Constants,outputHeight)==4);
#else
static_assert(sizeof(Constants)==16&&offsetof(Constants,outputHeight)==4);
#endif
// Input semantics POSITION.xy / TEXCOORD0.xy / COLOR0.rgba / TEXCOORD1.x.
// Bind two R8_UNORM atlas SRVs to t0/t1; row 0 is the FIRST archived row
// (same increasing-v addressing used to upload the original GL texture).
// Use linear clamp sampler s0. Draw last into output-size target after post
// with depth/stencil disabled, no culling, straight-alpha blend including
// GL's alpha factors, and triangle-list topology. Frame packet preserves
// original order and does not require half-texel or UV flips.
inline constexpr char Hlsl[]=R"hlsl(
cbuffer HudConstants : register(b0) { float2 outputSize; float2 pad; };
Texture2D<float> glyphAtlas : register(t0);
Texture2D<float> menuAtlas : register(t1);
SamplerState coverageSampler : register(s0);
struct HudIn { float2 position : POSITION; float2 tex : TEXCOORD0; float4 tint : COLOR0; float selector : TEXCOORD1; };
struct HudOut { float4 position : SV_POSITION; float2 tex : TEXCOORD0; float4 tint : COLOR0; float selector : TEXCOORD1; };
HudOut hudVS(HudIn v) {
    HudOut o;
    o.position=float4(v.position.x/outputSize.x*2.-1.,1.-v.position.y/outputSize.y*2.,.5,1.);
    o.tex=v.tex;o.tint=v.tint;o.selector=v.selector;return o;
}
float hashHud(float2 p) { return frac(sin(dot(p,float2(42.13,117.73)))*43758.53); }
float cloudHud(float2 p) {
    float2 t=floor(p),f=frac(p),c=f*f*(3.-2.*f);
    return lerp(lerp(hashHud(t),hashHud(t+float2(1,0)),c.x),
        lerp(hashHud(t+float2(0,1)),hashHud(t+1.),c.x),c.y);
}
float4 hudPS(HudOut o) : SV_TARGET {
    if(o.selector>2.5) {
        float2 edge=min(o.tex,1.-o.tex);
        float border=smoothstep(.005,.12,min(edge.x,edge.y));
        float tone=.77+border*.12+cloudHud(o.tex*7.)*.075+cloudHud(o.tex*19.)*.035+
            cloudHud(o.tex*float2(250,770))*.025;
        return float4(o.tint.rgb*tone,o.tint.a);
    }
    float cover=o.selector>1.5?menuAtlas.Sample(coverageSampler,o.tex):
        o.selector>.5?glyphAtlas.Sample(coverageSampler,o.tex):1.;
    return float4(o.tint.rgb,o.tint.a*cover);
}
)hlsl";
}
