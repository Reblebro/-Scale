#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <type_traits>

namespace leviathan {
// Cell-centred, constant-mass local water only. Not a remap of pressure,
// solid masks, free surfaces or staggered boundary faces. Rebuild those
// dependent states before resuming a pressure-coupled domain.
template<class V> struct WaterPatchShift {
    bool accepted{};
    std::size_t retained{}, entered{}, exited{};
    double massIn{}, massOut{}, energyIn{}, energyOut{};
    V momentumIn{}, momentumOut{};
};

template<class Water, class Incoming>
auto shiftWaterPatch(Water& water, std::array<int,3> cells, Incoming&& incoming) {
    using V = std::decay_t<decltype(water.origin)>;
    using Report = WaterPatchShift<V>;
    constexpr int S = Water::Side;
    const auto finiteV=[](const V& v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);};
    const auto inside=[](int x,int y,int z){return x>=0&&x<S&&y>=0&&y<S&&z>=0&&z<S;};
    const double h=water.cellSize, m=water.cellMass;
    if(!std::isfinite(h)||h<=0||!std::isfinite(m)||m<=0||!finiteV(water.origin))return Report{};
    for(int d:cells)if(d<=-S||d>=S)return Report{}; // requires overlap
    for(const auto& v:water.velocity)if(!finiteV(v))return Report{};
    V origin=water.origin;
    for(int a=0;a<3;++a){
        const double delta=double(cells[a])*h;
        origin[a]+=delta;
        const double last=origin[a]+(S-.5)*h;
        if(!std::isfinite(origin[a])||!std::isfinite(last)||
           std::abs((origin[a]-water.origin[a])-delta)>h*1e-6||
           last-(origin[a]+(S-1.5)*h)<h*.999999||
           last-(origin[a]+(S-1.5)*h)>h*1.000001)return Report{};
    }
    Report r;
    auto account=[&](V v,bool entering){
        V& p=entering?r.momentumIn:r.momentumOut;
        double& e=entering?r.energyIn:r.energyOut;
        p+=v*m;
        e+=.5*m*(v.x*v.x+v.y*v.y+v.z*v.z);
        return finiteV(p)&&std::isfinite(e);
    };
    auto next=water.velocity;
    for(int z=0;z<S;++z)for(int y=0;y<S;++y)for(int x=0;x<S;++x){
        const int i=Water::index(x,y,z);
        const int ox=x+cells[0],oy=y+cells[1],oz=z+cells[2];
        if(inside(ox,oy,oz)){
            next[i]=water.velocity[Water::index(ox,oy,oz)];
            ++r.retained;
        }else{
            V center=origin+V{(x+.5)*h,(y+.5)*h,(z+.5)*h};
            if(!finiteV(center))return Report{};
            V v=incoming(center);
            if(!finiteV(v)||!account(v,true))return Report{};
            next[i]=v;
            ++r.entered;
        }
        if(!inside(x-cells[0],y-cells[1],z-cells[2])){
            if(!account(water.velocity[i],false))return Report{};
            ++r.exited;
        }
    }
    r.massIn=m*double(r.entered);r.massOut=m*double(r.exited);
    if(r.entered!=r.exited||!std::isfinite(r.massIn)||!std::isfinite(r.massOut))return Report{};
    // No changes before acceptance, including if the incoming callback throws.
    water.velocity=next;water.origin=origin;r.accepted=true;
    return r;
}
}
