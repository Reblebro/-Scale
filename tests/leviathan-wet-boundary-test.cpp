#include "../src/leviathan-wet-boundary.hpp"
#include "../src/leviathan-point-tail.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
using namespace std::chrono_literals;
int main(){
    LabWorld world(true);world.base.fill(-14.);
    const WetFootprint wet{-12,-6,-9,-5,-10};
    const Vec shift{0,12,0},current{.2,-.1,.3};
    PointTail a{ReefFish,{-8.05,-12,-7.1}},b{ReefFish,{-9.25,-12,-7.1}};
    a.rigid.body.velocity={18,0,0};
    LocalWater water(.25,{-10.5,-1.5,-8.5});water.velocity.fill(current);
    WaterFlow flow;assert(flow.project(water).accepted);
    PhysicalResidency physical;EntityRegions<2> regions;OceanClock clock;
    auto make=[&](Vec pa,Vec pb){
        std::array<PhysicalInterest,2> request{
            sweptInterest(a.rigid.body.position,pa,.12,PhysicalReason::Actor),
            sweptInterest(b.rigid.body.position,pb,.12,PhysicalReason::Actor)};
        physical.update(request,Step);
        return std::array<BoundaryActorInterest,2>{{
            {{11,pa,request[0].swept},{request[0].swept.lo+shift,request[0].swept.hi+shift}},
            {{22,pb,request[1].swept},{request[1].swept.lo+shift,request[1].swept.hi+shift}}}};
    };
    auto start=make(a.rigid.body.position,b.rigid.body.position);
    std::array<EntityRegionUpdate,2> roster{start[0].region,start[1].region};
    assert(regions.initialize(0,roster,physical)==EntityRegionStatus::Accepted);
    auto nextA=a,nextB=b;assert(nextA.rigid.advance(Step)&&nextB.rigid.advance(Step));
    auto actors=make(nextA.rigid.body.position,nextB.rigid.body.position);
    const auto before=water;const auto pressure=flow.pressureImpulse;
    const auto prior=*regions.find(11);
    int calls=0;
    auto incoming=[&](Vec,int axis)->std::optional<double>{++calls;return current[axis];};
    auto unchanged=[&]{
        assert(water.origin==before.origin&&water.velocity==before.velocity&&flow.pressureImpulse==pressure);
        assert(regions.tick()==0&&regions.find(11)->owner==prior.owner&&regions.find(11)->center==prior.center);
    };
    // Reject bed, footprint, surface and actual construction before querying
    // any incoming face. No resizing the pool or modifying the saved world.
    auto blocked=world;blocked.base.fill(-11.95);
    auto q=prepareWetBoundary(water,flow,regions,physical,blocked,wet,1,actors,shift,incoming);
    assert(q.status==WetBoundaryStatus::WetGeometry&&!q.clearance.aboveBed&&calls==0);unchanged();
    auto narrow=wet;narrow.maxX=-8.;
    q=prepareWetBoundary(water,flow,regions,physical,world,narrow,1,actors,shift,incoming);
    assert(q.status==WetBoundaryStatus::WetGeometry&&!q.clearance.insideFootprint&&calls==0);unchanged();
    auto shallow=wet;shallow.surface=-12.;
    q=prepareWetBoundary(water,flow,regions,physical,world,shallow,1,actors,shift,incoming);
    assert(q.status==WetBoundaryStatus::WetGeometry&&!q.clearance.belowSurface&&calls==0);unchanged();
    blocked=world;blocked.base.fill(-12.4);
    for(int n=0;n<4;++n)assert(blocked.edit({-18,0,-18},-1,{}));
    const int cell=(TerrainRadius-8)*GridSide+TerrainRadius-9;
    assert(blocked.build(cell,1,{}));
    // A construction stack can intersect the envelope even when the bed is clear.
    q=prepareWetBoundary(water,flow,regions,physical,blocked,wet,1,actors,shift,incoming);
    assert(q.status==WetBoundaryStatus::WetGeometry&&q.clearance.aboveBed&&!q.clearance.clearConstruction&&calls==0);unchanged();
    // Successful preparation and actual opt-in face point impulse are
    // staged under the same original clock. This is not PointTail::step:
    // body movement is the controlled free sweep and impulse is a reference.
    const auto P0=water.momentum()+a.rigid.body.momentum()+b.rigid.body.momentum();
    const auto saved=world.encode();
    FaceCoupling::Report load;WetBoundaryReport accepted;double divergence{};
    auto tick=clock.advance(8333334ns,[&](std::uint64_t id,double){
        auto w=water;auto f=flow;auto rr=regions;auto aa=nextA,bb=nextB;
        accepted=prepareWetBoundary(w,f,rr,physical,world,wet,id+1,actors,shift,incoming);
        if(accepted.status!=WetBoundaryStatus::Prepared)return OceanClock::TickDecision::Reject;
        aa.rigid.body.position+=shift;
        const auto sample=FaceCoupling::sample(w,aa.rigid.body.position);assert(sample&&length(sample->velocity-current)<1e-13);
        load=FaceCoupling::point(aa.rigid,w,{},Vec{-1,0,0},.1,0.);
        assert(load.accepted&&length(load.impulse)>0&&load.work==0);
        aa.rigid.body.position=aa.rigid.body.position-shift;
        const auto projected=f.project(w);assert(projected.accepted);divergence=projected.after;
        a=aa;b=bb;water=w;flow=f;regions=rr;
        return OceanClock::TickDecision::Commit;
    });
    assert(!tick.rejected&&tick.stepped==1&&regions.tick()==clock.ticks());
    assert(regions.find(11)->owner!=prior.owner&&accepted.boundary.transfer.retained==1584);
    const double residual=length(water.momentum()+a.rigid.body.momentum()+b.rigid.body.momentum()-P0);
    assert(residual<1e-7&&divergence<=1e-8&&world.encode()==saved);
    std::cout<<std::setprecision(12)<<"PASS wet geometry gate and explicit staggered load on one accepted boundary trial; retained="
        <<accepted.boundary.transfer.retained<<" incoming="<<calls<<" P_residual_Ns="<<residual
        <<" dissipated_J="<<load.dissipated<<" divergence="<<divergence<<"\n";
}
