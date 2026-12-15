#pragma once
#include "leviathan-dynamic-tail.hpp"
#include "leviathan-water-interest.hpp"

namespace leviathan {
// Geometry-only, no actor or fluid advancement. Both paths contain the
// actual staged COM vertices from the tick owner, including any contact
// substep extrema. Between vertices the caller must guarantee straight
// COM motion or supply a conservative additional path margin.
inline std::optional<WaterInterestBounds> animalWaterInterest(
    const DynamicTail& animal, std::span<const Vec> torsoPath,
    std::span<const Vec> tailPath,double wakeMargin=0.,double pathMargin=0.){
    if(!jointBodyValid(animal.torso)||!jointBodyValid(animal.tail)||
       !std::isfinite(animal.tailLength)||animal.tailLength<=0||
       !std::isfinite(animal.species.length)||animal.species.length<=animal.tailLength||
       !std::isfinite(wakeMargin)||wakeMargin<0||
       !std::isfinite(pathMargin)||pathMargin<0||
       torsoPath.size()>128||tailPath.size()>128)return {};
    WaterInterestBounds out{};
    bool first=true;
    auto include=[&](const RigidSwimBody& body,double segmentLength,std::span<const Vec> path){
        const double a=segmentLength*.5;
        const double b=std::sqrt(3*body.body.volume/(4*Pi*a));
        const double radius=std::max({a,b,body.body.radius()})+wakeMargin+pathMargin;
        if(!std::isfinite(radius)||radius<=0)return false;
        auto add=[&](Vec p){
            if(!finite(p))return false;
            const Vec lo=p-Vec{radius,radius,radius},hi=p+Vec{radius,radius,radius};
            if(!finite(lo)||!finite(hi))return false;
            for(int i=0;i<3;++i){
                if(lo[i]>=hi[i])return false;
                out.lo[i]=first?lo[i]:std::min(out.lo[i],lo[i]);
                out.hi[i]=first?hi[i]:std::max(out.hi[i],hi[i]);
            }
            first=false;return true;
        };
        if(!add(body.body.position))return false;
        for(Vec p:path)if(!add(p))return false;
        return true;
    };
    if(!include(animal.torso,animal.species.length-animal.tailLength,torsoPath)||
       !include(animal.tail,animal.tailLength,tailPath))return {};
    return out;
}
// Coverage of legacy trilinear sample interval, not certification of the
// staggered face sampler, pressure topology, terrain or actual wet volume.
inline bool animalInterestCovered(const LocalWater& water,const WaterInterestBounds& b){
    if(!finite(b.lo)||!finite(b.hi)||!finite(water.origin)||
       !std::isfinite(water.cellSize)||water.cellSize<=0||
       !std::isfinite(water.cellMass)||water.cellMass<=0||
       !std::isfinite(1./water.cellMass)||
       !std::isfinite(water.density)||water.density<=0)return false;
    const double mass=water.density*water.cellSize*water.cellSize*water.cellSize;
    if(!std::isfinite(mass)||mass<=0||std::abs(water.cellMass-mass)/mass>1e-12)return false;
    for(Vec v:water.velocity)if(!finite(v))return false;
    for(int a=0;a<3;++a)if(b.lo[a]>b.hi[a])return false;
    for(unsigned i=0;i<8;++i){
        Vec p{(i&1)?b.hi.x:b.lo.x,(i&2)?b.hi.y:b.lo.y,(i&4)?b.hi.z:b.lo.z};
        const auto s=water.sample(p);
        if(!s||!finite(s->velocity)||!std::isfinite(s->inverseMass)||s->inverseMass<=0)return false;
    }
    return true;
}
}
