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
    Vec p{0,area.surface-.65,-6};
    for(int i=0;i<=hz;++i){
        double t=double(i)/hz;
        p+=s.frame(area,p,{},hands(-.35+.60*t),std::int64_t(i)*1000000000/hz,true,noFloor);
    }
    assert(s.wet&&s.ticks==120&&s.swimmer.rigid.body.velocity.z<0);
    return p;
}
int main(){
    scalevr::LabWorld world(true);WaterArea area(world);TrackedSwimmer s;Vec p{0,area.surface-.65,-6};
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
    time+=500000000;assert(length(s.frame(area,p,{},hands(-.3),time,true,noFloor))==0&&s.ticks==ticks&&s.dropped>0);
    auto dry=p;dry.y=area.surface+.2;time+=8333334;
    assert(length(s.frame(area,dry,{},hands(.1),time,true,noFloor))==0&&!s.wet&&!s.lastTime);
    time+=8333334;assert(length(s.frame(area,p,{},hands(.1),time,true,noFloor))==0&&s.wet);
    assert(!s.syncRegion(area,p,{},false)&&!s.wet);
    auto a=replay(60),b=replay(72),c=replay(90),d=replay(120);
    assert(length(a-d)<.015&&length(b-d)<.015&&length(c-d)<.015);
    // Stationary physical hands with moving head/body: no false powered stroke.
    TrackedSwimmer stationary;Vec center{0,area.surface-.65,-6};auto fixed=hands(-.25);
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
    auto mesh=johnProxy();assert(mesh.indices.size()/3==11520);
    Swim3D swimmer;swimmer.joints[0]={1,.5,.6,0};
    auto rest=limb(swimmer.dimensions,0,{});auto posed=paddle(swimmer.dimensions,0,swimmer.joints[0]).limb;
    auto part=proxyPart(swimmer,{},4);
    assert(length(part.position+scalevr::rotate(part.orientation,rest.root)-posed.root)<1e-8);
    assert(length(part.position+scalevr::rotate(part.orientation,rest.joint)-posed.joint)<1e-8);
    std::cout<<"PASS still hands, tracked stroke, tracking/focus reseed, bounded catch-up, waterline, 60/72/90/120Hz cadence and John proxy rig\n";
    std::cout<<"stroke displacement "<<length(a-Vec{0,area.surface-.65,-6})<<" m; cadence max delta "<<std::max({length(a-d),length(b-d),length(c-d)})<<" m\n";
}
