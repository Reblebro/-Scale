#pragma once
#include "leviathan-behavior.hpp"
#include "leviathan-dynamic-tail.hpp"
#include "leviathan-face-coupling.hpp"

namespace leviathan::behavior {
// Caller-owned one-tick AI trial. It mutates neither the accepted actor,
// water field, memory nor clock. The scene owner applies actuator, advances
// its one shared field transaction, then settles measured work and publishes
// memory only if that outer transaction commits.
struct DynamicAutonomyTrial {
    bool valid{},deferredTurn{},settled{};
    Memory memory{};
    Request request{};
    TailIntent actuator{};
    double budgetBefore{},reservedWork{},actualWork{},refundedWork{};
};
template<class Clearance>
DynamicAutonomyTrial stageDynamicAutonomy(
    const DynamicTail& actor,const LocalWater& water,const FaceMask& solid,
    const Memory& acceptedMemory,std::uint64_t tick,Vec goal,Clearance&& clearance,
    Profile profile=Reef,double straightHeadingTolerance=.25){
    DynamicAutonomyTrial out;
    if(!jointBodyValid(actor.torso)||!jointBodyValid(actor.tail)||
       !std::isfinite(actor.species.mass)||actor.species.mass<=0.||
       !finite(goal)||!std::isfinite(acceptedMemory.remainingJoules)||
       acceptedMemory.remainingJoules<0.||
       !std::isfinite(straightHeadingTolerance)||straightHeadingTolerance<0.||
       straightHeadingTolerance>Pi)return out;
    const auto torsoFlow=FaceCoupling::sample(water,actor.torso.body.position,solid);
    const auto tailFlow=FaceCoupling::sample(water,actor.tail.body.position,solid);
    const Vec forward=scalevr::rotate(actor.torso.orientation,{0,0,-1});
    const double forwardLength=length(Vec{forward.x,0.,forward.z});
    const double yaw=std::atan2(forward.x,-forward.z);
    const Vec position=actor.center();
    const Vec velocity=actor.momentum()/actor.species.mass;
    const Vec current=torsoFlow&&tailFlow?
        (torsoFlow->velocity*actor.torso.body.mass+
         tailFlow->velocity*actor.tail.body.mass)/actor.species.mass:Vec{};
    const Observation observation{tick,position,velocity,current,yaw,
        bool(torsoFlow)&&bool(tailFlow)&&forwardLength>.5&&finite(position)&&
        finite(velocity)&&finite(current)};
    out.budgetBefore=acceptedMemory.remainingJoules;
    out.memory=acceptedMemory;
    out.request=decide(out.memory,profile,actor.species,observation,goal,
        std::forward<Clearance>(clearance));
    if(!out.request.accepted)return {};
    double effort=out.request.command.effort;
    if(effort>0.&&std::abs(std::remainder(out.request.command.desiredYaw-yaw,2*Pi))>
                   straightHeadingTolerance){
        out.memory.remainingJoules=std::min(out.budgetBefore,
            out.memory.remainingJoules+out.request.reservedWork);
        out.memory.effort=0.;out.memory.mode=Mode::Avoid;
        out.request.command.effort=0.;out.request.reservedWork=0.;
        out.request.mode=Mode::Avoid;effort=0.;out.deferredTurn=true;
    }
    out.actuator={effort,0.};
    out.reservedWork=out.request.reservedWork;
    out.valid=true;
    return out;
}
// Settle only after the outer physics transaction accepts. A rejected
// scene discards this entire trial, including its memory and reservation.
inline bool settleDynamicAutonomy(DynamicAutonomyTrial& trial,double actualWork){
    if(!trial.valid||trial.settled||!std::isfinite(actualWork)||actualWork<0.||
       actualWork>trial.reservedWork+1e-10*std::max(1.,trial.reservedWork))return false;
    trial.actualWork=actualWork;
    trial.refundedWork=std::max(0.,trial.reservedWork-actualWork);
    trial.memory.remainingJoules=std::min(trial.budgetBefore,
        trial.memory.remainingJoules+trial.refundedWork);
    trial.settled=true;
    return true;
}
}
