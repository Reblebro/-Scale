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
    LabWorld world(true);auto created=CanonicalReef::create(world);check(bool(created),"canonical reef creation");
    auto scene=std::move(*created);
    CanonicalReefRouteSensor sensor{world,scene.footprint,scene.water,scene.domain.excluded(),scene.animal,scene.worldOffset()};
    const std::array<Vec,16> dirs{{
        {0,0,-1},{.383,0,-.924},{.707,0,-.707},{.924,0,-.383},
        {1,0,0},{.924,0,.383},{.707,0,.707},{.383,0,.924},
        {0,0,1},{-.383,0,.924},{-.707,0,.707},{-.924,0,.383},
        {-1,0,0},{-.924,0,-.383},{-.707,0,-.707},{-.383,0,-.924}}};
    Vec chosen{};double best=0.;
    for(Vec d:dirs){const auto q=sensor(scene.animal.center(),d,3.,.4);if(q&&*q>best){best=*q;chosen=d;}}
    check(best>.4&&length(chosen)>.5,"no conservative route in canonical pool");
    faceDirection(scene.animal,chosen);
    const double distance=std::min(.15,best*.3);
    const Vec goal=scene.animal.center()+unit(chosen)*distance;
    CanonicalReefAutonomyState state;state.memory=Memory{96.};
    const Vec initial=scene.animal.center();
    const auto start=std::chrono::steady_clock::now();
    for(unsigned frame=0;frame<hz;++frame){
        const auto ns=std::int64_t(frame+1)*1000000000/hz-std::int64_t(frame)*1000000000/hz;
        const auto q=advanceCanonicalReefAutonomy(scene,world,state,goal,
            std::chrono::nanoseconds(ns),Reef,256,.05);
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
    check(state.memory.remainingJoules<96.&&state.memory.remainingJoules>=0.,"energy memory not updated");
    std::cout<<std::setprecision(12)<<"W04_CANONICAL_AUTONOMY hz="<<hz
        <<" ticks="<<scene.clock.ticks()<<" decisions="<<state.memory.decisions
        <<" deferred_turns="<<state.deferredTurns<<" accepted="<<state.acceptedTicks
        <<" rejected="<<state.rejectedTicks<<" route_m="<<best<<" goal_m="<<distance
        <<" travel_m="<<length(scene.animal.center()-initial)<<" actual_work_J="<<state.actualWork
        <<" reserved_J="<<state.reservedWork<<" remaining_J="<<state.memory.remainingJoules
        <<" P_residual_Ns="<<scene.maxMomentumResidual<<" pressure_loss_J="<<scene.pressureLoss
        <<" cpu_ms="<<ms<<"\n";
    return Replay{std::move(scene),std::move(state),goal,unit(chosen),best,hz};
}
int main(){
    std::cout<<std::unitbuf;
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
    world.resources=100;
    const Vec fieldCenter{a.scene.water.origin.x+LocalWater::Side*a.scene.water.cellSize*.5,
        0.,a.scene.water.origin.z+LocalWater::Side*a.scene.water.cellSize*.5};
    const int cx=int(std::lround(fieldCenter.x))+TerrainRadius;
    const int cz=int(std::lround(fieldCenter.z))+TerrainRadius;
    bool edited=false;
    for(int dz=-2;dz<=2&&!edited;++dz)for(int dx=-2;dx<=2&&!edited;++dx){
        const int x=cx+dx,z=cz+dz;
        if(x<=1||z<=1||x>=GridSide-1||z>=GridSide-1)continue;
        bool open=true;
        for(int by=-1;by<=0;++by)for(int bx=-1;bx<=0;++bx)
            if(world.blocks[(z+by)*GridStride+x+bx])open=false;
        if(!open)continue;
        const Vec p{double(x-TerrainRadius),0.,double(z-TerrainRadius)};
        bool all=true;
        for(int n=0;n<8;++n)all=world.edit(p,1,{18,0,18})&&all;
        edited=all;
    }
    check(edited,"geometry invalidation fixture edit");
    const auto changed=terrainWaterMask(world,a.scene.footprint,a.scene.water,a.scene.worldOffset());
    check(changed&&changed->solid!=a.scene.domain.excluded(),"fixture did not change admitted water mask");
    const auto reject=advanceCanonicalReefAutonomy(a.scene,world,a.autonomy,a.goal,
        std::chrono::nanoseconds(8333334),Reef,256,.05);
    check(reject.rejected&&reject.stepped==0&&a.scene.clock.ticks()==ticks&&
          a.autonomy.memory.remainingJoules==memory.remainingJoules&&
          a.autonomy.memory.lastTick==memory.lastTick&&a.scene.water.velocity==saved,
          "geometry rejection committed behavior or field state");
    std::cout<<"PASS one canonical terrain-water scene clock owns dynamic-tail behavior, W04 memory, W08 anatomy, W07 domain and W10 pressure/face exchange\n";
}
