#pragma once
#include "leviathan-boundary-transaction.hpp"
#include "vr-wet-clearance.hpp"
#include "leviathan-face-coupling.hpp"

namespace leviathan {
// Fully submerged reference only: require actual canonical bed and solid
// clearance before allowing an upstream field provider to be consulted.
// Surface-crossing actors need a separate contact/immersion acceptance path.
enum class WetBoundaryStatus {Invalid,WetGeometry,Boundary,FaceSupport,Prepared};
struct WetBoundaryReport {
    WetBoundaryStatus status=WetBoundaryStatus::Invalid;
    std::uint64_t rejectedActor{};
    scalevr::WetClearance clearance{};
    BoundaryReport boundary{};
};
template<std::size_t Capacity,class Incoming>
WetBoundaryReport prepareWetBoundary(LocalWater& water,WaterFlow& flow,
    scalevr::EntityRegions<Capacity>& regions,const scalevr::PhysicalResidency& physical,
    const scalevr::LabWorld& world,const scalevr::WetFootprint& footprint,
    std::uint64_t tick,std::span<const BoundaryActorInterest> actors,
    Vec worldToWater,Incoming&& incoming,int pressureLimit=64){
    WetBoundaryReport out;
    if(actors.empty()||actors.size()>Capacity||!finite(worldToWater))return out;
    for(const auto& actor:actors){
        const auto q=scalevr::wetClearance(world,footprint,actor.region.swept);
        if(!q.clear()){
            out.status=WetBoundaryStatus::WetGeometry;out.rejectedActor=actor.region.id;
            out.clearance=q;return out;
        }
    }
    auto w=water;auto f=flow;auto roster=regions;
    out.boundary=prepareBoundaryTransfer(w,f,roster,physical,tick,actors,worldToWater,
        std::forward<Incoming>(incoming),pressureLimit);
    if(out.boundary.status!=BoundaryStatus::Prepared){
        out.status=WetBoundaryStatus::Boundary;return out;
    }
    // All corners of the declared convex water-local swept bounds must
    // have the actual three component stencils; no cell-centered substitute.
    // This is unmasked field support, not a certification of fluid wall BCs.
    for(const auto& actor:actors)for(unsigned corner=0;corner<8;++corner){
        const auto& b=actor.water;
        const Vec p{(corner&1)?b.hi.x:b.lo.x,(corner&2)?b.hi.y:b.lo.y,(corner&4)?b.hi.z:b.lo.z};
        if(!FaceCoupling::sample(w,p)){
            out.status=WetBoundaryStatus::FaceSupport;out.rejectedActor=actor.region.id;return out;
        }
    }
    water=w;flow=f;regions=roster;out.status=WetBoundaryStatus::Prepared;return out;
}
}
