#pragma once
#include "leviathan-finite-construction.hpp"

namespace leviathan {
// Contact generation for world-axis-aligned moving boxes. At an impact
// time the shared rectangle/edge/point is the intersection of the actual
// support features. No infinite-plane extrapolation outside the obstacle.
// General rotated feature clipping belongs to the next narrowphase.
inline std::optional<Vec> alignedWorldHalf(const RigidSwimBody& b,Vec half){
    if(!contactBodyValid(b)||!finite(half)||half.x<=0||half.y<=0||half.z<=0)return {};
    Vec extent{};std::array<bool,3> used{};
    for(int i=0;i<3;++i){
        Vec local{};local[i]=1.;
        const Vec a=scalevr::rotate(b.orientation,local);
        int axis=0;
        for(int j=1;j<3;++j)if(std::abs(a[j])>std::abs(a[axis]))axis=j;
        if(used[axis]||std::abs(std::abs(a[axis])-1.)>1e-12)return {};
        for(int j=0;j<3;++j)if(j!=axis&&std::abs(a[j])>1e-12)return {};
        used[axis]=true;extent[axis]=half[i];
    }
    return extent;
}
struct FiniteFaceImpact {
    double time{},gap{};
    ContactPoint contact{};
};
inline std::optional<FiniteFaceImpact> finiteFaceImpact(const RigidSwimBody& b,Vec half,Box obstacle,
    double dt=Step,double friction=0.,double restitution=0.){
    if(!std::isfinite(friction)||friction<0||!std::isfinite(restitution)||restitution<0||restitution>1||
        b.angularMomentum!=Vec{})return {};
    const auto extent=alignedWorldHalf(b,half);
    if(!extent)return {};
    const auto event=sweepFiniteBox(b,half,obstacle,dt);
    if(event.kind!=FiniteSweepKind::Touch)return {};
    int axis=0;
    for(int j=1;j<3;++j)if(std::abs(event.axis[j])>std::abs(event.axis[axis]))axis=j;
    const double sign=event.axis[axis]>=0?1.:-1.;
    Vec normal{};normal[axis]=sign;
    if(length(normal-event.axis)>1e-12||dot(b.body.velocity,normal)<=0)return {};
    const auto center=b.body.position+b.body.velocity*event.time;
    const double face=sign>0?obstacle.lo[axis]:obstacle.hi[axis];
    const double gap=sign*(face-center[axis])-(*extent)[axis];
    const double tol=1e-10*std::max({half.x,half.y,half.z,
        obstacle.hi.x-obstacle.lo.x,obstacle.hi.y-obstacle.lo.y,obstacle.hi.z-obstacle.lo.z});
    if(!finite(center)||!std::isfinite(gap)||std::abs(gap)>tol)return {};
    Vec point{};point[axis]=face;
    for(int i=0;i<3;++i)if(i!=axis){
        const double lo=std::max(center[i]-(*extent)[i],obstacle.lo[i]);
        const double hi=std::min(center[i]+(*extent)[i],obstacle.hi[i]);
        if(lo>hi)return {}; // do not invent a point outside either face
        point[i]=lo+(hi-lo)*.5;
    }
    if(!finite(point))return {};
    return FiniteFaceImpact{event.time,gap,{point,normal,0.,friction,restitution,.2}};
}
}
