#pragma once
#include "vr-wet-clearance.hpp"
#include "leviathan-face-coupling.hpp"
#include "leviathan-masked-transport.hpp"

namespace leviathan {
// Initialization/reference geometry adapter, not a moving-mask remapper.
// Only wholly wet, solid-free cells are admitted. Cut cells are blocked
// conservatively (reported as rejected volume, not exact displacement).
// An explicit stationary outer shell prevents periodic wrap through the
// canonical finite pool. No free-surface dynamics or pressure solve here.
struct TerrainWaterMask {
    FaceMask solid{};
    Vec fieldOrigin{},waterToWorld{};
    double cellSize{},density{},cellMass{};
    unsigned fluid{},shell{},geometryBlocked{};
    double admittedVolume{},excludedInteriorVolume{};
};
inline std::optional<TerrainWaterMask> terrainWaterMask(
    const scalevr::LabWorld& world,const scalevr::WetFootprint& wet,
    const LocalWater& water,Vec waterToWorld){
    if(!WaterFlow::valid(water)||!finite(water.origin)||!finite(waterToWorld)||
       !std::isfinite(water.cellSize)||water.cellSize<=0||
       !std::isfinite(water.density)||water.density<=0||
       !std::isfinite(wet.minX)||!std::isfinite(wet.maxX)||
       !std::isfinite(wet.minZ)||!std::isfinite(wet.maxZ)||
       !std::isfinite(wet.surface)||wet.minX>=wet.maxX||wet.minZ>=wet.maxZ)return {};
    constexpr int S=LocalWater::Side;
    const double h=water.cellSize,volume=h*h*h,expected=water.density*volume;
    if(!std::isfinite(expected)||expected<=0||
       std::abs(water.cellMass/expected-1.)>1e-12)return {};
    const Vec origin=water.origin+waterToWorld;
    const Vec end=origin+Vec{S*h,S*h,S*h};
    if(!finite(origin)||!finite(end)||
       !scalevr::LabWorld::interior(origin)||!scalevr::LabWorld::interior(end)||
       std::abs((end.x-origin.x)/h-S)>1e-8||
       std::abs((end.y-origin.y)/h-S)>1e-8||
       std::abs((end.z-origin.z)/h-S)>1e-8)return {};
    TerrainWaterMask out;
    out.fieldOrigin=water.origin;out.waterToWorld=waterToWorld;
    out.cellSize=h;out.density=water.density;out.cellMass=water.cellMass;
    for(int z=0;z<S;++z)for(int y=0;y<S;++y)for(int x=0;x<S;++x){
        const int i=LocalWater::index(x,y,z);
        if(x==0||y==0||z==0||x==S-1||y==S-1||z==S-1){
            out.solid[i]=true;++out.shell;continue;
        }
        const Vec lo=origin+Vec{x*h,y*h,z*h},hi=origin+Vec{(x+1)*h,(y+1)*h,(z+1)*h};
        if(!finite(lo)||!finite(hi)||lo.x>=hi.x||lo.y>=hi.y||lo.z>=hi.z)return {};
        const auto q=scalevr::wetClearance(world,wet,{lo,hi});
        if(!q.valid)return {};
        out.solid[i]=!q.clear();
        if(out.solid[i])++out.geometryBlocked;else ++out.fluid;
    }
    out.admittedVolume=out.fluid*volume;
    out.excludedInteriorVolume=out.geometryBlocked*volume;
    if(!std::isfinite(out.admittedVolume)||!std::isfinite(out.excludedInteriorVolume))return {};
    return out;
}
// An active field may use the current geometry only when its mask matches.
// Never silently close/open active DOFs; W07/W10 own remap and pressure.
inline bool terrainMaskUnchanged(const TerrainWaterMask& admitted,const TerrainWaterMask& current){
    return admitted.solid==current.solid&&admitted.fieldOrigin==current.fieldOrigin&&
        admitted.waterToWorld==current.waterToWorld&&admitted.cellSize==current.cellSize&&
        admitted.density==current.density&&admitted.cellMass==current.cellMass;
}
}
