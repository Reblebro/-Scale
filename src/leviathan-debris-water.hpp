#pragma once
#include "leviathan-rotated-displacement.hpp"
#include "leviathan-flow.hpp"

namespace leviathan::structure {
// External hydrostatic background load, not resolved pressure traction.
// No water mutation or pose advance. Use exactly once in the reduced-order
// unmasked water mode; do not combine with a pressure-resolved solid mask.
struct CubeHydrostatic {
    Vec impulse{},angularImpulse{};
    double wetVolume{};
};
inline std::optional<CubeHydrostatic> cubeHydrostatic(const Fragment& f,double surfaceY,double density,double dt){
    if(!std::isfinite(density)||density<=0||!std::isfinite(dt)||dt<=0||dt>Step)return {};
    const auto wet=rotatedFragmentDisplacement(f,surfaceY);
    if(!wet)return {};
    const Vec buoyancy{0,density*Gravity*wet->volumeM3*dt,0};
    CubeHydrostatic result{buoyancy-Vec{0,f.rigid.body.mass*Gravity*dt,0},
        cross(wet->centroid-f.rigid.body.position,buoyancy),wet->volumeM3};
    if(!finite(result.impulse)||!finite(result.angularImpulse))return {};
    return result;
}
// Fully wet unit cube projected area (m²) for a unit flow direction.
// Sum of the three projected orthogonal faces, not the sphere proxy.
inline std::optional<double> cubeProjectedArea(Orientation q,Vec direction){
    const auto n=length(direction);
    const double norm=std::hypot(std::hypot(q.x,q.y),std::hypot(q.z,q.w));
    if(!std::isfinite(n)||n<=1e-12||!std::isfinite(norm)||std::abs(norm-1.)>1e-10)return {};
    const auto local=inverseRotate(scalevr::normalized(q),direction/n);
    const double area=std::abs(local.x)+std::abs(local.y)+std::abs(local.z);
    if(!std::isfinite(area))return {};
    return area;
}
struct DebrisWaterReport {
    bool accepted{};
    CubeHydrostatic hydro{};
    Vec dragImpulse{};
    double projectedArea{},passiveKineticChange{},hydroKickWork{};
};
// Form drag only, at the center of mass, using the shared passive point
// impulse. Cd is the existing fragment assumption (.8), NOT calibrated
// cube drag, skin friction, rotational damping or resolved pressure drag.
// Fully submerged cubes only: reject a partial/dry cube without mutation
// instead of silently omitting wet-area resistance or approximating entry.
// No clock, fluid projection, or pose advance here. The caller must stage
// this together with other actor loads and commit only after field acceptance.
// This adapter is for the *unmasked* LocalWater mode, not SolidWater.
inline DebrisWaterReport applyDebrisWaterLoads(Fragment& fragment,LocalWater& water,double surfaceY,double dt=Step){
    if(!WaterFlow::valid(water)||!finite(water.origin)||!std::isfinite(water.density)||water.density<=0||
       !std::isfinite(dt)||dt<=0||dt>Step)return {};
    // LocalWater exposes geometry publicly. Fail before sampling an invalid
    // grid origin (NaN could otherwise reach the floor-to-int conversion).
    // Preserve its uniform-density cell mass contract for the paired impulse.
    const double expected=water.density*water.cellSize*water.cellSize*water.cellSize;
    if(!std::isfinite(expected)||expected<=0||
       std::abs(water.cellMass/expected-1.)>1e-12)return {};
    const auto law=materialLaw(fragment.material);
    if(!law||!movableMaterial(fragment.material)||fragment.rigid.body.mass!=law->density)return {};
    const auto hydro=cubeHydrostatic(fragment,surfaceY,water.density,dt);
    if(!hydro||hydro->wetVolume!=1.)return {};
    auto next=fragment;auto field=water;
    const auto sample=field.sample(next.rigid.body.position);
    if(!sample||!finite(sample->velocity)||!std::isfinite(sample->inverseMass)||sample->inverseMass<=0)return {};
    DebrisWaterReport out;out.hydro=*hydro;
    const Vec rel=next.rigid.body.velocity-sample->velocity;
    const double speed=length(rel);
    if(!std::isfinite(speed))return {};
    if(speed>1e-10){
        const auto area=cubeProjectedArea(next.rigid.orientation,rel);
        if(!area)return {};
        out.projectedArea=*area;
        const double requested=.5*field.density*next.rigid.body.drag*(*area)*speed*speed*dt;
        if(!std::isfinite(requested))return {};
        const Vec direction=rel*(-1./speed);
        const auto j=pointImpulse(next.rigid,field,{},direction,requested,0.);
        out.dragImpulse=direction*j.impulse;
        // Independent paired-energy formula; excludes background gravity.
        out.passiveKineticChange=-j.impulse*speed+.5*j.impulse*j.impulse*
            (1./next.rigid.body.mass+sample->inverseMass);
        if(!std::isfinite(out.passiveKineticChange)||out.passiveKineticChange>1e-10)return {};
    }
    const double before=next.rigid.energy();
    next.rigid.body.velocity+=hydro->impulse/next.rigid.body.mass;
    next.rigid.angularMomentum+=hydro->angularImpulse;
    out.hydroKickWork=next.rigid.energy()-before;
    if(!next.rigid.valid()||!WaterFlow::valid(field)||!std::isfinite(out.hydroKickWork))return {};
    fragment=next;water=field;out.accepted=true;return out;
}
}
