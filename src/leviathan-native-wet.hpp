#pragma once
#include "leviathan-swim-contact.hpp"
#include "vr-wet-clearance.hpp"

namespace leviathan {
// Native reduced-order water admission from the authoritative terrain,
// independent of render residency. Section spheres are clipped against
// the local horizontal bed-height proxy (not exact sloping cut volumes).
// A section intersecting a construction box is conservatively excluded.
// No pressure boundary, cell-volume redistribution or mask is implied.
inline bool swimSectionBlocked(const scalevr::LabWorld& world,Vec center,double radius){
    if(!finite(center)||!std::isfinite(radius)||radius<=0)return true;
    const Vec pad{radius,radius,radius};
    const Box b{center-pad,center+pad};
    if(!scalevr::LabWorld::interior(b.lo)||!scalevr::LabWorld::interior(b.hi))return true;
    const int x0=int(std::floor(b.lo.x))+scalevr::TerrainRadius;
    const int x1=int(std::floor(b.hi.x))+scalevr::TerrainRadius;
    const int z0=int(std::floor(b.lo.z))+scalevr::TerrainRadius;
    const int z1=int(std::floor(b.hi.z))+scalevr::TerrainRadius;
    for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)
        if(world.blocks[z*scalevr::GridSide+x]&&b.intersects(world.blockBox(x,z)))return true;
    return false;
}
inline double canonicalSectionWet(const scalevr::LabWorld& world,Vec worldCenter,double radius,double surface){
    if(!finite(worldCenter)||!std::isfinite(surface)||!std::isfinite(radius)||radius<=0||
       swimSectionBlocked(world,worldCenter,radius))return 0.;
    const auto bed=world.height(worldCenter);
    if(!bed||!std::isfinite(*bed)||*bed>=surface)return 0.;
    return std::clamp(sphereWet(worldCenter.y-surface,radius)-sphereWet(worldCenter.y-*bed,radius),0.,1.);
}
// Wet state requires a real water column at the tracked body centre.
// Partial immersion remains valid; the surface hysteresis is owned by
// WaterArea. A buried or constructed-over centre cannot activate swimming.
inline bool canonicalWaterColumn(const scalevr::LabWorld& world,Vec center,double surface){
    if(!finite(center)||!std::isfinite(surface)||swimSectionBlocked(world,center,.01))return false;
    const auto bed=world.height(center);
    return bed&&std::isfinite(*bed)&&*bed<surface&&center.y>*bed;
}
// Conservative full horizontal proxy envelope for artificial movement;
// the diagonal of each canonical roof triangle is included in its maximum.
// A tracked pose already below this envelope is not teleported upward.
inline std::optional<double> canonicalSwimBed(const scalevr::LabWorld& world,Vec a,Vec b){
    if(!finite(a)||!finite(b))return {};
    const Box box{{std::min(a.x,b.x)+SwimLower.x,0,std::min(a.z,b.z)+SwimLower.z},
                  {std::max(a.x,b.x)+SwimUpper.x,0,std::max(a.z,b.z)+SwimUpper.z}};
    if(!scalevr::LabWorld::interior(box.lo)||!scalevr::LabWorld::interior(box.hi)||
       box.hi.x-box.lo.x>2.||box.hi.z-box.lo.z>2.)return {};
    double high=-std::numeric_limits<double>::infinity();
    const int x0=int(std::floor(box.lo.x))+scalevr::TerrainRadius,x1=int(std::floor(box.hi.x))+scalevr::TerrainRadius;
    const int z0=int(std::floor(box.lo.z))+scalevr::TerrainRadius,z1=int(std::floor(box.hi.z))+scalevr::TerrainRadius;
    for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x){
        const auto roof=world.roof(x,z);
        for(double y:roof.elevation)if(!std::isfinite(y))return {};
        high=std::max(high,scalevr::roofMaximum(roof,std::max(box.lo.x,roof.x0),
            std::min(box.hi.x,roof.x0+1),std::max(box.lo.z,roof.z0),std::min(box.hi.z,roof.z0+1)));
    }
    if(!std::isfinite(high))return {};
    return high;
}
}
