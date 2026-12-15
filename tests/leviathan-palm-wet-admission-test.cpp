#include "../src/leviathan-palm-wet-admission.hpp"
#include "../src/leviathan-face-coupling.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace leviathan;
using namespace scalevr;

int main(){
    LabWorld world(true);world.base.fill(-2.);
    constexpr int bx=TerrainRadius,bz=TerrainRadius;
    const int block=bz*GridSide+bx;
    world.resources=4;assert(world.build(block,1,{-4,0,-4}));
    const WetFootprint wet{-6,6,-6,6,0.};
    LocalWater water(.4,{-2.4,-4.7,-2.4});
    CanonicalWetDomain domain;
    const auto geometry=domain.initialize(world,wet,water);
    assert(geometry.status==CanonicalWetDomain::Status::Accepted);
    assert(geometry.admitted>0&&geometry.freeFaces[0]>0&&geometry.freeFaces[1]>0&&geometry.freeFaces[2]>0);
    TerrainWaterMaskCache cache;
    PalmWetAdmission admission(world,wet,water,domain,cache);
    const SwimTerrainContact endpointOnly{world};

    const Vec left{-1.2,-1.5,.5},right{1.6,-1.5,.5},middle{.5,-1.5,.5};
    assert(endpointOnly.admitPalm(left)&&endpointOnly.admitPalm(right));
    assert(FaceCoupling::sample(water,left,domain.excluded()));
    assert(FaceCoupling::sample(water,right,domain.excluded()));
    assert(!FaceCoupling::sample(water,middle,domain.excluded()));
    const auto crossed=admission.inspect(left,right);
    assert(crossed.status==PalmWetAdmission::Status::Geometry);
    assert(!crossed.geometryClear&&crossed.maskCurrent&&!crossed.stencilSupported);
    assert(crossed.wetFraction>.999999);

    // The same full path above the block is geometrically clear and every
    // possible staggered trilinear stencil along it is admitted.
    const Vec aboveLeft{-1.2,-.7,.5},aboveRight{1.6,-.7,.5},aboveMid{.5,-.7,.5};
    assert(endpointOnly.admitPalm(aboveLeft)&&endpointOnly.admitPalm(aboveRight));
    assert(FaceCoupling::sample(water,aboveLeft,domain.excluded()));
    assert(FaceCoupling::sample(water,aboveRight,domain.excluded()));
    assert(FaceCoupling::sample(water,aboveMid,domain.excluded()));
    const auto clear=admission.inspect(aboveLeft,aboveRight);
    assert(clear.accepted()&&clear.geometryClear&&clear.maskCurrent&&clear.stencilSupported);
    assert(clear.wetFraction>.999999&&clear.possibleStencilNodes>0);

    // Reference all three W06 palm components through the existing W10
    // masked point impulse. No collocated sample/deposition enters this test.
    const Vec normal=unit(Vec{.2,.8,.5}),sweep{1.2,.4,.7};
    const auto atMid=admission.inspect(aboveMid,aboveMid);
    assert(atMid.accepted()&&FaceCoupling::sample(water,aboveMid,domain.excluded()));
    Swim3D swimmer;swimmer.rigid.body.position=aboveMid;
    const auto before=MaskedTransport::account(water,domain.excluded(),{});
    const Vec momentumBefore=before.momentum+swimmer.rigid.body.momentum();
    Vec tangent=unit(cross(normal,{0,1,0}));if(length(tangent)<.5)tangent=unit(cross(normal,{1,0,0}));
    const std::array<std::pair<Vec,double>,3> components{{
        {normal,.018},{tangent,.018*.15},{unit(cross(normal,tangent)),.018*.15}}};
    const double initialBudget=Swim3D::Power*Step/2.;
    double budget=initialBudget,totalWork=0.;
    for(const auto& [axis,area]:components){
        const auto sample=FaceCoupling::sample(water,aboveMid,domain.excluded());assert(sample);
        const double speed=dot(swimmer.rigid.pointVelocity({})+sweep-sample->velocity,axis);
        const double requested=.5*water.density*1.1*area*speed*speed*atMid.wetFraction*Step;
        const auto impulse=FaceCoupling::point(swimmer.rigid,water,{},axis*(speed>0?-1.:1.),
            requested,budget,domain.excluded());
        assert(impulse.accepted&&std::isfinite(impulse.energyResidual));
        assert(impulse.work>=0&&impulse.work<=budget);
        budget=std::max(0.,budget-impulse.work);totalWork+=impulse.work;
    }
    assert(totalWork>0&&totalWork<=initialBudget&&budget>=0);
    const auto after=MaskedTransport::account(water,domain.excluded(),{});
    const Vec momentumResidual=after.momentum+swimmer.rigid.body.momentum()-momentumBefore;
    assert(length(momentumResidual)<1e-10);
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(!MaskedTransport::freeFace(domain.excluded(),i,a))
            assert(water.velocity[i][a]==0.);
    // A palm partly cut by a construction block has an exact 50% wet
    // volume; the geometry gate refuses the overlapping swept volume.
    const auto edge=admission.inspect({.9,-1.5,.5},{.9,-1.5,.5});
    assert(edge.status==PalmWetAdmission::Status::Geometry);
    assert(std::abs(edge.wetFraction-.5)<1e-9);

    // A palm crossing the free surface has exact 70% water volume. The
    // remaining mixed/shell stencil is not silently treated as full water.
    const Vec surface{1.6,-.02,1.6};
    const auto partial=admission.inspect(surface,surface);
    assert(endpointOnly.admitPalm(surface));
    assert(std::abs(partial.wetFraction-.7)<1e-9);
    assert(partial.geometryClear&&partial.maskCurrent&&!partial.stencilSupported);
    assert(partial.status==PalmWetAdmission::Status::Stencil);
    assert(!FaceCoupling::sample(water,surface,domain.excluded()));

    // A blocked force stencil is rejected without changing either actor or
    // field, even if a caller bypasses the admission preflight.
    Swim3D blocked;blocked.rigid.body.position=middle;
    const auto bodyBefore=blocked.rigid;const auto fieldBefore=water.velocity;
    const auto refused=FaceCoupling::point(blocked.rigid,water,{},Vec{0,0,1},.01,.001,domain.excluded());
    assert(!refused.accepted&&blocked.rigid.body.position==bodyBefore.body.position);
    assert(blocked.rigid.body.velocity==bodyBefore.body.velocity&&water.velocity==fieldBefore);

    // Geometry is immutable for an admitted field. A real occupancy edit
    // invalidates the adapter rather than reusing a stale mask.
    world.resources=4;assert(world.build(block,-1,{-4,0,-4}));
    const auto stale=admission.inspect(aboveLeft,aboveRight);
    assert(stale.status==PalmWetAdmission::Status::GeometryChanged&&!stale.maskCurrent);
    assert(cache.counters().rebuilds==2&&cache.counters().hits>=3&&cache.counters().rejections==0);
    std::cout<<"PASS swept palm geometry, exact partial volume, all-path face stencil, masked impulse and stale-mask rejection\n";
    std::cout<<"PALM wet_cells="<<geometry.admitted<<" path_nodes="<<clear.possibleStencilNodes
             <<" crossed_wet_fraction="<<crossed.wetFraction
             <<" construction_edge_fraction="<<edge.wetFraction
             <<" surface_fraction="<<partial.wetFraction
             <<" impulse_J="<<totalWork<<" P_residual_Ns="<<length(momentumResidual)<<" budget_left_J="<<budget<<" mask_cache_hits="<<cache.counters().hits<<" mask_rebuilds="<<cache.counters().rebuilds<<" rollback=1 stale_mask=1\n";
}
