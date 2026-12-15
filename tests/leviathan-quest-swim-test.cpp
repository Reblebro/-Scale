#include "../src/leviathan-quest-swim.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
static TrackedPalms hands(double z){
    return {TrackedPalm{{-.30,.25,z},{0,0,1},{-.30,.25,z}},TrackedPalm{{.30,.25,z},{0,0,1},{.30,.25,z}}};
}
static std::optional<double> noFloor(Vec){return {};}
static Vec replay(int hz){
    scalevr::LabWorld world(true);WaterArea area(world);TrackedSwimmer s;
    Vec p{0,area.surface-1.10,-6};
    for(int i=0;i<=hz;++i){
        double t=double(i)/hz;
        p+=s.frame(area,p,{},hands(-.35+.60*t),std::int64_t(i)*1000000000/hz,true,noFloor);
    }
    assert(s.wet&&s.ticks==120&&s.clock.ticks()==120&&s.clock.discardedTicks()==0&&s.clock.fractionUnits()==0&&s.swimmer.rigid.body.velocity.z<0);
    return p;
}
int main(){
    scalevr::LabWorld world(true);WaterArea area(world);TrackedSwimmer s;Vec p{0,area.surface-1.10,-6};
    assert(!area.immersed({0,area.surface+.2,-6},false));assert(!area.immersed({5,area.surface-1,-6},true));
    for(int i=0;i<=120;++i)p+=s.frame(area,p,{},hands(-.3),std::int64_t(i)*1000000000/120,true,noFloor);
    assert(s.wet&&s.ticks==120&&length(s.swimmer.rigid.body.velocity)<1e-9);
    auto start=p;std::int64_t time=1000000000;
    for(int i=1;i<=48;++i){time=1000000000+std::int64_t(i)*1000000000/120;p+=s.frame(area,p,{},hands(-.3+.012*i),time,true,noFloor);}
    assert(p.z<start.z&&s.swimmer.rigid.body.velocity.z<0);
    TrackedPalms lost=hands(.2);lost[0].reset();
    time+=8333334;assert(length(s.frame(area,p,{},lost,time,true,noFloor))==0);
    assert(!s.lastTime&&length(s.swimmer.rigid.body.velocity)==0);
    time+=8333334;assert(length(s.frame(area,p,{},hands(-.4),time,true,noFloor))==0);
    time+=8333334;assert(length(s.frame(area,p,{},hands(-.4),time,true,noFloor))<1e-5);
    auto ticks=s.ticks;s.suspend();time+=500000000;
    assert(length(s.frame(area,p,{},hands(.3),time,true,noFloor))==0&&s.ticks==ticks);
    const auto rejectedBefore=s.clock.discardedTicks();
    time+=500000000;assert(length(s.frame(area,p,{},hands(-.3),time,true,noFloor))==0&&s.ticks==ticks&&s.dropped>0);
    assert(s.clock.discardedTicks()==rejectedBefore+60&&s.clock.fractionUnits()==0);
    auto dry=p;dry.y=area.surface+.2;time+=8333334;
    assert(length(s.frame(area,dry,{},hands(.1),time,true,noFloor))==0&&!s.wet&&!s.lastTime);
    time+=8333334;assert(length(s.frame(area,p,{},hands(.1),time,true,noFloor))==0&&s.wet);
    assert(!s.syncRegion(area,p,{},false)&&!s.wet);
    auto a=replay(60),b=replay(72),c=replay(90),d=replay(120);
    assert(length(a-d)<.015&&length(b-d)<.015&&length(c-d)<.015);
    // Stationary physical hands with moving head/body: no false powered stroke.
    TrackedSwimmer stationary;Vec center{0,area.surface-1.10,-6};auto fixed=hands(-.25);
    stationary.frame(area,center,{},fixed,0,true,noFloor);
    for(int i=1;i<=60;++i){
        Vec shift{.001*i,0,0};auto movedHead=fixed;
        for(auto& hand:movedHead)hand->offset=hand->offset-shift;
        Vec delta=stationary.frame(area,center+shift,{},movedHead,std::int64_t(i)*1000000000/120,true,noFloor);
        assert(length(delta)<1e-9&&stationary.work==0);
    }
    // Use the actual teleport rig/terrain for same-world entry and exit.
    scalevr::TrackingRig rig;Vec trackedHead{};
    Vec wetLanding{0,0,-6};wetLanding.y=world.height(wetLanding).value();
    assert(rig.teleport(wetLanding,trackedHead,-1.65));
    Vec body=rig.toWorld({trackedHead,{}}).position-Vec{0,WaterArea::EyeOffset,0};
    assert(area.immersed(body,false));
    TrackedSwimmer crossing;
    auto floor=[&](Vec point){return world.height(point);};
    const auto camera=rig.orientation();
    crossing.frame(area,body,camera,hands(-.25),0,true,floor);
    for(int i=1;i<=24;++i){
        Vec delta=crossing.frame(area,body,camera,hands(-.25+.01*i),std::int64_t(i)*1000000000/120,true,floor);
        rig.origin+=delta;body+=delta;
        assert(rig.orientation().x==camera.x&&rig.orientation().z==camera.z&&rig.orientation().y==camera.y);
    }
    assert(crossing.wet);
    // A physical crouch below the coarse bed proxy may not launch the head.
    crossing.suspend();body.y=wetLanding.y+.40;
    crossing.frame(area,body,camera,hands(-.25),1000000000,true,floor);
    Vec correction=crossing.frame(area,body,camera,hands(-.25),1008333334,true,floor);
    assert(std::abs(correction.y)<.01);
    Vec dryLanding{0,0,0};dryLanding.y=world.height(dryLanding).value();
    assert(rig.teleport(dryLanding,trackedHead,rig.toWorld({trackedHead,{}}).position.y-1.65));
    body=rig.toWorld({trackedHead,{}}).position-Vec{0,WaterArea::EyeOffset,0};
    assert(length(crossing.frame(area,body,camera,hands(-.25),1016666667,true,floor))==0&&!crossing.wet);
    // Distributed immersion and actual finite patch edges.
    RigidSwimBody volume;volume.body.position={0,-2,-6};
    auto full=immersion(volume,SeaDensity,[](Vec){return true;});
    assert(std::abs(full.fraction-1)<1e-10);
    volume.orientation={0,0,std::sin(.2),std::cos(.2)};
    auto tilted=immersion(volume,SeaDensity,[](Vec){return true;});
    assert(std::abs(tilted.fraction-1)<1e-10&&tilted.torque.z<0);
    volume.orientation={};
    volume.body.position.y=0;
    auto partial=immersion(volume,SeaDensity,[](Vec){return true;});
    assert(partial.fraction>0&&partial.fraction<1);
    assert(palmImmersion({4.1,-.5,-6},-4,4,-10,-2)==0);
    assert(palmImmersion({0,.1,-6},-4,4,-10,-2)==0);
    assert(std::abs(palmImmersion({0,-.1,-6},-4,4,-10,-2)-1)<1e-10);
    Vec velocity{2,0,1};
    auto wall=[](Vec v){return v.x>=.3;};
    auto clipped=clipSwimMotion({0,0,0},{.6,0,.2},velocity,wall);
    assert(clipped.x<.3&&std::abs(clipped.z-.2)<1e-10&&velocity.x==0&&velocity.z==1);
    velocity={2,0,0};assert(clipSwimMotion({.5,0,0},{.6,0,0},velocity,wall)==(Vec{.5,0,0}));
    // Use actual saved construction occupancy and box geometry.
    scalevr::LabWorld built(true);
    int bx=scalevr::TerrainRadius,bz=scalevr::TerrainRadius-6;
    built.blocks[bz*scalevr::GridSide+bx]=2;
    auto box=built.blockBox(bx,bz);
    Vec blockCenter=(box.lo+box.hi)*.5;
    assert(swimBlockOverlap(built,blockCenter));
    assert(!swimBlockOverlap(built,blockCenter+Vec{0,3,0}));
    // Analytic contact position, including thin geometry below the old
    // 4 cm sample interval and a grazing trajectory.
    const Box thin{{.020,0,0},{.021,1,1}};
    const Vec tinyLo{-.001,-.001,-.001},tinyHi{.001,.001,.001};
    double stop=sweptBoxAxis({0,.5,.5},tinyLo,tinyHi,thin,0,.04);
    assert(std::abs(stop-.019)<1e-12);
    assert(sweptBoxAxis({0,1.01,.5},tinyLo,tinyHi,thin,0,.04)==.04);
    double reverse=sweptBoxAxis({.04,.5,.5},tinyLo,tinyHi,thin,0,0);
    assert(std::abs(reverse-.022)<1e-12);
    // Real authoritative saved construction. The swept query must land
    // within floating-point tolerance of the face and retain tangential speed.
    const SwimConstructionContact construction{built};
    Vec startContact{box.lo.x-.27-.333,blockCenter.y,blockCenter.z};
    assert(!construction(startContact));
    velocity={6,0,.25};
    const auto sampled=clipSwimMotion(startContact,startContact+Vec{.6,0,.03},velocity,
        [&](Vec p){return construction(p);});
    const double sampledGap=box.lo.x-(sampled.x+.27);
    assert(sampledGap>.001&&sampledGap<.04);
    velocity={6,0,.25};
    auto hit=clipSwimMotion(startContact,startContact+Vec{.6,0,.03},velocity,construction);
    const double gap=box.lo.x-(hit.x+.27);
    assert(gap>=-1e-12&&gap<1e-10&&!construction(hit));
    assert(std::abs(hit.z-startContact.z-.03)<1e-12&&velocity.x==0&&velocity.z==.25);
    // Repeat resting/tangential contacts without creep through the face.
    for(int i=0;i<1000;++i){
        velocity={1,0,0};hit=clipSwimMotion(hit,hit+Vec{.005,0,0},velocity,construction);
        assert(!construction(hit)&&velocity.x==0);
    }
    assert(std::abs(box.lo.x-hit.x-.27)<1e-10);
    // Physical head already overlapping does not cause artificial translation.
    velocity={1,0,0};
    assert(clipSwimMotion(blockCenter,blockCenter+Vec{1,0,0},velocity,construction)==blockCenter);
    assert(length(velocity)==0);
    // Render geometry can be absent: occupancy is still authoritative.
    assert(built.terrain.empty()&&construction(blockCenter));
    // The actual TrackedSwimmer::frame consumer, not only the direct query.
    WaterArea builtWater(built);TrackedSwimmer actual;
    Vec actualPos{box.lo.x-.27-.02,blockCenter.y,blockCenter.z};
    assert(builtWater.immersed(actualPos,false)&&!construction(actualPos));
    actual.frame(builtWater,actualPos,{},hands(-.25),0,true,noFloor,construction);
    actual.swimmer.rigid.body.velocity={1,0,0};
    for(int i=1;i<=12;++i)
        actualPos+=actual.frame(builtWater,actualPos,{},hands(-.25),std::int64_t(i)*1000000000/120,true,noFloor,construction);
    assert(actual.contacts>0&&!construction(actualPos));
    assert(std::abs(actualPos.x-(box.lo.x-.27))<1e-10);
    std::cout<<"PASS swept construction contact; sampled gap "<<sampledGap<<" m; exact gap "<<gap<<" m; 1000 repeated resting contacts; actual tracked frame contact\n";
    // Actual frame path with an obstacle: constrain artificial movement
    // without affecting tracking origin or rotating the headset.
    TrackedSwimmer contact;Vec pos{0,area.surface-1.1,-6};
    contact.frame(area,pos,{},hands(-.25),0,true,noFloor);
    contact.swimmer.rigid.body.velocity={1,0,-.3};
    for(int i=1;i<=60;++i)
        pos+=contact.frame(area,pos,{},hands(-.25),std::int64_t(i)*1000000000/120,true,noFloor,[](Vec p){return p.x>=.02;});
    assert(contact.contacts>0&&pos.x<.02&&pos.z< -6);
    auto mesh=johnProxy();assert(mesh.indices.size()/3==11520);
    Swim3D swimmer;swimmer.joints[0]={1,.5,.6,0};
    auto rest=limb(swimmer.dimensions,0,{});auto posed=paddle(swimmer.dimensions,0,swimmer.joints[0]).limb;
    auto part=proxyPart(swimmer,{},4);
    assert(length(part.position+scalevr::rotate(part.orientation,rest.root)-posed.root)<1e-8);
    assert(length(part.position+scalevr::rotate(part.orientation,rest.joint)-posed.joint)<1e-8);
    std::cout<<"PASS still hands, tracked stroke, tracking/focus reseed, bounded catch-up, waterline, 60/72/90/120Hz cadence and John proxy rig\n";
    std::cout<<"stroke displacement "<<length(a-Vec{0,area.surface-1.10,-6})<<" m; cadence max delta "<<std::max({length(a-d),length(b-d),length(c-d)})<<" m\n";
}
