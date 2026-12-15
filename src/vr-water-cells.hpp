#pragma once
#include "vr-wet-clearance.hpp"
#include "leviathan-physics.hpp"
#include <cmath>
namespace scalevr {
// Canonical world coordinate for a water-grid lattice plane. Apply the
// integer/half-integer cell offset to the local origin before the world
// translation so a shared plane is bit-identical on both adjacent cells.
inline double waterLatticeCoordinate(double localOrigin,double worldOffset,
                                     double latticeIndex,double cellSize) noexcept {
    return std::fma(latticeIndex,cellSize,localOrigin)+worldOffset;
}
inline Vec waterLatticePoint(Vec localOrigin,Vec worldOffset,
                             double x,double y,double z,double cellSize) noexcept {
    return {waterLatticeCoordinate(localOrigin.x,worldOffset.x,x,cellSize),
            waterLatticeCoordinate(localOrigin.y,worldOffset.y,y,cellSize),
            waterLatticeCoordinate(localOrigin.z,worldOffset.z,z,cellSize)};
}

// Geometry evidence only. Mixed cells are not automatically solid, dry,
// or fluid. No volume/momentum transfer or pressure boundary is implied.
enum class WaterCellKind : unsigned char {Unavailable,Solid,Dry,Wet,Mixed};
struct WaterCellGeometry {
    std::array<WaterCellKind,leviathan::LocalWater::Count> cells{};
    bool valid{};
    unsigned count(WaterCellKind kind)const{
        return static_cast<unsigned>(std::count(cells.begin(),cells.end(),kind));
    }
};
inline WaterCellGeometry classifyWaterCells(const LabWorld& world,const WetFootprint& wet,
        const leviathan::LocalWater& water,Vec worldOffset){
    using W=leviathan::LocalWater;
    WaterCellGeometry result;
    const double h=water.cellSize;
    if(!finite(water.origin)||!finite(worldOffset)||!std::isfinite(h)||h<=0||
       !std::isfinite(wet.surface)||!std::isfinite(wet.minX)||!std::isfinite(wet.maxX)||
       !std::isfinite(wet.minZ)||!std::isfinite(wet.maxZ)||
       wet.minX>=wet.maxX||wet.minZ>=wet.maxZ)return result;
    const Vec origin=waterLatticePoint(water.origin,worldOffset,0.,0.,0.,h);
    const Vec end=waterLatticePoint(water.origin,worldOffset,W::Side,W::Side,W::Side,h);
    if(!finite(origin)||!finite(end))return result;
    for(int a=0;a<3;++a)if(end[a]<=origin[a])return result;
    // The horizontal roof and construction candidates are shared by all
    // vertical cells in the column. Evaluate exact clipped linear extrema.
    for(int z=0;z<W::Side;++z)for(int x=0;x<W::Side;++x){
        const double lx=waterLatticeCoordinate(water.origin.x,worldOffset.x,x,h);
        const double hx=waterLatticeCoordinate(water.origin.x,worldOffset.x,x+1.,h);
        const double lz=waterLatticeCoordinate(water.origin.z,worldOffset.z,z,h);
        const double hz=waterLatticeCoordinate(water.origin.z,worldOffset.z,z+1.,h);
        if(!(hx>lx&&hz>lz)||!LabWorld::interior({lx,0,lz})||!LabWorld::interior({hx,0,hz}))continue;
        const int x0=int(std::floor(lx))+TerrainRadius,x1=int(std::ceil(hx))+TerrainRadius-1;
        const int z0=int(std::floor(lz))+TerrainRadius,z1=int(std::ceil(hz))+TerrainRadius-1;
        double low=std::numeric_limits<double>::infinity(),high=-low;
        std::vector<Box> structures;
        for(int rz=z0;rz<=z1;++rz)for(int rx=x0;rx<=x1;++rx){
            auto roof=world.roof(rx,rz);
            for(double a:roof.elevation)if(!std::isfinite(a))return {};
            const double a=std::max(lx,roof.x0),b=std::min(hx,roof.x0+1);
            const double c=std::max(lz,roof.z0),d=std::min(hz,roof.z0+1);
            high=std::max(high,roofMaximum(roof,a,b,c,d));
            for(double& value:roof.elevation)value=-value;
            low=std::min(low,-roofMaximum(roof,a,b,c,d));
            const int n=world.blocks[rz*GridSide+rx];
            if(n<0||n>MaxStack)return {};
            if(n){
                const auto box=world.blockBox(rx,rz);
                if(lx<box.hi.x&&hx>box.lo.x&&lz<box.hi.z&&hz>box.lo.z)structures.push_back(box);
            }
        }
        if(!std::isfinite(low)||!std::isfinite(high))return {};
        const bool inside=lx>=wet.minX&&hx<=wet.maxX&&lz>=wet.minZ&&hz<=wet.maxZ;
        const bool outside=hx<=wet.minX||lx>=wet.maxX||hz<=wet.minZ||lz>=wet.maxZ;
        for(int y=0;y<W::Side;++y){
            const double ly=waterLatticeCoordinate(water.origin.y,worldOffset.y,y,h);
            const double hy=waterLatticeCoordinate(water.origin.y,worldOffset.y,y+1.,h);
            if(!(hy>ly))return {};
            bool allSolid=hy<=low,anySolid=ly<high;
            for(const auto& box:structures){
                if(ly<box.hi.y&&hy>box.lo.y)anySolid=true;
                if(lx>=box.lo.x&&hx<=box.hi.x&&lz>=box.lo.z&&hz<=box.hi.z&&ly>=box.lo.y&&hy<=box.hi.y)allSolid=true;
            }
            auto& kind=result.cells[W::index(x,y,z)];
            if(allSolid)kind=WaterCellKind::Solid;
            else if(anySolid)kind=WaterCellKind::Mixed;
            else if(outside||ly>=wet.surface)kind=WaterCellKind::Dry;
            else if(inside&&hy<=wet.surface)kind=WaterCellKind::Wet;
            else kind=WaterCellKind::Mixed;
        }
    }
    result.valid=true;
    return result;
}
}
