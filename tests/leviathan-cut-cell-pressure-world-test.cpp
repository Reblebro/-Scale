#include "../src/leviathan-cut-face-geometry.hpp"
#include "../src/leviathan-cut-cell-pressure.hpp"
#include "../src/leviathan-quest-swim.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>
using namespace leviathan;
using namespace scalevr;

static std::uint32_t nextRandom(std::uint32_t& state){
    state^=state<<13;state^=state>>17;state^=state<<5;return state;
}
static double unitRandom(std::uint32_t& state){
    return double(nextRandom(state))/double(UINT32_MAX);
}
static double percentile(std::vector<double> values,double p){
    std::sort(values.begin(),values.end());
    const auto index=static_cast<std::size_t>(std::ceil(p*values.size()))-1;
    return values[std::min(index,values.size()-1)];
}
int main(){
    LabWorld world(true);
    WaterArea area(world);
    TrackedSwimmer swimmer;
    assert(swimmer.enableSharedTerrainWater(world,area));
    const auto geometry=measureCutFaceGeometry(
        world,swimmer.sharedFootprint,swimmer.water,swimmer.sharedWorldOffset);
    assert(geometry.valid&&geometry.wetCells>0&&geometry.partialCells>0&&geometry.partialFaces>0);

    struct Face {int cell{},axis{};};
    std::vector<Face> faces;
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
        for(int x=0;x<LocalWater::Side;++x){
            const int i=LocalWater::index(x,y,z);
            if(geometry.cellVolume[i]<=0.)continue;
            const int p[3]={x,y,z};
            for(int axis=0;axis<3;++axis){
                if(p[axis]==LocalWater::Side-1)continue;
                const int stride[3]={1,LocalWater::Side,LocalWater::Side*LocalWater::Side};
                const int j=i+stride[axis];
                if(geometry.cellVolume[j]<=0.||!geometry.faceOpen(axis,i))continue;
                faces.push_back({i,axis});
            }
        }
    assert(!faces.empty());

    CutCellPressure pressure;
    std::vector<double> timings;
    timings.reserve(16);
    std::uint32_t random=0x7c31a5d9u;
    CutCellPressure::Report last;
    for(int trial=0;trial<16;++trial){
        swimmer.water.velocity.fill({});
        for(const auto face:faces)
            swimmer.water.velocity[face.cell][face.axis]=(unitRandom(random)-.5)*.02;
        const auto start=std::chrono::steady_clock::now();
        last=pressure.project(swimmer.water,geometry,world,swimmer.sharedFootprint,
                              swimmer.sharedWorldOffset,2048,1e-8);
        const auto finish=std::chrono::steady_clock::now();
        assert(last.accepted);
        assert(last.activeFaces==static_cast<int>(faces.size()));
        assert(last.components>0&&last.divergenceAfter<4e-8);
        assert(last.energyAfter<=last.energyBefore+1e-10*std::max(1.,last.energyBefore));
        timings.push_back(std::chrono::duration<double,std::milli>(finish-start).count());
    }
    const double p50=percentile(timings,.50),p95=percentile(timings,.95);
    assert(std::isfinite(p50)&&std::isfinite(p95)&&p50>0.&&p95>=p50);
    std::cout<<"CUT_PRESSURE_WORLD wet_cells="<<geometry.wetCells
             <<" partial_cells="<<geometry.partialCells
             <<" partial_faces="<<geometry.partialFaces
             <<" active_faces="<<last.activeFaces
             <<" components="<<last.components
             <<" iterations="<<last.iterations
             <<" max_div="<<last.divergenceAfter
             <<" pressure_p50_ms="<<p50
             <<" pressure_p95_ms="<<p95<<"\n";
    std::cout<<"PASS terrain-backed generated-world geometry pressure projection host reference; not Quest certification\n";
}
