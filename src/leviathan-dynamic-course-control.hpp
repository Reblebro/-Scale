#pragma once
#include "leviathan-dynamic-tail.hpp"
#include "leviathan-face-tail-loads.hpp"

namespace leviathan::behavior {
// Closed-loop controller for the existing two-segment hinge actuator.
// It does not change anatomy, impulse kernels, hinge limits or physics.
// The target is a world-horizontal course; all actuator output is expressed
// through the existing effort/bend contract.
struct DynamicCourseGains {
    double proportional=1.8; // 1/s, desired heading-error correction
    double damping=1.0;       // dimensionless, measured torso yaw-rate feedback
};
struct DynamicCourseCommand {
    TailIntent actuator{};
    double yaw{},targetYaw{},yawError{},yawRate{};
    double minYawRate{},maxYawRate{},desiredYawRate{};
    double jointRate{},desiredJointRate{},predictedJointRate{},bend{};
    bool valid{};
};
inline double dynamicTailYaw(const DynamicTail& actor){
    const Vec forward=scalevr::rotate(actor.torso.orientation,{0,0,-1});
    return std::atan2(forward.x,-forward.z);
}
inline double predictedJointRate(const DynamicTail& actor,double effort,double bend,double dt=Step){
    const double phase=std::remainder(actor.phase+2*Pi*actor.species.frequency*effort*dt,2*Pi);
    const double bias=.65*std::clamp(bend,-1.,1.);
    const double target=actor.species.amplitude*effort*
        (bias+(1.-std::abs(bias))*std::sin(phase));
    return std::clamp(4*Pi*actor.species.frequency*(target-actor.jointAngle()),
        -actor.species.maxJointRate,actor.species.maxJointRate);
}
// Invert the production gait target, rather than guessing a bend sign.
// The target curve is piecewise linear in bend; evaluate both valid inverse
// branches and endpoints because its derivative changes sign near gait peaks.
inline std::optional<DynamicCourseCommand> dynamicCourseCommand(
    const DynamicTail& actor,Vec targetDirection,double effort,
    DynamicCourseGains gains={},double dt=Step){
    DynamicCourseCommand out;
    if(!jointBodyValid(actor.torso)||!jointBodyValid(actor.tail)||
       !std::isfinite(actor.phase)||!finite(targetDirection)||
       !std::isfinite(effort)||effort<=0.||effort>1.||
       !std::isfinite(dt)||dt<=0.||dt>Step||
       !std::isfinite(gains.proportional)||gains.proportional<=0.||
       !std::isfinite(gains.damping)||gains.damping<0.||
       !std::isfinite(actor.species.frequency)||actor.species.frequency<=0.||
       !std::isfinite(actor.species.amplitude)||actor.species.amplitude<=0.||
       !std::isfinite(actor.species.maxJointRate)||actor.species.maxJointRate<=0.)return {};
    targetDirection.y=0.;
    const double targetLength=length(targetDirection);
    const Vec forward=scalevr::rotate(actor.torso.orientation,{0,0,-1});
    const Vec horizontalForward{forward.x,0.,forward.z};
    const double forwardLength=length(horizontalForward);
    const Vec axis=unit(actor.axis());
    const double axisUp=dot(axis,{0,1,0});
    if(!std::isfinite(targetLength)||targetLength<1e-10||
       !std::isfinite(forwardLength)||forwardLength<.5||
       !finite(axis)||axisUp<.95)return {};
    const double inverseTorso=dot(axis,actor.torso.inverseInertia(axis));
    const double inverseTail=dot(axis,actor.tail.inverseInertia(axis));
    if(!std::isfinite(inverseTorso)||inverseTorso<=0.||
       !std::isfinite(inverseTail)||inverseTail<=0.)return {};
    const double torsoInertia=1./inverseTorso,tailInertia=1./inverseTail;
    const double totalInertia=torsoInertia+tailInertia;
    const double totalMomentum=dot(axis,actor.torso.angularMomentum+actor.tail.angularMomentum);
    if(!std::isfinite(totalInertia)||totalInertia<=0.||!std::isfinite(totalMomentum))return {};
    out.yaw=dynamicTailYaw(actor);
    out.targetYaw=std::atan2(targetDirection.x,-targetDirection.z);
    out.yawError=std::remainder(out.targetYaw-out.yaw,2*Pi);
    // Game yaw is opposite right-handed positive world-Y angular velocity.
    out.yawRate=-dot(actor.torso.omega(),axis)*axisUp;
    if(!std::isfinite(out.yaw)||!std::isfinite(out.targetYaw)||
       !std::isfinite(out.yawError)||!std::isfinite(out.yawRate))return {};
    // Bound the requested torso rate by what the existing relative hinge
    // rate can produce for this actual inertia split and current total L.
    const double omegaMin=(totalMomentum-tailInertia*actor.species.maxJointRate)/totalInertia;
    const double omegaMax=(totalMomentum+tailInertia*actor.species.maxJointRate)/totalInertia;
    out.minYawRate=-omegaMax*axisUp;
    out.maxYawRate=-omegaMin*axisUp;
    if(!std::isfinite(out.minYawRate)||!std::isfinite(out.maxYawRate)||
       out.minYawRate>out.maxYawRate)return {};
    out.desiredYawRate=std::clamp(gains.proportional*out.yawError-
        gains.damping*out.yawRate,out.minYawRate,out.maxYawRate);
    const double desiredAxisOmega=-out.desiredYawRate/axisUp;
    out.jointRate=actor.jointRate();
    out.desiredJointRate=std::clamp(
        (totalMomentum-totalInertia*desiredAxisOmega)/tailInertia,
        -actor.species.maxJointRate,actor.species.maxJointRate);
    const double phase=std::remainder(actor.phase+
        2*Pi*actor.species.frequency*effort*dt,2*Pi);
    const double sine=std::sin(phase);
    const double targetAngle=actor.jointAngle()+
        out.desiredJointRate/(4*Pi*actor.species.frequency);
    const double normalized=targetAngle/(actor.species.amplitude*effort);
    double bestBend=0.,bestError=std::numeric_limits<double>::infinity();
    auto consider=[&](double bend){
        if(!std::isfinite(bend)||bend< -1.||bend>1.)return;
        const double rate=predictedJointRate(actor,effort,bend,dt);
        const double error=std::abs(rate-out.desiredJointRate);
        if(error<bestError-1e-12||
           (std::abs(error-bestError)<=1e-12&&std::abs(bend)<std::abs(bestBend))){
            bestError=error;bestBend=bend;
        }
    };
    consider(-1.);consider(0.);consider(1.);
    if(std::abs(.65*(1.+sine))>1e-12){
        const double bend=(normalized-sine)/(.65*(1.+sine));
        if(bend>=-1.&&bend<=0.)consider(bend);
    }
    if(std::abs(.65*(1.-sine))>1e-12){
        const double bend=(normalized-sine)/(.65*(1.-sine));
        if(bend>=0.&&bend<=1.)consider(bend);
    }
    out.bend=bestBend;
    out.predictedJointRate=predictedJointRate(actor,effort,bestBend,dt);
    out.actuator={effort,bestBend};
    out.valid=std::isfinite(out.predictedJointRate)&&std::isfinite(bestError);
    if(!out.valid)return {};
    return out;
}
}
