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
// Two transverse angular constraints align the local hinge axes. They do not
// restrict rotation around the common axis. Apply after actuator/external work,
// with anchor/contact iterations controlled by the tick owner.
struct HingeAlignment {
    Vec axisA{0,0,1},axisB{0,0,1};
    double stabilization=.2,maxCorrectionRate=.5,maxImpulse=10.;
};
struct AlignmentResult {
    bool accepted{};
    double angleError{},transverseRateResidual{},impulseUsed{},kineticChange{};
};
inline AlignmentResult solveHingeAlignment(RigidSwimBody& a,RigidSwimBody& b,const HingeAlignment& h,
                                            double dt=Step,unsigned iterations=8){
    if(&a==&b||!jointBodyValid(a)||!jointBodyValid(b)||
       !finite(h.axisA)||!finite(h.axisB)||std::abs(length(h.axisA)-1.)>1e-6||
       std::abs(length(h.axisB)-1.)>1e-6||!std::isfinite(h.stabilization)||
       h.stabilization<0||h.stabilization>1||!std::isfinite(h.maxCorrectionRate)||
       h.maxCorrectionRate<0||!std::isfinite(h.maxImpulse)||h.maxImpulse<0||
       !std::isfinite(dt)||dt<=0||dt>Step||iterations==0||iterations>32)return {};
    auto x=a,y=b;
    Vec na=scalevr::rotate(x.orientation,h.axisA),nb=scalevr::rotate(y.orientation,h.axisB);
    const double cosine=std::clamp(dot(na,nb),-1.,1.);
    // An antiparallel pair has no unique shortest alignment direction.
    if(cosine<-.99)return {};
    Vec n=unit(na+nb),error=cross(na,nb);
    double sine=length(error),angle=std::atan2(sine,cosine),before=x.energy()+y.energy();
    if(!finite(n)||!std::isfinite(angle)||!std::isfinite(before))return {};
    Vec u=unit(cross(n,std::abs(n.x)<.7?Vec{1,0,0}:Vec{0,1,0})),v=cross(n,u),bias{};
    if(sine>1e-12)bias=error*(std::min(h.maxCorrectionRate,h.stabilization*angle/dt)/sine);
    double used=0;
    for(unsigned pass=0;pass<iterations;++pass){
        for(Vec tangent:{u,v}){
            double k=dot(tangent,x.inverseInertia(tangent)+y.inverseInertia(tangent));
            double rate=dot(y.omega()-x.omega()+bias,tangent);
            if(!std::isfinite(k)||k<=0||!std::isfinite(rate))return {};
            double remaining=std::max(0.,h.maxImpulse-used);
            double j=std::clamp(-rate/k,-remaining,remaining);
            x.angularMomentum+=tangent*(-j);y.angularMomentum+=tangent*j;
            used+=std::abs(j);
        }
    }
    Vec relative=y.omega()-x.omega();
    double residual=length(relative-n*dot(relative,n)),change=x.energy()+y.energy()-before;
    if(!jointBodyValid(x)||!jointBodyValid(y)||!std::isfinite(residual)||!std::isfinite(change))return {};
    a=x;b=y;return {true,angle,residual,used,change};
}
// Unilateral predictive angular stop for a nearly aligned hinge.
// Both local axes and reference vectors are unit and orthogonal. The signed
// angle is limited to the principal branch (-pi,pi). For axis separation up
// to 0.05 rad use the common bisector; reject larger misalignments so the
// caller must recover alignment instead of silently accepting a bad stop.
struct HingeStop {
    Vec axisA{0,0,1},axisB{0,0,1},refA{1,0,0},refB{1,0,0};
    double minimum=-.5,maximum=.5;
    double maxCorrectionRate=.5,maxImpulse=10.;
    // Optional passive relative rate envelope, independent of motor intent.
    double maxRelativeRate=std::numeric_limits<double>::max();
};
// Shared predictive interval for both row solving and convergence checks.
// If already outside an angle limit, recovery is bounded by the rate cap.
inline bool hingeStopInterval(const HingeStop& s,double theta,double dt,double& lower,double& upper){
    if(!std::isfinite(s.maxRelativeRate)||s.maxRelativeRate<0)return false;
    lower=(s.minimum-theta)/dt;upper=(s.maximum-theta)/dt;
    const double correction=std::min(s.maxCorrectionRate,s.maxRelativeRate);
    if(lower>0)lower=std::min(lower,correction);
    if(upper<0)upper=std::max(upper,-correction);
    lower=std::max(lower,-s.maxRelativeRate);upper=std::min(upper,s.maxRelativeRate);
    return std::isfinite(lower)&&std::isfinite(upper)&&lower<=upper;
}
struct StopResult {
    bool accepted{};
    double angle{},rateBefore{},rateAfter{},angularImpulse{},kineticChange{};
};
inline StopResult solveHingeStop(RigidSwimBody& a,RigidSwimBody& b,const HingeStop& s,double dt=Step){
    auto unitPair=[](Vec axis,Vec ref){
        return finite(axis)&&finite(ref)&&std::abs(length(axis)-1.)<1e-6&&
            std::abs(length(ref)-1.)<1e-6&&std::abs(dot(axis,ref))<1e-6;
    };
    if(&a==&b||!jointBodyValid(a)||!jointBodyValid(b)||!unitPair(s.axisA,s.refA)||
       !unitPair(s.axisB,s.refB)||!std::isfinite(s.minimum)||!std::isfinite(s.maximum)||
       s.minimum<=-Pi+.01||s.maximum>=Pi-.01||s.minimum>s.maximum||
       !std::isfinite(s.maxCorrectionRate)||s.maxCorrectionRate<0||
       !std::isfinite(s.maxImpulse)||s.maxImpulse<0||!std::isfinite(dt)||dt<=0||dt>Step)return {};
    Vec na=scalevr::rotate(a.orientation,s.axisA),nb=scalevr::rotate(b.orientation,s.axisB);
    if(dot(na,nb)<std::cos(.05))return {};
    Vec n=unit(na+nb);
    Vec x=scalevr::rotate(a.orientation,s.refA),y=scalevr::rotate(b.orientation,s.refB);
    x=unit(x-n*dot(x,n));y=unit(y-n*dot(y,n));
    double theta=std::atan2(dot(n,cross(x,y)),dot(x,y));
    if(!std::isfinite(theta)||std::abs(theta)>=Pi-.001)return {};
    double v=dot(b.omega()-a.omega(),n);
    double k=dot(n,a.inverseInertia(n)+b.inverseInertia(n));
    if(!std::isfinite(v)||!std::isfinite(k)||k<=0)return {};
    // Limit predicted one-step angle. If already outside, correct toward the
    // bound gradually; that numerical correction can add kinetic energy.
    double lower{},upper{};
    if(!hingeStopInterval(s,theta,dt,lower,upper))return {};
    double j=std::clamp((std::clamp(v,lower,upper)-v)/k,-s.maxImpulse,s.maxImpulse);
    auto p=a,q=b;p.angularMomentum+=n*(-j);q.angularMomentum+=n*j;
    double after=dot(q.omega()-p.omega(),n),work=j*v+.5*j*j*k;
    if(!jointBodyValid(p)||!jointBodyValid(q)||!std::isfinite(after)||!std::isfinite(work))return {};
    a=p;b=q;return {true,theta,v,after,j,work};
}
}
