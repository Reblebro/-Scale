#pragma once
#include "math.hpp"
#include <algorithm>
#include <cstdint>

// A bounded horizontal velocity field for the campaign, in world metres/sec.
// This is an ambient current, not the separate Leviathan fluid solver. Each
// band travels perpendicular to its spatial gradient (in-plane divergence 0).
namespace campaign_water {
inline constexpr double MaxSpeed=.52;
struct Still { Vec operator()(Vec) const { return {}; } };
inline bool finite(Vec p){
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);
}
inline Vec bounded(Vec flow){
    if(!std::isfinite(flow.x)||!std::isfinite(flow.z))return {};
    flow.y=0.;
    const double scale=std::max(std::abs(flow.x),std::abs(flow.z));
    if(scale<=MaxSpeed && std::hypot(flow.x,flow.z)<=MaxSpeed)return flow;
    // Normalize before the hypot: two individually valid coordinates can
    // still overflow the magnitude and erase all directional information.
    const Vec direction=flow/scale;
    return direction*(MaxSpeed/std::hypot(direction.x,direction.z));
}
inline Vec current(Vec position,std::uint64_t seed){
    if(!finite(position))return {};
    const double p1=2.*Pi*double(seed&0xffffu)/65536.;
    const double p2=2.*Pi*double((seed>>16)&0xffffu)/65536.;
    const double p3=2.*Pi*double((seed>>32)&0xffffu)/65536.;
    const double x=position.x,z=position.z;
    const double a=.23*std::sin(z*.041+p1);
    const double b=.16*std::cos(x*.057+p2);
    const double c=.13*std::sin((x+z)*.026+p3);
    const double depth=std::clamp((25.-position.y)/15.,0.,1.);
    const double strength=1.-.52*depth*depth*(3.-2.*depth);
    return bounded(Vec{a+c*.7071067811865476,0,b-c*.7071067811865476}*strength);
}
}
