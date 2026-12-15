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
int main(){
    std::cout<<std::setprecision(12);
    LabWorld world(true);
    // Controlled flat-bottom basin gives both actors a complete full-cell
    // face stencil; seeded irregular-terrain support is covered separately.
    world.base.fill(-2.);
    WaterArea area(world);TrackedSwimmer scene;
    assert(scene.enableSharedTerrainWater(world,area,true));
    assert(scene.autonomyEnabled&&scene.autonomousAnimal&&scene.sharedTerrainReady);
    assert(scene.sharedCutGeometry.valid&&scene.sharedCutGeometry.matches(world,scene.sharedFootprint,
        scene.water,scene.sharedWorldOffset));
    const WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const Vec offset{0.,area.surface,0.};
    assert(behavior::dynamicTailWetSupported(*scene.autonomousAnimal,*scene.autonomousAnimal,
        scene.water,scene.sharedDomain.excluded(),world,footprint,offset,&scene.sharedCutGeometry));
    SwimTerrainContact contact{world};
    Vec center{};bool found=false;double best=std::numeric_limits<double>::infinity();
    for(double z=-9.5;z<=-2.5;z+=.25)for(double x=-3.5;x<=3.5;x+=.25){
        const auto bed=world.height({x,0,z});if(!bed)continue;
        Vec candidate{x,*bed+.82,z};
        if(!area.immersed(candidate,false)||!canonicalWaterColumn(world,candidate,area.surface)||contact(candidate))continue;
        const double score=x*x+(z+6.)*(z+6.);
        if(score<best){best=score;center=candidate;found=true;}
    }
    assert(found);
    const auto firstHands=palms(-.35);
    assert(scene.frame(area,center,{},firstHands,0,true,noFloor,contact,&world)==Vec{});
    PalmWetAdmission palmProbe(world,scene.sharedFootprint,scene.water,scene.sharedDomain,
                                scene.sharedDomain.maskCache(),scene.sharedWorldOffset);
    const auto bodySupport=nativeHumanFaceSupport(scene.swimmer.rigid,scene.swimmer.rigid,scene.water,area,world,
        scene.sharedDomain.excluded(),&scene.sharedCutGeometry);
    assert(bodySupport.supported);
    for(size_t i=0;i<2;++i){
        const Vec p=scene.swimmer.rigid.body.position+scene.previous[i]->offset;
        const Vec end=area.world(p);
        const auto q=palmProbe.inspect(end-Vec{0,0,.001},end);
        const auto direct=FaceCoupling::sample(scene.water,p,scene.sharedDomain.excluded(),scene.sharedCutGeometry);
        assert(q.status==PalmWetAdmission::Status::Accepted&&direct);
    }
    for(int i=1;i<=240;++i){
        const auto delta=scene.frame(area,center,{},palms(-.35+.001*i),
            std::int64_t(i)*1000000000/120,true,noFloor,contact,&world);
        assert(leviathan::finite(delta)&&!contact(center+delta));
        center+=delta;
    }
    assert(scene.sharedDomainTicks==240&&scene.clock.ticks()==240&&scene.autonomyTicks==240);
    assert(scene.sharedPalmAdmitted==480&&scene.sharedPalmGeometryBlocked==0&&
           scene.sharedPalmNoImmersion==0&&scene.sharedPalmStencilRejects==0&&
           scene.sharedPalmInvalidRejects==0&&scene.sharedPalmGeometryChanged==0);
    assert(scene.sharedSupportRejects==0&&scene.work>0.);
    assert(scene.autonomyRejected==0&&scene.autonomyMemory.decisions>0);
    assert(scene.autonomousAnimal->center().z<scene.autonomySpawn.z-1e-5);
    assert(scene.autonomyActualWork>0.&&scene.autonomyReservedWork>=scene.autonomyActualWork);
    assert(std::abs(scene.autonomyReservedWork-scene.autonomyActualWork-scene.autonomyRefundedWork)<1e-6);
    assert(std::abs(scene.autonomyMemory.remainingJoules-(96.-scene.autonomyActualWork))<1e-6);
    const Vec fishAfterCruise=scene.autonomousAnimal->center();
    const auto memoryAfterCruise=scene.autonomyMemory;
    const auto animalAfterCruise=*scene.autonomousAnimal;
    const auto fieldAfterCruise=scene.water.velocity;
    const auto lostTickCount=scene.autonomyTicks;
    auto lost=palms(-.35+.001*240);lost[0].reset();
    assert(scene.frame(area,center,{},lost,2008333333,true,noFloor,contact,&world)==Vec{});
    assert(scene.autonomyTicks==lostTickCount&&scene.autonomousAnimal->center()==fishAfterCruise&&
           sameAnimal(*scene.autonomousAnimal,animalAfterCruise)&&
           sameMemory(scene.autonomyMemory,memoryAfterCruise)&&scene.water.velocity==fieldAfterCruise);
    assert(scene.frame(area,center,{},palms(-.35+.001*240),2016666666,true,noFloor,contact,&world)==Vec{});
    assert(scene.autonomyTicks==lostTickCount&&scene.autonomousAnimal->center()==fishAfterCruise&&
           sameAnimal(*scene.autonomousAnimal,animalAfterCruise)&&sameMemory(scene.autonomyMemory,memoryAfterCruise));
    const auto maskBefore=terrainWaterMask(world,footprint,scene.water,offset);assert(maskBefore);
    Vec editPosition{};bool editFound=false;
    for(int z=-9;z<=-3&&!editFound;++z)for(int x=-3;x<=3&&!editFound;++x){
        if(std::hypot(double(x)-center.x,double(z)-center.z)<1.5)continue;
        LabWorld probe=world;probe.resources=100;bool applied=true;
        for(int i=0;i<4;++i)applied=probe.edit({double(x),0,double(z)},1,{18,0,18})&&applied;
        if(!applied)continue;
        const auto changed=terrainWaterMask(probe,footprint,scene.water,offset);
        if(changed&&changed->solid!=maskBefore->solid){editPosition={double(x),0,double(z)};editFound=true;}
    }
    assert(editFound);world.resources=100;
    for(int i=0;i<4;++i)assert(world.edit(editPosition,1,{18,0,18}));
    const auto maskAfter=terrainWaterMask(world,footprint,scene.water,offset);
    assert(maskAfter&&maskAfter->solid!=maskBefore->solid);
    const auto fishBeforeEdit=scene.autonomousAnimal->center();
    const auto memoryBeforeEdit=scene.autonomyMemory;
    const auto animalBeforeEdit=*scene.autonomousAnimal;
    const auto fieldBeforeEdit=scene.water.velocity;
    const auto humanBeforeEdit=scene.swimmer.rigid.body;
    assert(scene.frame(area,center,{},palms(-.35+.001*240),2025000000,true,noFloor,contact,&world)==Vec{});
    assert(scene.sharedTerrainInvalid&&scene.autonomyTicks==lostTickCount);
    assert(scene.sharedPalmGeometryChanged>0);
    assert(scene.autonomousAnimal->center()==fishBeforeEdit&&
           sameAnimal(*scene.autonomousAnimal,animalBeforeEdit)&&
           sameMemory(scene.autonomyMemory,memoryBeforeEdit)&&scene.water.velocity==fieldBeforeEdit&&
           scene.swimmer.rigid.body.position==humanBeforeEdit.position&&
           scene.swimmer.rigid.body.velocity==humanBeforeEdit.velocity);
    // Separate native scene: request a lateral waypoint and verify the
    // DynamicTail hinge, not a pose correction, rotates the actual torso.
    {
        LabWorld turnWorld(true);turnWorld.base.fill(-2.);
        WaterArea turnArea(turnWorld);turnArea.surface=0.;TrackedSwimmer turning;
        assert(turning.enableSharedTerrainWater(turnWorld,turnArea,true));
        const WetFootprint turnFootprint{turnArea.MinX,turnArea.MaxX,turnArea.MinZ,turnArea.MaxZ,turnArea.surface};
        const Vec turnOffset{0.,turnArea.surface,0.};
        for(const Vec heading:std::array<Vec,2>{{{1,0,0},{-1,0,0}}}){
            auto probe=*turning.autonomousAnimal;
            assert(behavior::orientDynamicTail(probe,heading));
            assert(behavior::dynamicTailWetSupported(probe,probe,turning.water,
                turning.sharedDomain.excluded(),turnWorld,turnFootprint,turnOffset,&turning.sharedCutGeometry));
        }
        const Vec turnSpawn=turning.autonomousAnimal->center();
        turning.autonomyGoal=turnSpawn+Vec{.6,0,0};
        SwimTerrainContact turnContact{turnWorld};
        Vec turnCenter{};bool turnFound=false;double score=std::numeric_limits<double>::infinity();
        for(double z=-9.5;z<=-2.5;z+=.25)for(double x=-3.5;x<=3.5;x+=.25){
            const auto bed=turnWorld.height({x,0,z});if(!bed)continue;
            Vec candidate{x,*bed+.90,z};
            if(!turnArea.immersed(candidate,false)||!canonicalWaterColumn(turnWorld,candidate,turnArea.surface)||turnContact(candidate))continue;
            const double q=x*x+(z+6.)*(z+6.);if(q<score){score=q;turnCenter=candidate;turnFound=true;}
        }
        assert(turnFound);
        assert(turning.frame(turnArea,turnCenter,{},palms(-.35),0,true,noFloor,turnContact,&turnWorld)==Vec{});
        for(int i=1;i<=1200;++i){
            const auto delta=turning.frame(turnArea,turnCenter,{},palms(-.35),
                std::int64_t(i)*1000000000/120,true,noFloor,turnContact,&turnWorld);
            assert(leviathan::finite(delta)&&!turnContact(turnCenter+delta));turnCenter+=delta;
        }
        const Vec forward=scalevr::rotate(turning.autonomousAnimal->torso.orientation,{0,0,-1});
        const double yaw=std::atan2(forward.x,-forward.z);
        std::cout<<"QUEST_TURN yaw_rad="<<yaw<<" tail_joint_rad="<<turning.autonomousAnimal->jointAngle()
            <<" torso_omega_y="<<turning.autonomousAnimal->torso.omega().y
            <<" bend="<<turning.autonomyLastBend<<" desired_yaw="<<turning.autonomyMemory.desiredYaw
            <<" effort="<<turning.autonomyMemory.effort<<" mode="<<int(turning.autonomyMemory.mode)
            <<" dx="<<turning.autonomousAnimal->center().x-turnSpawn.x
            <<" work_J="<<turning.autonomyActualWork<<" rejected="<<turning.autonomyRejected<<"\n";
        std::cout<<"QUEST_TURN_ACCEPTANCE ticks="<<turning.autonomyTicks
            <<" rejected="<<turning.autonomyRejected
            <<" deferred="<<turning.autonomyDeferredTurns
            <<" shared_ticks="<<turning.sharedDomainTicks
            <<" initial_support="<<turning.autonomyInitialSupportRejects
            <<" decision="<<turning.autonomyDecisionRejects
            <<" actuator="<<turning.autonomyActuatorRejects
            <<" post_support="<<turning.autonomyPostSupportRejects
            <<" settlement="<<turning.autonomySettlementRejects
            <<" invalid="<<turning.sharedTerrainInvalid<<std::endl;
        assert(turning.autonomyTicks==1200&&turning.autonomyRejected==0&&turning.autonomyDeferredTurns==0);
        assert((yaw>.3&&turning.autonomousAnimal->center().x>turnSpawn.x+.01)&&
            "native dynamic-tail hinge did not steer toward the lateral waypoint");
    }
    // Mirror the maneuver in the opposite direction to catch sign errors
    // in the hinge-to-game-yaw mapping.
    {
        LabWorld turnWorld(true);turnWorld.base.fill(-2.);
        WaterArea turnArea(turnWorld);turnArea.surface=0.;TrackedSwimmer turning;
        assert(turning.enableSharedTerrainWater(turnWorld,turnArea,true));
        const WetFootprint turnFootprint{turnArea.MinX,turnArea.MaxX,turnArea.MinZ,turnArea.MaxZ,turnArea.surface};
        const Vec turnOffset{0.,turnArea.surface,0.};
        for(const Vec heading:std::array<Vec,2>{{{1,0,0},{-1,0,0}}}){
            auto probe=*turning.autonomousAnimal;
            assert(behavior::orientDynamicTail(probe,heading));
            assert(behavior::dynamicTailWetSupported(probe,probe,turning.water,
                turning.sharedDomain.excluded(),turnWorld,turnFootprint,turnOffset,&turning.sharedCutGeometry));
        }
        const Vec turnSpawn=turning.autonomousAnimal->center();
        turning.autonomyGoal=turnSpawn+Vec{-.6,0,0};
        SwimTerrainContact turnContact{turnWorld};
        Vec turnCenter{};bool turnFound=false;double score=std::numeric_limits<double>::infinity();
        for(double z=-9.5;z<=-2.5;z+=.25)for(double x=-3.5;x<=3.5;x+=.25){
            const auto bed=turnWorld.height({x,0,z});if(!bed)continue;
            Vec candidate{x,*bed+.90,z};
            if(!turnArea.immersed(candidate,false)||!canonicalWaterColumn(turnWorld,candidate,turnArea.surface)||turnContact(candidate))continue;
            const double q=x*x+(z+6.)*(z+6.);if(q<score){score=q;turnCenter=candidate;turnFound=true;}
        }
        assert(turnFound);
        assert(turning.frame(turnArea,turnCenter,{},palms(-.35),0,true,noFloor,turnContact,&turnWorld)==Vec{});
        for(int i=1;i<=1200;++i){
            const auto delta=turning.frame(turnArea,turnCenter,{},palms(-.35),
                std::int64_t(i)*1000000000/120,true,noFloor,turnContact,&turnWorld);
            assert(leviathan::finite(delta)&&!turnContact(turnCenter+delta));turnCenter+=delta;
        }
        const Vec forward=scalevr::rotate(turning.autonomousAnimal->torso.orientation,{0,0,-1});
        const double yaw=std::atan2(forward.x,-forward.z);
        std::cout<<"QUEST_TURN_LEFT yaw_rad="<<yaw<<" dx="
            <<turning.autonomousAnimal->center().x-turnSpawn.x<<" rejected="<<turning.autonomyRejected<<"\n";
        assert(turning.autonomyTicks==1200&&turning.autonomyRejected==0&&turning.autonomyDeferredTurns==0);
        assert((yaw<-.3&&turning.autonomousAnimal->center().x<turnSpawn.x-.01)&&
            "native dynamic-tail hinge did not steer toward the negative-X waypoint");
    }
    std::cout<<"QUEST_AUTONOMY ticks="<<scene.autonomyTicks
        <<" travel_m="<<length(fishAfterCruise-scene.autonomySpawn)
        <<" actual_J="<<scene.autonomyActualWork
        <<" reserved_J="<<scene.autonomyReservedWork
        <<" refunded_J="<<scene.autonomyRefundedWork
        <<" remaining_J="<<scene.autonomyMemory.remainingJoules
        <<" motor_J="<<scene.autonomyMotorWork<<" thrust_J="<<scene.autonomyThrustWork
        <<" route_queries="<<scene.autonomyRouteQueries<<" route_cells="<<scene.autonomyRouteCells
        <<" decisions="<<scene.autonomyMemory.decisions
        <<" shared_ticks="<<scene.sharedDomainTicks
        <<" tracking_loss_reset=1 geometry_rollback=1\n"
        <<"PASS autonomous articulated reef creature shares Quest human water, face exchange, pressure, transport and one fixed physics tick\n";
}
