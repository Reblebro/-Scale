#pragma once
#include "leviathan-face-handoff.hpp"
#include "leviathan-water-interest.hpp"
#include "vr-entity-residency.hpp"

namespace leviathan {
// A reference preparation stage for an unmasked periodic outgoing-face
// field. It owns neither actor dynamics nor an accepted clock tick. The
// caller must supply a complete staged actor roster and commit those actors
// with these trial states. No assumption that terrain residency == wetness.
struct BoundaryActorInterest {
    scalevr::EntityRegionUpdate region; // world coordinates
    WaterInterestBounds water;          // water-local coordinates
};
enum class BoundaryStatus {
    Invalid,Region,Interest,Incoming,Field,Prepared
};
struct BoundaryReport {
    BoundaryStatus status=BoundaryStatus::Invalid;
    scalevr::EntityRegionStatus region=scalevr::EntityRegionStatus::Roster;
    WaterInterestPlan plan{};
    FaceHandoff::Report transfer{};
};
template<std::size_t Capacity,class Incoming>
BoundaryReport prepareBoundaryTransfer(LocalWater& water,WaterFlow& flow,
    scalevr::EntityRegions<Capacity>& regions,const scalevr::PhysicalResidency& physical,
    std::uint64_t stagedTick,std::span<const BoundaryActorInterest> actors,
    Vec worldToWater,Incoming&& incoming,int pressureLimit=64){
    BoundaryReport out;
    if(actors.empty()||actors.size()>Capacity||!finite(worldToWater)||
       !WaterFlow::valid(water)||pressureLimit<1||pressureLimit>128||
       !std::all_of(flow.pressureImpulse.begin(),flow.pressureImpulse.end(),[](double v){return std::isfinite(v);}))
        return out;
    std::array<scalevr::EntityRegionUpdate,Capacity> roster{};
    std::array<WaterInterestBounds,Capacity> bounds{};
    for(std::size_t i=0;i<actors.size();++i){
        const auto& a=actors[i];
        if(!finite(a.region.swept.lo)||!finite(a.region.swept.hi)||
           !finite(a.water.lo)||!finite(a.water.hi))return out;
        const Vec lo=a.region.swept.lo+worldToWater,hi=a.region.swept.hi+worldToWater;
        if(!finite(lo)||!finite(hi))return out;
        // Bind the field request to the very same swept actor volume.
        // Larger wake/rotation support is allowed, undersized support is not.
        for(int axis=0;axis<3;++axis)
            if(lo[axis]>hi[axis]||a.water.lo[axis]>lo[axis]||a.water.hi[axis]<hi[axis])
                return out;
        roster[i]=a.region;bounds[i]=a.water;
    }
    auto nextRegions=regions;
    out.region=nextRegions.commit(stagedTick,
        std::span<const scalevr::EntityRegionUpdate>(roster).first(actors.size()),physical);
    if(out.region!=scalevr::EntityRegionStatus::Accepted){
        out.status=BoundaryStatus::Region;return out;
    }
    const auto requested=std::span<const WaterInterestBounds>(bounds).first(actors.size());
    // One full cell of halo also covers the outgoing-face half-cell offset.
    out.plan=planWaterInterest(water,requested,1.);
    if(out.plan.status!=WaterInterestStatus::Ready&&out.plan.status!=WaterInterestStatus::Shift){
        out.status=BoundaryStatus::Interest;return out;
    }
    auto nextWater=water;auto nextFlow=flow;
    if(out.plan.status==WaterInterestStatus::Shift){
        bool unavailable=false;
        try{
            out.transfer=FaceHandoff::shift(nextWater,nextFlow,out.plan.cells,
                [&](Vec p,int axis)->std::optional<double>{
                    auto v=incoming(p,axis);
                    if(!v||!std::isfinite(*v))unavailable=true;
                    return v;
                },pressureLimit);
        }catch(...){out.status=BoundaryStatus::Incoming;return out;}
        if(!out.transfer.accepted){
            out.status=unavailable?BoundaryStatus::Incoming:BoundaryStatus::Field;return out;
        }
        if(planWaterInterest(nextWater,requested,1.).status!=WaterInterestStatus::Ready){
            out.status=BoundaryStatus::Interest;return out;
        }
    }
    // Publish to the caller's trial only. A failed outer body/contact/wet
    // geometry check must still discard the entire outer trial.
    water=nextWater;flow=nextFlow;regions=nextRegions;
    out.status=BoundaryStatus::Prepared;return out;
}
}
