#pragma once
#include "leviathan-swim3d.hpp"

namespace leviathan {
// Dynamic/dynamic point joint on the existing rigid-body state. SI units.
// No integration, pose correction, gravity, contact or fluid ownership here.
// Solve after external impulses and before the single authoritative advance.
struct JointAnchor {
    Vec localA{}, localB{};
    double stabilization=.2; // fraction of separation corrected per step
    double maxCorrectionSpeed=.25; // m/s, explicit numerical correction bound
    double maxImpulse=100.; // N s per solver call (sum of absolute row impulses)
};
struct JointResult {
    bool accepted{};
    double separation{}, velocityResidual{}, impulseUsed{}, kineticChange{};
};
inline Vec jointMomentum(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.momentum()+b.body.momentum();
}
inline Vec jointAngularMomentum(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.angularMomentum+b.angularMomentum+
        cross(a.body.position,a.body.momentum())+cross(b.body.position,b.body.momentum());
}
inline bool jointBodyValid(const RigidSwimBody& b){
    const auto q=b.orientation;
    return b.valid()&&std::abs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1.)<1e-6;
}
inline JointResult solveAnchor(RigidSwimBody& a,RigidSwimBody& b,const JointAnchor& joint,
                               double dt=Step,unsigned iterations=8){
    if(&a==&b||!jointBodyValid(a)||!jointBodyValid(b)||!finite(joint.localA)||!finite(joint.localB)||
       !std::isfinite(dt)||dt<=0||dt>Step||iterations==0||iterations>32||
       !std::isfinite(joint.stabilization)||joint.stabilization<0||joint.stabilization>1||
       !std::isfinite(joint.maxCorrectionSpeed)||joint.maxCorrectionSpeed<0||
       !std::isfinite(joint.maxImpulse)||joint.maxImpulse<0)return {};
    auto x=a,y=b;
    const Vec pa=x.body.position+scalevr::rotate(x.orientation,joint.localA);
    const Vec pb=y.body.position+scalevr::rotate(y.orientation,joint.localB);
    const Vec error=pb-pa;
    // Use a common world application point, so internal impulses cancel both
    // linear and angular momentum even when the anchors are slightly separated.
    // This midpoint approximation is valid for small anchor errors; the actual
    // anchor separation and velocity error are reported, not hidden.
    const Vec p=pa+error*.5,ra=p-x.body.position,rb=p-y.body.position;
    const double separation=length(error),before=x.energy()+y.energy();
    if(!finite(p)||!std::isfinite(separation)||!std::isfinite(before))return {};
    Vec bias{};
    if(separation>1e-12)bias=error*(std::min(joint.maxCorrectionSpeed,joint.stabilization*separation/dt)/separation);
    double used=0.;
    for(unsigned pass=0;pass<iterations;++pass){
        for(int i=0;i<3;++i){
            Vec n{};n[i]=1.;
            Vec ta=cross(ra,n),tb=cross(rb,n);
            double k=1./x.body.mass+1./y.body.mass+
                dot(ta,x.inverseInertia(ta))+dot(tb,y.inverseInertia(tb));
            double v=dot(y.pointVelocity(rb)-x.pointVelocity(ra)+bias,n);
            if(!std::isfinite(k)||k<=0||!std::isfinite(v))return {};
            double remain=std::max(0.,joint.maxImpulse-used);
            double j=std::clamp(-v/k,-remain,remain);
            Vec impulse=n*j;
            y.body.velocity+=impulse/y.body.mass;x.body.velocity+=impulse*(-1./x.body.mass);
            y.angularMomentum+=cross(rb,impulse);x.angularMomentum+=cross(ra,impulse*(-1.));
            used+=std::abs(j);
        }
    }
    double residual=length(y.pointVelocity(pb-y.body.position)-x.pointVelocity(pa-x.body.position));
    double change=x.energy()+y.energy()-before;
    if(!jointBodyValid(x)||!jointBodyValid(y)||!std::isfinite(residual)||!std::isfinite(change))return {};
    a=x;b=y;
    return {true,separation,residual,used,change};
}
struct AngularActuation {
    bool accepted{};
    double angularImpulse{}, positiveWork{}, kineticChange{};
};
// One shared world-space axis; bounded relative-speed actuator, NOT a full
// hinge (axis alignment and angular stops are separate future constraints).
// Positive work is the exact two-body rotational kinetic energy increase.
inline AngularActuation actuateAxis(RigidSwimBody& a,RigidSwimBody& b,Vec axis,
    double targetRate,double maxRate,double maxTorque,double joules,double dt=Step){
    if(&a==&b||!jointBodyValid(a)||!jointBodyValid(b)||!finite(axis)||
       !std::isfinite(targetRate)||!std::isfinite(maxRate)||maxRate<0||
       !std::isfinite(maxTorque)||maxTorque<0||!std::isfinite(joules)||joules<0||
       !std::isfinite(dt)||dt<=0||dt>Step)return {};
    double axisLength=length(axis);
    if(!std::isfinite(axisLength)||axisLength<1e-12)return {};
    Vec n=axis/axisLength;
    double k=dot(n,a.inverseInertia(n)+b.inverseInertia(n));
    double v=dot(b.omega()-a.omega(),n);
    if(!std::isfinite(k)||k<=0||!std::isfinite(v))return {};
    double requested=(std::clamp(targetRate,-maxRate,maxRate)-v)/k;
    if(!std::isfinite(requested))return {};
    double sign=requested<0?-1.:1.,u=v*sign;
    double magnitude=std::min(std::abs(requested),maxTorque*dt);
    // Limit positive work while still allowing passive braking with zero budget.
    double disc=std::hypot(u,std::sqrt(2*k*joules));
    double cap=u>=0?(joules==0?0.:2*joules/(disc+u)):(disc-u)/k;
    double j=sign*std::min(magnitude,cap);
    double work=j*v+.5*j*j*k;
    if(!std::isfinite(j)||!std::isfinite(work))return {};
    auto x=a,y=b;
    x.angularMomentum+=n*(-j);y.angularMomentum+=n*j;
    if(!jointBodyValid(x)||!jointBodyValid(y))return {};
    a=x;b=y;
    return {true,j,std::max(0.,work),work};
}
}
