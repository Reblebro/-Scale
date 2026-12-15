#pragma once
#include "leviathan-piloted-sub.hpp"
#include "leviathan-contact-impulse.hpp"
#include "leviathan-water-interest.hpp"

namespace leviathan {
// Geometry-only handoff to W02. Caller supplies the actual staged COM
// endpoint (including forces/contact); this is not a second integrator.
// A circumradius encloses all orientations of the existing hull proxy.
// Optional wake margin is owned by the caller/field model, not guessed here.
// Coordinates must already be in the same local frame as LocalWater.
inline std::optional<WaterInterestBounds> hullWaterInterest(const PilotedSub& sub,
    Vec stagedEnd,double wakeMargin=0.){
    if(!sub.valid()||!contactBodyValid(sub.rigid)||!finite(stagedEnd)||
       !std::isfinite(wakeMargin)||wakeMargin<0.)return {};
    const auto h=sub.halfExtent;
    const double radius=std::max(std::hypot(std::hypot(h.x,h.y),h.z),sub.rigid.body.radius())+wakeMargin;
    if(!std::isfinite(radius)||radius<=0)return {};
    WaterInterestBounds b;
    for(int a=0;a<3;++a){
        b.lo[a]=std::min(sub.rigid.body.position[a],stagedEnd[a])-radius;
        b.hi[a]=std::max(sub.rigid.body.position[a],stagedEnd[a])+radius;
        if(!std::isfinite(b.lo[a])||!std::isfinite(b.hi[a])||b.lo[a]>=b.hi[a])return {};
    }
    return b;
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
