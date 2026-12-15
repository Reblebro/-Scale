#pragma once
#include "leviathan-quest-swim.hpp"
#include "leviathan-face-coupling.hpp"
#include "leviathan-native-wet.hpp"

namespace leviathan {
// Read-only support witness for W12's distributed HumanVolume drag model.
// Unlike the earlier COM-drag model, every positively displaced section is
// an actual FaceCoupling application point. A wet section with no complete
// 3-axis stencil must not silently disappear from the accepted drag ledger.
// This is not a free-surface, cut-cell mass, or swept-skin solver.
struct NativeHumanSectionSupport {
    bool supported{};
    double wetFraction{};
    unsigned sampledPoses{},wetSections{},missingSections{};
    Vec firstUnsupported{};
};
inline Orientation sectionSupportNlerp(Orientation a,Orientation b,double t){
    const double d=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;
    if(d<0.)b={-b.x,-b.y,-b.z,-b.w};
    Orientation q{a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,
                  a.z+(b.z-a.z)*t,a.w+(b.w-a.w)*t};
    const double n=std::hypot(std::hypot(q.x,q.y),std::hypot(q.z,q.w));
    return n>1e-12&&std::isfinite(n)?Orientation{q.x/n,q.y/n,q.z/n,q.w/n}:a;
}
// Check all actually wet HumanVolume section application points at start,
// midpoint and end of the accepted COM trajectory. This matches the existing
// W12 distributed drag quadrature, not the older single-COM drag approximation.
inline NativeHumanSectionSupport nativeHumanSectionFaceSupport(
    const RigidSwimBody& before,const RigidSwimBody& after,
    const LocalWater& water,const WaterArea& area,const scalevr::LabWorld& world,
    const FaceMask& solid){
    NativeHumanSectionSupport out;
    if(!before.valid()||!after.valid()||!WaterFlow::valid(water)||
       !std::isfinite(area.surface))return out;
    for(double t:{0.,.5,1.}){
        RigidSwimBody pose=before;
        pose.body.position=before.body.position*(1.-t)+after.body.position*t;
        pose.orientation=sectionSupportNlerp(before.orientation,after.orientation,t);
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
    }
    out.supported=out.missingSections==0;
    return out;
}
}
