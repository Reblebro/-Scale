#pragma once
#include "leviathan-quest-swim.hpp"

namespace leviathan {
// Reduced-order human form geometry, not measured drag coefficients.
// Longitudinal axis is body-local +Y (head-to-foot), width is X, depth Z.
// Volume matches the existing neutral-buoyancy body, aspect ratio follows
// the John torso proxy (.225/.13). Normalize the broadside area to the
// existing .48 m² reference rather than silently recalibrating it.
struct HumanResistanceProfile {
    Vec radius{};
    double broadsideArea{};
    static std::optional<HumanResistanceProfile> from(const HumanDimensions& dimensions,const Body& body){
        if(!body.valid()||!std::isfinite(dimensions.stature)||dimensions.stature<=0)return {};
        const double y=dimensions.stature*.5;
        constexpr double aspect=.225/.13;
        const double product=3*body.volume/(4*Pi*y);
        const Vec r{std::sqrt(product*aspect),y,std::sqrt(product/aspect)};
        if(!finite(r)||r.x<=0||r.y<=0||r.z<=0)return {};
        return HumanResistanceProfile{r,body.area};
    }
    // Orthogonal projection of an ellipsoid onto a plane normal to flow.
    double area(Vec localFlow) const {
        const double speed=length(localFlow);
        if(!finite(localFlow)||!std::isfinite(speed)||speed<=1e-12||
           !finite(radius)||radius.x<=0||radius.y<=0||radius.z<=0||
           !std::isfinite(broadsideArea)||broadsideArea<0)return 0;
        const Vec n=localFlow/speed;
        return broadsideArea*std::hypot(std::hypot(n.x*radius.z/radius.x,n.y*radius.z/radius.y),n.z);
    }
};
struct HumanFormReport {Vec impulse{};double projectedArea{},dissipatedJ{};};
// Alternative to the existing torso form drag, NOT an additional force.
// No surface shear or active paddle force is included. The caller owns
// staging, pose advancement and wet fraction from distributed immersion.
inline HumanFormReport applyHumanFormResistance(RigidSwimBody& body,LocalWater& water,
    const HumanResistanceProfile& profile,double wet,double dt=Step){
    HumanFormReport out;
    if(!body.valid()||!std::isfinite(wet)||wet<0||wet>1||!std::isfinite(dt)||dt<=0||dt>Step||
       !std::isfinite(water.density)||water.density<=0||wet==0)return out;
    const auto sample=water.sample(body.body.position);if(!sample)return out;
    const Vec relative=body.body.velocity-sample->velocity;
    const double speed=length(relative);
    if(!finite(relative)||!std::isfinite(speed)||speed<=1e-10)return out;
    const double area=profile.area(inverseRotate(body.orientation,relative));
    const double requested=.5*water.density*body.body.drag*area*wet*speed*speed*dt;
    if(!std::isfinite(requested)||requested<=0)return out;
    const Vec direction=relative*(-1./speed);
    const double inverse=1./body.body.mass+sample->inverseMass;
    const auto result=pointImpulse(body,water,{},direction,requested,0.);
    out.impulse=direction*result.impulse;out.projectedArea=area;
    out.dissipatedJ=std::max(0.,result.impulse*speed-.5*inverse*result.impulse*result.impulse);
    return out;
}
}
