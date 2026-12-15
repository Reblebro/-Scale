#pragma once
#include "leviathan-contact-impulse.hpp"

namespace leviathan {
// Constant-velocity spherical proxy sweep within one physical interval.
// The body kernel still owns advancement; this query never changes state.
// Not a hull/mesh CCD method, and no arbitrary collision impulse is generated.
struct SphereImpact {
    double time{};
    ContactPoint contact{};
    double distanceResidual{}; // metres; nonzero exposes numerical TOI error
};
inline std::optional<SphereImpact> sweptSpheres(Vec a,Vec av,double ar,Vec b,Vec bv,double br,double dt){
    if(!finite(a)||!finite(av)||!finite(b)||!finite(bv)||
       !std::isfinite(ar)||ar<=0||!std::isfinite(br)||br<=0||
       !std::isfinite(dt)||dt<0||dt>Step)return {};
    const Vec offset=b-a,relative=bv-av,travel=relative*dt;
    const double radius=ar+br;
    if(!finite(offset)||!finite(travel)||!std::isfinite(radius))return {};
    const double scale=std::max({radius,std::abs(offset.x),std::abs(offset.y),std::abs(offset.z),
        std::abs(travel.x),std::abs(travel.y),std::abs(travel.z)});
    if(!std::isfinite(scale)||scale<=0)return {};
    // Scale before products; retain the same calculation for very small
    // and very large spheres. Avoid accepting an under-resolved radius.
    const double r=radius/scale;
    if(r<1e-12)return {};
    const Vec p=offset/scale,v=travel/scale;
    const double distance=length(p);
    const bool initiallyTouching=distance<=r;
    double f=0.;
    if(!initiallyTouching){
        const double speed2=dot(v,v),approach=dot(p,v);
        if(speed2<=0||approach>=0)return {};
        const Vec crossTerm=cross(p,v);
        // Equivalent to (p·v)^2-|v|²(|p|²-r²), without subtracting
        // the large parallel contribution for near-head-on sweeps.
        const double disc=std::fma(speed2,r*r,-dot(crossTerm,crossTerm));
        if(!std::isfinite(disc)||disc<0)return {};
        const double denom=-approach+std::sqrt(disc);
        const double c=(distance-r)*(distance+r);
        if(denom<=0)return {};
        f=c/denom; // stable early root
        if(!std::isfinite(f)||f<0||f>1)return {};
    }
    const double t=f*dt;
    const Vec d=p+v*f;
    const double separationLength=length(d);
    Vec normal{};
    if(separationLength>0)normal=d/separationLength;
    else{
        // Coincident centers have no geometric normal. Prefer the opposing
        // relative velocity, then a deterministic axis when both are still.
        const double speed=length(v);
        normal=speed>0?v*(-1./speed):Vec{1,0,0};
    }
    const Vec pa=a+av*t,pb=b+bv*t;
    const Vec point=pa+((pb-pa)+normal*(ar-br))*.5;
    const double separation=(separationLength-r)*scale;
    if(!finite(normal)||!finite(point)||!std::isfinite(separation))return {};
    return SphereImpact{t,{point,normal,initiallyTouching?separation:0.,0.,0.,0.},
        initiallyTouching?0.:std::abs(separation)};
}
inline std::optional<SphereImpact> sweptBodySpheres(const RigidSwimBody& a,const RigidSwimBody& b,double dt=Step){
    if(&a==&b||!contactBodyValid(a)||!contactBodyValid(b))return {};
    return sweptSpheres(a.body.position,a.body.velocity,a.body.radius(),
        b.body.position,b.body.velocity,b.body.radius(),dt);
}
}
