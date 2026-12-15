#pragma once
#include "leviathan-solid-water.hpp"
#include "leviathan-masked-transport.hpp"

namespace leviathan {
// Fixed, closed terrain domain only. Actor loads must be staged on the
// same mask before this call; caller owns pose, clock and outer transaction.
// Never interpret the closed lid or blocked mixed cells as a free surface.
struct StationaryWaterReport {
    SolidWater::StaticReport initial{},final{};
    MaskedTransport::Report transport{};
    Vec anchorImpulse{},momentumResidual{};
    double energyBefore{},energyAfter{};
    bool accepted{};
};
inline StationaryWaterReport advanceStationaryWater(const SolidWater& terrain,
    LocalWater& water,double dt=Step,double nu=0.,int pressureLimit=256,
    int graphLimit=192,int maxSubsteps=16,double tolerance=1e-8){
    StationaryWaterReport out;
    if(!terrain.stationary()||!WaterFlow::valid(water)||
       !std::isfinite(dt)||dt<=0.||dt>Step||!std::isfinite(nu)||nu<0.||
       !std::isfinite(tolerance)||tolerance<=0.||pressureLimit<1||pressureLimit>256||
       graphLimit<1||graphLimit>256||maxSubsteps<1||maxSubsteps>32)return out;
    const auto& mask=terrain.solidMask();
    const auto before=MaskedTransport::account(water,mask,{});
    if(!finite(before.momentum)||!std::isfinite(before.energy)||!std::isfinite(before.mass))return out;
    out.energyBefore=before.energy;
    auto trial=water;
    out.initial=terrain.projectStationary(trial,pressureLimit,tolerance);
    if(!out.initial.accepted)return out;
    out.transport=MaskedTransport::advance(trial,mask,{},dt,nu,maxSubsteps,graphLimit,tolerance);
    if(!out.transport.accepted||out.transport.advancedSeconds!=dt)return out;
    out.final=terrain.projectStationary(trial,pressureLimit,tolerance);
    if(!out.final.accepted)return out;
    const auto after=MaskedTransport::account(trial,mask,{});
    out.anchorImpulse=out.initial.anchorImpulse+out.final.anchorImpulse;
    out.momentumResidual=after.momentum+out.anchorImpulse-before.momentum;
    out.energyAfter=after.energy;
    const double scale=std::sqrt(2.*before.energy)*std::sqrt(before.mass);
    if(!finite(out.anchorImpulse)||!finite(out.momentumResidual)||
       !std::isfinite(after.energy)||!std::isfinite(scale)||
       length(out.momentumResidual)>1e-10*std::max(1.,scale)||
       after.energy>before.energy+2e-9*std::max(1.,before.energy))return out;
    water=trial;out.accepted=true;return out;
}
}
