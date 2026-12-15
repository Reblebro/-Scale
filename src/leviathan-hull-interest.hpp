#pragma once
#include "leviathan-piloted-sub.hpp"
#include "leviathan-contact-impulse.hpp"
#include "leviathan-water-interest.hpp"

namespace leviathan {
// Shared shape-envelope helper. The caller supplies every accepted COM
// segment endpoint (including intermediate contact/rebound extrema).
// Valid for piecewise-linear translation with any orientation and a
// proven circumradius; not a bound for an arbitrary curved trajectory.
// Bounded by W05's existing max 1024 substeps + initial position.
inline std::optional<WaterInterestBounds> sweptShapeWaterInterest(
    std::span<const Vec> centers,double radius,double wakeMargin=0.){
    if(centers.empty()||centers.size()>1025||!std::isfinite(radius)||radius<=0.||
       !std::isfinite(wakeMargin)||wakeMargin<0.)return {};
    const double extent=radius+wakeMargin;
    if(!std::isfinite(extent))return {};
    WaterInterestBounds b{centers.front(),centers.front()};
    for(Vec p:centers){
        if(!finite(p))return {};
        for(int a=0;a<3;++a){
            b.lo[a]=std::min(b.lo[a],p[a]);b.hi[a]=std::max(b.hi[a],p[a]);
        }
    }
    for(int a=0;a<3;++a){
        b.lo[a]-=extent;b.hi[a]+=extent;
        if(!std::isfinite(b.lo[a])||!std::isfinite(b.hi[a])||b.lo[a]>=b.hi[a])return {};
    }
    return b;
}
// Geometry-only handoff to W02. Coordinates must match LocalWater.
// Explicit intermediate COM points are required for a multi-stage path.
// Wake margin remains owned by the caller, never invented here.
inline std::optional<WaterInterestBounds> hullWaterPathInterest(const PilotedSub& sub,
    std::span<const Vec> centers,double wakeMargin=0.){
    if(!sub.valid()||!contactBodyValid(sub.rigid)||centers.empty()||
       centers.front()!=sub.rigid.body.position)return {};
    const auto h=sub.halfExtent;
    const double radius=std::max(std::hypot(std::hypot(h.x,h.y),h.z),sub.rigid.body.radius());
    return sweptShapeWaterInterest(centers,radius,wakeMargin);
}
// Backward-compatible single straight segment only. Do not pass merely
// the final COM of a multi-stage contact trajectory.
inline std::optional<WaterInterestBounds> hullWaterInterest(const PilotedSub& sub,
    Vec stagedEnd,double wakeMargin=0.){
    const std::array<Vec,2> centers{sub.rigid.body.position,stagedEnd};
    return hullWaterPathInterest(sub,centers,wakeMargin);
}
// Check the corners of the convex trilinear sample domain. This only
// certifies sampling coverage; physical water region, solids, pressure
// topology and boundary exchange still require their respective owners.
inline bool hullInterestCovered(const LocalWater& water,const WaterInterestBounds& b){
    if(!PilotedSub::validWater(water)||!finite(b.lo)||!finite(b.hi))return false;
    for(int a=0;a<3;++a)if(b.lo[a]>b.hi[a])return false;
    for(unsigned i=0;i<8;++i){
        Vec p{(i&1)?b.hi.x:b.lo.x,(i&2)?b.hi.y:b.lo.y,(i&4)?b.hi.z:b.lo.z};
        const auto s=water.sample(p);
        if(!s||!finite(s->velocity)||!std::isfinite(s->inverseMass)||s->inverseMass<=0)return false;
    }
    return true;
}
}
