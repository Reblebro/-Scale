#include "../src/vr-water-cut-geometry.hpp"
#include "../src/leviathan-living-water.hpp"
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace scalevr;
using namespace leviathan;
static void eq(double a,double b,double tol=1e-10){assert(std::abs(a-b)<=tol);}
static void analytic(){
    LabWorld world(true);world.base.fill(-2.);
    const WetFootprint wet{-3,3,-3,3,0};
    auto q=measureWetBox(world,wet,{{0,-3,0},{1,1,1}});
    assert(q.valid);eq(q.volume,2);eq(q.face[0],2);eq(q.face[1],2);eq(q.face[2],0);eq(q.face[3],0);
    q=measureWetBox(world,wet,{{0,-1,0},{1,0,1}});
    assert(q.valid);eq(q.volume,1);for(double a:q.face)eq(a,1);
    // Analytic plane y=x on a unit tile: water below y=1 is a
    // triangular prism of volume 1/2, with linear vertical face openings.
    for(int z=0;z<GridStride;++z)for(int x=0;x<GridStride;++x)world.base[z*GridStride+x]=x-TerrainRadius;
    q=measureWetBox(world,{-3,3,-3,3,1},{{0,0,0},{1,1,1}});
    assert(q.valid);eq(q.volume,.5);eq(q.face[0],1);eq(q.face[1],0);eq(q.face[2],0);
    eq(q.face[3],1);eq(q.face[4],.5);eq(q.face[5],.5);
    q=measureWetBox(world,{.25,.75,0,1,1},{{0,0,0},{1,1,1}});
    assert(q.valid);eq(q.volume,.25);eq(q.face[0],0);eq(q.face[1],0);eq(q.face[3],.5);
    eq(q.face[4],.25);eq(q.face[5],.25);
    world.base.fill(-2.);
    const int cell=(TerrainRadius+1)*GridSide+TerrainRadius+1;
    for(int n=0;n<4;++n)assert(world.edit({-18,0,-18},-1,{}));
    assert(world.build(cell,1,{20,0,20}));
    const Box b{{1,-2,1},{2,-1,2}};
    q=measureWetBox(world,wet,b);assert(q.valid);eq(q.volume,1-.8*.8*.65);
    const auto inside=measureWetBox(world,wet,{{1.2,-1.9,1.2},{1.8,-1.5,1.8}});
    assert(inside.valid);eq(inside.volume,0);for(double a:inside.face)eq(a,0);
    const auto saved=world.encode();assert(world.build(cell,-1,{20,0,20}));
    eq(measureWetBox(world,wet,b).volume,1);
    assert(world.decode(saved));eq(measureWetBox(world,wet,b).volume,q.volume);
    assert(!measureWetBox(world,wet,{{30,0,0},{32,1,1}}).valid);
    std::cout<<"PASS flat, analytic ramp, clipped footprint, construction volume and face area, reload\n";
}
int main(){
    analytic();
    LabWorld world(true);WaterArea area(world);LivingWaterScene scene(area);
    const WetFootprint wet{WaterArea::MinX,WaterArea::MaxX,WaterArea::MinZ,WaterArea::MaxZ,area.surface};
    const Vec offset{0,area.surface,0};const auto saved=world.encode();const auto original=scene.water.velocity;
    const auto start=std::chrono::steady_clock::now();
    const auto coarse=measureWetGrid(world,wet,scene.water,offset);
    const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    assert(coarse.valid);
    const auto kinds=classifyWaterCells(world,wet,scene.water,offset);assert(kinds.valid);
    double total=0,faceResidual=0,subResidual=0;unsigned partial=0;
    const double h=scene.water.cellSize,cap=h*h*h;
    const Vec origin=scene.water.origin+offset;
    for(int z=0;z<12;++z)for(int y=0;y<12;++y)for(int x=0;x<12;++x){
        const auto id=LocalWater::index(x,y,z);const auto& q=coarse.cells[id];total+=q.volume;
        if(q.volume>1e-10&&q.volume<cap-1e-10)++partial;
        if(kinds.cells[id]==WaterCellKind::Solid||kinds.cells[id]==WaterCellKind::Dry)eq(q.volume,0);
        if(kinds.cells[id]==WaterCellKind::Wet)eq(q.volume,cap);
        for(int a=0;a<3;++a){
            int p[3]={x,y,z};if(++p[a]>=12)continue;
            const auto& neighbor=coarse.cells[LocalWater::index(p[0],p[1],p[2])];
            faceResidual=std::max(faceResidual,std::abs(q.face[2*a+1]-neighbor.face[2*a]));
        }
        if(q.volume<=1e-10||q.volume>=cap-1e-10)continue;
        double sum=0;
        for(int k=0;k<8;++k){
            const Vec lo=origin+Vec{(x+.5*(k&1))*h,(y+.5*((k>>1)&1))*h,(z+.5*((k>>2)&1))*h};
            const auto child=measureWetBox(world,wet,{lo,lo+Vec{h*.5,h*.5,h*.5}});
            assert(child.valid);sum+=child.volume;
        }
        subResidual=std::max(subResidual,std::abs(sum-q.volume));
    }
    assert(total>0&&partial>0&&faceResidual<1e-9&&subResidual<1e-9);
    const auto shifted=measureWetGrid(world,wet,LocalWater(h,scene.water.origin+Vec{h,0,-h}),offset);
    assert(shifted.valid);unsigned shared=0;
    for(int z=1;z<12;++z)for(int y=0;y<12;++y)for(int x=0;x<11;++x){
        const auto& a=shifted.cells[LocalWater::index(x,y,z)];
        const auto& b=coarse.cells[LocalWater::index(x+1,y,z-1)];
        eq(a.volume,b.volume);for(int k=0;k<6;++k)eq(a.face[k],b.face[k]);++shared;
    }
    assert(world.encode()==saved&&scene.water.velocity==original);
    std::cout<<std::setprecision(12)<<"PASS SEEDED_CUT volume_m3="<<total<<" partial_cells="<<partial
        <<" shared_face_residual_m2="<<faceResidual<<" child_volume_residual_m3="<<subResidual
        <<" shift_cells="<<shared<<" geometry_ms="<<ms<<"\n";
}
