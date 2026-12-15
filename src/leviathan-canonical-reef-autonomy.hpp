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
// Physics success is not yet an outer AI transaction commit: settlement may
// still reject the measured work. Keep the scene's accepted state and live
// clock untouched until both checks succeed. CanonicalReef::step owns the
// physical solve; no alternative load or pressure implementation is needed.
inline ReefReject commitCanonicalAutonomyTrial(CanonicalReef& scene,
    const scalevr::LabWorld& world,DynamicAutonomyTrial& trial,int pressureLimit){
    if(!trial.valid||trial.settled)return ReefReject::Input;
    auto candidate=scene;
    const auto result=candidate.step(world,trial.actuator,pressureLimit);
    if(result!=ReefReject::None)return result;
    if(!settleDynamicAutonomy(trial,candidate.last.work))return ReefReject::Animal;
    // Publish only the fields owned by the existing physical step. Never
    // overwrite the live OceanClock from inside its callback.
    scene.animal=std::move(candidate.animal);
    scene.water=std::move(candidate.water);
    scene.domain=std::move(candidate.domain);
    scene.last=candidate.last;
    scene.totalWork=candidate.totalWork;
    scene.anchorReaction=candidate.anchorReaction;
    scene.maxMomentumResidual=candidate.maxMomentumResidual;
    scene.pressureLoss=candidate.pressureLoss;
    scene.geometryGeneration=candidate.geometryGeneration;
    scene.loadGeneration=candidate.loadGeneration;
    return ReefReject::None;
}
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
        scene.rejection=commitCanonicalAutonomyTrial(scene,world,trial,pressureLimit);
        if(scene.rejection!=ReefReject::None){++state.rejectedTicks;return OceanClock::TickDecision::Reject;}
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
