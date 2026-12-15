#pragma once
#include "leviathan-behavior.hpp"
#include "leviathan-face-tail-loads.hpp"
#include "vr-wet-clearance.hpp"

namespace leviathan::behavior {
// A finite conservative swept-box query, not collision resolution. The
// world remains authoritative; no cached clearance survives a world edit.
// Position is water-local; worldOffset maps it to canonical terrain.
struct WetRouteSensor {
    const scalevr::LabWorld& world;
    scalevr::WetFootprint footprint;
    Vec worldOffset{};
    unsigned queries{},cells{};
    static constexpr unsigned Refinements=8;
    std::optional<double> operator()(Vec at,Vec direction,double range,double radius){
        if(!finite(at)||!finite(direction)||!finite(worldOffset)||
           !std::isfinite(range)||range<=0.||range>128.||
           !std::isfinite(radius)||radius<=0.||radius>64.)return {};
        const double norm=length(direction);
        if(!std::isfinite(norm)||std::abs(norm-1.)>1e-8)return {};
        const Vec start=at+worldOffset,pad{radius,radius,radius};
        auto clear=[&](double distance){
            const Vec end=start+direction*distance;
            Box box;
            for(int i=0;i<3;++i){
                box.lo[i]=std::min(start[i],end[i])-pad[i];
                box.hi[i]=std::max(start[i],end[i])+pad[i];
            }
            const auto q=scalevr::wetClearance(world,footprint,box);
            ++queries;cells+=q.cells;
            return q;
        };
        const auto initial=clear(0.);
        if(!initial.valid)return {};
        if(!initial.clear())return 0.;
        if(clear(range).clear())return range;
        // Nested bounds imply every accepted prefix is conservative.
        // Unavailable geometry is never reported as a clear distance.
        double lo=0.,hi=range;
        for(unsigned i=0;i<Refinements;++i){
            const double mid=lo+(hi-lo)*.5;
            if(clear(mid).clear())lo=mid;else hi=mid;
        }
        return lo;
    }
};
// The body COM course and water sample use the same frame as FaceTailLoads.
// This is a perception adapter only; no steering sign or actuator authority
// is inferred from the torso orientation.
inline Observation observeFaceTail(const DynamicTail& actor,const LocalWater& water,
                                  const FaceMask& solid,std::uint64_t tick){
    const Vec p=actor.center(),v=actor.momentum()/actor.species.mass;
    const Vec forward=horizontal(scalevr::rotate(actor.torso.orientation,{0,0,-1}));
    const auto sample=sampleFaces(water,solid,p);
    return {tick,p,v,sample?sample->velocity:Vec{},
        length(forward)>1e-8?headingOf(forward):0.,
        bool(sample)&&jointBodyValid(actor.torso)&&jointBodyValid(actor.tail)&&
        std::isfinite(actor.species.mass)&&actor.species.mass>0.&&
        finite(p)&&finite(v)&&finite(forward)&&length(forward)>1e-8};
}
}
