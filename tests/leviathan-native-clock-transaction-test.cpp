#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
using namespace leviathan;
using namespace scalevr;

static bool near(double a,double b,double tolerance=1e-7){
    return std::isfinite(a)&&std::isfinite(b)&&std::abs(a-b)<=tolerance;
}
static bool nearVec(Vec a,Vec b,double tolerance=1e-7){
    return leviathan::finite(a)&&leviathan::finite(b)&&length(a-b)<=tolerance;
}
static bool nearQuat(Quaternion a,Quaternion b,double tolerance=1e-7){
    return near(a.x,b.x,tolerance)&&near(a.y,b.y,tolerance)&&
        near(a.z,b.z,tolerance)&&near(a.w,b.w,tolerance);
}
static TrackedPalms palmsAt(std::int64_t timeNs){
    const double z=-.35+.12*double(timeNs)*1e-9;
    return {TrackedPalm{{-.30,-.10,z},{0,0,1},{-.30,-.10,z}},
            TrackedPalm{{ .30,-.10,z},{0,0,1},{ .30,-.10,z}}};
}
static std::optional<double> noFloor(Vec){return {};}

struct Scenario {
    LabWorld world{true};
    std::unique_ptr<WaterArea> area;
    TrackedSwimmer scene;
    std::unique_ptr<SwimTerrainContact> contact;
    Vec center{};

    Scenario(){
        world.base.fill(-2.);
        area=std::make_unique<WaterArea>(world);
        contact=std::make_unique<SwimTerrainContact>(SwimTerrainContact{world});
        assert(scene.enableSharedTerrainWater(world,*area,true));
        double best=std::numeric_limits<double>::infinity();
        bool found=false;
        for(double z=-9.5;z<=-2.5;z+=.25)for(double x=-3.5;x<=3.5;x+=.25){
            const auto bed=world.height({x,0,z});
            if(!bed)continue;
            const Vec candidate{x,*bed+.82,z};
            if(!area->immersed(candidate,false)||
               !canonicalWaterColumn(world,candidate,area->surface)||(*contact)(candidate))continue;
            const double score=x*x+(z+6.)*(z+6.);
            if(score<best){best=score;center=candidate;found=true;}
        }
        assert(found);
    }

    void prime(){
        const auto delta=scene.frame(*area,center,{},palmsAt(0),0,true,
            noFloor,*contact,&world);
        assert(delta==Vec{});
    }

    void runRate(int hz){
        prime();
        for(int i=1;i<=hz;++i){
            const auto time=std::int64_t(i)*1'000'000'000/hz;
            const auto delta=scene.frame(*area,center,{},palmsAt(time),time,true,
                noFloor,*contact,&world);
            assert(leviathan::finite(delta));
            center+=delta;
            assert(!(*contact)(center));
        }
        assert(scene.clock.ticks()==120);
        assert(scene.clock.fractionUnits()==0);
        assert(scene.sharedDomainTicks==120&&scene.autonomyTicks==120&&scene.ticks==120);
        assert(scene.dropped==0&&scene.autonomyRejected==0);
        assert(scene.sharedPalmAdmitted==240);
        assert(scene.sharedPalmGeometryBlocked==0&&scene.sharedPalmNoImmersion==0&&
               scene.sharedPalmStencilRejects==0&&scene.sharedPalmInvalidRejects==0&&
               scene.sharedPalmGeometryChanged==0);
        assert(scene.sharedSupportRejects==0);
    }
};

static double maxJointError{};
static bool sameMemory(const behavior::Memory& a,const behavior::Memory& b){
    return near(a.remainingJoules,b.remainingJoules)&&
        near(a.desiredYaw,b.desiredYaw)&&near(a.effort,b.effort)&&
        a.lastTick==b.lastTick&&a.nextDecision==b.nextDecision&&
        a.turnSide==b.turnSide&&a.mode==b.mode&&a.initialized==b.initialized&&
        a.decisions==b.decisions&&a.limitedTicks==b.limitedTicks&&
        a.missingSensors==b.missingSensors;
}
static bool sameAnimal(const DynamicTail& a,const DynamicTail& b){
    return nearVec(a.torso.body.position,b.torso.body.position)&&
        nearVec(a.torso.body.velocity,b.torso.body.velocity)&&
        nearVec(a.torso.angularMomentum,b.torso.angularMomentum)&&
        nearQuat(a.torso.orientation,b.torso.orientation)&&
        nearVec(a.tail.body.position,b.tail.body.position)&&
        nearVec(a.tail.body.velocity,b.tail.body.velocity)&&
        nearVec(a.tail.angularMomentum,b.tail.angularMomentum)&&
        nearQuat(a.tail.orientation,b.tail.orientation)&&near(a.phase,b.phase);
}
static void samePhysical(const TrackedSwimmer& a,const TrackedSwimmer& b,const char* label){
    assert(nearVec(a.swimmer.rigid.body.position,b.swimmer.rigid.body.position));
    assert(nearVec(a.swimmer.rigid.body.velocity,b.swimmer.rigid.body.velocity));
    if(!nearVec(a.swimmer.rigid.angularMomentum,b.swimmer.rigid.angularMomentum))
        std::cerr<<"CLOCK_MISMATCH "<<label<<" human_L_a="<<a.swimmer.rigid.angularMomentum.x<<","<<a.swimmer.rigid.angularMomentum.y<<","<<a.swimmer.rigid.angularMomentum.z
                 <<" human_L_b="<<b.swimmer.rigid.angularMomentum.x<<","<<b.swimmer.rigid.angularMomentum.y<<","<<b.swimmer.rigid.angularMomentum.z
                 <<" delta="<<length(a.swimmer.rigid.angularMomentum-b.swimmer.rigid.angularMomentum)<<"\\n";
    assert(nearVec(a.swimmer.rigid.angularMomentum,b.swimmer.rigid.angularMomentum));
    assert(nearQuat(a.swimmer.rigid.orientation,b.swimmer.rigid.orientation));
    for(std::size_t i=0;i<a.swimmer.joints.size();++i){
        const auto& x=a.swimmer.joints[i];const auto& y=b.swimmer.joints[i];
        maxJointError=std::max({maxJointError,std::abs(x.swing-y.swing),
            std::abs(x.spread-y.spread),std::abs(x.bend-y.bend),std::abs(x.feather-y.feather)});
        if(!near(x.swing,y.swing,1e-5)||!near(x.spread,y.spread,1e-5)||
           !near(x.bend,y.bend,1e-5)||!near(x.feather,y.feather,1e-5))
            std::cerr<<"CLOCK_JOINT_MISMATCH "<<label<<" limb="<<i
                <<" delta="<<std::abs(x.swing-y.swing)<<","<<std::abs(x.spread-y.spread)<<","
                <<std::abs(x.bend-y.bend)<<","<<std::abs(x.feather-y.feather)
                <<" max="<<maxJointError<<"\\n";
        assert(near(x.swing,y.swing,1e-5)&&near(x.spread,y.spread,1e-5)&&
               near(x.bend,y.bend,1e-5)&&near(x.feather,y.feather,1e-5));
    }
    assert(near(a.swimmer.positiveWork,b.swimmer.positiveWork));
    assert(a.autonomousAnimal&&b.autonomousAnimal&&sameAnimal(*a.autonomousAnimal,*b.autonomousAnimal));
    assert(sameMemory(a.autonomyMemory,b.autonomyMemory));
    assert(a.water.velocity.size()==b.water.velocity.size());
    for(std::size_t i=0;i<a.water.velocity.size();++i)
        assert(nearVec(a.water.velocity[i],b.water.velocity[i]));
    assert(a.sharedDomain.excluded()==b.sharedDomain.excluded());
    assert(a.clock.ticks()==b.clock.ticks());
    assert(a.clock.discardedTicks()==b.clock.discardedTicks());
    assert(a.clock.fractionUnits()==b.clock.fractionUnits());
    assert(a.clock.discardedFractionUnits()==b.clock.discardedFractionUnits());
    assert(a.sharedDomainTicks==b.sharedDomainTicks&&a.autonomyTicks==b.autonomyTicks&&
           a.terrainTicks==b.terrainTicks&&a.ticks==b.ticks&&a.dropped==b.dropped);
    assert(near(a.work,b.work)&&near(a.wetFraction,b.wetFraction));
    assert(near(a.autonomyActualWork,b.autonomyActualWork));
    assert(near(a.autonomyReservedWork,b.autonomyReservedWork));
    assert(near(a.autonomyRefundedWork,b.autonomyRefundedWork));
    assert(near(a.autonomyMotorWork,b.autonomyMotorWork));
    assert(near(a.autonomyThrustWork,b.autonomyThrustWork));
    assert(near(a.autonomyLastBend,b.autonomyLastBend));
    assert(a.autonomyRouteQueries==b.autonomyRouteQueries&&
           a.autonomyRouteCells==b.autonomyRouteCells);
    for(std::size_t i=0;i<2;++i)
        assert(nearVec(a.pendingSweep[i],b.pendingSweep[i]));
    assert(a.lastTime==b.lastTime);
}
static void sameScenario(const Scenario& a,const Scenario& b,const char* label){
    assert(nearVec(a.center,b.center));
    samePhysical(a.scene,b.scene,label);
}

// The first post-tick collision query injects a bad goal. It runs only after
// the first tick has committed, so the following tick must reject atomically.
struct InjectGoalAfterFirstCommit {
    TrackedSwimmer& scene;
    SwimTerrainContact& contact;
    unsigned calls{};
    bool operator()(Vec center){
        if(calls++==0)scene.autonomyGoal.x=std::numeric_limits<double>::quiet_NaN();
        return contact(center);
    }
    bool bedClear(const Box& box)const{return contact.bedClear(box);}
    double sweepAxis(Vec center,int axis,double distance)const{
        return contact.sweepAxis(center,axis,distance);
    }
};

static void cadenceReplay(){
    Scenario at72,at90,at120;
    at72.runRate(72);at90.runRate(90);at120.runRate(120);
    sameScenario(at72,at90,"72/90 cadence");sameScenario(at72,at120,"72/120 cadence");
    std::cout<<"NATIVE_CADENCE ticks=120 rates=72,90,120 state_equivalent=1 tolerance=1e-7\n";
}

static void partialBatchRollback(){
    Scenario rejected,reference;
    rejected.prime();reference.prime();

    InjectGoalAfterFirstCommit inject{rejected.scene,*rejected.contact};
    const auto delta=rejected.scene.frame(*rejected.area,rejected.center,{},palmsAt(25'000'000),
        25'000'000,true,noFloor,inject,&rejected.world);
    assert(leviathan::finite(delta));rejected.center+=delta;
    assert(inject.calls==1);
    assert(rejected.scene.clock.ticks()==1&&rejected.scene.sharedDomainTicks==1&&
           rejected.scene.autonomyTicks==1&&rejected.scene.ticks==1);
    assert(rejected.scene.clock.discardedTicks()==2&&rejected.scene.clock.fractionUnits()==0);
    assert(rejected.scene.dropped==1&&rejected.scene.autonomyRejected==1);

    // Reproduce the exact first fixed-tick sample and sweep from the
    // three-tick frame, then reject the remaining due ticks in the reference.
    TrackedPalms endHands=palmsAt(25'000'000),sample;
    for(std::size_t i=0;i<2;++i)endHands[i]=boundedPalm(*endHands[i],{},i);
    std::array<Vec,2> sweep{};
    const double f=1./3.;
    for(std::size_t i=0;i<2;++i){
        const auto a=*reference.scene.previous[i],b=*endHands[i];
        Vec normal=unit(a.normal*(1-f)+b.normal*f);
        if(length(normal)<.5)normal=b.normal;
        sample[i]=TrackedPalm{a.offset*(1-f)+b.offset*f,normal,
            a.trackingPosition*(1-f)+b.trackingPosition*f};
        sweep[i]=(b.trackingPosition-a.trackingPosition)/.025;
    }
    std::uint64_t referenceCalls{};
    const auto referenceTiming=reference.scene.clock.advance(std::chrono::nanoseconds(25'000'000),
        [&](std::uint64_t,double){
            if(referenceCalls++!=0)return OceanClock::TickDecision::Reject;
            const Vec before=reference.scene.swimmer.rigid.body.position;
            if(!reference.scene.tick(*reference.area,sample,sweep,&reference.world))
                return OceanClock::TickDecision::Reject;
            const Vec desired=reference.scene.swimmer.rigid.body.position;
            reference.scene.swimmer.rigid.body.position=reference.area->local(
                clipSwimMotion(reference.area->world(before),reference.area->world(desired),
                    reference.scene.swimmer.rigid.body.velocity,*reference.contact));
            if(length(reference.scene.swimmer.rigid.body.position-desired)>1e-7)
                ++reference.scene.contacts;
            const Vec endpointWorld=reference.area->world(reference.scene.swimmer.rigid.body.position);
            return reference.area->immersed(endpointWorld,true)&&
                canonicalWaterColumn(reference.world,endpointWorld,reference.area->surface)?
                OceanClock::TickDecision::Commit:OceanClock::TickDecision::CommitStop;
        });
    assert(referenceTiming.rejected&&reference.scene.clock.ticks()==1);
    ++reference.scene.dropped;
    reference.scene.clock.discardFraction();
    reference.scene.pendingSweep={};
    reference.scene.previous=endHands;
    reference.scene.lastTime=25'000'000;
    const Vec referenceDelta=reference.area->world(reference.scene.swimmer.rigid.body.position)-reference.center;
    assert(leviathan::finite(referenceDelta));reference.center+=referenceDelta;
    rejected.scene.autonomyGoal=reference.scene.autonomyGoal;
    sameScenario(rejected,reference,"rejected prefix");

    const auto recoveryTime=33'333'334;
    const auto recovered=rejected.scene.frame(*rejected.area,rejected.center,{},palmsAt(recoveryTime),
        recoveryTime,true,noFloor,*rejected.contact,&rejected.world);
    const auto expected=reference.scene.frame(*reference.area,reference.center,{},palmsAt(recoveryTime),
        recoveryTime,true,noFloor,*reference.contact,&reference.world);
    assert(leviathan::finite(recovered)&&leviathan::finite(expected));
    rejected.center+=recovered;reference.center+=expected;
    sameScenario(rejected,reference,"recovery");
    assert(rejected.scene.clock.ticks()==2&&rejected.scene.clock.discardedTicks()==2);
    assert(rejected.scene.sharedDomainTicks==2&&rejected.scene.autonomyTicks==2);
    assert(rejected.scene.dropped==1);
    std::cout<<"NATIVE_PARTIAL_BATCH accepted=2 rejected=1 discarded=2 recovery=matched\n";
}

static void trackingGapDiscardsInterval(){
    Scenario interrupted,reference;
    interrupted.prime();
    const auto gap=interrupted.scene.frame(*interrupted.area,interrupted.center,{},palmsAt(60'000'000),
        60'000'000,true,noFloor,*interrupted.contact,&interrupted.world);
    assert(gap==Vec{});
    assert(interrupted.scene.clock.ticks()==0&&interrupted.scene.sharedDomainTicks==0&&
           interrupted.scene.autonomyTicks==0&&interrupted.scene.ticks==0);
    assert(interrupted.scene.clock.discardedTicks()==7);
    assert(interrupted.scene.clock.discardedFractionUnits()==200'000'000);
    assert(interrupted.scene.clock.fractionUnits()==0&&interrupted.scene.dropped==1);

    // A fresh scene first sampled at the resumed timestamp is the physical
    // reference. Give it the same elapsed-time ledger, then both receive only
    // the post-gap hand displacement.
    const auto primed=reference.scene.frame(*reference.area,reference.center,{},palmsAt(60'000'000),
        60'000'000,true,noFloor,*reference.contact,&reference.world);
    assert(primed==Vec{});
    reference.scene.clock.discardElapsed(60'000'000);
    reference.scene.dropped=1;
    sameScenario(interrupted,reference,"tracking gap");

    const auto resumedAt=68'333'334;
    const auto a=interrupted.scene.frame(*interrupted.area,interrupted.center,{},palmsAt(resumedAt),
        resumedAt,true,noFloor,*interrupted.contact,&interrupted.world);
    const auto b=reference.scene.frame(*reference.area,reference.center,{},palmsAt(resumedAt),
        resumedAt,true,noFloor,*reference.contact,&reference.world);
    assert(leviathan::finite(a)&&leviathan::finite(b));
    interrupted.center+=a;reference.center+=b;
    sameScenario(interrupted,reference,"tracking gap");
    assert(interrupted.scene.clock.ticks()==1&&interrupted.scene.clock.discardedTicks()==7);
    assert(interrupted.scene.sharedDomainTicks==1&&interrupted.scene.autonomyTicks==1);
    assert(interrupted.scene.dropped==1);
    std::cout<<"NATIVE_GAP discarded_ticks=7 discarded_fraction_units=200000000 stale_sweep=0 recovery=matched\n";
}

static void focusLossDiscardsInterval(){
    Scenario interrupted,reference;
    interrupted.prime();reference.prime();
    const auto lost=interrupted.scene.frame(*interrupted.area,interrupted.center,{},palmsAt(60'000'000),
        60'000'000,false,noFloor,*interrupted.contact,&interrupted.world);
    assert(lost==Vec{});
    assert(!interrupted.scene.wet);
    assert(interrupted.scene.clock.ticks()==0&&interrupted.scene.sharedDomainTicks==0&&
           interrupted.scene.autonomyTicks==0&&interrupted.scene.ticks==0);
    assert(interrupted.scene.clock.discardedTicks()==7);
    assert(interrupted.scene.clock.discardedFractionUnits()==200'000'000);
    assert(interrupted.scene.clock.fractionUnits()==0&&interrupted.scene.dropped==1);

    reference.scene.clock.discardElapsed(60'000'000);
    reference.scene.suspend();
    reference.scene.wet=false;
    reference.scene.dropped=1;
    sameScenario(interrupted,reference,"focus loss");

    const auto reacquiredAt=68'333'334;
    const auto a=interrupted.scene.frame(*interrupted.area,interrupted.center,{},palmsAt(reacquiredAt),
        reacquiredAt,true,noFloor,*interrupted.contact,&interrupted.world);
    const auto b=reference.scene.frame(*reference.area,reference.center,{},palmsAt(reacquiredAt),
        reacquiredAt,true,noFloor,*reference.contact,&reference.world);
    assert(a==Vec{}&&b==Vec{});
    sameScenario(interrupted,reference,"focus reacquire baseline");

    const auto resumedAt=76'666'668;
    const auto resumedA=interrupted.scene.frame(*interrupted.area,interrupted.center,{},palmsAt(resumedAt),
        resumedAt,true,noFloor,*interrupted.contact,&interrupted.world);
    const auto resumedB=reference.scene.frame(*reference.area,reference.center,{},palmsAt(resumedAt),
        resumedAt,true,noFloor,*reference.contact,&reference.world);
    assert(leviathan::finite(resumedA)&&leviathan::finite(resumedB));
    interrupted.center+=resumedA;reference.center+=resumedB;
    sameScenario(interrupted,reference,"focus recovery");
    assert(interrupted.scene.clock.ticks()==1&&interrupted.scene.clock.discardedTicks()==7);
    assert(interrupted.scene.sharedDomainTicks==1&&interrupted.scene.autonomyTicks==1);
    assert(interrupted.scene.dropped==1);
    std::cout<<"NATIVE_FOCUS_LOSS discarded_ticks=7 discarded_fraction_units=200000000 reacquire_baseline=reset recovery=matched\\n";
}

static void invalidTrackingDiscardsInterval(){
    auto verify=[&](TrackedPalms broken,const char* label){
        Scenario interrupted,reference;
        interrupted.prime();reference.prime();
        constexpr std::int64_t lostAt=8'333'333;
        const auto lost=interrupted.scene.frame(*interrupted.area,interrupted.center,{},broken,
            lostAt,true,noFloor,*interrupted.contact,&interrupted.world);
        assert(lost==Vec{});
        assert(interrupted.scene.clock.ticks()==0&&interrupted.scene.sharedDomainTicks==0&&
               interrupted.scene.autonomyTicks==0&&interrupted.scene.ticks==0);
        assert(interrupted.scene.clock.discardedTicks()==0);
        assert(interrupted.scene.clock.discardedFractionUnits()==999'999'960);
        assert(interrupted.scene.clock.fractionUnits()==0);
        assert(interrupted.scene.dropped==1);

        reference.scene.clock.discardElapsed(std::uint64_t(lostAt));
        reference.scene.suspend();
        reference.scene.dropped=1;
        sameScenario(interrupted,reference,label);

        constexpr std::int64_t reacquiredAt=16'666'667;
        const auto a=interrupted.scene.frame(*interrupted.area,interrupted.center,{},palmsAt(reacquiredAt),
            reacquiredAt,true,noFloor,*interrupted.contact,&interrupted.world);
        const auto b=reference.scene.frame(*reference.area,reference.center,{},palmsAt(reacquiredAt),
            reacquiredAt,true,noFloor,*reference.contact,&reference.world);
        assert(a==Vec{}&&b==Vec{});
        sameScenario(interrupted,reference,"invalid tracking reacquire baseline");

        constexpr std::int64_t resumedAt=25'000'001;
        const auto resumedA=interrupted.scene.frame(*interrupted.area,interrupted.center,{},palmsAt(resumedAt),
            resumedAt,true,noFloor,*interrupted.contact,&interrupted.world);
        const auto resumedB=reference.scene.frame(*reference.area,reference.center,{},palmsAt(resumedAt),
            resumedAt,true,noFloor,*reference.contact,&reference.world);
        assert(leviathan::finite(resumedA)&&leviathan::finite(resumedB));
        interrupted.center+=resumedA;reference.center+=resumedB;
        sameScenario(interrupted,reference,"invalid tracking recovery");
        assert(interrupted.scene.clock.ticks()==1&&interrupted.scene.clock.discardedTicks()==0);
        assert(interrupted.scene.clock.discardedFractionUnits()==999'999'960);
        assert(interrupted.scene.sharedDomainTicks==1&&interrupted.scene.autonomyTicks==1);
        assert(interrupted.scene.dropped==1);
        std::cout<<"NATIVE_INVALID_TRACKING kind="<<label
                 <<" discarded_ticks=0 discarded_fraction_units=999999960"
                 <<" reacquire_baseline=reset recovery=matched\\n";
    };

    auto missing=palmsAt(8'333'333);
    missing[1].reset();
    verify(missing,"missing_palm");

    auto invalid=palmsAt(8'333'333);
    invalid[1]->normal={};
    verify(invalid,"invalid_palm");
}


int main(){
    try{
        std::cout<<std::setprecision(12);
        cadenceReplay();
        partialBatchRollback();
        trackingGapDiscardsInterval();
        focusLossDiscardsInterval();
        invalidTrackingDiscardsInterval();
        std::cout<<"PASS native Quest clock cadence, accepted-prefix rollback and recovery\n";
    }catch(const std::exception& e){
        std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;
    }
}
