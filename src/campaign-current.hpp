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
inline Vec boundedHorizontal(Vec flow,double cap){
    if(!std::isfinite(flow.x)||!std::isfinite(flow.z))return {};
    flow.y=0.;
    const double scale=std::max(std::abs(flow.x),std::abs(flow.z));
    if(scale<=cap && std::hypot(flow.x,flow.z)<=cap)return flow;
    // Normalize before the hypot: two individually valid coordinates can
    // still overflow the magnitude and erase all directional information.
    const Vec direction=flow/scale;
    return direction*(cap/std::hypot(direction.x,direction.z));
}
inline Vec bounded(Vec flow){return boundedHorizontal(flow,MaxSpeed);}
// Current, swimming and scout movement need an uninterrupted water path.
// Sample more finely than the 1/64 m tier-three cells within the bounded
// movement budget, then refine the first detected wet/dry crossing.
struct WaterPrefix { double wetDistance{},dryDistance{};bool complete{}; };
template<class Accept>
WaterPrefix waterPrefix(Vec from,int axis,double amount,const Accept& accept){
    if(!std::isfinite(amount)||!finite(from)||axis<0||axis>2)return {};
    if(amount==0.)return {0.,0.,true};
    const int segments=std::max(1,int(std::ceil(std::min(64.,std::abs(amount)/.012))));
    auto at=[&](double t){
        Vec p=from;p[axis]+=amount*t;
        return accept(p);
    };
    double previous=0.;
    for(int i=1;i<=segments;++i){
        const double t=double(i)/segments;
        if(at(t)){previous=t;continue;}
        double low=previous,high=t;
        for(int j=0;j<9;++j){
            const double middle=(low+high)*.5;
            if(at(middle))low=middle;else high=middle;
        }
        return {amount*low,amount*high,false};
    }
    return {amount,amount,true};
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
