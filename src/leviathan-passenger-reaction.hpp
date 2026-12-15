#pragma once
#include "leviathan-piloted-sub.hpp"
#include "leviathan-joint.hpp"

namespace leviathan {
// Physical passenger reference: an ideal point restraint at the passenger
// COM, not a full seat harness or cabin collision/pressure model. The
// hull retains its dry mass and inertia; passenger is a separate body.
// Use only on staged actor states; no clock, force application or pose writes.
struct PassengerPoint {
    Vec hullLocal{};
    double maxGap=.002; // declared numerical acceptance envelope, metres
    double maxImpulse=100.; // fixture safety budget, N s, not a harness rating
    double maxVelocityResidual=1e-8;
};
struct PassengerReaction {
    bool accepted{};
    JointResult joint{};
    Vec hullImpulse{},passengerImpulse{};
};
inline PassengerReaction solvePassengerPoint(PilotedSub& hull,RigidSwimBody& passenger,
    const PassengerPoint& seat,double dt=Step){
    if(&hull.rigid==&passenger||!hull.valid()||!jointBodyValid(hull.rigid)||
       !jointBodyValid(passenger)||!finite(seat.hullLocal)||
       !std::isfinite(seat.maxGap)||seat.maxGap<0||
       !std::isfinite(seat.maxImpulse)||seat.maxImpulse<0||
       !std::isfinite(seat.maxVelocityResidual)||seat.maxVelocityResidual<0||
       !std::isfinite(dt)||dt<=0||dt>Step)return {};
    auto a=hull.rigid,b=passenger;
    const double gap=length(b.body.position-a.body.position-scalevr::rotate(a.orientation,seat.hullLocal));
    if(!std::isfinite(gap)||gap>seat.maxGap)return {};
    const auto before=jointMomentum(a,b);
    const auto angularBefore=jointAngularMomentum(a,b);
    const double energyBefore=a.energy()+b.energy();
    const auto report=solveAnchor(a,b,{seat.hullLocal,{},0.,0.,seat.maxImpulse},dt,32);
    // Zero position bias: the restraint must be passive. Reject excessive
    // residual instead of pretending a budget-limited solve is attached.
    if(!report.accepted||report.velocityResidual>seat.maxVelocityResidual||
       !std::isfinite(energyBefore)||!std::isfinite(report.kineticChange)||
       report.kineticChange>1e-10*std::max(1.,energyBefore))return {};
    const Vec ja=(a.body.velocity-hull.rigid.body.velocity)*a.body.mass;
    const Vec jb=(b.body.velocity-passenger.body.velocity)*b.body.mass;
    const auto after=jointMomentum(a,b),angularAfter=jointAngularMomentum(a,b);
    if(!finite(ja)||!finite(jb)||!finite(before)||!finite(after)||!finite(angularBefore)||!finite(angularAfter)||
       length(after-before)>1e-9*std::max(1.,length(before))||
       length(angularAfter-angularBefore)>1e-9*std::max(1.,length(angularBefore)))return {};
    hull.rigid=a;passenger=b;
    return {true,report,ja,jb};
}
struct PassengerAdvanceReport {
    bool accepted{};
    unsigned completedSubsteps{};
    double maxGap{},maxVelocityResidual{},passengerImpulse{},kineticLoss{},maxPError{},maxLError{};
};
// Laboratory accuracy reference: partition one already force-staged tick
// into bounded restraint/pose substeps. No repeated thrust, gravity, water
// update or separate clock. No positional correction or loosened tolerance.
// Computationally expensive; not the default/native passenger model.
inline PassengerAdvanceReport advancePassengerReference(PilotedSub& hull,RigidSwimBody& passenger,
    const PassengerPoint& seat,unsigned substeps,double dt=Step){
    PassengerAdvanceReport out;
    if(&hull.rigid==&passenger||!substeps||substeps>256||!std::isfinite(dt)||dt<=0||dt>Step)return out;
    auto h=hull;auto p=passenger;
    const double subdt=dt/double(substeps);
    for(unsigned i=0;i<substeps;++i){
        const auto P=jointMomentum(h.rigid,p),L=jointAngularMomentum(h.rigid,p);
        const auto r=solvePassengerPoint(h,p,seat,subdt);
        if(!r.accepted)return out;
        out.maxPError=std::max(out.maxPError,length(jointMomentum(h.rigid,p)-P));
        out.maxLError=std::max(out.maxLError,length(jointAngularMomentum(h.rigid,p)-L));
        out.maxVelocityResidual=std::max(out.maxVelocityResidual,r.joint.velocityResidual);
        out.passengerImpulse+=length(r.passengerImpulse);
        out.kineticLoss-=r.joint.kineticChange;
        if(!h.rigid.advance(subdt)||!p.advance(subdt))return out;
        const double gap=length(p.body.position-h.rigid.body.position-scalevr::rotate(h.rigid.orientation,seat.hullLocal));
        if(!std::isfinite(gap)||gap>seat.maxGap)return out;
        out.maxGap=std::max(out.maxGap,gap);
        ++out.completedSubsteps;
    }
    if(!std::isfinite(out.passengerImpulse)||!std::isfinite(out.kineticLoss))return out;
    hull=h;passenger=p;out.accepted=true;return out;
}

}
