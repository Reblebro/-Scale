#include "../src/leviathan-quest-swim.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
int main(){
    LabWorld world(true);WaterArea area(world);
    world.resources=100;
    const WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const double h=.30,width=LocalWater::Side*h;
    LocalWater water(h,{(area.MinX+area.MaxX-width)*.5,.15-width,
                        (area.MinZ+area.MaxZ-width)*.5});
    CanonicalWetDomain domain;
    const auto init=domain.initialize(world,footprint,water,{0,area.surface,0});
    assert(init.status==CanonicalWetDomain::Status::Accepted&&init.admitted==400);
    assert(domain.cacheCounters().rebuilds==1&&domain.cacheCounters().hits==0);
    assert(domain.watchedPageCount()>0&&domain.watchedPageCount()<=4);
    for(int i=0;i<8;++i){
        const auto q=domain.advance(world,water,Step,1e-6,256,192,1e-8);
        assert(q.status==CanonicalWetDomain::Status::Accepted&&q.advancedSeconds==Step);
    }
    assert(domain.cacheCounters().hits==8&&domain.cacheCounters().rebuilds==1);
    // A distant canonical edit changes the global save epoch but not any
    // page intersecting this local field. The exact cached mask remains valid.
    assert(world.edit({18,0,18},-1,{}));
    const auto distant=domain.advance(world,water,Step,1e-6,256,192,1e-8);
    assert(distant.status==CanonicalWetDomain::Status::Accepted);
    assert(domain.cacheCounters().hits==9&&domain.cacheCounters().rebuilds==1);
    const auto acceptedVelocity=water.velocity;
    // Shifted lattice metadata must not be allowed to reuse the old mask,
    // even if its binary occupancy happens to look identical.
    auto shifted=water;shifted.origin.x+=.25;
    const auto shiftedBefore=shifted.velocity;
    const auto shiftedReport=domain.advance(world,shifted,Step,1e-6,256,192,1e-8);
    assert(shiftedReport.status==CanonicalWetDomain::Status::GeometryChanged);
    assert(shifted.velocity==shiftedBefore&&water.velocity==acceptedVelocity);
    assert(domain.cacheCounters().rebuilds==2);
    auto resized=water;resized.cellSize=.31;resized.cellMass=resized.density*std::pow(resized.cellSize,3);
    const auto resizedBefore=resized.velocity;
    assert(domain.advance(world,resized,Step,1e-6,256,192,1e-8).status==
           CanonicalWetDomain::Status::GeometryChanged);
    assert(resized.velocity==resizedBefore);
    auto denser=water;denser.density+=1.;denser.cellMass=denser.density*std::pow(denser.cellSize,3);
    const auto denserBefore=denser.velocity;
    assert(domain.advance(world,denser,Step,1e-6,256,192,1e-8).status==
           CanonicalWetDomain::Status::GeometryChanged);
    assert(denser.velocity==denserBefore);
    // Different world identity with the same mutation epochs must rebuild;
    // this copy has a different immutable base and therefore different wet mask.
    LabWorld other(true);other.base.fill(area.surface+1.);
    auto otherWater=water;const auto otherBefore=otherWater.velocity;
    assert(domain.advance(other,otherWater,Step,1e-6,256,192,1e-8).status==
           CanonicalWetDomain::Status::GeometryChanged);
    assert(otherWater.velocity==otherBefore);
    // An in-domain bed edit invalidates the fixed admitted mask. The adapter
    // rejects without remapping or mutating the previously accepted field.
    const auto old=water.velocity;
    assert(world.edit({0,0,-6},1,{}));
    const auto edited=domain.advance(world,water,Step,1e-6,256,192,1e-8);
    assert(edited.status==CanonicalWetDomain::Status::GeometryChanged);
    assert(water.velocity==old);
    assert(domain.cacheCounters().hits>=9&&domain.cacheCounters().rebuilds>=5);
    std::cout<<"CANONICAL_DOMAIN_CACHE hits="<<domain.cacheCounters().hits
        <<" rebuilds="<<domain.cacheCounters().rebuilds
        <<" rejections="<<domain.cacheCounters().rejections
        <<" watched_pages="<<domain.watchedPageCount()
        <<" admitted_cells="<<init.admitted
        <<" distant_edit_hit=1 shifted_origin_reject=1 spacing_reject=1 density_reject=1 world_identity_reject=1 local_edit_reject=1\\n"
        <<"PASS canonical wet domain validates exact cached terrain/world/water lattice before every field transaction\\n";
}
