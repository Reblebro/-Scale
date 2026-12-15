#include "../src/leviathan-bed-sweep.hpp"
#include "../src/leviathan-living-water.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
int main(){
    LabWorld flat(true);flat.base.fill(0.);
    RigidSwimBody b;b.body.position={.5,.3,.5};b.body.velocity={0,-24,0};
    const Vec half{.2,.2,.2};
    auto hit=sweepTerrainBed(flat,b,half);
    assert(hit.valid&&hit.kind==FiniteSweepKind::Touch&&std::abs(hit.time-.1/24)<1e-12);
    assert(length(hit.axis-Vec{0,-1,0})<1e-12);
    b.body.position.y=.19;b.body.velocity={};
    assert(sweepTerrainBed(flat,b,half).kind==FiniteSweepKind::InitialOverlap);
    b.body.position.y=.2;
    assert(sweepTerrainBed(flat,b,half).kind==FiniteSweepKind::Touch);
    b.body.position.y=.21;
    assert(sweepTerrainBed(flat,b,half).kind==FiniteSweepKind::Clear);
    // The canonical bed is a solid even when the whole proxy is below its
    // surface (not merely an intersection with a zero-thickness mesh).
    b.body.position.y=-100.;
    assert(sweepTerrainBed(flat,b,half).kind==FiniteSweepKind::InitialOverlap);
    b.body.position={.5,.3,.5};b.angularMomentum={0,0,3};
    b.inertia={1,1,1};
    assert(sweepTerrainBed(flat,b,half).kind==FiniteSweepKind::Clear);
    b.angularMomentum={0,0,80};
    assert(sweepTerrainBed(flat,b,half).kind==FiniteSweepKind::PossibleRotation);
    b.angularMomentum={};
    // Analytic sloping plane across both canonical triangles.
    for(int z=0;z<GridStride;++z)for(int x=0;x<GridStride;++x)
        flat.base[z*GridStride+x]=.25*(x-TerrainRadius);
    b.body.position={.5,.475,.5};b.body.velocity={0,-24,0};
    hit=sweepTerrainBed(flat,b,half);
    assert(hit.valid&&hit.kind==FiniteSweepKind::Touch&&std::abs(hit.time-.1/24)<1e-12);
    assert(length(hit.axis-unit(Vec{.25,-1,0}))<1e-12);
    // An oriented proxy has a different support extent along the plane.
    b.orientation={0,0,std::sin(Pi/8),std::cos(Pi/8)};
    const Vec slope{.25,-1,0};
    double extent=0;
    for(int i=0;i<3;++i){Vec axis{};axis[i]=1;extent+=half[i]*std::abs(dot(slope,scalevr::rotate(b.orientation,axis)));}
    b.body.position.y=.125+extent+.1;
    hit=sweepTerrainBed(flat,b,half);
    assert(hit.valid&&hit.kind==FiniteSweepKind::Touch&&std::abs(hit.time-.1/24)<1e-12);
    b.orientation={};
    // Diagonal high ridge: four corners of the object's footprint do not
    // witness the solid, but the canonical triangles do.
    flat.base.fill(-2.);
    flat.base[TerrainRadius*GridStride+TerrainRadius]=0.;
    flat.base[(TerrainRadius+1)*GridStride+TerrainRadius+1]=0.;
    b.body.position={.5,.05,.5};b.body.velocity={};
    assert(sweepTerrainBed(flat,b,{.3,.15,.1}).kind==FiniteSweepKind::InitialOverlap);
    // Repeat actual terrain edit and verify collision without render mesh.
    flat.base.fill(-2.);
    flat.resources=4;
    assert(flat.edit({10,0,10},1,{}));
    b.body.position={10,-1.6,10};
    assert(sweepTerrainBed(flat,b,{.1,.2,.1}).kind==FiniteSweepKind::InitialOverlap);
    assert(flat.edit({10,0,10},-1,{}));
    assert(sweepTerrainBed(flat,b,{.1,.2,.1}).kind==FiniteSweepKind::Clear&&flat.terrain.empty());
    b.body.position.x=TerrainRadius-.01;
    assert(!sweepTerrainBed(flat,b,half).valid);
    // Exact current seeded scene hull is initially intersecting canonical
    // terrain, independent of the renderer. Do not change scene placement.
    LabWorld seeded(true);WaterArea area(seeded);LivingWaterScene scene(area);
    auto hull=scene.hull.rigid;
    hull.body.position=area.world(hull.body.position);
    auto initial=sweepTerrainBed(seeded,hull,scene.hull.halfExtent,0);
    assert(initial.valid&&initial.kind==FiniteSweepKind::InitialOverlap);
    const auto saved=seeded.encode();
    hull.body.position.y+=5.;
    assert(sweepTerrainBed(seeded,hull,scene.hull.halfExtent,0).kind==FiniteSweepKind::Clear);
    assert(seeded.encode()==saved&&seeded.terrain.empty());
    std::cout<<"PASS canonical bed solid: flat/slope TOI, rotated proxy, diagonal ridge, actual terrain edit, seeded initial hull overlap and no mesh dependency\n";
    std::cout<<"slope TOI "<<hit.time<<" s; initial seeded hull tested triangles "<<initial.tested<<"\n";
}
