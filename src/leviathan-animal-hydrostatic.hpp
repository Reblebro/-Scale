#pragma once
#include "leviathan-animal-resistance.hpp"

namespace leviathan {
// Analytic constant-density hydrostatics for the existing smooth segment
// geometry. This is an alternative to spherical proxy or mesh pressure,
// NEVER an additional buoyancy or resolved pressure force.
struct AnimalHydrostaticReport {
    double submergedFraction{},displacedVolume{};
    Vec buoyancyCenterOffset{},force{},torque{};
};
inline std::optional<AnimalHydrostaticReport> animalHydrostatic(
    const RigidSwimBody& body,double lengthM,double surfaceY,double density){
    const auto shape=AnimalSurface::from(lengthM,body.body.volume);
    const double norm=std::hypot(std::hypot(body.orientation.x,body.orientation.y),
                                 std::hypot(body.orientation.z,body.orientation.w));
    if(!shape||!body.valid()||!std::isfinite(norm)||std::abs(norm-1.)>1e-8||
       !std::isfinite(surfaceY)||!std::isfinite(density)||density<=0)return {};
    // Ellipsoid = rotated diag(b,b,a) unit ball. Transform the horizontal
    // plane to that ball; its normal is A^T world-up. The cap volume ratio
    // is unchanged by the affine map and so is its transformed centroid.
    const Vec up=inverseRotate(body.orientation,{0,1,0});
    const Vec n{shape->b*up.x,shape->b*up.y,shape->a*up.z};
    const double support=length(n),level=surfaceY-body.body.position.y;
    if(!std::isfinite(support)||support<=0||!std::isfinite(level))return {};
    AnimalHydrostaticReport r;
    if(level<=-support)return r;
    if(level>=support)r.submergedFraction=1.;
    else{
        const double h=std::clamp(1.+level/support,0.,2.);
        r.submergedFraction=h*h*(3.-h)/4.;
        // Stable cap centroid: cancel h² analytically rather than divide
        // two tiny values near first water contact.
        const double centroid=-3.*(2.-h)*(2.-h)/(4.*(3.-h));
        const Vec p=n*(centroid/support);
        r.buoyancyCenterOffset=scalevr::rotate(body.orientation,
            {shape->b*p.x,shape->b*p.y,shape->a*p.z});
    }
    r.displacedVolume=body.body.volume*r.submergedFraction;
    r.force={0,density*Gravity*r.displacedVolume,0};
    r.torque=cross(r.buoyancyCenterOffset,r.force);
    if(!finite(r.force)||!finite(r.torque)||!finite(r.buoyancyCenterOffset)||
       !std::isfinite(r.displacedVolume))return {};
    return r;
}
// Optional staged external hydrostatic + gravity load. No pressure reaction
// into the dynamic field is asserted: this model assumes an imposed static
// hydrostatic background. Caller owns coherent work and tick accounting.
inline std::optional<std::array<AnimalHydrostaticReport,2>> applyAnimalHydrostaticPair(
    DynamicTail& animal,double surfaceY,double density,double dt=Step){
    if(!std::isfinite(dt)||dt<=0||dt>Step)return {};
    auto trial=animal;
    const auto torso=animalHydrostatic(trial.torso,trial.species.length-trial.tailLength,surfaceY,density);
    const auto tail=animalHydrostatic(trial.tail,trial.tailLength,surfaceY,density);
    if(!torso||!tail)return {};
    auto load=[&](RigidSwimBody& b,const AnimalHydrostaticReport& r){
        b.body.velocity.y+=(r.force.y/b.body.mass-Gravity)*dt;
        b.angularMomentum+=r.torque*dt;
        return b.valid()&&std::isfinite(b.energy());
    };
    if(!load(trial.torso,*torso)||!load(trial.tail,*tail))return {};
    animal=trial;return std::array{*torso,*tail};
}
}
