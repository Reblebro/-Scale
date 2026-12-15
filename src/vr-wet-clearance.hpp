#pragma once
#include "vr-world.hpp"
#include <limits>
namespace scalevr {
// Query for a fully submerged, solid-free conservative body AABB.
// World-space metres, existing canonical terrain. No new water, collision
// impulses, free-surface dynamics or claim that an AABB is the body shape.
struct WetFootprint {double minX,maxX,minZ,maxZ,surface;};
struct WetClearance {
    bool valid{},insideFootprint{},belowSurface{},aboveBed{},clearConstruction{};
    double bedClearance{},surfaceClearance{},highestSolid{};
    unsigned cells{},constructionCandidates{};
    bool clear()const{return valid&&insideFootprint&&belowSurface&&aboveBed&&clearConstruction;}
};
// Extremum of the two linear roof triangles over a clipped horizontal
// rectangle. The four corners alone are insufficient at the diagonal.
inline double roofMaximum(const TerrainRoof& r,double x0,double x1,double z0,double z1){
    double high=std::max({r.height(x0,z0),r.height(x0,z1),r.height(x1,z0),r.height(x1,z1)});
    const double shift=r.z0-r.x0;
    const double first=std::max(x0,z0-shift),last=std::min(x1,z1-shift);
    if(first<=last)high=std::max({high,r.height(first,first+shift),r.height(last,last+shift)});
    return high;
}
inline WetClearance wetClearance(const LabWorld& world,const WetFootprint& wet,const Box& swept){
    if(!finite(swept.lo)||!finite(swept.hi)||!LabWorld::interior(swept.lo)||!LabWorld::interior(swept.hi)||
       !std::isfinite(wet.minX)||!std::isfinite(wet.maxX)||!std::isfinite(wet.minZ)||!std::isfinite(wet.maxZ)||
       !std::isfinite(wet.surface)||wet.minX>=wet.maxX||wet.minZ>=wet.maxZ)return {};
    for(int a=0;a<3;++a)if(swept.lo[a]>swept.hi[a])return {};
    WetClearance out;
    out.insideFootprint=swept.lo.x>=wet.minX&&swept.hi.x<=wet.maxX&&swept.lo.z>=wet.minZ&&swept.hi.z<=wet.maxZ;
    out.surfaceClearance=wet.surface-swept.hi.y;
    out.belowSurface=out.surfaceClearance>0.;
    out.clearConstruction=true;
    double high=-std::numeric_limits<double>::infinity();
    double constructionHigh=high;
    const int x0=int(std::floor(swept.lo.x))+TerrainRadius,x1=int(std::floor(swept.hi.x))+TerrainRadius;
    const int z0=int(std::floor(swept.lo.z))+TerrainRadius,z1=int(std::floor(swept.hi.z))+TerrainRadius;
    for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x){
        const auto roof=world.roof(x,z);
        for(double y:roof.elevation)if(!std::isfinite(y))return {};
        const double rx=x-TerrainRadius,rz=z-TerrainRadius;
        high=std::max(high,roofMaximum(roof,std::max(rx,swept.lo.x),std::min(rx+1,swept.hi.x),
            std::max(rz,swept.lo.z),std::min(rz+1,swept.hi.z)));
        ++out.cells;
        const int n=world.blocks[z*GridSide+x];
        if(n<0||n>MaxStack)return {};
        if(!n)continue;
        ++out.constructionCandidates;
        const auto b=world.blockBox(x,z);
        const bool horizontal=swept.lo.x<=b.hi.x&&swept.hi.x>=b.lo.x&&
            swept.lo.z<=b.hi.z&&swept.hi.z>=b.lo.z;
        if(horizontal){
            constructionHigh=std::max(constructionHigh,b.hi.y);
            if(swept.lo.y<=b.hi.y&&swept.hi.y>=b.lo.y)out.clearConstruction=false;
        }
    }
    out.bedClearance=swept.lo.y-high;
    out.highestSolid=std::max(high,constructionHigh);
    if(!std::isfinite(out.bedClearance)||!std::isfinite(out.surfaceClearance))return {};
    out.aboveBed=out.bedClearance>0.;
    out.valid=true;
    return out;
}
// Conservative open interval for the center of a specified local AABB,
// at fixed horizontal position. All overlapping construction is treated
// as extending down to the bed. This may reject free space beneath an
// overhang; it cannot authorize such space or perform a pose correction.
// margin is a caller-selected clearance requirement in metres, not physics tuning.
struct WetPlacementBand {bool valid{},available{};double minY{},maxY{};};
inline WetPlacementBand wetPlacementBand(const LabWorld& world,const WetFootprint& wet,
        Vec horizontal,Box offsets,double margin=0.){
    if(!finite(horizontal)||!finite(offsets.lo)||!finite(offsets.hi)||
       !std::isfinite(margin)||margin<0)return {};
    for(int i=0;i<3;++i)if(offsets.lo[i]>0||offsets.hi[i]<0)return {};
    const Box probe{{horizontal.x+offsets.lo.x-margin,0,horizontal.z+offsets.lo.z-margin},
                    {horizontal.x+offsets.hi.x+margin,0,horizontal.z+offsets.hi.z+margin}};
    const auto q=wetClearance(world,wet,probe);
    if(!q.valid||!q.insideFootprint)return {};
    const double lo=q.highestSolid-offsets.lo.y+margin,hi=wet.surface-offsets.hi.y-margin;
    if(!std::isfinite(lo)||!std::isfinite(hi))return {};
    return {true,lo<hi,lo,hi};
}
}
