#pragma once
#include "leviathan-swim-contact.hpp"
#include "vr-wet-clearance.hpp"

namespace leviathan {
// Native tracked player uses an upright clearance proxy, not a freely
// rotating rigid hull. Sweep its whole footprint against canonical terrain
// (including the roof diagonal) and existing exact construction contact.
// This is mechanical contact only; not a resolved fluid boundary.
// Never move an already-overlapping physical headset to "correct" it.
struct SwimTerrainContact {
    const scalevr::LabWorld& world;
    bool bedClear(const Box& box) const {
        // WetClearance also reports water/blocks. Here only the bed is
        // relevant: partial submersion and leaving water are legal, while
        // construction retains its original strict face-contact semantics.
        const scalevr::WetFootprint domain{-scalevr::TerrainRadius,scalevr::TerrainRadius,
            -scalevr::TerrainRadius,scalevr::TerrainRadius,0.};
        const auto q=scalevr::wetClearance(world,domain,box);
        return q.valid&&q.bedClearance>=0.;
    }
    // Conservative palm-sized AABB, matching the existing .05m
    // immersion proxy. This admits only active force application; tracking
    // history, visual arm fitting and waterline remain independent.
    bool admitPalm(Vec point)const{
        constexpr Vec radius{.05,.05,.05};
        const scalevr::WetFootprint domain{-scalevr::TerrainRadius,scalevr::TerrainRadius,
            -scalevr::TerrainRadius,scalevr::TerrainRadius,0.};
        const auto q=scalevr::wetClearance(world,domain,{point-radius,point+radius});
        return q.valid&&q.aboveBed&&q.clearConstruction;
    }
    bool operator()(Vec center)const{
        return !bedClear(swimBounds(center))||swimBlockOverlap(world,center);
    }
    bool clearPrefix(Vec center,int axis,double target)const{
        Vec end=center;end[axis]=target;
        Box path=swimBounds(center);const Box finish=swimBounds(end);
        path.lo[axis]=std::min(path.lo[axis],finish.lo[axis]);
        path.hi[axis]=std::max(path.hi[axis],finish.hi[axis]);
        // For axis translation the swept AABB equals this union. Checking
        // the whole prefix prevents an endpoint-clear ridge tunnel.
        return bedClear(path);
    }
    double sweepAxis(Vec center,int axis,double distance)const{
        if(axis<0||axis>2||!finite(center)||!std::isfinite(distance)||
           std::abs(distance)>1.||(*this)(center))return axis>=0&&axis<3?center[axis]:0.;
        const double target=SwimConstructionContact{world}.sweepAxis(center,axis,distance);
        if(target==center[axis]||clearPrefix(center,axis,target))return target;
        // Prefix clearance is monotonic along a fixed axis. Bounded
        // bisection retains a known-clear lower fraction, with no snap up.
        double clear=0.,blocked=1.;
        for(int i=0;i<32;++i){
            const double t=(clear+blocked)*.5;
            if(clearPrefix(center,axis,center[axis]+(target-center[axis])*t))clear=t;
            else blocked=t;
        }
        return center[axis]+(target-center[axis])*clear;
    }
};
}
