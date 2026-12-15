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
}
