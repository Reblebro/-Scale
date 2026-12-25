#include "../src/net-session.hpp"
#include <cassert>
#include <iostream>
#include <thread>
using namespace scale::net;
using namespace std::chrono_literals;
int main(){
    Session host,guest;
    Avatar large{0,{10,32,10},0,0,1.5,Posture::Stand,Stone,true};
    SharedWorld world{62108432,{{0,{10,30,10},Stone},{3,{640,1984,640},Air},
        {2,{160,496,160},Grass,SoilHeights{0,64,128,256},true}},
        {{{11,31,10},{0,1,0},RoofTile,Stone,true,0,2},{{10,31,10},{0,1,0},Door,Stone,false,1,1}}};
    auto bytes=encodeWorld(world);auto decoded=decodeWorld(bytes);
    assert(decoded&&decoded->seed==world.seed&&decoded->edits.size()==3&&decoded->edits[2].surface==world.edits[2].surface);
    assert(decoded->devices.size()==2&&decoded->devices[0].id==Door&&!decoded->devices[0].closed&&decoded->devices[1].id==RoofTile);
    auto duplicate=world;duplicate.devices.push_back(duplicate.devices.front());assert(encodeWorld(duplicate).empty());
    auto invalid=bytes;invalid[16]=255;assert(!decodeWorld(invalid));
    assert(!decodeAvatar(encodeAvatar({0,{10,32,10},0,0,-1})));
    assert(!validEdit({9,{0,0,0},Stone}));
    assert(!host.local()&&!guest.local());
    unsigned accepted=0;
    host.gates([](const Avatar&,const Avatar& a){return a.feet.y>=31&&a.feet.y<40;},
        [&](const Avatar& a,const Edit& e){if(length(e.position.v()-a.feet)>4)return false;++accepted;world.edits.push_back(e);return true;},
        [](const Avatar&,Vec p)->std::optional<Vec>{return Vec{p.x+.1,p.y,p.z};});
    unsigned chestTransfers=0;std::array<unsigned,4> resets{};
    host.slotReset([&](uint8_t slot){++resets[slot];});
    host.chestGate([&](uint8_t slot,uint8_t item,bool deposit){
        assert(slot==1&&item==Stone&&deposit);++chestTransfers;return true;
    });
    assert(host.host({0x7f000001,0},777,true,false)&&host.publishWorld(world));
    assert(guest.join({0x7f000001,0},{*host.local(),777},33,1));
    Avatar small=large;small.slot=1;
    SharedScene scene{};scene.solarClock=150;scene.witnessPresent=true;scene.witness={12,32,12};scene.witnessYaw=1.;scene.chestPresent=true;scene.chest={10,32,10};scene.chestStock[Stone]=3;scene.northPresent=true;scene.north={11,32,10};scene.northYaw=.5;scene.northAnomaly=true;
    uint64_t now=1;
    bool synced=false;
    auto pump=[&](unsigned ticks,bool applyCorrection=true){
        for(unsigned i=0;i<ticks;++i){
            now+=10;host.tick(now,large,scene);guest.tick(now,small);
            if(auto w=guest.takeWorld()){assert(w->seed==world.seed);assert(w->edits.size()==world.edits.size()&&w->devices.size()==world.devices.size());synced=true;}
            if(auto a=guest.takeCorrection();a&&applyCorrection)small=*a;
            std::this_thread::sleep_for(1ms);
        }
    };
    pump(40);assert(synced&&guest.ready()&&guest.localSlot()==1&&host.roster()[1]);
    small.height=PlayerHeight/64.;pump(20,false);
    assert(host.roster()[1]->height==PlayerHeight/64.);
    // Micro opts in first; host cannot forcibly perch an unwilling peer.
    assert(host.request(CrewAction::Perch,now));pump(8,false);
    assert(host.roster()[1]->carrier==Unassigned);
    assert(guest.request(CrewAction::Perch,now));pump(8,false);
    assert(host.roster()[1]->consent);
    assert(host.request(CrewAction::Perch,now));pump(10);
    assert(host.roster()[1]->posture==Posture::Perched&&small.carrier==0);
    large.feet.x+=.6;pump(8);
    assert(length(small.feet-large.feet)<1.5);
    assert(guest.request(CrewAction::Dismount,now));pump(10);
    assert(small.posture==Posture::Stand&&small.carrier==Unassigned);
    small.height=PlayerHeight/1024.;pump(20,false);
    assert(host.roster()[1]->height==MinHeight);
    auto v=guest.visual(0,now);assert(v&&v->height==1.5&&guest.scene().witnessPresent);
    assert(guest.scene().northPresent&&guest.scene().northAnomaly&&guest.scene().chestStock[Stone]==3);
    assert(guest.requestChest(Stone,true,now));pump(10,false);assert(chestTransfers==1);
    assert(guest.requestEdit({0,{10,31,10},Air},now));pump(10,false);assert(accepted==1);
    assert(guest.requestEdit({0,{1000,31,10},Air},now));pump(10,false);assert(accepted==1);
    synced=false;assert(host.publishWorld(world));pump(30);assert(synced);
    assert(guest.requestEdit({0,{10,31,10},Bedrock},now)==false);
    scene.scoutPresent=true;scene.scout={10,32,10};scene.scoutPiloted=true;
    small.height=1.5;pump(20,false);
    assert(guest.request(CrewAction::Navigate,now));pump(10);
    assert(small.posture==Posture::Navigator);
    scene.scout.z+=2;pump(10);
    assert(length(small.feet-scene.scout)<1.);
    assert(guest.request(CrewAction::LeaveCrew,now));pump(10);
    assert(small.posture==Posture::Stand);
    // Two additional actual UDP peers hot-join the same host while the
    // original peer remains in session. Every accepted roster slot is unique.
    Session peer2,peer3;
    assert(peer2.join({0x7f000001,0},{*host.local(),777},34,now));
    assert(peer3.join({0x7f000001,0},{*host.local(),777},35,now));
    Avatar a2=large,a3=large;
    for(unsigned i=0;i<80;++i){
        now+=10;host.tick(now,large,scene);guest.tick(now,small);peer2.tick(now,a2);peer3.tick(now,a3);
        if(auto x=peer2.takeCorrection())a2=*x;
        if(auto x=peer3.takeCorrection())a3=*x;
        std::this_thread::sleep_for(1ms);
    }
    assert(peer2.ready()&&peer3.ready()&&peer2.localSlot()!=peer3.localSlot());
    for(const auto& a:host.roster())assert(a);
    for(const auto& a:peer2.roster())assert(a);
    for(const auto& a:peer3.roster())assert(a);
    assert(resets[1]==1&&resets[2]==1&&resets[3]==1);
    guest.close();
    for(unsigned i=0;i<170;++i){
        now+=100;host.tick(now,large,scene);peer2.tick(now,a2);peer3.tick(now,a3);
    }
    assert(!host.roster()[1]&&resets[1]==2);
    assert(guest.join({0x7f000001,0},{*host.local(),777},36,now));
    for(unsigned i=0;i<60;++i){
        now+=10;host.tick(now,large,scene);guest.tick(now,small);peer2.tick(now,a2);peer3.tick(now,a3);
    }
    assert(guest.ready()&&guest.localSlot()==1&&resets[1]==3);
    guest.close();peer2.close();peer3.close();host.close();assert(!guest.local()&&!host.local());
    std::cout<<"PASS four-player co-op loopback: exact 1.50m/2.34375cm/1.46484mm, consented perch, safe dismount, world delta, rejected edit, shared chest, North/Witness state and Scout navigator\n";
}
