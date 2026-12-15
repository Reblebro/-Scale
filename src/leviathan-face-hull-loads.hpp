#pragma once
#include "leviathan-piloted-sub.hpp"
#include "leviathan-face-coupling.hpp"

namespace leviathan {
// Hull force stage for W10's staggered, mask-aware water field. It reuses
// the existing eight-motor allocation and six drag stations, but every
// fluid exchange goes through FaceCoupling. No pressure, transport, pose,
// clock, terrain-mask construction or remap is owned here.
enum class FaceHullFailure {None,InvalidInput,MotorStencil,MotorExchange,DragStencil,DragExchange,InvalidState};
struct FaceHullLoadsReport {
    FaceHullFailure failure=FaceHullFailure::InvalidInput;
    PilotReport actuator{};
    unsigned attemptedThrusters{};
    Vec passiveImpulse{},passiveTorqueImpulse{};
    double passiveDissipation{};
    unsigned passiveStations{},skippedPassiveStations{};
    // Gravity/buoyancy are external to the fluid exchange ledger.
    Vec externalImpulse{},externalAngularImpulse{};
    bool accepted{};
};
inline bool applyFaceHullLoads(PilotedSub& hull,LocalWater& water,const FaceMask& solid,
    PilotCommand command,FaceHullLoadsReport& report,double dt=Step){
    report={};
    if(!hull.valid()||!PilotedSub::validInput(command)||!PilotedSub::validWater(water)||
       !std::isfinite(dt)||dt<=0.||dt>Step){report.failure=FaceHullFailure::InvalidInput;return false;}
    auto h=hull;auto w=water;FaceHullLoadsReport out;
    auto reject=[&](FaceHullFailure why){out.failure=why;report=out;return false;};
    auto clamp=[](double v){return std::clamp(v,-1.,1.);};
    command={clamp(command.surge),clamp(command.sway),clamp(command.heave),
             clamp(command.pitch),clamp(command.yaw),clamp(command.roll)};
    const double wet=h.rigid.body.submerged();
    auto motor=[&](Vec local,Vec axis,double effort){
        effort=clamp(effort);
        if(std::abs(effort)<1e-12||wet<=0.||h.thrustPerMotor<=0.||h.power<=0.)return true;
        ++out.attemptedThrusters;
        const Vec offset=scalevr::rotate(h.rigid.orientation,local);
        if(h.rigid.body.position.y+offset.y>0.)return true;
        // A submerged motor must have a complete free-face stencil. Do not
        // silently turn a blocked or out-of-domain actuator into lost thrust.
        if(!FaceCoupling::sample(w,h.rigid.body.position+offset,solid)){out.failure=FaceHullFailure::MotorStencil;return false;}
        const Vec direction=scalevr::rotate(h.rigid.orientation,axis)*(effort<0.?-1.:1.);
        const auto exchange=FaceCoupling::point(h.rigid,w,offset,direction,
            h.thrustPerMotor*std::abs(effort)*wet*dt,
            h.power*std::abs(effort)*dt/8.,solid);
        if(!exchange.accepted){out.failure=FaceHullFailure::MotorExchange;return false;}
        out.actuator.impulse+=exchange.impulse;
        out.actuator.torqueImpulse+=cross(offset,exchange.impulse);
        out.actuator.positiveWork+=exchange.work;
        ++out.actuator.wetThrusters;
        return true;
    };
    // Same motor locations, mixing, power allocation and sign convention as
    // PilotedSub::actuate. Only the fluid sampling/deposition representation
    // changes from collocated cells to outgoing staggered faces.
    for(int side:{-1,1})if(!motor({side*h.halfExtent.x,0,0},{0,0,-1},command.surge+side*command.yaw))return reject(out.failure);
    for(int end:{-1,1})if(!motor({0,0,end*h.halfExtent.z},{1,0,0},command.sway+end*command.yaw))return reject(out.failure);
    for(int side:{-1,1})for(int end:{-1,1})
        if(!motor({side*h.halfExtent.x,0,end*h.halfExtent.z},{0,1,0},
                  command.heave-end*command.pitch+side*command.roll))return reject(out.failure);
    // Six distributed form-drag stations. Passive exchanges have zero work
    // budget and are rejected if their masked face stencil is unavailable.
    for(int axis=0;axis<3;++axis)for(int sign:{-1,1}){
        Vec local{};local[axis]=sign*h.halfExtent[axis];
        const Vec offset=scalevr::rotate(h.rigid.orientation,local);
        if(wet<=0.||h.rigid.body.position.y+offset.y>0.)continue;
        const auto sample=FaceCoupling::sample(w,h.rigid.body.position+offset,solid);
        if(!sample){++out.skippedPassiveStations;continue;}
        const Vec relative=h.rigid.pointVelocity(offset)-sample->velocity;
        const double speed=length(relative);
        if(!std::isfinite(speed))return reject(FaceHullFailure::InvalidState);
        if(speed<1e-10)continue;
        const double requested=.5*w.density*h.rigid.body.drag*h.rigid.body.area/6.*
            wet*speed*speed*dt;
        if(!std::isfinite(requested)||requested<0.)return reject(FaceHullFailure::InvalidState);
        if(requested==0.)continue;
        const auto exchange=FaceCoupling::point(h.rigid,w,offset,relative*(-1./speed),
            requested,0.,solid);
        if(!exchange.accepted)return reject(FaceHullFailure::DragExchange);
        out.passiveImpulse+=exchange.impulse;
        out.passiveTorqueImpulse+=cross(offset,exchange.impulse);
        out.passiveDissipation+=exchange.dissipated;
        ++out.passiveStations;
    }
    // Keep the existing hydrostatic model. Report its net momentum change
    // separately so the caller can close the fluid/solid impulse ledger.
    const Vec beforeMomentum=h.rigid.body.momentum();
    const Vec beforeAngular=h.rigid.angularMomentum;
    const Vec center=h.rigid.body.position;
    const Vec buoyant{0,w.density*h.rigid.body.volume*Gravity*h.rigid.body.submerged(),0};
    h.rigid.angularMomentum+=cross(scalevr::rotate(h.rigid.orientation,h.buoyancyOffset),buoyant)*dt;
    hydrostatics(h.rigid.body,w,dt);
    out.externalImpulse=h.rigid.body.momentum()-beforeMomentum;
    out.externalAngularImpulse=(h.rigid.angularMomentum-beforeAngular)+cross(center,out.externalImpulse);
    if(!h.valid()||!PilotedSub::validWater(w)||!finite(out.actuator.impulse)||
       !finite(out.actuator.torqueImpulse)||!std::isfinite(out.actuator.positiveWork)||
       !finite(out.passiveImpulse)||!finite(out.passiveTorqueImpulse)||
       !std::isfinite(out.passiveDissipation)||out.passiveDissipation<0.||
       !finite(out.externalImpulse)||!finite(out.externalAngularImpulse))return reject(FaceHullFailure::InvalidState);
    out.failure=FaceHullFailure::None;out.accepted=true;hull=h;water=w;report=out;return true;
}
}
