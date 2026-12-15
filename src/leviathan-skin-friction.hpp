#pragma once
#include "leviathan-water-properties.hpp"

namespace leviathan {
// Explicit closures, not automatic transition prediction. Blasius: smooth,
// zero-pressure-gradient laminar flat plate, mean coefficient over length L.
// ITTC-1957: model-ship correlation line, not universal animal skin friction.
// References: https://majidbastankhah.github.io/l4-fluid-mechanics/notes/ch4.html
// https://www.ittc.info/media/10176/75-02-02-021.pdf equation (5).
enum class FrictionRegime { LaminarFlatPlate, ITTC1957 };
struct SkinFriction {
    double reynolds{},coefficient{},force{},power{};
};
inline std::optional<SkinFriction> skinFriction(double temperature,double salinity,
    double speed,double lengthM,double wettedArea,FrictionRegime regime){
    const auto p=nearSurfaceWater(temperature,salinity);
    if(!p||!std::isfinite(speed)||speed<0||!std::isfinite(lengthM)||lengthM<=0||
       !std::isfinite(wettedArea)||wettedArea<0)return {};
    if(regime!=FrictionRegime::LaminarFlatPlate&&regime!=FrictionRegime::ITTC1957)return {};
    if(speed==0||wettedArea==0)return SkinFriction{};
    const double re=(speed/p->kinematicViscosity)*lengthM;
    if(!std::isfinite(re))return {};
    double cf{};
    // Conservative engineering usage windows, not universal transition limits.
    if(regime==FrictionRegime::LaminarFlatPlate){
        if(re<1e4||re>5e5)return {};
        cf=1.328/std::sqrt(re);
    }else{
        if(re<1e6||re>1e9)return {};
        const double d=std::log10(re)-2.;
        cf=.075/(d*d);
    }
    const double force=.5*p->density*speed*speed*wettedArea*cf;
    const double power=force*speed;
    if(!std::isfinite(force)||!std::isfinite(power)||force<=0)return {};
    return SkinFriction{re,cf,force,power};
}
// Single equivalent wetted surface, mean flow and length supplied by caller.
// Reuse the existing passive conservative shear impulse; linearize the
// resistance about the sampled slip for this tick. No pose advance. This
// is not a resolved boundary layer or a whole-hull resistance prediction.
// Recompute each tick and do not also apply an inclusive drag coefficient.
// Unsupported Re is an explicit rejection; caller needs another validated
// regime/geometry closure before activating this in arbitrary gameplay.
inline ShearReport applyCorrelatedSkinFriction(RigidSwimBody& body,LocalWater& water,
    double temperature,double salinity,Vec offset,Vec normal,double lengthM,
    double wettedArea,FrictionRegime regime,double dt=Step){
    const auto p=nearSurfaceWater(temperature,salinity);
    const double n=length(normal);
    if(!p||!body.valid()||!finite(offset)||!finite(normal)||!std::isfinite(n)||n<1e-10||
       !std::isfinite(dt)||dt<=0||dt>Step||!std::isfinite(water.cellSize)||water.cellSize<=0||
       water.density!=p->density||water.cellMass!=p->density*water.cellSize*water.cellSize*water.cellSize)return {};
    for(Vec v:water.velocity)if(!finite(v))return {};
    const auto sample=water.sample(body.body.position+offset);
    if(!sample)return {};
    const Vec unitNormal=normal/n,relative=body.pointVelocity(offset)-sample->velocity;
    const double speed=length(relative-unitNormal*dot(relative,unitNormal));
    const auto f=skinFriction(temperature,salinity,speed,lengthM,wettedArea,regime);
    if(!f)return {};
    if(f->force==0){ShearReport r;r.accepted=true;return r;}
    // mu*A/delta = F/U; effective layer is a derived linearization,
    // not a claim about the physical boundary-layer thickness.
    const double layer=2.*p->dynamicViscosity/(p->density*f->coefficient*speed);
    if(!std::isfinite(layer)||layer<=0)return {};
    const ShearSurface s{offset,unitNormal,wettedArea,1.,p->dynamicViscosity,layer};
    return applySurfaceShear(body,water,std::span<const ShearSurface>(&s,1),dt);
}
}
