#pragma once
#include "leviathan-canonical-reef.hpp"
#include "leviathan-behavior.hpp"
#include "leviathan-dynamic-autonomy-stage.hpp"

namespace leviathan::behavior {
struct CanonicalReefAutonomyState {
    Memory memory{96.};
    Request lastRequest{};
    std::uint64_t acceptedTicks{},rejectedTicks{};
    unsigned deferredTurns{};
    double reservedWork{},refundedWork{},actualWork{};
};
// The dynamic-tail turning actuator is deliberately not guessed here.
// Straight courses use the existing gait; a requested turn is safely deferred
// with its energy reservation refunded until W08 course control is qualified.
inline OceanClock::Result advanceCanonicalReefAutonomy(
    CanonicalReef& scene,const scalevr::LabWorld& world,
    CanonicalReefAutonomyState& state,Vec goal,
    std::chrono::nanoseconds elapsed,Profile profile=Reef,
    int pressureLimit=256,double straightHeadingTolerance=.25){
    if(!finite(goal)||!std::isfinite(straightHeadingTolerance)||
       straightHeadingTolerance<0.||straightHeadingTolerance>Pi||
       !std::isfinite(state.memory.remainingJoules)||state.memory.remainingJoules<0.)
        return {0,0,double(scene.clock.fractionUnits())/OceanClock::UnitsPerTick,true};
    DynamicWetRouteSensor clearance{world,scene.footprint,scene.water,scene.domain.excluded(),scene.animal,scene.worldOffset()};
    std::optional<Memory> pending;
    std::uint64_t pendingTick{};
    auto publish=[&](){
        if(pending&&scene.clock.ticks()>pendingTick){
            state.memory=*pending;pending.reset();
        }
    };
    const auto result=scene.clock.advance(elapsed,[&](std::uint64_t tick,double){
        publish();
        auto trial=stageDynamicAutonomy(scene.animal,scene.water,scene.domain.excluded(),
            state.memory,tick,goal,clearance,profile,straightHeadingTolerance);
        if(!trial.valid){scene.rejection=ReefReject::Input;++state.rejectedTicks;return OceanClock::TickDecision::Reject;}
        scene.rejection=scene.step(world,trial.actuator,pressureLimit);
        if(scene.rejection!=ReefReject::None){++state.rejectedTicks;return OceanClock::TickDecision::Reject;}
        if(!settleDynamicAutonomy(trial,scene.last.work)){
            scene.rejection=ReefReject::Animal;++state.rejectedTicks;return OceanClock::TickDecision::Reject;
        }
        pending=trial.memory;pendingTick=tick;
        state.lastRequest=trial.request;++state.acceptedTicks;
        state.reservedWork+=trial.reservedWork;state.refundedWork+=trial.refundedWork;
        state.actualWork+=trial.actualWork;
        if(trial.deferredTurn)++state.deferredTurns;
        return OceanClock::TickDecision::Commit;
    });
    publish();
    return result;
}
}
