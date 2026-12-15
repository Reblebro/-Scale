#include "../src/leviathan-cut-face-geometry.hpp"
#include "../src/leviathan-cut-cell-pressure.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
int main(){
    LabWorld world(true);WetFootprint wet{-1,1,-1,1,0};
    LocalWater water(1.,{},1.);
    CutFaceGeometry geometry;
    geometry.valid=true;geometry.worldIdentity=&world;
    geometry.loadGeneration=world.loadGeneration;geometry.pageGeneration=world.pageGeneration;
    geometry.footprint=wet;geometry.fieldOrigin=water.origin;
    geometry.waterToWorld={};geometry.cellSize=water.cellSize;geometry.density=water.density;
    const int a=LocalWater::index(4,4,4),b=LocalWater::index(5,4,4);
    geometry.cellVolume[a]=.5;geometry.cellVolume[b]=1.;
    geometry.dualVolume[0][a]=.3;geometry.dualMass[0][a]=.3;
    geometry.apertureArea[0][a]=.25;water.velocity[a].x=2.;
    const auto report=CutCellPressure{}.project(water,geometry,world,wet,Vec{},128,1e-12);
    assert(report.accepted&&report.activeFaces==1&&report.components==1);
    assert(std::abs(water.velocity[a].x)<1e-12&&report.divergenceAfter<1e-12);
    std::cout<<"PASS actual CutFaceGeometry API and generation-checked pressure projection\n";
}
