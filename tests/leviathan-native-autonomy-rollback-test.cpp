#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static TrackedPalms palms(double z){
    return {TrackedPalm{{-.30,-.10,z},{0,0,1},{-.30,-.10,z}},
            TrackedPalm{{.30,-.10,z},{0,0,1},{.30,-.10,z}}};
}
static std::optional<double> noFloor(Vec){return {};}
static bool sameMemory(const behavior::Memory& a,const behavior::Memory& b){
    return a.remainingJoules==b.remainingJoules&&a.desiredYaw==b.desiredYaw&&
        a.effort==b.effort&&a.lastTick==b.lastTick&&a.nextDecision==b.nextDecision&&
        a.turnSide==b.turnSide&&a.mode==b.mode&&a.initialized==b.initialized&&
        a.decisions==b.decisions&&a.limitedTicks==b.limitedTicks&&
        a.missingSensors==b.missingSensors;
}
static bool sameQuat(scalevr::Quaternion a,scalevr::Quaternion b){
    return a.x==b.x&&a.y==b.y&&a.z==b.z&&a.w==b.w;
}
static bool sameAnimal(const DynamicTail& a,const DynamicTail& b){
    return a.torso.body.position==b.torso.body.position&&
        a.torso.body.velocity==b.torso.body.velocity&&
        a.torso.angularMomentum==b.torso.angularMomentum&&
        sameQuat(a.torso.orientation,b.torso.orientation)&&
        a.tail.body.position==b.tail.body.position&&
        a.tail.body.velocity==b.tail.body.velocity&&
        a.tail.angularMomentum==b.tail.angularMomentum&&
        sameQuat(a.tail.orientation,b.tail.orientation)&&a.phase==b.phase;
}
static bool samePhysical(const TrackedSwimmer& a,const TrackedSwimmer& b){
    return a.swimmer.rigid.body.position==b.swimmer.rigid.body.position&&
        a.swimmer.rigid.body.velocity==b.swimmer.rigid.body.velocity&&
        a.swimmer.rigid.angularMomentum==b.swimmer.rigid.angularMomentum&&
        sameQuat(a.swimmer.rigid.orientation,b.swimmer.rigid.orientation)&&
        sameAnimal(*a.autonomousAnimal,*b.autonomousAnimal)&&
        sameMemory(a.autonomyMemory,b.autonomyMemory)&&
        a.water.velocity==b.water.velocity&&a.sharedDomain.excluded()==b.sharedDomain.excluded()&&
        a.clock.ticks()==b.clock.ticks()&&a.sharedDomainTicks==b.sharedDomainTicks&&
        a.autonomyTicks==b.autonomyTicks&&a.terrainTicks==b.terrainTicks&&a.ticks==b.ticks&&
        a.work==b.work&&a.wetFraction==b.wetFraction&&
        a.autonomyActualWork==b.autonomyActualWork&&a.autonomyReservedWork==b.autonomyReservedWork&&
        a.autonomyRefundedWork==b.autonomyRefundedWork&&a.autonomyMotorWork==b.autonomyMotorWork&&
        a.autonomyThrustWork==b.autonomyThrustWork;
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    LabWorld world(true);world.base.fill(-2.);
    WaterArea area(world);TrackedSwimmer scene;
    assert(scene.enableSharedTerrainWater(world,area,true));
    SwimTerrainContact contact{world};
    Vec center{};bool found=false;double best=std::numeric_limits<double>::infinity();
    for(double z=-9.5;z<=-2.5;z+=.25)for(double x=-3.5;x<=3.5;x+=.25){
        const auto bed=world.height({x,0,z});if(!bed)continue;
        Vec p{x,*bed+.90,z};
        if(!area.immersed(p,false)||!canonicalWaterColumn(world,p,area.surface)||contact(p))continue;
        const double score=x*x+(z+6.)*(z+6.);
        if(score<best){best=score;center=p;found=true;}
    }
    assert(found);
    assert(scene.frame(area,center,{},palms(-.35),0,true,noFloor,contact,&world)==Vec{});
    for(int i=1;i<=24;++i){
        const auto delta=scene.frame(area,center,{},palms(-.35+.001*i),
            std::int64_t(i)*1000000000/120,true,noFloor,contact,&world);
        assert(leviathan::finite(delta));center+=delta;
    }
    assert(scene.clock.ticks()==24&&scene.autonomyTicks==24&&scene.work>0.);
    const auto snapshot=scene;
    const auto hands=scene.previous;
    const std::array<Vec,2> sweep{{{0,0,.12},{0,0,.12}}};
    auto advance=[&](TrackedSwimmer& state){
        return state.clock.advance(std::chrono::nanoseconds(8333334),[&](std::uint64_t,double){
            return state.tick(area,hands,sweep,&world)?
                OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
        });
    };
    // Exact clean reference proves this input really advances both bodies
    // and performs positive human and creature actuator work.
    auto clean=scene;const auto reference=advance(clean);
    assert(!reference.rejected&&reference.stepped==1&&clean.work>0.);
    assert(clean.autonomyTicks==25&&clean.autonomyActualWork>snapshot.autonomyActualWork);
    assert(clean.water.velocity!=snapshot.water.velocity);
    // Invalid AI goal is detected after human loads on the trial field.
    // The attempted diagnostics may change, but committed physical state,
    // ledger, memory and fixed-tick count must not.
    scene.autonomyGoal.x=std::numeric_limits<double>::quiet_NaN();
    const auto rejected=advance(scene);
    assert(rejected.rejected&&rejected.stepped==0&&scene.autonomyRejected==snapshot.autonomyRejected+1);
    assert(samePhysical(scene,snapshot));
    scene.autonomyGoal=snapshot.autonomyGoal;
    const auto recovered=advance(scene);
    assert(!recovered.rejected&&recovered.stepped==1&&samePhysical(scene,clean));
    std::cout<<"W04_NATIVE_ROLLBACK accepted_before="<<snapshot.clock.ticks()
        <<" accepted_after="<<scene.clock.ticks()<<" clean_human_work_J="<<clean.work
        <<" clean_fish_work_J="<<clean.autonomyActualWork-snapshot.autonomyActualWork
        <<" rejected_goal=1 physical_rollback=1 exact_recovery=1\n"
        <<"PASS actual native human/fish shared-water trial rejects invalid AI goal without committing human loads or creature memory\n";
}
