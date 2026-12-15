#include "../src/leviathan-quest-swim.hpp"
#include "../src/vr-water-cut-geometry.hpp"
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
int main(){
    LabWorld world(true);WaterArea area(world);TrackedSwimmer swimmer;
    assert(swimmer.enableSharedTerrainWater(world,area));
    const WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const double h=swimmer.water.cellSize,capacity=h*h*h;
    const Vec origin=swimmer.water.origin+swimmer.sharedWorldOffset;
    assert(std::abs(h-.30)<1e-12&&capacity>0);
    std::uint64_t full=0,partial=0,zero=0,positiveFaces=0,partialFaces=0;
    std::uint64_t fullShell=0,fullInteriorExcluded=0,fullAdmitted=0;
    const auto& mask=swimmer.sharedDomain.excluded();
    double exactVolume=0.,partialVolume=0.,fullVolume=0.;
    const auto begin=std::chrono::steady_clock::now();
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x){
        const Box cell{origin+Vec{x*h,y*h,z*h},origin+Vec{(x+1)*h,(y+1)*h,(z+1)*h}};
        const int i=LocalWater::index(x,y,z);
        const auto m=measureWetBox(world,footprint,cell);
        assert(m.valid&&std::isfinite(m.volume)&&m.volume>=0&&m.volume<=capacity*(1+1e-10));
        exactVolume+=m.volume;
        if(m.volume<=1e-12)++zero;
        else if(m.volume>=capacity-1e-10){
            ++full;fullVolume+=m.volume;
            if(x==0||y==0||z==0||x==LocalWater::Side-1||y==LocalWater::Side-1||z==LocalWater::Side-1)++fullShell;
            else if(mask[i])++fullInteriorExcluded;else ++fullAdmitted;
        }
        else{++partial;partialVolume+=m.volume;}
        for(double a:m.face){
            assert(std::isfinite(a)&&a>=0);
            if(a>1e-12){++positiveFaces;if(a<h*h-1e-10)++partialFaces;}
        }
    }
    const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    unsigned admitted=0;for(bool solid:mask)admitted+=!solid;
    const double admittedVolume=admitted*capacity;
    const double omitted=exactVolume-admittedVolume;
    assert(admitted==swimmer.sharedAdmittedCells&&admitted>0);
    assert(full>=admitted&&fullAdmitted==admitted&&partial>0&&exactVolume>=admittedVolume-1e-9);
    assert(std::isfinite(omitted)&&omitted>=-1e-9);
    const double retained=100.*admittedVolume/exactVolume;
    std::cout<<std::setprecision(12)
        <<"NATIVE_CUT_VOLUME h_m="<<h<<" exact_water_m3="<<exactVolume
        <<" full_cell_water_m3="<<fullVolume<<" partial_cell_water_m3="<<partialVolume
        <<" admitted_binary_m3="<<admittedVolume<<" omitted_water_m3="<<omitted
        <<" retained_percent="<<retained<<" full_cells="<<full<<" partial_cells="<<partial
        <<" zero_cells="<<zero<<" admitted_cells="<<admitted<<" full_shell_excluded="<<fullShell<<" full_interior_excluded="<<fullInteriorExcluded
        <<" positive_face_traces="<<positiveFaces<<" partial_face_traces="<<partialFaces
        <<" geometry_scan_ms="<<elapsed<<"\n";
    std::cout<<"PASS exact cut-cell volume inventory on the actual native Quest water lattice; no fluid state modified\n";
}
