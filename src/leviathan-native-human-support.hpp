#pragma once
#include "leviathan-quest-swim.hpp"
#include "leviathan-face-coupling.hpp"
#include "leviathan-native-wet.hpp"

namespace leviathan {
// Read-only admission for the existing human immersion quadrature and COM
// drag sample. The sealed terrain field must not silently omit a wet body
// load merely because the 3-axis staggered stencil falls outside its patch.
// This is not a skin mesh, swept palm test, or cut-cell volume model.
struct NativeHumanFaceSupport {
    bool supported{};
    double wetFraction{};
    unsigned sampledPoses{},wetSections{},missingSections{},missingCenters{};
    Vec firstUnsupported{};
};
inline Orientation supportNlerp(Orientation a,Orientation b,double t){
    const double d=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;
    if(d<0.)b={-b.x,-b.y,-b.z,-b.w};
    Orientation q{a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,
                  a.z+(b.z-a.z)*t,a.w+(b.w-a.w)*t};
    const double n=std::hypot(std::hypot(q.x,q.y),std::hypot(q.z,q.w));
    return n>1e-12&&std::isfinite(n)?Orientation{q.x/n,q.y/n,q.z/n,q.w/n}:a;
}
// Check start, midpoint and end of the accepted COM trajectory. At each pose,
// every actually wet HumanVolume section and the COM drag stencil must have
// all three unmasked W10 face components. A missing wet stencil is rejection,
// not a zero-force substitute. Dry sections need no fluid sample.
inline NativeHumanFaceSupport nativeHumanFaceSupport(
    const RigidSwimBody& before,const RigidSwimBody& after,
    const LocalWater& water,const WaterArea& area,const scalevr::LabWorld& world,
    const FaceMask& solid){
    NativeHumanFaceSupport out;
    if(!before.valid()||!after.valid()||!WaterFlow::valid(water)||
       !std::isfinite(area.surface))return out;
    for(double t:{0.,.5,1.}){
        RigidSwimBody pose=before;
        pose.body.position=before.body.position*(1.-t)+after.body.position*t;
        pose.orientation=supportNlerp(before.orientation,after.orientation,t);
        if(!pose.valid()||!finite(pose.body.position))return out;
        ++out.sampledPoses;
        double wet{};
        for(const auto section:HumanVolume){
            const Vec offset=scalevr::rotate(pose.orientation,{0,section.y,0});
            const Vec p=pose.body.position+offset;
            if(!area.inside(p))continue;
            const double fraction=canonicalSectionWet(world,area.world(p),section.radius,area.surface);
            const double displaced=section.fraction*fraction;
            wet+=displaced;
            if(displaced<=1e-8)continue;
            ++out.wetSections;
            if(!FaceCoupling::sample(water,p,solid)){
                ++out.missingSections;
                if(out.firstUnsupported==Vec{})out.firstUnsupported=p;
            }
        }
        out.wetFraction=std::max(out.wetFraction,wet);
        // The current reduced-order passive torso drag is sampled at COM.
        // If any body volume is wet, that required sample must be supported.
        if(wet>1e-6&&!FaceCoupling::sample(water,pose.body.position,solid)){
            ++out.missingCenters;
            if(out.firstUnsupported==Vec{})out.firstUnsupported=pose.body.position;
        }
    }
    out.supported=out.missingSections==0&&out.missingCenters==0;
    return out;
}
}
