#pragma once
#include "leviathan-joint.hpp"

namespace leviathan {
// One staged two-body hinge solve, no body advancement or motor/fluid/contact
// ownership. Limits are aggregate absolute row impulses per invocation/tick,
// not a new allowance on every sweep. A failed solve never commits partial rows.
// Outer contact/hinge island owners must not reissue the full budget per pass.
struct HingeSolve {
    JointAnchor anchor;
    HingeAlignment alignment;
    HingeStop stop;
    unsigned maxSweeps=32;
    double linearTolerance=1e-5; // m/s, residual against stabilized target
    double angularTolerance=1e-5; // rad/s, residual against stabilized target
    // Optional conservative cap on the sum of positive kinetic changes of
    // individual rows (not net work or actuator energy). Units J.
    double maxPositiveRowEnergy=std::numeric_limits<double>::max();
};
enum class HingeStatus { Invalid, Unconverged, EnergyBudget, Converged };
struct HingeSolveReport {
    HingeStatus status=HingeStatus::Invalid;
    unsigned sweeps{};
    double anchorImpulse{},alignmentImpulse{},stopImpulse{};
    double linearResidual{},alignmentResidual{},stopResidual{};
    double gap{},tilt{},angle{},positiveCorrectionWork{},kineticChange{};
    bool accepted()const{return status==HingeStatus::Converged;}
};
inline bool hingeResidual(const RigidSwimBody& a,const RigidSwimBody& b,
                          const HingeSolve& h,double dt,HingeSolveReport& r){
    const Vec pa=a.body.position+scalevr::rotate(a.orientation,h.anchor.localA);
    const Vec pb=b.body.position+scalevr::rotate(b.orientation,h.anchor.localB);
    const Vec e=pb-pa,p=pa+e*.5;
    r.gap=length(e);
    Vec bias{};
    if(r.gap>1e-12)bias=e*(std::min(h.anchor.maxCorrectionSpeed,h.anchor.stabilization*r.gap/dt)/r.gap);
    r.linearResidual=length(b.pointVelocity(p-b.body.position)-a.pointVelocity(p-a.body.position)+bias);
    const Vec na=scalevr::rotate(a.orientation,h.alignment.axisA);
    const Vec nb=scalevr::rotate(b.orientation,h.alignment.axisB);
    const Vec n=unit(na+nb),err=cross(na,nb);
    const double sine=length(err),cosine=std::clamp(dot(na,nb),-1.,1.);
    if(cosine<std::cos(.05))return false;
    r.tilt=std::atan2(sine,cosine);
    Vec abias{};
    if(sine>1e-12)abias=err*(std::min(h.alignment.maxCorrectionRate,h.alignment.stabilization*r.tilt/dt)/sine);
    const Vec relative=b.omega()-a.omega()+abias;
    r.alignmentResidual=length(relative-n*dot(relative,n));
    Vec x=scalevr::rotate(a.orientation,h.stop.refA),y=scalevr::rotate(b.orientation,h.stop.refB);
    x=unit(x-n*dot(x,n));y=unit(y-n*dot(y,n));
    r.angle=std::atan2(dot(n,cross(x,y)),dot(x,y));
    const double rate=dot(b.omega()-a.omega(),n);
    double lower=(h.stop.minimum-r.angle)/dt,upper=(h.stop.maximum-r.angle)/dt;
    if(lower>0)lower=std::min(lower,h.stop.maxCorrectionRate);
    if(upper<0)upper=std::max(upper,-h.stop.maxCorrectionRate);
    r.stopResidual=std::max({0.,lower-rate,rate-upper});
    return std::isfinite(r.gap)&&std::isfinite(r.linearResidual)&&std::isfinite(r.tilt)&&
           std::isfinite(r.alignmentResidual)&&std::isfinite(r.angle)&&std::isfinite(r.stopResidual);
}
inline HingeSolveReport solveBoundedHinge(RigidSwimBody& a,RigidSwimBody& b,const HingeSolve& h,double dt=Step){
    HingeSolveReport r;
    if(&a==&b||!jointBodyValid(a)||!jointBodyValid(b)||!std::isfinite(dt)||dt<=0||dt>Step||
       h.maxSweeps==0||h.maxSweeps>64||!std::isfinite(h.linearTolerance)||h.linearTolerance<0||
       !std::isfinite(h.angularTolerance)||h.angularTolerance<0||
       !std::isfinite(h.maxPositiveRowEnergy)||h.maxPositiveRowEnergy<0||
       h.alignment.axisA!=h.stop.axisA||h.alignment.axisB!=h.stop.axisB)return r;
    auto x=a,y=b;
    const double before=x.energy()+y.energy();
    if(!std::isfinite(before))return r;
    auto account=[&](double d){r.positiveCorrectionWork+=std::max(0.,d);};
    for(unsigned i=0;i<h.maxSweeps;++i){
        auto pin=h.anchor;
        auto align=h.alignment;
        auto stop=h.stop;
        // Preserve invalid original caps for validation on the first call;
        // subtract only accepted actual row expenditure thereafter.
        if(i){
            pin.maxImpulse=std::max(0.,pin.maxImpulse-r.anchorImpulse);
            align.maxImpulse=std::max(0.,align.maxImpulse-r.alignmentImpulse);
            stop.maxImpulse=std::max(0.,stop.maxImpulse-r.stopImpulse);
        }
        const auto p=solveAnchor(x,y,pin,dt,1);
        if(!p.accepted)return r;
        const auto q=solveHingeAlignment(x,y,align,dt,1);
        if(!q.accepted)return r;
        const auto s=solveHingeStop(x,y,stop,dt);
        if(!s.accepted)return r;
        ++r.sweeps;
        r.anchorImpulse+=p.impulseUsed;
        r.alignmentImpulse+=q.impulseUsed;
        r.stopImpulse+=std::abs(s.angularImpulse);
        account(p.kineticChange);account(q.kineticChange);account(s.kineticChange);
        r.kineticChange=x.energy()+y.energy()-before;
        if(!std::isfinite(r.positiveCorrectionWork)||!std::isfinite(r.kineticChange)||
           !std::isfinite(r.anchorImpulse)||!std::isfinite(r.alignmentImpulse)||!std::isfinite(r.stopImpulse)||
           !hingeResidual(x,y,h,dt,r))return r;
        if(r.positiveCorrectionWork>h.maxPositiveRowEnergy){r.status=HingeStatus::EnergyBudget;return r;}
        if(r.linearResidual<=h.linearTolerance&&r.alignmentResidual<=h.angularTolerance&&r.stopResidual<=h.angularTolerance){
            a=x;b=y;r.status=HingeStatus::Converged;return r;
        }
    }
    r.status=HingeStatus::Unconverged;
    return r;
}
}
