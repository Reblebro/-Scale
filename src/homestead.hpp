#pragma once
#include "world.hpp"

// Shared by the placement preview and the actual edit. Keep construction
// snapping independent of sculpting, and of the player's current eye angle.
namespace homestead {
inline bool basicFurniture(int id) {
    return id==Door || id==Seat || id==Plank || id==RoofTile || id==Lantern;
}
inline bool buildingMaterial(int id) {
    return basicFurniture(id) || id==Timber || id==Stone || id==Dirt || id==Clay ||
           id==Sand || id==CampTile;
}
inline bool portableRecipe(int id) {
    // No kiln, generator or iron is necessary to make a first shelter.
    return id==Door || id==Seat || id==Plank;
}
inline std::optional<Cell> snap(const Hit& hit,Vec point,int tier) {
    if(tier<0 || tier>FineDepth || hit.level<0 || hit.level>FineDepth ||
       std::find(Sides.begin(),Sides.end(),hit.normal)==Sides.end())return {};
    if(hit.level==tier)return hit.previous;
    const double width=1.0/subdivisions(hit.level);
    for(int axis=0;axis<3;axis++)if(hit.normal[axis])
        point[axis]=(hit.cell[axis]+(hit.normal[axis]>0?1:0))*width+
                    hit.normal[axis]*width*1e-5;
    if(!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))return {};
    return floorCell(point*subdivisions(tier));
}
inline Box cellBox(Cell cell,int tier) {
    const double width=1.0/subdivisions(tier);
    const Vec lo=cell.v()*width;
    return {lo,lo+Vec{width,width,width}};
}
// Preserve the existing campaign parser's maximum accepted whole-unit stock.
// Check before any irreversible terrain, fixture or ingredient transfer.
inline constexpr std::int64_t MaxStock=999999LL*FullBlock;
inline bool canReceive(std::int64_t balance,int count=1) {
    return balance>=0 && balance<=MaxStock && count>=0 &&
           std::int64_t(count)<=(MaxStock-balance)/FullBlock;
}
inline bool canSpend(std::int64_t balance,int count=1) {
    return count>0 && balance>=std::int64_t(count)*FullBlock;
}
// Positive quarter turns rotate local +X to +Z around the cell center.
// Exact axis swaps avoid floating-point slivers at cell boundaries.
inline Vec rotateVector(Vec p,int turns) {
    switch((turns%4+4)%4){
        case 1:return {-p.z,p.y,p.x};
        case 2:return {-p.x,p.y,-p.z};
        case 3:return {p.z,p.y,-p.x};
        default:return p;
    }
}
inline Vec rotatePoint(Vec p,int turns) {
    constexpr Vec center{.5,0,.5};
    return center+rotateVector(p-center,turns);
}
inline Box rotateBounds(Box b,Vec origin,int turns) {
    const auto a=origin+rotatePoint(b.lo-origin,turns);
    const auto z=origin+rotatePoint(b.hi-origin,turns);
    return {{std::min(a.x,z.x),std::min(a.y,z.y),std::min(a.z,z.z)},
            {std::max(a.x,z.x),std::max(a.y,z.y),std::max(a.z,z.z)}};
}
// A doorway has two separately collidable one-cell halves but one inventory
// item. Existing one-cell doors remain valid and need no save migration.
inline constexpr Cell DoorUp{0,1,0};
inline bool validDoorPair(int part,int neighborPart) {
    return (part==1 && neighborPart==2) || (part==2 && neighborPart==1);
}
inline Cell partner(Cell cell,int part) { return part==1?cell+DoorUp:cell-DoorUp; }
}
