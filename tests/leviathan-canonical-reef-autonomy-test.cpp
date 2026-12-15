#include "../src/leviathan-canonical-reef-autonomy.hpp"
#include <iomanip>
#include <iostream>
#include <stdexcept>
using namespace leviathan;using namespace leviathan::behavior;using namespace scalevr;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static void faceDirection(DynamicTail& actor,Vec direction){
    direction.y=0.;direction=unit(direction);
    const double yaw=std::atan2(direction.x,-direction.z);
    const scalevr::Quaternion q{0,-std::sin(yaw*.5),0,std::cos(yaw*.5)};
    const Vec center=actor.center();
    for(RigidSwimBody* body:{&actor.torso,&actor.tail}){
        body->body.position=center+scalevr::rotate(q,body->body.position-center);
        body->body.velocity=scalevr::rotate(q,body->body.velocity);
        body->angularMomentum=scalevr::rotate(q,body->angularMomentum);
        body->orientation=scalevr::compose(q,body->orientation);
    }
    check(actor.anchorGap()<1e-8&&std::abs(actor.jointAngle())<1e-8,"spawn orientation broke hinge");
}
static std::optional<CanonicalReef> createReefWithLargerPatch(const LabWorld& world){
    const WaterArea area(world);
    const WetFootprint wet{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    DynamicTail probe(ReefFish,{});
    auto bounds=CanonicalReef::segmentSweep(probe.torso,probe.torso,ReefFish.length-probe.tailLength);
    const auto tail=CanonicalReef::segmentSweep(probe.tail,probe.tail,probe.tailLength);
    for(int axis=0;axis<3;++axis){
        bounds.lo[axis]=std::min(bounds.lo[axis],tail.lo[axis]);
        bounds.hi[axis]=std::max(bounds.hi[axis],tail.hi[axis]);
    }
    for(double h:{.30,.28,.26,.24,.22,.20,.18}){
        const double half=LocalWater::Side*h*.5;
        for(double z=wet.minZ+1;z<=wet.maxZ-1;z+=.25)
            for(double x=wet.minX+1;x<=wet.maxX-1;x+=.25){
                const auto band=wetPlacementBand(world,wet,{x,0,z},bounds,.02);
                if(!band.valid||!band.available)continue;
                const Vec center{x,(band.minY+band.maxY)*.5-wet.surface,z};
                LocalWater water(h,center-Vec{half,half,half-.06});
                CanonicalReef scene(wet,water,center);
                scene.admission=scene.domain.initialize(world,wet,water,{0,wet.surface,0});
                if(scene.admission.status!=CanonicalWetDomain::Status::Accepted||
                   !scene.admission.solid||scene.admission.admitted==scene.admission.wet||
                   !scene.supported(scene.animal,scene.animal,water,world))continue;
                scene.geometryGeneration=world.saveGeneration;scene.loadGeneration=world.loadGeneration;
                return scene;
            }
    }
    return {};
}
struct Replay {
    CanonicalReef scene;
    CanonicalReefAutonomyState autonomy;
    Vec goal{},direction{};
    double routeDistance{};
    unsigned rate{};
    Replay(CanonicalReef s,CanonicalReefAutonomyState a,Vec g,Vec d,double r,unsigned hz):
        scene(std::move(s)),autonomy(std::move(a)),goal(g),direction(d),routeDistance(r),rate(hz){}
};
static Replay run(unsigned hz){
    LabWorld world(true);auto created=createReefWithLargerPatch(world);if(!created)created=CanonicalReef::create(world);check(bool(created),"canonical reef creation");
    auto scene=std::move(*created);
    DynamicWetRouteSensor sensor{world,scene.footprint,scene.water,scene.domain.excluded(),scene.animal,scene.worldOffset()};
    const std::array<Vec,16> dirs{{
        {0,0,-1},{.383,0,-.924},{.707,0,-.707},{.924,0,-.383},
        {1,0,0},{.924,0,.383},{.707,0,.707},{.383,0,.924},
        {0,0,1},{-.383,0,.924},{-.707,0,.707},{-.924,0,.383},
        {-1,0,0},{-.924,0,-.383},{-.707,0,-.707},{-.383,0,-.924}}};
    Vec chosen{};double best=0.;
    for(Vec d:dirs){const auto q=sensor(scene.animal.center(),d,3.,.4);if(q&&*q>best){best=*q;chosen=d;}}
    check(best>.4&&length(chosen)>.5,"no conservative route in canonical pool");
    faceDirection(scene.animal,chosen);
    const double distance=std::min(.6,best*.5);
    const Vec goal=scene.animal.center()+unit(chosen)*distance;
    CanonicalReefAutonomyState state;state.memory=Memory{96.};
    const Vec initial=scene.animal.center();
    const auto start=std::chrono::steady_clock::now();
    for(unsigned frame=0;frame<hz;++frame){
        const auto ns=std::int64_t(frame+1)*1000000000/hz-std::int64_t(frame)*1000000000/hz;
        const auto q=advanceCanonicalReefAutonomy(scene,world,state,goal,
            std::chrono::nanoseconds(ns),Reef,256,.25);
        check(q.discarded==0&&!q.rejected,"autonomy clock rejected a valid scene tick");
    }
    const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    check(scene.clock.ticks()==120&&state.acceptedTicks==120&&state.rejectedTicks==0,"wrong accepted tick count");
    check(state.memory.initialized&&state.memory.lastTick==119&&state.memory.decisions>0,"behavior memory not committed");
    std::cout<<"W04_AUTONOMY_DIAG hz="<<hz<<" mode="<<int(state.lastRequest.mode)
        <<" effort="<<state.lastRequest.command.effort<<" reserved="<<state.lastRequest.reservedWork
        <<" missing_sensors="<<state.memory.missingSensors<<" deferred="<<state.deferredTurns
        <<" last_work="<<scene.last.work<<" actual_work="<<state.actualWork
        <<" route="<<best<<" yaw="<<std::atan2(scalevr::rotate(scene.animal.torso.orientation,{0,0,-1}).x,
            -scalevr::rotate(scene.animal.torso.orientation,{0,0,-1}).z)<<"\\n";
    check(scene.totalWork>0.&&state.actualWork>0.&&state.reservedWork>=state.actualWork-1e-8,
        "autonomous straight cruise did not produce bounded work");
    check(scene.maxMomentumResidual<1e-8&&std::isfinite(scene.pressureLoss),"canonical field accounting");
    check(state.memory.remainingJoules<96.&&state.memory.remainingJoules>=0.&&
          std::abs(96.-state.memory.remainingJoules-state.actualWork)<1e-6&&
          std::abs(state.refundedWork-(state.reservedWork-state.actualWork))<1e-6,
          "unused energy allowance was not refunded after accepted work");
    std::cout<<std::setprecision(12)<<"W04_CANONICAL_AUTONOMY hz="<<hz
        <<" ticks="<<scene.clock.ticks()<<" decisions="<<state.memory.decisions
        <<" deferred_turns="<<state.deferredTurns<<" accepted="<<state.acceptedTicks
        <<" rejected="<<state.rejectedTicks<<" route_m="<<best<<" cell_m="<<scene.water.cellSize<<" goal_m="<<distance
        <<" travel_m="<<length(scene.animal.center()-initial)<<" actual_work_J="<<state.actualWork
        <<" reserved_J="<<state.reservedWork<<" refunded_J="<<state.refundedWork<<" remaining_J="<<state.memory.remainingJoules
        <<" P_residual_Ns="<<scene.maxMomentumResidual<<" pressure_loss_J="<<scene.pressureLoss
        <<" cpu_ms="<<ms<<"\n";
    return Replay{std::move(scene),std::move(state),goal,unit(chosen),best,hz};
}
static void stageSettlementTest(){
    LabWorld world(true);auto created=CanonicalReef::create(world);check(bool(created),"stage fixture reef");
    auto scene=std::move(*created);Memory accepted{96.};
    check(dynamicTailWetSupported(scene.animal,scene.animal,scene.water,scene.domain.excluded(),
        world,scene.footprint,scene.worldOffset()),"full actor wet support helper");
    auto rotated=scene.animal;
    check(orientDynamicTail(rotated,{1,0,0})&&dynamicTailWetSupported(scene.animal,rotated,
        scene.water,scene.domain.excluded(),world,scene.footprint,scene.worldOffset()),
        "spawn orientation/support helper");
    const Vec center=scene.animal.center();
    auto clear=[](Vec,Vec,double range,double)->std::optional<double>{return range;};
    auto straight=stageDynamicAutonomy(scene.animal,scene.water,scene.domain.excluded(),
        accepted,0,center+Vec{0,0,-.5},clear,Reef,.25);
    check(straight.valid&&straight.actuator.effort>0.&&straight.reservedWork>0.&&
          accepted.remainingJoules==96.,"staging mutated accepted memory or failed straight cruise");
    const double actual=straight.reservedWork*.25;
    check(settleDynamicAutonomy(straight,actual)&&straight.settled&&
          std::abs(straight.memory.remainingJoules-(96.-actual))<1e-10&&
          std::abs(straight.refundedWork-(straight.reservedWork-actual))<1e-10,
          "measured-work settlement/refund");
    check(!settleDynamicAutonomy(straight,actual),"double settlement accepted");
    auto turn=stageDynamicAutonomy(scene.animal,scene.water,scene.domain.excluded(),
        accepted,0,center+Vec{.5,0,0},clear,Reef,.25);
    check(turn.valid&&turn.deferredTurn&&turn.actuator.effort==0.&&
          turn.reservedWork==0.&&turn.memory.remainingJoules==96.,
          "unverified turn was not deferred/refunded");
    check(settleDynamicAutonomy(turn,0.)&&turn.memory.remainingJoules==96.,
          "deferred turn charged energy");
    auto overspend=stageDynamicAutonomy(scene.animal,scene.water,scene.domain.excluded(),
        accepted,0,center+Vec{0,0,-.5},clear,Reef,.25);
    check(overspend.valid&&!settleDynamicAutonomy(overspend,overspend.reservedWork+1.),
          "overspend settlement accepted");
    std::cout<<"PASS caller-owned autonomy staging, deferred turn refund, measured-work settlement and one-shot commit\n";
}
static void lateSettlementRollback(){
    LabWorld world(true);
    auto created=CanonicalReef::create(world);
    check(bool(created),"late settlement fixture");
    auto scene=std::move(*created);
    const auto snapshot=scene;
    Memory memory{96.};
    auto clear=[](Vec,Vec,double range,double)->std::optional<double>{return range;};
    auto trial=stageDynamicAutonomy(scene.animal,scene.water,scene.domain.excluded(),
        memory,0,scene.animal.center()+Vec{0,0,-.5},clear,Reef,.25);
    check(trial.valid&&trial.actuator.effort>0.,"late settlement powered input");
    auto physical=scene;
    check(physical.step(world,trial.actuator)==ReefReject::None&&physical.last.work>1e-10,
        "fixture must reach successful positive-work physics before settlement rejection");
    auto insufficient=trial;
    insufficient.reservedWork=0.; // Inject inconsistent allowance, not a new physics input.
    const auto result=scene.clock.advance(std::chrono::nanoseconds(8333334),[&](std::uint64_t,double){
        return commitCanonicalAutonomyTrial(scene,world,insufficient,256)==ReefReject::None?
            OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
    });
    check(result.rejected&&result.stepped==0&&scene.clock.ticks()==0&&!insufficient.settled&&
        scene.animal.phase==snapshot.animal.phase&&
        scene.animal.torso.body.position==snapshot.animal.torso.body.position&&
        scene.animal.tail.body.position==snapshot.animal.tail.body.position&&
        scene.animal.torso.body.velocity==snapshot.animal.torso.body.velocity&&
        scene.animal.tail.body.velocity==snapshot.animal.tail.body.velocity&&
        scene.animal.torso.angularMomentum==snapshot.animal.torso.angularMomentum&&
        scene.animal.tail.angularMomentum==snapshot.animal.tail.angularMomentum&&
        scene.water.velocity==snapshot.water.velocity&&
        scene.domain.excluded()==snapshot.domain.excluded()&&
        scene.last.work==snapshot.last.work&&scene.last.thrust==snapshot.last.thrust&&
        scene.last.divergence==snapshot.last.divergence&&scene.totalWork==snapshot.totalWork&&
        scene.anchorReaction==snapshot.anchorReaction&&
        scene.maxMomentumResidual==snapshot.maxMomentumResidual&&scene.pressureLoss==snapshot.pressureLoss&&
        scene.geometryGeneration==snapshot.geometryGeneration&&scene.loadGeneration==snapshot.loadGeneration&&
        memory.remainingJoules==96.,"late settlement rejection leaked committed physics");
    const auto recovery=scene.clock.advance(std::chrono::nanoseconds(8333334),[&](std::uint64_t,double){
        return commitCanonicalAutonomyTrial(scene,world,trial,256)==ReefReject::None?
            OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
    });
    check(!recovery.rejected&&recovery.stepped==1&&scene.clock.ticks()==1&&trial.settled&&
        scene.water.velocity==physical.water.velocity&&scene.totalWork==physical.totalWork&&
        scene.animal.center()==physical.animal.center(),"late rejection recovery diverged from clean physics");
    std::cout<<"PASS late measured-work rejection rolls back actor, field, clock and ledger; clean retry exact\n";
}
int main(){
    std::cout<<std::unitbuf;
    stageSettlementTest();
    lateSettlementRollback();
    auto a=run(72);auto b=run(90);auto c=run(120);
    check(a.scene.animal.torso.body.position==b.scene.animal.torso.body.position&&
          a.scene.animal.torso.body.position==c.scene.animal.torso.body.position&&
          a.scene.animal.tail.body.position==b.scene.animal.tail.body.position&&
          a.scene.animal.tail.body.position==c.scene.animal.tail.body.position&&
          a.scene.animal.torso.body.velocity==b.scene.animal.torso.body.velocity&&
          a.scene.animal.torso.body.velocity==c.scene.animal.torso.body.velocity&&
          a.scene.animal.tail.body.velocity==b.scene.animal.tail.body.velocity&&
          a.scene.animal.tail.body.velocity==c.scene.animal.tail.body.velocity&&
          a.scene.water.velocity==b.scene.water.velocity&&a.scene.water.velocity==c.scene.water.velocity&&
          a.autonomy.memory.remainingJoules==b.autonomy.memory.remainingJoules&&
          a.autonomy.memory.remainingJoules==c.autonomy.memory.remainingJoules&&
          a.autonomy.memory.decisions==b.autonomy.memory.decisions&&
          a.autonomy.memory.decisions==c.autonomy.memory.decisions,
          "frame cadence changed accepted creature/field/memory state");
    // Geometry rejection must not publish a behavior decision or spend
    // reserved work. This exercises the outer scene/AI transaction boundary.
    auto world=LabWorld(true);
    const auto memory=a.autonomy.memory;
    const auto ticks=a.scene.clock.ticks();
    const auto saved=a.scene.water.velocity;
    bool edited=false;
    const int x0=int(std::floor(a.scene.water.origin.x)),x1=int(std::ceil(
        a.scene.water.origin.x+LocalWater::Side*a.scene.water.cellSize));
    const int z0=int(std::floor(a.scene.water.origin.z)),z1=int(std::ceil(
        a.scene.water.origin.z+LocalWater::Side*a.scene.water.cellSize));
    for(int z=z0;z<=z1&&!edited;++z)for(int x=x0;x<=x1&&!edited;++x){
        auto candidate=world;candidate.resources=100;
        const Vec p{double(x),0.,double(z)};
        bool all=true;
        for(int n=0;n<8&&all;++n)all=candidate.edit(p,1,{18,0,18});
        if(!all)continue;
        const auto changed=terrainWaterMask(candidate,a.scene.footprint,a.scene.water,a.scene.worldOffset());
        if(changed&&changed->solid!=a.scene.domain.excluded()){
            world=std::move(candidate);edited=true;
        }
    }
    check(edited,"could not find a canonical terrain edit that changes admitted water mask");
    const auto reject=advanceCanonicalReefAutonomy(a.scene,world,a.autonomy,a.goal,
        std::chrono::nanoseconds(8333334),Reef,256,.05);
    check(reject.rejected&&reject.stepped==0&&a.scene.clock.ticks()==ticks&&
          a.autonomy.memory.remainingJoules==memory.remainingJoules&&
          a.autonomy.memory.lastTick==memory.lastTick&&a.scene.water.velocity==saved,
          "geometry rejection committed behavior or field state");
    std::cout<<"PASS one canonical terrain-water scene clock owns dynamic-tail behavior, W04 memory, W08 anatomy, W07 domain and W10 pressure/face exchange\n";
}
