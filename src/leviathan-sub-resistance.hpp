#pragma once
#include "leviathan-piloted-sub.hpp"
#include "leviathan-contact-impulse.hpp"

namespace leviathan {
// Form resistance only. Ellipsoid aspect ratio is a geometric proxy;
// the existing calibrated-in-game forward reference area and Cd stay
// unchanged. The ellipsoid is NOT used for displaced volume/inertia.
// Skin friction, viscosity and pressure traction belong to separate models.
inline std::optional<double> hullFormArea(const PilotedSub& sub,Vec worldDirection){
    if(!sub.valid()||!contactBodyValid(sub.rigid)||!finite(worldDirection))return {};
    const double speed=std::hypot(std::hypot(worldDirection.x,worldDirection.y),worldDirection.z);
    if(!std::isfinite(speed)||speed<1e-12)return {};
    const Vec n=inverseRotate(sub.rigid.orientation,worldDirection/speed);
    const auto h=sub.halfExtent;
    // Ellipsoid projected area pi*a*b*c*sqrt((nx/a)^2+...).
    // Divide by forward projection pi*a*b, then multiply by legacy area.
    const double ratio=std::hypot(std::hypot(n.x*(h.z/h.x),n.y*(h.z/h.y)),n.z);
    const double area=sub.rigid.body.area*ratio;
    if(!std::isfinite(area)||area<0)return {};
    return area;
}
struct HullFormReport {
    bool accepted{};
    Vec impulse{},torqueImpulse{};
    unsigned stations{};
    double dissipation{};
};
// Fully submerged, unmasked, finite field reference mode only. This
// REPLACES passiveDrag, never supplements it; caller owns other forces,
// the body advance, and pressure/shear ownership. No gravity or thrust here.
inline HullFormReport applyHullFormResistance(PilotedSub& sub,LocalWater& water,double dt=Step){
    if(!sub.valid()||!contactBodyValid(sub.rigid)||!PilotedSub::validWater(water)||
       !std::isfinite(dt)||dt<=0||dt>Step)return {};
    const auto h=sub.halfExtent;
    const Vec up=inverseRotate(sub.rigid.orientation,{0,1,0});
    const double top=std::hypot(std::hypot(up.x*h.x,up.y*h.y),up.z*h.z);
    if(!std::isfinite(top)||sub.rigid.body.position.y+top>0||sub.rigid.body.submerged()!=1.)return {};
    auto next=sub;auto field=water;
    HullFormReport report;
    const double before=next.rigid.energy()+field.kineticEnergy();
    if(!std::isfinite(before))return {};
    for(int axis=0;axis<3;++axis)for(int sign:{-1,1}){
        Vec local{};local[axis]=sign*h[axis];
        const Vec r=scalevr::rotate(next.rigid.orientation,local);
        const auto sample=field.sample(next.rigid.body.position+r);
        if(!sample)return {}; // no silent missing surface fraction
        ++report.stations;
        const Vec relative=next.rigid.pointVelocity(r)-sample->velocity;
        const double speed=std::hypot(std::hypot(relative.x,relative.y),relative.z);
        if(!std::isfinite(speed))return {};
        if(speed<1e-10)continue;
        const auto area=hullFormArea(next,relative);
        if(!area)return {};
        const double requested=.5*field.density*next.rigid.body.drag*(*area/6.)*speed*speed*dt;
        if(!std::isfinite(requested)||requested<0)return {};
        if(requested==0)continue;
        const Vec n=relative*(-1./speed);
        const auto result=pointImpulse(next.rigid,field,r,n,requested,0.);
        const Vec impulse=n*result.impulse;
        report.impulse+=impulse;
        report.torqueImpulse+=cross(r,impulse);
    }
    const double after=next.rigid.energy()+field.kineticEnergy();
    if(!std::isfinite(after)||!finite(report.impulse)||!finite(report.torqueImpulse)||
       !next.valid()||!PilotedSub::validWater(field)||after-before>1e-10*std::max(1.,before))return {};
    report.dissipation=std::max(0.,before-after);
    report.accepted=true;sub=next;water=field;
    return report;
}
}
