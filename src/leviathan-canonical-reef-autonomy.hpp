#pragma once
#include "leviathan-canonical-reef.hpp"
#include "leviathan-behavior.hpp"

namespace leviathan::behavior {
// Read-only terrain corridor query for the canonical reef. The actor remains
// water-local; worldOffset maps its swept bounds into the saved LabWorld.
// Every query reads current canonical geometry, so construction edits cannot
// leave a stale route cache.
struct CanonicalReefRouteSensor {
    const scalevr::LabWorld& world;
    scalevr::WetFootprint footprint;
    const LocalWater& water;
    const FaceMask& solid;
    const DynamicTail& animal;
    Vec worldOffset{};
    unsigned queries{},inspectedCells{};
    static constexpr unsigned Refinements=8;
    std::optional<double> operator()(Vec at,Vec direction,double range,double radius){
        if(!finite(at)||!finite(direction)||!finite(worldOffset)||
           !std::isfinite(range)||range<=0.||range>128.||
           !std::isfinite(radius)||radius<=0.||radius>64.)return {};
        const double magnitude=length(direction);
        if(!std::isfinite(magnitude)||std::abs(magnitude-1.)>1e-8)return {};
        const Vec start=at+worldOffset,pad{radius,radius,radius};
        auto clear=[&](double distance){
            const Vec end=start+direction*distance;
            Box swept;
            for(int axis=0;axis<3;++axis){
                swept.lo[axis]=std::min(start[axis],end[axis])-pad[axis];
                swept.hi[axis]=std::max(start[axis],end[axis])+pad[axis];
            }
            const auto q=scalevr::wetClearance(world,footprint,swept);
            ++queries;inspectedCells+=q.cells;
            if(!q.clear())return false;
            const double spacing=std::max(water.cellSize*.5,.025);
            const unsigned steps=std::max(1u,static_cast<unsigned>(std::ceil(distance/spacing)));
            const Vec origin=animal.center();
            const std::array<Vec,2> offsets{{animal.torso.body.position-origin,
                                             animal.tail.body.position-origin}};
            for(unsigned n=0;n<=steps;++n){
                const Vec center=at+direction*(distance*double(n)/steps);
                for(Vec offset:offsets)if(!FaceCoupling::sample(water,center+offset,solid))return false;
            }
            return true;
        };
        const auto initial=clear(0.);
        if(!initial)return {};
        if(clear(range))return range;
        double lo=0.,hi=range;
        for(unsigned i=0;i<Refinements;++i){
            const double mid=lo+(hi-lo)*.5;
            if(clear(mid))lo=mid;else hi=mid;
        }
        return lo;
    }
};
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
    int pressureLimit=256,double straightHeadingTolerance=.05){
    if(!finite(goal)||!std::isfinite(straightHeadingTolerance)||
       straightHeadingTolerance<0.||straightHeadingTolerance>Pi||
       !std::isfinite(state.memory.remainingJoules)||state.memory.remainingJoules<0.)
        return {0,0,double(scene.clock.fractionUnits())/OceanClock::UnitsPerTick,true};
    CanonicalReefRouteSensor clearance{world,scene.footprint,scene.water,scene.domain.excluded(),scene.animal,scene.worldOffset()};
    std::optional<Memory> pending;
    std::uint64_t pendingTick{};
    auto publish=[&](){
        if(pending&&scene.clock.ticks()>pendingTick){
            state.memory=*pending;pending.reset();
        }
    };
    const auto result=scene.clock.advance(elapsed,[&](std::uint64_t tick,double){
        publish();
        const auto torsoFlow=FaceCoupling::sample(scene.water,scene.animal.torso.body.position,scene.domain.excluded());
        const auto tailFlow=FaceCoupling::sample(scene.water,scene.animal.tail.body.position,scene.domain.excluded());
        const Vec forward=scalevr::rotate(scene.animal.torso.orientation,{0,0,-1});
        const double forwardLength=length(Vec{forward.x,0.,forward.z});
        const double yaw=std::atan2(forward.x,-forward.z);
        const Vec velocity=scene.animal.momentum()/scene.animal.species.mass;
        const Vec current=torsoFlow&&tailFlow?
            (torsoFlow->velocity*scene.animal.torso.body.mass+
             tailFlow->velocity*scene.animal.tail.body.mass)/scene.animal.species.mass:Vec{};
        const Observation observation{tick,scene.animal.center(),velocity,current,yaw,
            bool(torsoFlow)&&bool(tailFlow)&&jointBodyValid(scene.animal.torso)&&
            jointBodyValid(scene.animal.tail)&&forwardLength>.5&&finite(velocity)&&finite(current)};
        auto trial=state.memory;
        auto request=decide(trial,profile,scene.animal.species,observation,goal,clearance);
        if(!request.accepted){scene.rejection=ReefReject::Input;++state.rejectedTicks;return OceanClock::TickDecision::Reject;}
        bool deferred=false;
        double effort=request.command.effort;
        if(effort>0.&&std::abs(std::remainder(request.command.desiredYaw-yaw,2*Pi))>
                       straightHeadingTolerance){
            // decide() reserves a conservative actuator allowance. Since the
            // only currently qualified dynamic-tail command is straight,
            // refund the reservation before publishing this deferred decision.
            trial.remainingJoules=std::min(state.memory.remainingJoules,
                trial.remainingJoules+request.reservedWork);
            trial.effort=0.;trial.mode=Mode::Avoid;
            request.command.effort=0.;request.reservedWork=0.;request.mode=Mode::Avoid;
            effort=0.;deferred=true;
        }
        scene.rejection=scene.step(world,{effort,0.},pressureLimit);
        if(scene.rejection!=ReefReject::None){++state.rejectedTicks;return OceanClock::TickDecision::Reject;}
        // The pre-tick reservation is a hard allowance. Charge measured
        // positive actuator work and refund the unused allowance only after
        // the canonical scene tick has committed.
        const double unused=std::max(0.,request.reservedWork-scene.last.work);
        trial.remainingJoules=std::min(state.memory.remainingJoules,trial.remainingJoules+unused);
        pending=trial;pendingTick=tick;
        state.lastRequest=request;++state.acceptedTicks;
        state.reservedWork+=request.reservedWork;state.refundedWork+=unused;
        state.actualWork+=scene.last.work;
        if(deferred)++state.deferredTurns;
        return OceanClock::TickDecision::Commit;
    });
    publish();
    return result;
}
}
