#pragma once
#include "leviathan-wet-cube-area.hpp"
#include "leviathan-canonical-wet-domain.hpp"
#include "leviathan-face-coupling.hpp"
#include "vr-wet-clearance.hpp"

namespace leviathan::structure {

// Force-only partial-immersion adapter for detached homogeneous unit cubes.
// It deliberately uses CanonicalWetDomain's conservative full-cell mask and
// the existing uniform FaceCoupling path. A partially immersed fragment is
// admitted only when its COM stencil is wholly supported by that mask.
// It does not deposit into partial fluid cells or enable cut-cell pressure.
//
// Hydrostatics are an external background load. Do not combine this with a
// water pressure field that already contains hydrostatic pressure.
struct MaskedDebrisWaterReport {
    bool accepted{};
    CubeHydrostatic hydro{};
    Vec dragImpulse{};
    double wetVolume{},projectedArea{},wettedSolidArea{},waterplaneArea{};
    double passiveKineticChange{},hydroKickWork{},energyResidual{};
};

// The conservative terrain query uses the fragment's complete rotated AABB.
// The free-surface condition is intentionally not part of this test: the
// exact clipped-cube geometry below decides how much of the body is wet.
inline std::optional<scalevr::Box> fragmentBounds(const Fragment& fragment) {
    if (!fragment.rigid.valid() || !finite(fragment.rigid.body.position)) return {};
    const Orientation q = scalevr::normalized(fragment.rigid.orientation);
    scalevr::Box bounds;
    const double inf = std::numeric_limits<double>::infinity();
    bounds.lo = {inf,inf,inf};
    bounds.hi = {-inf,-inf,-inf};
    for (unsigned i=0;i<8;++i) {
        const Vec local{i&1 ? .5 : -.5,
                        i&2 ? .5 : -.5,
                        i&4 ? .5 : -.5};
        const Vec point = fragment.rigid.body.position + scalevr::rotate(q,local);
        if (!finite(point)) return {};
        for (int a=0;a<3;++a) {
            bounds.lo[a] = std::min(bounds.lo[a],point[a]);
            bounds.hi[a] = std::max(bounds.hi[a],point[a]);
        }
    }
    if (!finite(bounds.lo) || !finite(bounds.hi)) return {};
    return bounds;
}

inline MaskedDebrisWaterReport applyMaskedDebrisWaterLoads(
        Fragment& fragment, LocalWater& water, const CanonicalWetDomain& domain,
        const scalevr::LabWorld& world, const scalevr::WetFootprint& footprint,
        Vec worldOffset={}, double dt=Step) {
    if (!domain.ready() || !WaterFlow::valid(water) || !finite(water.origin) ||
        !finite(worldOffset) || !std::isfinite(dt) || dt<=0. || dt>Step ||
        !fragment.rigid.valid() || !std::isfinite(fragment.rigid.body.drag) ||
        fragment.rigid.body.drag<0.) return {};

    const auto law=materialLaw(fragment.material);
    if (!law || !movableMaterial(fragment.material) || fragment.matter!=FullVolume ||
        fragment.rigid.body.volume!=1. || fragment.rigid.body.mass!=law->density) return {};

    const double expected=water.density*water.cellSize*water.cellSize*water.cellSize;
    if (!std::isfinite(expected) || expected<=0. ||
        std::abs(water.cellMass/expected-1.)>1e-12) return {};

    const double surfaceY=footprint.surface-worldOffset.y;
    if (!std::isfinite(surfaceY)) return {};
    const auto localBounds=fragmentBounds(fragment);
    if (!localBounds) return {};
    const scalevr::Box worldBounds{localBounds->lo+worldOffset,
                                   localBounds->hi+worldOffset};
    const auto clearance=scalevr::wetClearance(world,footprint,worldBounds);
    if (!clearance.valid || !clearance.insideFootprint ||
        !clearance.aboveBed || !clearance.clearConstruction) return {};

    const auto hydro=cubeHydrostatic(fragment,surfaceY,water.density,dt);
    if (!hydro || !finite(hydro->impulse) || !finite(hydro->angularImpulse) ||
        !std::isfinite(hydro->wetVolume) || hydro->wetVolume<=0. ||
        hydro->wetVolume>1.+1e-12) return {};

    // Keep both actor and field private until this force stage is accepted.
    // The caller must still advance CanonicalWetDomain on the same outer
    // trial and publish neither copy if that field transaction rejects.
    auto next=fragment;
    auto field=water;
    const auto sample=FaceCoupling::sample(field,next.rigid.body.position,domain.excluded());
    if (!sample || !finite(sample->velocity)) return {};

    MaskedDebrisWaterReport out;
    out.hydro=*hydro;
    out.wetVolume=hydro->wetVolume;
    const Vec relative=next.rigid.body.velocity-sample->velocity;
    const double speed=length(relative);
    if (!finite(relative) || !std::isfinite(speed)) return {};

    if (speed>1e-10) {
        const auto area=wetCubeArea(next.rigid.body.position,1.,next.rigid.orientation,
                                    surfaceY,relative);
        if (!area || !std::isfinite(area->projectedM2) ||
            !std::isfinite(area->wettedSolidM2) ||
            !std::isfinite(area->waterplaneM2) || area->projectedM2<0.) return {};
        const double requested=.5*field.density*next.rigid.body.drag*
            area->projectedM2*speed*speed*dt;
        if (!std::isfinite(requested) || requested<0.) return {};
        const auto exchange=FaceCoupling::point(next.rigid,field,{},relative*(-1./speed),
                                                  requested,0.,domain.excluded());
        if (!exchange.accepted) return {};
        out.dragImpulse=exchange.impulse;
        out.projectedArea=area->projectedM2;
        out.wettedSolidArea=area->wettedSolidM2;
        out.waterplaneArea=area->waterplaneM2;
        out.passiveKineticChange=exchange.work-exchange.dissipated;
        out.energyResidual=exchange.energyResidual;
        if (!finite(out.dragImpulse) || !std::isfinite(out.passiveKineticChange) ||
            out.passiveKineticChange>1e-10 || !std::isfinite(out.energyResidual)) return {};
    }

    const double beforeHydro=next.rigid.energy();
    next.rigid.body.velocity+=hydro->impulse/next.rigid.body.mass;
    next.rigid.angularMomentum+=hydro->angularImpulse;
    out.hydroKickWork=next.rigid.energy()-beforeHydro;
    if (!next.rigid.valid() || !WaterFlow::valid(field) ||
        !std::isfinite(out.hydroKickWork)) return {};

    fragment=next;
    water=field;
    out.accepted=true;
    return out;
}

} // namespace leviathan::structure
