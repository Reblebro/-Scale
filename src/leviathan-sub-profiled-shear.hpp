#pragma once
#include "leviathan-sub-resistance.hpp"
#include "leviathan-water-properties.hpp"

namespace leviathan {
// ITTC-1957 model-ship correlation line, resistance test 7.5-02-02-01.
// https://www.ittc.info/media/11780/75-02-02-01.pdf
// This is an engineering reference envelope, not the published validity
// range of the formula, and not a calibrated submerged-hull drag law.
inline std::optional<double> hullSkinCoefficient(double re){
    if(!std::isfinite(re)||re<1e6||re>1e9)return {};
    const double d=std::log10(re)-2.;
    return .075/(d*d);
}
struct HullShearGeometry {
    std::array<ShearSurface,128> surfaces{};
    double area{};
};
// Midpoint surface quadrature of the existing hull ellipsoid proxy.
// Full wet geometry only. Unlike form area this is actual proxy surface
// area, not projected area or displaced volume. No new hull inertia.
inline std::optional<HullShearGeometry> hullShearGeometry(const PilotedSub& sub){
    if(!sub.valid()||!contactBodyValid(sub.rigid))return {};
    const Vec h=sub.halfExtent;
    const Vec up=inverseRotate(sub.rigid.orientation,{0,1,0});
    const double top=std::hypot(std::hypot(h.x*up.x,h.y*up.y),h.z*up.z);
    if(!std::isfinite(top)||sub.rigid.body.position.y+top>0||sub.rigid.body.submerged()!=1.)return {};
    HullShearGeometry result;
    constexpr unsigned N=8,M=16;
    constexpr double dTheta=Pi/N,dPhi=2*Pi/M;
    for(unsigned i=0;i<N;++i)for(unsigned j=0;j<M;++j){
        const double theta=(i+.5)*dTheta,phi=(j+.5)*dPhi;
        const double st=std::sin(theta),ct=std::cos(theta),sp=std::sin(phi),cp=std::cos(phi);
        const Vec local{h.x*st*cp,h.y*ct,h.z*st*sp};
        const Vec a{h.x*ct*cp,-h.y*st,h.z*ct*sp},b{-h.x*st*sp,0,h.z*st*cp};
        const double area=length(cross(a,b))*dTheta*dPhi;
        const Vec n=unit({local.x/h.x/h.x,local.y/h.y/h.y,local.z/h.z/h.z});
        if(!std::isfinite(area)||area<=0||length(n)<.5)return {};
        auto& panel=result.surfaces[i*M+j];
        panel.offset=scalevr::rotate(sub.rigid.orientation,local);
        panel.normal=scalevr::rotate(sub.rigid.orientation,n);
        panel.area=area;result.area+=area;
    }
    if(!std::isfinite(result.area)||result.area<=0)return {};
    return result;
}
struct ProfiledHullShear {
    bool accepted{};
    double reynolds{},coefficient{},wettedArea{},flatPlateForceReference{};
    ShearReport shear{};
};
// Smooth-wall engineering comparison only: apply mean ITTC coefficient
// to initial local tangent slip. Equivalent closure length 2*nu/(Cf*|u_t|)
// reproduces the quadratic tangent stress at the sampled state; it is NOT
// a physical boundary-layer thickness. The Dipper primitive handles finite
// effective mass, torque, reaction and passive slip limiting.
// No form drag, hydrostatics, pressure traction, or thrust is applied.
// Do not combine with an unseparated total drag coefficient.
inline ProfiledHullShear applyProfiledHullShear(PilotedSub& sub,LocalWater& water,
    double temperature,double salinity,double dt=Step){
    auto properties=nearSurfaceWater(temperature,salinity);
    if(!properties||!PilotedSub::validWater(water)||!std::isfinite(dt)||dt<=0||dt>Step||
       water.density!=properties->density||water.cellMass!=properties->density*water.cellSize*water.cellSize*water.cellSize)return {};
    auto geometry=hullShearGeometry(sub);
    if(!geometry)return {};
    auto center=water.sample(sub.rigid.body.position);
    if(!center||!finite(center->velocity))return {};
    const Vec slip=sub.rigid.body.velocity-center->velocity;
    const double speed=std::hypot(std::hypot(slip.x,slip.y),slip.z);
    const double re=speed*(2.*sub.halfExtent.z)/properties->kinematicViscosity;
    const auto cf=hullSkinCoefficient(re);
    if(!cf)return {};
    for(auto& panel:geometry->surfaces){
        auto sample=water.sample(sub.rigid.body.position+panel.offset);
        if(!sample||!finite(sample->velocity))return {};
        const Vec relative=sub.rigid.pointVelocity(panel.offset)-sample->velocity;
        const Vec n=unit(panel.normal);
        const Vec tangent=cross(n,cross(relative,n));
        const double u=length(tangent),relativeSpeed=length(relative);
        if(!std::isfinite(u)||!std::isfinite(relativeSpeed))return {};
        if(u<=std::max(1e-12,64.*std::numeric_limits<double>::epsilon()*relativeSpeed)){panel.wetFraction=0;continue;}
        panel.layerThickness=2.*properties->kinematicViscosity/(*cf*u);
        if(!std::isfinite(panel.layerThickness)||panel.layerThickness<=0)return {};
    }
    const double reference=.5*properties->density*(*cf)*geometry->area*speed*speed;
    if(!std::isfinite(reference))return {};
    auto next=sub;auto field=water;
    auto shear=applyProfiledSurfaceShear(next.rigid,field,temperature,salinity,geometry->surfaces,dt);
    if(!shear.accepted)return {};
    sub=next;water=field;
    return {true,re,*cf,geometry->area,reference,shear};
}
}
