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
    double bedClearance{},surfaceClearance{};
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
        bool overlap=true;
        for(int a=0;a<3;++a)overlap=overlap&&swept.lo[a]<=b.hi[a]&&swept.hi[a]>=b.lo[a];
        if(overlap)out.clearConstruction=false;
    }
    out.bedClearance=swept.lo.y-high;
    if(!std::isfinite(out.bedClearance)||!std::isfinite(out.surfaceClearance))return {};
    out.aboveBed=out.bedClearance>0.;
    out.valid=true;
    return out;
}
}
