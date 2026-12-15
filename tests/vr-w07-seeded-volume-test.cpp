#include "../src/vr-water-cut-geometry.hpp"
#include "../src/leviathan-canonical-wet-domain.hpp"
#include "../src/leviathan-living-water.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace scalevr;
using namespace leviathan;
using D=CanonicalWetDomain;
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    LabWorld world(true);WaterArea area(world);
    const auto saved=world.encode();
    const WetFootprint wet{WaterArea::MinX,WaterArea::MaxX,WaterArea::MinZ,WaterArea::MaxZ,area.surface};
    const Vec offset{0,area.surface,0};
    LocalWater water(.75,{-4.5,-5.25,-10.5});
    const auto geo=measureWetGrid(world,wet,water,offset);assert(geo.valid);
    D domain;const auto g=domain.initialize(world,wet,water,offset);
    double volume=0,represented=0,partial=0,excludedWet=0;
    unsigned positive=0;
    for(int i=0;i<LocalWater::Count;++i){
        const double v=geo.cells[i].volume;volume+=v;
        if(v>1e-10)++positive;
        if(v>1e-10&&v<water.cellSize*water.cellSize*water.cellSize-1e-10)partial+=v;
        if(g.status==D::Status::Accepted){
            if(!domain.excluded()[i])represented+=v;
            else if(v>=water.cellSize*water.cellSize*water.cellSize-1e-10)excludedWet+=v;
        }
    }
    assert(volume>0&&partial>0);
    std::cout<<"SEEDED_DOMAIN status="<<int(g.status)<<" actual_volume_m3="<<volume<<" admitted_m3="<<represented
        <<" partial_volume_m3="<<partial<<" shell_volume_m3="<<excludedWet<<" positive_cells="<<positive
        <<" candidate_cells="<<g.admitted<<" candidate_volume_m3="<<g.admittedVolume
        <<" free_faces_xyz="<<g.freeFaces[0]<<","<<g.freeFaces[1]<<","<<g.freeFaces[2]
        <<" admitted_fraction="<<represented/volume<<"\n";
    if(g.status!=D::Status::Accepted){
        assert(g.status==D::Status::NoWetSupport&&!domain.ready()&&water.momentum()==Vec{}&&world.encode()==saved);
        assert(std::any_of(g.freeFaces.begin(),g.freeFaces.end(),[](unsigned n){return n==0;}));
        return 0;
    }
    assert(std::abs(represented-g.admittedVolume)<1e-10);
    assert(std::abs(volume-represented-partial-excludedWet)<1e-9);
    // Find a point with a complete non-wrapping wet face stencil. No
    // renormalization, nearest-neighbor fallback, or synthetic water.
    std::optional<Vec> sample;
    for(int z=0;z<45&&!sample;++z)for(int y=0;y<45&&!sample;++y)for(int x=0;x<45&&!sample;++x){
        const Vec p=water.origin+Vec{(.5+x*.25)*water.cellSize,(.5+y*.25)*water.cellSize,(.5+z*.25)*water.cellSize};
        if(FaceCoupling::sample(water,p,domain.excluded()))sample=p;
    }
    if(!sample){
        std::cout<<"SEEDED_STENCIL available=0; sealed geometry admitted but no full staggered point support\n";
        assert(world.encode()==saved);return 0;
    }
    RigidSwimBody body;body.body.position=*sample;
    const auto before=body.body.momentum()+domain.account(water).momentum;
    const auto kick=FaceCoupling::point(body,water,{},Vec{1,0,0},.01,1.,domain.excluded());
    assert(kick.accepted&&length(kick.impulse)>0);
    const auto pressure=domain.advance(world,water,Step,1e-6);
    assert(pressure.status==D::Status::Accepted);
    const auto residual=body.body.momentum()+domain.account(water).momentum-before-pressure.wallImpulse;
    assert(length(residual)<1e-7&&pressure.after.after<=1e-8&&world.encode()==saved);
    std::cout<<"PASS SEEDED_STENCIL available=1 point="<<sample->x<<","<<sample->y<<","<<sample->z
        <<" impulse_Ns="<<length(kick.impulse)<<" P_residual_Ns="<<length(residual)
        <<" divergence="<<pressure.after.after<<"\n";
}
