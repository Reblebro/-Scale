#include "../src/net-session.hpp"
#include <cassert>
#include <iostream>
#include <thread>
#include <chrono>
using namespace scale::net;
int main(){
    Session host,guest;
    Avatar macro{0,{9.3,31.5,10.5},0,0,1.5},micro=macro;
    micro.slot=1;
    bool wet=false,visible=true;unsigned opens=0,clears=0,beacons=0;
    host.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},
        [](const Avatar&,Vec p)->std::optional<Vec>{return p+Vec{.1,0,0};});
    host.teamGates([&](const Avatar& a){return wet&&a.slot==1;},[&](Vec,Vec){return visible;},
        [&](TeamAction a,const TeamSite& t){assert(t.present);opens+=a==TeamAction::Latch;clears+=a==TeamAction::Leverage;beacons+=a==TeamAction::Beacon;return true;},macro.feet);
    assert(host.host({0x7f000001,0},4815,false,false));
    assert(host.installTeamSite({10,32,10}));
    assert(!host.installTeamSite({11,32,10}));
    assert(host.publishWorld({1,{},{}}));
    assert(guest.join({0x7f000001,0},{*host.local(),4815},32,1));
    uint64_t now=1;
    auto tick=[&](unsigned count,bool correction=true,unsigned step=100){
        for(unsigned i=0;i<count;++i){
            now+=step;host.tick(now,macro);guest.tick(now,micro);
            if(auto a=guest.takeCorrection();a&&correction)micro=*a;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    tick(80);assert(guest.ready()&&host.roster()[1]&&guest.scene().team.present);
    assert(!host.requestTeam(TeamAction::Latch,0,now));
    visible=false;assert(!host.requestTeam(TeamAction::Beacon,0,now));visible=true;
    assert(guest.requestTeam(TeamAction::Beacon,0,now));tick(20);
    assert(beacons==1&&guest.scene().team.beacon);
    assert(guest.requestTeam(TeamAction::Beacon,0,now));tick(10);assert(beacons==1);
    macro.feet={9.1,31.5,12.5};tick(5);assert(host.requestTeam(TeamAction::Leverage,0,now));tick(8);
    assert(clears==1&&guest.scene().team.cleared);
    // Macro cannot trigger latch at any range; tiny player must actually reach its back side.
    macro.height=PlayerHeight/64.;macro.feet={11.035,32.013,10.53125};tick(4);
    assert(host.requestTeam(TeamAction::Latch,0,now));tick(6);
    assert(opens==1&&guest.scene().team.open);
    // Scale-aware downed guest, host-owned hazard, blocked revive and no movement.
    micro.height=MinHeight;tick(8,false);
    wet=true;tick(460);assert(guest.scene().life[1].downed&&host.scene().life[1].downed);
    const auto casualty=host.roster()[1]->feet;
    micro.feet.x+=.06;tick(7,false);assert(host.roster()[1]->feet==casualty);
    macro.height=MinHeight;macro.feet=casualty+Vec{.1,0,0};tick(3);
    assert(!host.requestTeam(TeamAction::Revive,1,now));
    macro.feet=casualty+Vec{.004,0,0};tick(3);
    visible=false;assert(!host.requestTeam(TeamAction::Revive,1,now));visible=true;
    assert(host.requestTeam(TeamAction::Revive,1,now));tick(10);
    assert(!guest.scene().life[1].downed&&guest.scene().life[1].graceMs>0);
    tick(630);assert(guest.scene().life[1].downed);
    tick(360);assert(!guest.scene().life[1].downed&&guest.scene().life[1].graceMs>0);
    assert(host.roster()[1]->feet!=casualty);
    guest.close();host.close();
    CrewLife l{};advanceLife(l,BreathMs,true);assert(l.downed&&validLife(l));advanceLife(l,BleedoutMs,true);assert(l.bleedMs==BleedoutMs);
    std::cout<<"PASS asymmetric co-op: scale and visibility gates, reliable beacon, micro latch, macro leverage, SOS freeze, micro rescue distance, revive and bleedout recovery\n";
}
