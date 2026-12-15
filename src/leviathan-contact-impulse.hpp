#pragma once
#include "leviathan-swim3d.hpp"

namespace leviathan {
// Contact normal points from A towards B. Both impulses act at the same
// world-space point. A null B denotes an anchored, stationary surface;
// its reaction is reported, not counted as closed-system conservation.
// No pose correction, no integration, no contact generation in this solver.
struct ContactPoint {
    Vec point{},normal{};
    double separation{}; // metres; negative means overlap
    double friction=.5,restitution=0.;
    double bounceThreshold=.2; // m/s; suppress restitution at resting contact
};
struct ContactResult {
    bool accepted{};
    double normalImpulse{},normalVelocityBefore{},normalVelocityAfter{},kineticChange{};
    Vec tangentImpulse{},anchorReaction{};
};
inline bool contactBodyValid(const RigidSwimBody& b){
    const auto q=b.orientation;
    return b.valid()&&std::abs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1.)<1e-6;
}
inline ContactResult solveContact(RigidSwimBody& a,RigidSwimBody* b,const ContactPoint& contact){
    if(b==&a||!contactBodyValid(a)||(b&&!contactBodyValid(*b))||
       !finite(contact.point)||!finite(contact.normal)||
       !std::isfinite(contact.separation)||!std::isfinite(contact.friction)||contact.friction<0||
       !std::isfinite(contact.restitution)||contact.restitution<0||contact.restitution>1||
       !std::isfinite(contact.bounceThreshold)||contact.bounceThreshold<0)return {};
    const double norm=length(contact.normal);
    if(!std::isfinite(norm)||norm<1e-12)return {};
    const Vec n=contact.normal/norm;
    auto x=a; RigidSwimBody y;if(b)y=*b;
    const Vec ra=contact.point-x.body.position,rb=b?contact.point-y.body.position:Vec{};
    auto relative=[&](){return (b?y.pointVelocity(rb):Vec{})-x.pointVelocity(ra);};
    auto response=[&](Vec direction){
        Vec effect=direction/x.body.mass+cross(x.inverseInertia(cross(ra,direction)),ra);
        if(b)effect+=direction/y.body.mass+cross(y.inverseInertia(cross(rb,direction)),rb);
        return effect;
    };
    auto apply=[&](Vec j){
        x.body.velocity+=j*(-1./x.body.mass);x.angularMomentum+=cross(ra,j*(-1.));
        if(b){y.body.velocity+=j/y.body.mass;y.angularMomentum+=cross(rb,j);}
    };
    const double vn=dot(relative(),n),before=x.energy()+(b?y.energy():0.);
    if(!finite(ra)||!finite(rb)||!std::isfinite(vn)||!std::isfinite(before))return {};
    // A positive separation or a separating contact is not an impact.
    if(contact.separation>0||vn>=0)return {true,0,vn,vn,0,{},{}};
    const double k=dot(response(n),n);
    if(!std::isfinite(k)||k<=0)return {};
    const double restitution=-vn>=contact.bounceThreshold?contact.restitution:0.;
    double j=-(1.+restitution)*vn/k;
    if(!std::isfinite(j)||j<0)return {};
    apply(n*j);
    Vec tangent=relative()-n*dot(relative(),n),jt{};
    const double speed=length(tangent);
    if(!std::isfinite(speed))return {};
    if(speed>1e-12&&contact.friction>0){
        const Vec t=tangent/speed;
        const Vec influence=response(t);
        const double kt=dot(influence,t);
        if(!std::isfinite(kt)||kt<=0)return {};
        // One directional Coulomb row. Bound tangential impulse to avoid
        // reversing slip or creating a new closing normal velocity.
        double amount=std::min(speed/kt,contact.friction*j);
        const double coupling=dot(influence,n),available=std::max(0.,dot(relative(),n));
        if(!std::isfinite(coupling)||!std::isfinite(available))return {};
        if(coupling>0)amount=std::min(amount,available/coupling);
        if(!std::isfinite(amount)||amount<0)return {};
        jt=t*(-amount);apply(jt);
    }
    const double after=x.energy()+(b?y.energy():0.),vAfter=dot(relative(),n);
    const double residualTolerance=1e-10*std::max(1.,std::abs(vn));
    // Transactional finite-state/energy validation. No position bias can
    // manufacture kinetic energy; penetration is left to the caller's CCD
    // or explicitly accounted constraint stabilization.
    if(!contactBodyValid(x)||(b&&!contactBodyValid(y))||!std::isfinite(after)||
       !std::isfinite(vAfter)||vAfter< -residualTolerance||
       after-before>1e-10*std::max(1.,before))return {};
    a=x;if(b)*b=y;
    return {true,j,vn,vAfter,after-before,jt,b?Vec{}:n*j+jt};
}
}
