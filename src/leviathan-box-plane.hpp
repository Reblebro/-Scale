#pragma once
#include "leviathan-contact-impulse.hpp"

namespace leviathan {
// Stationary infinite plane, in metres: free space satisfies dot(n,x)<=offset.
// n is a unit outward normal from the moving box toward the anchored solid.
struct StaticPlane {Vec normal{};double offset{};};
struct PlaneSupport {
    double separation{}; // positive free gap; negative overlap
    Vec point{};          // centroid of the most exposed feature
    std::array<Vec,8> vertices{};
    unsigned count{};
};
inline bool validPlane(StaticPlane p){
    return finite(p.normal)&&std::isfinite(p.offset)&&
        std::abs(dot(p.normal,p.normal)-1.)<=1e-12;
}
// Oriented box support (not its world AABB). Face/edge ties use their
// centroid to avoid an arbitrary corner impulse on symmetric impacts.
// Tie tolerance is scaled to the box, independent of world origin.
inline std::optional<PlaneSupport> boxPlaneSupport(const RigidSwimBody& b,Vec half,StaticPlane p){
    if(!contactBodyValid(b)||!validPlane(p)||!finite(half)||
       half.x<=0||half.y<=0||half.z<=0)return {};
    const auto localN=inverseRotate(b.orientation,p.normal);
    const double support=std::abs(localN.x)*half.x+std::abs(localN.y)*half.y+
                         std::abs(localN.z)*half.z;
    const double separation=p.offset-dot(p.normal,b.body.position)-support;
    const double tol=1e-12*std::max({half.x,half.y,half.z});
    if(!std::isfinite(support)||!std::isfinite(separation)||!std::isfinite(tol))return {};
    PlaneSupport result;result.separation=separation;
    Vec sum{};
    for(unsigned i=0;i<8;++i){
        const Vec local{(i&1)?half.x:-half.x,(i&2)?half.y:-half.y,(i&4)?half.z:-half.z};
        if(support-dot(localN,local)>tol)continue;
        const Vec arm=scalevr::rotate(b.orientation,local);
        const Vec world=b.body.position+arm;
        if(!finite(arm)||!finite(world))return {};
        result.vertices[result.count++]=world;sum+=arm;
    }
    if(!result.count)return {};
    result.point=b.body.position+sum/double(result.count);
    if(!finite(result.point))return {};
    return result;
}
struct BoxPlaneSweep {
    bool valid{},hit{};
    double time{},initialSeparation{};
    ContactPoint contact{};
};
// Exact linear time of impact at a FIXED orientation. This is not full
// rotating-box CCD: callers must not use it for an unbounded angular sweep.
// No state mutation, timestep advance, pose correction or automatic force.
inline BoxPlaneSweep sweepBoxPlaneLinear(const RigidSwimBody& b,Vec half,StaticPlane p,double dt=Step){
    if(!std::isfinite(dt)||dt<0||dt>Step)return {};
    auto support=boxPlaneSupport(b,half,p);
    if(!support)return {};
    const double v=dot(b.body.velocity,p.normal);
    if(!std::isfinite(v))return {};
    double time=0;
    if(support->separation>0){
        if(v<=0||dt==0)return {true,false,dt,support->separation,{}};
        time=support->separation/v;
        if(!std::isfinite(time)||time>dt)return {true,false,dt,support->separation,{}};
    }
    const Vec at=support->point+b.body.velocity*time;
    if(!finite(at))return {};
    return {true,true,time,support->separation,
            {at,p.normal,std::min(0.,support->separation),0.,0.,.2}};
}
// The instantaneous contact at the current pose is useful to dynamic
// solvers with angular movement. No impulse is returned for a positive gap;
// an initially overlapping shape is reported, not teleported out.
inline std::optional<ContactPoint> boxPlaneContact(const RigidSwimBody& b,Vec half,StaticPlane p,
    double friction=.5,double restitution=0.,double bounceThreshold=.2){
    auto s=boxPlaneSupport(b,half,p);
    if(!s||s->separation>0||!std::isfinite(friction)||friction<0||
       !std::isfinite(restitution)||restitution<0||restitution>1||
       !std::isfinite(bounceThreshold)||bounceThreshold<0)return {};
    return ContactPoint{s->point,p.normal,s->separation,friction,restitution,bounceThreshold};
}
enum class PlaneAdvanceStatus { Invalid, Accepted, InitialOverlap, RotationRequired };
struct PlaneAdvance {
    PlaneAdvanceStatus status=PlaneAdvanceStatus::Invalid;
    double advanced{},contactGap{},finalSeparation{},contactEnergyChange{};
    Vec anchorReaction{};
    unsigned contacts{};
};
// Conservative rotational clearance envelope for the existing midpoint
// body integrator. For any elapsed interval t, the total rotation angle
// cannot exceed |L|*t/min(I), so every vertex moves by at most r*min(2,angle).
inline double boxRotationTravel(const RigidSwimBody& b,Vec half,double dt){
    const double omegaBound=length(b.angularMomentum)/std::min({b.inertia.x,b.inertia.y,b.inertia.z});
    return length(half)*std::min(2.,omegaBound*dt);
}
// Advance an ALREADY force-staged body. No actuator, water, gravity or clock
// operations. A clear rotating sweep is accepted conservatively; a collision
// is supported only when angular motion is below the declared positional
// tolerance. Ambiguous rotation/initial overlap is explicitly rejected.
// All body writes commit only on success; outer tick owns body+water rollback.
inline PlaneAdvance advanceBoxPlane(RigidSwimBody& body,Vec half,StaticPlane plane,double dt=Step,
                                    double friction=0.,double restitution=0.){
    if(!std::isfinite(dt)||dt<=0||dt>Step||!std::isfinite(friction)||friction<0||
       !std::isfinite(restitution)||restitution<0||restitution>1)return {};
    const auto start=boxPlaneSupport(body,half,plane);
    if(!start)return {};
    const double tol=1e-10*std::max({half.x,half.y,half.z});
    if(!std::isfinite(tol)||tol<=0)return {};
    if(start->separation< -tol)return {PlaneAdvanceStatus::InitialOverlap};
    auto next=body;
    const auto travel=boxRotationTravel(next,half,dt);
    const double toward=std::max(0.,dot(next.body.velocity,plane.normal)*dt);
    if(!std::isfinite(travel)||!std::isfinite(toward))return {};
    PlaneAdvance out;
    if(start->separation>toward+travel+tol){
        if(!next.advance(dt))return {};
    }else{
        if(travel>tol*.25)return {PlaneAdvanceStatus::RotationRequired};
        const auto event=sweepBoxPlaneLinear(next,half,plane,dt);
        if(!event.valid)return {};
        if(!event.hit){
            if(!next.advance(dt))return {};
        }else{
            if(!next.advance(event.time))return {};
            const auto support=boxPlaneSupport(next,half,plane);
            if(!support||std::abs(support->separation)>tol)return {};
            // Record the signed gap separately. A predicted linear impact
            // within the declared numerical tolerance is a zero-gap contact
            // event, not a fabricated penetration or positional correction.
            out.contactGap=support->separation;
            ContactPoint point{support->point,plane.normal,0.,friction,restitution,.2};
            const auto response=solveContact(next,nullptr,point);
            if(!response.accepted)return {};
            out.anchorReaction=response.anchorReaction;
            out.contactEnergyChange=response.kineticChange;
            out.contacts=response.normalImpulse>0?1u:0u;
            const double remaining=dt-event.time;
            const double afterTravel=boxRotationTravel(next,half,remaining);
            const double afterToward=std::max(0.,dot(next.body.velocity,plane.normal)*remaining);
            if(!std::isfinite(afterTravel)||!std::isfinite(afterToward))return {};
            if(support->separation-afterToward-afterTravel< -tol)
                return {PlaneAdvanceStatus::RotationRequired};
            if(!next.advance(remaining))return {};
        }
    }
    const auto final=boxPlaneSupport(next,half,plane);
    if(!final||final->separation< -tol)return {};
    out.finalSeparation=final->separation;
    out.advanced=dt;out.status=PlaneAdvanceStatus::Accepted;
    body=next;
    return out;
}

}
