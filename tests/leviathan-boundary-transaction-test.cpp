#include "../src/leviathan-boundary-transaction.hpp"
#include "../src/leviathan-point-tail.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
using namespace std::chrono_literals;

constexpr Vec translation{0,12,0};
constexpr Vec current{.2,-.1,.3};
struct Fixture {
    PointTail a{ReefFish,{-8.05,-12,-7.1}},b{ReefFish,{-9.25,-12,-7.1}};
    LocalWater water{.25,{-10.5,-1.5,-8.5}};
    WaterFlow flow;
    PhysicalResidency physical;
    EntityRegions<2> owners;
    OceanClock clock;
    Fixture(){
        a.rigid.body.velocity={18,0,0};
        water.velocity.fill(current);assert(flow.project(water).accepted);
        auto u=updates(a.rigid.body.position,b.rigid.body.position);
        std::array<EntityRegionUpdate,2> records{u[0].region,u[1].region};
        assert(owners.initialize(0,records,physical)==EntityRegionStatus::Accepted);
    }
    std::array<BoundaryActorInterest,2> updates(Vec endA,Vec endB){
        std::array<PhysicalInterest,2> requests{
            sweptInterest(a.rigid.body.position,endA,.12,PhysicalReason::Actor),
            sweptInterest(b.rigid.body.position,endB,.12,PhysicalReason::Actor)};
        physical.update(requests,Step);
        return {{
            {{11,endA,requests[0].swept},{requests[0].swept.lo+translation,requests[0].swept.hi+translation}},
            {{22,endB,requests[1].swept},{requests[1].swept.lo+translation,requests[1].swept.hi+translation}}
        }};
    }
};
static void unchanged(const Fixture& a,const Fixture& b){
    assert(a.water.origin==b.water.origin&&a.water.velocity==b.water.velocity&&
           a.flow.pressureImpulse==b.flow.pressureImpulse&&a.owners.tick()==b.owners.tick());
    for(auto id:{11u,22u}){
        auto x=a.owners.find(id),y=b.owners.find(id);
        assert(x&&y&&x->center==y->center&&x->owner==y->owner);
    }
    assert(a.a.rigid.body.position==b.a.rigid.body.position&&a.b.rigid.body.position==b.b.rigid.body.position);
}
int main(){
    Fixture s;const auto initial=s;
    auto a=s.a,b=s.b;assert(a.rigid.advance(Step)&&b.rigid.advance(Step));
    auto u=s.updates(a.rigid.body.position,b.rigid.body.position);
    assert(planWaterInterest(s.water,std::span<const WaterInterestBounds>(&u[0].water,1)).status==WaterInterestStatus::Shift);
    auto incoming=[](Vec,int axis)->std::optional<double>{return current[axis];};
    // Wrong roster, insufficient water extent and missing physical readiness
    // must all reject without invoking the upstream boundary provider.
    int calls=0;
    auto counted=[&](Vec p,int axis){++calls;return incoming(p,axis);};
    auto bad=u;bad[1].region.id=11;
    auto rejected=prepareBoundaryTransfer(s.water,s.flow,s.owners,s.physical,1,bad,translation,counted);
    assert(rejected.status==BoundaryStatus::Region&&calls==0);unchanged(s,initial);
    bad=u;bad[0].water.hi.x-=.01;
    rejected=prepareBoundaryTransfer(s.water,s.flow,s.owners,s.physical,1,bad,translation,counted);
    assert(rejected.status==BoundaryStatus::Invalid&&calls==0);unchanged(s,initial);
    PhysicalResidency empty;
    rejected=prepareBoundaryTransfer(s.water,s.flow,s.owners,empty,1,u,translation,counted);
    assert(rejected.status==BoundaryStatus::Region&&calls==0);unchanged(s,initial);
    // The region commit is already accepted on a copy when the incoming
    // field fails. Neither region nor field is visible to the caller.
    rejected=prepareBoundaryTransfer(s.water,s.flow,s.owners,s.physical,1,u,translation,
        [&](Vec,int)->std::optional<double>{if(++calls==17)return {};return .1;});
    assert(rejected.region==EntityRegionStatus::Accepted&&rejected.status==BoundaryStatus::Incoming&&calls==17);
    unchanged(s,initial);
    rejected=prepareBoundaryTransfer(s.water,s.flow,s.owners,s.physical,1,u,translation,
        [](Vec,int)->std::optional<double>{throw std::runtime_error("upstream unavailable");});
    assert(rejected.status==BoundaryStatus::Incoming);unchanged(s,initial);
    rejected=prepareBoundaryTransfer(s.water,s.flow,s.owners,s.physical,1,u,translation,
        [](Vec p,int axis)->std::optional<double>{return .1*std::sin(7*p.x+5*p.y+3*p.z+axis);},1);
    assert(rejected.status==BoundaryStatus::Field&&!rejected.transfer.projection.accepted);
    unchanged(s,initial);
    // Actual existing clock owns the outer transaction. No force sampling
    // from the face field here: body motion is a controlled free sweep.
    const int previous=s.owners.find(11)->owner;
    BoundaryReport report;
    auto result=s.clock.advance(8333334ns,[&](std::uint64_t tick,double){
        auto w=s.water;auto f=s.flow;auto regions=s.owners;
        report=prepareBoundaryTransfer(w,f,regions,s.physical,tick+1,u,translation,incoming);
        if(report.status!=BoundaryStatus::Prepared)return OceanClock::TickDecision::Reject;
        s.a=a;s.b=b;s.water=w;s.flow=f;s.owners=regions;
        return OceanClock::TickDecision::Commit;
    });
    assert(result.stepped==1&&!result.rejected&&s.clock.ticks()==s.owners.tick());
    assert(s.owners.find(11)->owner!=previous&&s.owners.find(11)->center==a.rigid.body.position);
    assert((report.plan.cells==std::array<int,3>{1,0,0})&&report.transfer.accepted&&report.transfer.retained==1584);
    assert((s.water.origin==initial.water.origin+Vec{.25,0,0}));
    assert(length(report.transfer.momentumResidual)<1e-7&&std::abs(report.transfer.energyResidual)<1e-7);
    assert(report.transfer.projection.after<=1e-8);
    for(auto v:s.water.velocity)assert(length(v-current)<1e-13);
    // Even a successful preparation can be discarded by a later outer
    // contact/wetness veto. Do not advance the accepted roster/clock state.
    const auto accepted=s;
    auto next=s.updates(s.a.rigid.body.position,s.b.rigid.body.position);
    auto failed=s.clock.advance(8333334ns,[&](std::uint64_t tick,double){
        auto w=s.water;auto f=s.flow;auto regions=s.owners;
        const auto prepared=prepareBoundaryTransfer(w,f,regions,s.physical,tick+1,next,translation,incoming);
        assert(prepared.status==BoundaryStatus::Prepared&&prepared.plan.status==WaterInterestStatus::Ready);
        return OceanClock::TickDecision::Reject;
    });
    assert(failed.rejected&&failed.stepped==0&&s.clock.ticks()==s.owners.tick());unchanged(s,accepted);
    std::cout<<std::setprecision(12)<<"PASS staged ownership plus face transfer, one physical tick, region/page seam and outer rollback; retained="
        <<report.transfer.retained<<" P_residual_Ns="<<length(report.transfer.momentumResidual)
        <<" E_residual_J="<<report.transfer.energyResidual<<" divergence="<<report.transfer.projection.after<<"\n";
}
