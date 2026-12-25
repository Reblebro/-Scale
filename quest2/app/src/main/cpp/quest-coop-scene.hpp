#pragma once
#include "quest-coop.hpp"
#include "coop-art.hpp"

namespace scalevr::coop {
inline Color materialColor(int m){
    switch(m){
        case Grass:return {.25f,.44f,.17f};case Leaves:return {.17f,.35f,.12f};case Timber:return {.36f,.22f,.12f};
        case Dirt:return {.39f,.27f,.17f};case Sand:return {.66f,.57f,.39f};case Water:return {.04f,.25f,.39f};
        case Quartz:return {.63f,.71f,.73f};case CopperOre:return {.52f,.30f,.19f};case Clay:return {.50f,.36f,.24f};
        default:return {.40f,.42f,.39f};
    }
}
inline std::vector<TerrainVertex> vertices(const Geometry& g){
    std::vector<TerrainVertex> v;v.reserve(g.points.size());
    for(const auto& p:g.points){
        const auto light=float(std::clamp(.68+.32*dot({p.nx,p.ny,p.nz},unit({.4,1,.2})),.36,1.));
        v.push_back({p.x,p.y,p.z,p.r*light,p.g*light,p.b*light});
    }
    return v;
}
// Bounded local representation of the actual replicated World's leaves and
// roof profiles. Geometry is rebased before float conversion for mm-scale VR.
inline std::vector<TerrainVertex> terrainMesh(World& world,Vec center,double radius){
    Geometry g;
    const Vec r{radius,std::min(radius,7.),radius};
    world.visitMatter({center-r,center+r},[&](Leaf leaf){
        if(g.points.size()>180000)return false;
        if(leaf.material==Air)return true;
        const auto b=leaf.bounds();const auto col=materialColor(leaf.material);
        if(const auto* roof=world.leafRoof(leaf)){
            std::array<Vec,4> high{{{b.lo.x,b.hi.y,b.lo.z},{b.hi.x,b.hi.y,b.lo.z},{b.hi.x,b.hi.y,b.hi.z},{b.lo.x,b.hi.y,b.hi.z}}};
            for(auto& p:high)p.y=std::clamp(roof->height(p.x,p.z),b.lo.y,b.hi.y);
            if(std::all_of(high.begin(),high.end(),[&](Vec p){return p.y<=b.lo.y;}))return true;
            for(auto face:TerrainRoof::faces)g.triangle(high[face[0]]-center,high[face[1]]-center,high[face[2]]-center,leaf.material,col);
            for(unsigned i=0;i<4;++i){
                auto a=high[i],z=high[(i+1)%4];auto lowA=a,lowZ=z;lowA.y=lowZ.y=b.lo.y;
                g.quad(a-center,z-center,lowZ-center,lowA-center,leaf.material,col);
            }
        }else{
            for(int side=0;side<6;++side){
                world.visibleFace(leaf,side,[&](Leaf face){
                    if(g.points.size()>180000)return;
                    const double width=1./subdivisions(face.level);
                    g.face(face.position.v()*width-center,width,side,leaf.material,col);
                });
            }
        }
        return true;
    });
    return vertices(g);
}
inline std::vector<TerrainVertex> devices(const SharedWorld& snapshot,Vec origin,double radius){
    Geometry g;
    for(const auto& d:snapshot.devices){
        if(length(d.cell.v()-origin)>radius)continue;
        const auto p=d.cell.v()-origin;
        const Color color{.30f,.39f,.40f};
        if(d.id==Door||d.id==OpenDoor){
            if(d.closed)g.box(p+Vec{.05,0,.43},p+Vec{.95,1,.57},d.material,color);
            else g.box(p+Vec{.05,0,.03},p+Vec{.18,1,.91},d.material,color);
        }else g.box(p+Vec{.10,0,.10},p+Vec{.90,.65,.90},d.material,color);
        if(g.points.size()>50000)break;
    }
    return vertices(g);
}
}
