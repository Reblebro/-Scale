#pragma once
#include "leviathan-piloted-sub.hpp"
#include "leviathan-contact-impulse.hpp"

namespace leviathan {
// One anchored plane and conservative bounding sphere around the hull.
// The plane normal points into traversable space; offset is n dot planePoint.
// Not an exact rotated hull, terrain query, manifold or multi-contact solver.
// Uses W05's impulse solver and W01's existing body advancement.
struct HullPlane {
    Vec inward{0,1,0};
    double offset{},friction=.4,restitution=0.;
};
struct HullContactReport {
    PilotReport pilot{};
    ContactResult contact{};
    double impactTime{};
    bool hit{};
};
inline bool stepHullPlane(PilotedSub& sub,LocalWater& water,PilotCommand command,
                          HullPlane plane,HullContactReport& report,double dt=Step){
    report={};
    const double norm=length(plane.inward);
    if(!std::isfinite(norm)||std::abs(norm-1.)>1e-9||!std::isfinite(plane.offset)||
       !std::isfinite(plane.friction)||plane.friction<0||
       !std::isfinite(plane.restitution)||plane.restitution<0||plane.restitution>1||
       !contactBodyValid(sub.rigid)||!sub.valid())return false;
    const double radius=length(sub.halfExtent);
    const double tolerance=1e-9*std::max(1.,radius);
    if(!std::isfinite(radius)||radius<=0)return false;
    auto clearance=[&](const PilotedSub& s){
        return dot(plane.inward,s.rigid.body.position)-plane.offset-radius;
    };
    const double initial=clearance(sub);
    if(!std::isfinite(initial)||initial < -tolerance)return false;
    auto next=sub;auto field=water;HullContactReport trial;
    if(!next.applyForces(field,command,trial.pilot,dt))return false;
    const double vn=dot(plane.inward,next.rigid.body.velocity);
    if(!std::isfinite(vn))return false;
    if(vn<0&&initial+vn*dt<=0){
        trial.hit=true;
        trial.impactTime=std::clamp(std::max(0.,initial)/(-vn),0.,dt);
        if(!next.rigid.advance(trial.impactTime))return false;
        const Vec point=next.rigid.body.position-plane.inward*radius;
        trial.contact=solveContact(next.rigid,nullptr,{point,plane.inward*(-1.),0.,
            plane.friction,plane.restitution,.2});
        if(!trial.contact.accepted||!next.rigid.advance(dt-trial.impactTime))return false;
    }else if(!next.rigid.advance(dt))return false;
    if(!contactBodyValid(next.rigid)||!std::isfinite(clearance(next))||clearance(next)<-tolerance)return false;
    sub=next;water=field;report=trial;
    return true;
}
}
