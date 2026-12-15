#include "../src/leviathan-finite-construction.hpp"
#include <cassert>
#include <iostream>
#include <random>
using namespace leviathan;
int main(){
    RigidSwimBody b;b.body.position={-2,0,0};b.body.velocity={400,0,0};
    const Box obstacle{{0,-.5,-.5},{1,.5,.5}};
    const Vec half{.25,.25,.25};
    const auto hit=sweepFiniteBox(b,half,obstacle);
    assert(hit.kind==FiniteSweepKind::Touch&&std::abs(hit.time-.004375)<1e-12);
    assert(hit.axis==(Vec{1,0,0}));
    b.body.position.z=.751;
    assert(sweepFiniteBox(b,half,obstacle).kind==FiniteSweepKind::Clear);
    b.body.position={.1,0,0};b.body.velocity={};
    assert(sweepFiniteBox(b,half,obstacle).kind==FiniteSweepKind::InitialOverlap);
    b.body.position={-.25,0,0};
    assert(sweepFiniteBox(b,half,obstacle).kind==FiniteSweepKind::Touch);
    // Oriented box, translated along its local diagonal toward a finite
    // obstacle face. Analytical support along X is 3/sqrt(2).
    b.body.position={-4,0,0};b.body.velocity={400,0,0};
    b.orientation={0,std::sin(Pi/8),0,std::cos(Pi/8)};
    const auto rotated=sweepFiniteBox(b,{1,.5,2},{{0,-10,-10},{1,10,10}});
    assert(rotated.kind==FiniteSweepKind::Touch&&std::abs(rotated.time-(4-3/std::sqrt(2.))/400)<1e-12);
    // Rotation cannot silently reuse a fixed-orientation TOI.
    b.body.position={-1.1,0,0};b.body.velocity={};b.orientation={};
    b.inertia={1,1,1};b.angularMomentum={0,40,0};
    assert(sweepFiniteBox(b,{1,.5,2},obstacle).kind==FiniteSweepKind::PossibleRotation);
    b.body.position.x=-10;
    assert(sweepFiniteBox(b,{1,.5,2},obstacle).kind==FiniteSweepKind::Clear);
    // Independent axis-aligned reference: known entry into a finite
    // slab at many geometric scales, translated and mirrored directions.
    std::mt19937 rng(503);std::uniform_real_distribution<double> u(.1,1.);
    double maxRelative=0;
    for(double scale:{1e-6,1e-3,1.,40.,1e6})for(int i=0;i<800;++i){
        const double radius=u(rng)*scale,gap=u(rng)*scale,dist=gap+radius;
        const int axis=i%3;const double sign=i%2?1.:-1.;
        Vec lo{-scale,-scale,-scale},hi{scale,scale,scale};
        b.body.position={};b.body.position[axis]=sign*(scale+dist);
        b.body.velocity={};b.body.velocity[axis]=-sign*gap*240.;
        b.angularMomentum={};
        auto event=sweepFiniteBox(b,{radius,radius,radius},{lo,hi});
        assert(event.kind==FiniteSweepKind::Touch);
        maxRelative=std::max(maxRelative,std::abs(event.time-1./240.)*240.);
        assert(std::abs(event.axis[axis]+sign)<1e-12);
    }
    assert(maxRelative<1e-9);
    // Canonical world block collision without CPU render mesh. Use actual
    // LabWorld mutation API, then remove the block and repeat the query.
    scalevr::LabWorld world(true);
    int id=-1;
    for(int z=2;z<scalevr::GridSide-2&&id<0;++z)
        for(int x=2;x<scalevr::GridSide-2&&id<0;++x)
            if(world.roof(x,z).high()-world.roof(x,z).low()<=.5)
                id=z*scalevr::GridSide+x;
    assert(id>=0);
    world.resources=scalevr::BlockCost;
    assert(world.build(id,1,{0,100,100}));
    const auto box=world.blockBox(id%scalevr::GridSide,id/scalevr::GridSide);
    b.body.position={box.lo.x-.6,(box.lo.y+box.hi.y)*.5,(box.lo.z+box.hi.z)*.5};
    b.body.velocity={120,0,0};b.angularMomentum={};
    const auto actual=sweepConstruction(world,b,{.1,.1,.1});
    assert(actual.valid&&actual.block==id&&actual.kind==FiniteSweepKind::Touch&&actual.queried==1);
    assert(std::abs(actual.time-.5/120.)<1e-12&&world.terrain.empty());
    assert(world.build(id,-1,{0,100,100}));
    const auto removed=sweepConstruction(world,b,{.1,.1,.1});
    assert(removed.valid&&removed.kind==FiniteSweepKind::Clear&&removed.queried==0);
    b.body.position.x=scalevr::TerrainRadius-.01;
    assert(!sweepConstruction(world,b,{.1,.1,.1}).valid);
    std::cout<<"PASS finite construction SAT: grazing miss, rotated support, initial overlap, rotation uncertainty, actual block edit and mesh-independent query\n";
    std::cout<<"4000 analytical sweeps; max relative TOI error "<<maxRelative<<"; actual block TOI "<<actual.time<<" s\n";
}
