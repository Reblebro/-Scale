#pragma once
#include "leviathan-swim3d.hpp"
#include <span>

namespace leviathan {
// Reduced-order Newtonian wall-shear closure: tau = mu * tangentialSlip / layer.
// Layer thickness is an explicit model parameter, NOT the simulation grid
// spacing or a measured turbulent boundary layer. No form/pressure drag,
// lift or propulsion here. Do not add to a drag coefficient that already
// includes skin friction without recalibrating the force decomposition.
struct ShearSurface {
    Vec offset{},normal{0,1,0}; // world-space from COM, outward normal
    double area{},wetFraction{1.},dynamicViscosity{.001},layerThickness{.01};
};
struct ShearReport {
    bool accepted{};
    unsigned applied{};
    Vec bodyImpulse{},bodyAngularImpulse{};
    double dissipated{};
};
inline ShearReport applySurfaceShear(RigidSwimBody& body,LocalWater& water,
                                    std::span<const ShearSurface> surfaces,double dt=Step){
    if(!body.valid()||!std::isfinite(dt)||dt<=0||dt>Step||
       !std::isfinite(water.cellSize)||water.cellSize<=0||
       !std::isfinite(water.cellMass)||water.cellMass<=0||
       !std::isfinite(water.density)||water.density<=0||!finite(water.origin)||
       surfaces.size()>128)return {};
    for(Vec v:water.velocity)if(!finite(v))return {};
    auto trialBody=body;
    auto trialWater=water;
    ShearReport out;
    for(const auto& s:surfaces){
        const double nLength=length(s.normal);
        if(!finite(s.offset)||!finite(s.normal)||!std::isfinite(nLength)||nLength<1e-10||
           !std::isfinite(s.area)||s.area<0||
           !std::isfinite(s.wetFraction)||s.wetFraction<0||s.wetFraction>1||
           !std::isfinite(s.dynamicViscosity)||s.dynamicViscosity<0||
           !std::isfinite(s.layerThickness)||s.layerThickness<=0)return {};
        if(s.area==0||s.wetFraction==0||s.dynamicViscosity==0)continue;
        const Vec n=s.normal/nLength;
        auto sample=trialWater.sample(trialBody.body.position+s.offset);
        if(!sample||!finite(sample->velocity)||!std::isfinite(sample->inverseMass)||
           sample->inverseMass<=0)return {};
        const Vec relative=trialBody.pointVelocity(s.offset)-sample->velocity;
        if(!finite(relative))return {};
        // Cross-product projection avoids subtracting nearly equal vectors
        // when slip is almost entirely normal to the surface.
        const Vec tangent=cross(n,cross(relative,n));
        const double speed=length(tangent);
        const double relativeSpeed=length(relative);
        if(!std::isfinite(speed)||!std::isfinite(relativeSpeed))return {};
        if(speed<=std::max(1e-12,64.*std::numeric_limits<double>::epsilon()*relativeSpeed))continue;
        const Vec direction=tangent*(-1./speed);
        const Vec lever=cross(s.offset,direction);
        const double inverse=1./trialBody.body.mass+sample->inverseMass+
                              dot(lever,trialBody.inverseInertia(lever));
        const double damping=s.dynamicViscosity*(s.area*s.wetFraction)/s.layerThickness;
        if(!std::isfinite(inverse)||inverse<=0||!std::isfinite(damping)||damping<0)return {};
        // Exact scalar slip decay with fixed direction/effective mass for
        // this substep. Handles stiff layers without overshooting equilibrium.
        const double exponent=damping*inverse*dt;
        if(!std::isfinite(exponent))return {};
        const double requested=(speed/inverse)*(-std::expm1(-exponent));
        if(!std::isfinite(requested)||requested<0)return {};
        if(requested==0)continue;
        const double opposing=dot(relative,direction);
        if(!std::isfinite(opposing)||opposing>=0)return {};
        const auto r=pointImpulse(trialBody,trialWater,s.offset,direction,requested,0.);
        if(!std::isfinite(r.impulse)||r.impulse<0)return {};
        const Vec impulse=direction*r.impulse;
        const double dissipated=-r.impulse*(opposing+.5*r.impulse*inverse);
        if(!std::isfinite(dissipated)||dissipated<0)return {};
        out.bodyImpulse+=impulse;out.bodyAngularImpulse+=cross(s.offset,impulse);
        out.dissipated+=dissipated;
        if(r.impulse>0)++out.applied;
        if(!trialBody.valid()||!finite(out.bodyImpulse)||!finite(out.bodyAngularImpulse)||
           !std::isfinite(out.dissipated))return {};
    }
    for(Vec v:trialWater.velocity)if(!finite(v))return {};
    body=trialBody;water=trialWater;out.accepted=true;
    return out;
}
}
