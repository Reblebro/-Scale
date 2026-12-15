#pragma once
#include "leviathan-living-water.hpp"
#include "leviathan-tail-intent.hpp"

namespace leviathan::behavior {
// Adapter to the authoritative scene clock, not a second tick owner.
// The caller supplies a known waypoint and finite-range clearance query.
// memory belongs to this scene's PointTail actor; do not share it between
// identities or call this alongside another advance() for the same frame.
template<class Input,class Clearance>
OceanClock::Result advanceAutonomous(LivingWaterScene& scene,Memory& memory,
    const Profile& profile,double yawRate,Vec goal,std::chrono::nanoseconds elapsed,
    Input&& input,Clearance&& clearance,int pressureLimit=64){
    std::optional<Memory> pending;
    std::uint64_t pendingTick{};
    // A subsequent input is requested only after the previous tick committed.
    // At the final callback, verify the actual clock rather than assuming
    // successful field acceptance. No budget charged for discarded time.
    auto publish=[&](){
        if(pending && scene.clock.ticks()>pendingTick)memory=*pending;
        pending.reset();
    };
    auto callback=[&](std::uint64_t tick){
        publish();
        auto command=input(tick);
        auto trial=memory;
        // Guard the existing sampler against malformed public field metadata.
        if(!finite(scene.water.origin)||!std::isfinite(scene.water.cellSize)||
            scene.water.cellSize<=0.||!std::isfinite(scene.water.density)||scene.water.density<=0.){
            command.animal.effort=std::numeric_limits<double>::quiet_NaN();
            return command;
        }
        const auto request=decideTail(trial,profile,yawRate,scene.animal,scene.water,tick,goal,clearance);
        if(!request.behavior.accepted){
            command.animal.effort=std::numeric_limits<double>::quiet_NaN();
            return command;
        }
        command.animal=request.actuator;
        pending=trial;pendingTick=tick;
        return command;
    };
    try{
        auto result=scene.advance(elapsed,callback,pressureLimit);
        publish();
        return result;
    }catch(...){
        // Preserve prior accepted memory on an external callback exception.
        // Clock exception/time semantics remain the responsibility of W01.
        publish();
        throw;
    }
}
}
