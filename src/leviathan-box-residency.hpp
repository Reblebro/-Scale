#pragma once
#include "leviathan-swim3d.hpp"
#include "vr-entity-residency.hpp"

namespace leviathan {
// Conservative swept AABB of one free RigidSwimBody::advance segment.
// Fixed linear/angular momentum throughout the segment. The caller must
// union EVERY accepted segment if impulses change velocity mid-tick.
// No force application, pose advancement, page mutation or clock ownership.
inline std::optional<Box> sweptRigidBoxBounds(const RigidSwimBody& b,Vec half,double dt){
    if(!b.valid()||!finite(half)||half.x<=0||half.y<=0||half.z<=0||
       !std::isfinite(dt)||dt<0||dt>Step)return {};
    const auto q=b.orientation;
    if(std::abs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1.)>1e-12)return {};
    const double radius=length(half);
    const double omega=length(b.angularMomentum)/std::min({b.inertia.x,b.inertia.y,b.inertia.z});
    const double angular=radius*std::min(2.,omega*dt);
    const auto end=b.body.position+b.body.velocity*dt;
    if(!std::isfinite(radius)||!std::isfinite(omega)||!std::isfinite(angular)||!finite(end))return {};
    Vec extent{};
    for(int i=0;i<3;++i){
        Vec axis{};axis[i]=1.;
        const auto world=scalevr::rotate(q,axis);
        for(int j=0;j<3;++j)extent[j]+=half[i]*std::abs(world[j]);
    }
    Box out;
    for(int i=0;i<3;++i){
        const double r=std::min(radius,extent[i]+angular);
        // Outward rounding protects the zero-margin page-boundary case.
        out.lo[i]=std::nextafter(std::min(b.body.position[i],end[i])-r,-std::numeric_limits<double>::infinity());
        out.hi[i]=std::nextafter(std::max(b.body.position[i],end[i])+r,std::numeric_limits<double>::infinity());
    }
    if(!finite(out.lo)||!finite(out.hi))return {};
    return out;
}
inline std::optional<Box> unionRigidSweeps(Box a,Box b){
    if(!finite(a.lo)||!finite(a.hi)||!finite(b.lo)||!finite(b.hi))return {};
    Box out;
    for(int i=0;i<3;++i){
        if(a.lo[i]>a.hi[i]||b.lo[i]>b.hi[i])return {};
        out.lo[i]=std::min(a.lo[i],b.lo[i]);out.hi[i]=std::max(a.hi[i],b.hi[i]);
    }
    return out;
}
}
