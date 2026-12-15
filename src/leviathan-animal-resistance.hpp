#pragma once
#include "leviathan-dynamic-tail.hpp"
#include "leviathan-water-properties.hpp"

namespace leviathan {
// Reference-only, fully submerged smooth spheroid closure. Does not own
// thrust, gravity, buoyancy, pressure projection, contact or advancement.
// Pressure-only Cd is an explicit input, NOT the legacy aggregate drag Cd.
enum class SkinReference {LaminarPlate,ITTCTurbulent};
inline std::optional<double> referenceSkinCf(double re,SkinReference mode){
    if(!std::isfinite(re))return {};
    if(mode==SkinReference::LaminarPlate && re>=1e3&&re<=5e5)return 1.328/std::sqrt(re);
    if(mode==SkinReference::ITTCTurbulent && re>=1e6&&re<=1e9){
        const double q=std::log10(re)-2;
        return .075/(q*q);
    }
    return {};
}
struct AnimalSurface {
    double a{},b{}; // axial and transverse semiaxes, metres
    static std::optional<AnimalSurface> from(double length,double volume){
        if(!std::isfinite(length)||!std::isfinite(volume)||length<=0||volume<=0)return {};
        const double a=length*.5,b=std::sqrt(3*volume/(4*Pi*a));
        if(!std::isfinite(b)||b<=0||b>a)return {}; // prolate only
        return AnimalSurface{a,b};
    }
    double area()const{
        if(a==b)return 4*Pi*b*b;
        const double e=std::sqrt(std::max(0.,1-b*b/(a*a)));
        if(e<1e-8)return 4*Pi*b*b;
        return 2*Pi*b*b*(1+a*std::asin(e)/(b*e));
    }
    double projected(Vec n)const{
        return Pi*a*b*b*length({n.x/b,n.y/b,n.z/a});
    }
    // Midpoint ring quadrature with analytic total-area normalization.
    // Full surface normals and moment arms, not render mesh.
    std::array<ShearSurface,64> stations(Orientation q,double layer)const{
        std::array<ShearSurface,64> result{};
        double total=0;
        for(int i=0;i<8;++i)for(int j=0;j<8;++j){
            const double u=-1+(i+.5)*.25,phi=(j+.5)*Pi/4;
            const double r=b*std::sqrt(1-u*u);
            const Vec p{r*std::cos(phi),r*std::sin(phi),a*u};
            const Vec n=unit({p.x/(b*b),p.y/(b*b),p.z/(a*a)});
            const double dA=b*std::sqrt(a*a*(1-u*u)+b*b*u*u)*.25*Pi/4;
            auto& s=result[i*8+j];
            s.offset=scalevr::rotate(q,p);s.normal=scalevr::rotate(q,n);
            s.area=dA;s.layerThickness=layer;total+=dA;
        }
        for(auto& s:result)s.area*=area()/total;
        return result;
    }
};
struct AnatomyResistanceReport {
    bool accepted{};
    double reynolds{},cf{},projectedArea{},wettedArea{},formDissipated{},skinDissipated{};
    Vec formImpulse{},skinImpulse{},skinTorque{};
};
inline AnatomyResistanceReport applyAnimalResistance(RigidSwimBody& body,LocalWater& water,
        double lengthM,double pressureCd,bool skin,SkinReference mode,double t,double salinity,double dt=Step){
    AnatomyResistanceReport r;
    const auto profile=nearSurfaceWater(t,salinity);
    const auto shape=AnimalSurface::from(lengthM,body.body.volume);
    if(!profile||!shape||!body.valid()||!std::isfinite(pressureCd)||pressureCd<0||
       !std::isfinite(dt)||dt<=0||dt>Step||!std::isfinite(water.cellSize)||water.cellSize<=0||
       !finite(water.origin)||water.density!=profile->density||
       water.cellMass!=profile->density*water.cellSize*water.cellSize*water.cellSize||
       body.body.position.y+shape->a>=0)return r;
    for(Vec v:water.velocity)if(!finite(v))return r;
    auto b=body;auto w=water;
    auto sample=w.sample(b.body.position);if(!sample)return r;
    const Vec relative=b.body.velocity-sample->velocity;
    const double speed=length(relative);
    if(!std::isfinite(speed))return r;
    r.wettedArea=shape->area();
    if(speed>1e-12){
        r.projectedArea=shape->projected(inverseRotate(b.orientation,relative/speed));
        r.reynolds=speed*lengthM/profile->kinematicViscosity;
        if(skin){
            const auto cf=referenceSkinCf(r.reynolds,mode);if(!cf)return r;
            r.cf=*cf;
        }
        // Form pressure alone: actual projected area; paired passive impulse
        // at the COM. No pressure torque or resolved mask pressure in this mode.
        if(pressureCd>0){
            const double inverse=1/b.body.mass+sample->inverseMass;
            const double request=.5*w.density*pressureCd*r.projectedArea*speed*speed*dt;
            if(!std::isfinite(request))return r;
            const auto j=pointImpulse(b,w,{},relative*(-1/speed),request,0.);
            r.formImpulse=relative*(-j.impulse/speed);
            r.formDissipated=j.impulse*(speed-.5*j.impulse*inverse);
        }
    }
    if(skin){
        // A plate-mean Cf is a reference coefficient, not a fish measurement.
        // Match tau=0.5*rho*Cf*U² to the existing shear closure mu*U/delta.
        // Freeze the equivalent layer from the pre-load reference speed.
        // Curved local slip then determines actual shear, including torque.
        if(speed<=1e-12){
            // No justified reference speed for pure rotation/nonuniform flow.
            // Accept only genuinely quiescent surface slip; do not silently
            // discard a requested resistance mode.
            for(auto s:shape->stations(b.orientation,1.)){
                auto v=w.sample(b.body.position+s.offset);
                if(!v||length(b.pointVelocity(s.offset)-v->velocity)>1e-12)return r;
            }
        }else{
            const double layer=2*profile->dynamicViscosity/(w.density*r.cf*speed);
            if(!std::isfinite(layer)||layer<=0)return r;
            auto stations=shape->stations(b.orientation,layer);
            auto shear=applyProfiledSurfaceShear(b,w,t,salinity,stations,dt);
            if(!shear.accepted)return r;
            r.skinImpulse=shear.bodyImpulse;r.skinTorque=shear.bodyAngularImpulse;
            r.skinDissipated=shear.dissipated;
        }
    }
    if(!b.valid()||!std::isfinite(r.formDissipated)||r.formDissipated<0||
       !std::isfinite(r.skinDissipated)||r.skinDissipated<0)return r;
    for(Vec v:w.velocity)if(!finite(v))return r;
    body=b;water=w;r.accepted=true;return r;
}
// Atomic two-segment resistance-only stage. The caller must use this IN
// PLACE OF dragImpulse on both segments, never in addition. No pose update.
inline std::optional<std::array<AnatomyResistanceReport,2>> applyAnimalPairResistance(
        DynamicTail& animal,LocalWater& water,std::array<double,2> pressureCd,
        bool skin,SkinReference mode,double t,double salt,double dt=Step){
    auto a=animal;auto w=water;
    const auto torso=applyAnimalResistance(a.torso,w,a.species.length-a.tailLength,pressureCd[0],skin,mode,t,salt,dt);
    if(!torso.accepted)return {};
    const auto tail=applyAnimalResistance(a.tail,w,a.tailLength,pressureCd[1],skin,mode,t,salt,dt);
    if(!tail.accepted)return {};
    animal=a;water=w;return std::array{torso,tail};
}
}
