#include "../quest2/app/src/main/cpp/quest-coop-scene.hpp"
#include "../src/geometry-art.inl"
#include <cassert>
#include <iostream>
#include <thread>
using namespace scale::net;
using namespace scalevr::coop;
int main(){
    Client guest;
    assert(!guest.active()&&!guest.ready()&&!guest.voiceReady()&&!guest.pull(0));
    assert(!parseConfig("127.0.0.1:2222 open radio extra"));
    assert(!parseConfig("example.com:2222 muted proximity"));
    assert(!parseConfig("0.0.0.0:2222 muted proximity"));
    assert(!parseConfig("127.0.0.1:2222 stealth radio"));
    assert(!parseConfig("127.0.0.1:2222 listen weird"));
    assert(!guest.connect(*parseConfig("127.0.0.1:2222 open radio"),{},9,1)&&!guest.active());
    Session host;
    assert(host.host({0x7f000001,0},0xa78adc20,false,false));
    constexpr uint64_t seed=8265;
    World canonical(std::filesystem::path{});canonical.sculptedTerrain=true;canonical.setSeed(seed);
    canonical.stream({0,30,0},1);
    Vec spawn{};bool found=false;
    for(int z=-8;z<=8&&!found;++z)for(int x=-8;x<=8&&!found;++x){
        const auto roof=canonical.roof({x,0,z});if(!roof)continue;
        const double y=roof->high()+.08;
        const Vec p{x+.5,y,z+.5};
        if(y>25&&y<60&&!canonical.overlaps(p,1.)){spawn=p;found=true;}
    }
    assert(found);
    const auto testCell=floorCell(spawn+Vec{2.,2.,0});
    canonical.restoreEdit({0,testCell,Stone,{},true});
    const Edit exact{3,floorCell((testCell.v()+Vec{.2,.2,.2})*subdivisions(3)),Air};
    canonical.restoreEdit(exact);
    SharedWorld world{seed,canonical.edits(),{{testCell+Cell{1,0,0},{0,1,0},Door,Stone,true,0,0}}};
    assert(host.publishWorld(world));
    host.gates([&](const Avatar&,const Avatar& a){return !canonical.overlaps(a.feet,a.height/PlayerHeight);},
        [](const Avatar&,const Edit&){return false;},[&](const Avatar&,Vec){return std::optional<Vec>(spawn+Vec{.0,.0,.0});});
    host.radioGate([](const Avatar& a,radio::Action){return std::optional<Vec>(a.feet);});
    host.teamGates([](const Avatar&){return false;},[](Vec,Vec){return true;},[](TeamAction,const TeamSite&){return false;},spawn);
    radio::Network hardware{};hardware.units[0].tier=2;hardware.units[0].channel=1;hardware.relay=true;hardware.tower=spawn;
    assert(host.loadRadios(radio::save(hardware)));
    voice::Key key{};key[0]=87;key[31]=29;
    assert(host.enableVoice(key));
    const auto secret=makeJoinSecret({*host.local(),host.invitation()});
    auto config=parseConfig(secret+" ptt proximity");assert(config);
    assert(guest.connect(*config,key,1234,100));
    uint64_t now=100;
    Avatar macro{};macro.slot=0;macro.feet=spawn+Vec{0,0,.15};macro.height=PlayerHeight;
    auto pump=[&](unsigned count,bool focused=true){
        for(unsigned i=0;i<count;++i){now+=20;host.tick(now,macro);guest.tick(now,focused);host.tick(now,macro);}
    };
    pump(100);
    assert(guest.ready()&&guest.voiceReady()&&guest.snapshot()->seed==seed);
    assert(guest.snapshot()->devices==world.devices&&guest.snapshot()->edits.size()==world.edits.size());
    assert(guest.terrain()->sample(3,exact.position).id==Air);
    assert(guest.terrain()->sample(0,testCell).solid());
    assert(guest.roster()[0]&&guest.local().slot==1&&!guest.wantsCapture(false)&&guest.wantsCapture(true));
    const auto& av=guest.local();assert(av.feet==spawn&&av.height==PlayerHeight);
    // Canonical progression through the exact shared continuum; host receives
    // the real VR client's pose, not a duplicate mock protocol.
    for(double height:{PlayerHeight/64.,PlayerHeight/1024.}){
        for(unsigned i=0;i<12;++i){guest.move({},height,0.,0.,true);pump(3);}
        assert(std::abs(guest.local().height-height)<1e-8);
        assert(host.roster()[1]&&std::abs(host.roster()[1]->height-height)<1e-8);
    }
    // Shared exact leaf and physical mesh, including float rebasing.
    const auto mesh=terrainMesh(*guest.terrain(),testCell.v()+Vec{.2,.2,.2},.13);
    assert(!mesh.empty()&&mesh.size()<=180036);
    for(const auto& p:mesh)assert(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z));
    const auto art=scale::coop_art::radios();assert(!art[0].points.empty()&&!art[1].points.empty()&&!art[2].points.empty());
    assert(!scale::coop_art::avatar(0).points.empty());
    // Return macro for nearby voice test; progress is host reflected.
    for(unsigned i=0;i<12;++i){guest.move({},PlayerHeight,0.,0.,true);pump(3);}
    assert(host.roster()[1]&&host.roster()[1]->height==PlayerHeight);
    voice::Pcm tone{};for(unsigned i=0;i<tone.size();++i)tone[i]=int16_t(8000*std::sin(i*2*Pi*440./voice::Rate));
    bool heard=false;
    for(unsigned i=0;i<20;++i){
        assert(host.submitVoice(tone,now));pump(1);
        if(auto audio=guest.pull(now))for(float p:*audio)if(std::abs(p)>.002)heard=true;
    }
    assert(heard);
    assert(!guest.submit(tone,now,false));assert(guest.submit(tone,now,true));pump(3);
    assert(host.takeVoice().has_value());
    // A desktop host can hand over a real crafted radio by placing it;
    // the Quest client's normal interaction picks up that physical unit.
    assert(host.requestRadio(radio::Action::Drop,0,now));pump(3);
    assert(guest.interactRadio(now));pump(3);
    assert(host.scene().radios.units[1].tier==2&&!host.scene().radios.units[0].tier);
    assert(guest.interactRadio(now));pump(3);
    assert(host.requestRadio(radio::Action::PickUp,1,now));pump(3);
    assert(host.scene().radios.units[0].tier==2&&!host.scene().radios.units[1].tier);
    // Guest crafts using the same authoritative Session action protocol.
    assert(guest.radioAction(radio::Action::Resin,0,now));pump(4);
    assert(guest.radioAction(radio::Action::Walkie,0,now));pump(4);
    assert(host.scene().radios.units[1].tier==1);
    guest.toggleRoute();
    assert(guest.submit(tone,now,true));pump(3);
    auto routed=host.takeVoice();assert(routed&&routed->route==1);
    bool radioHeard=false;
    for(unsigned i=0;i<20;++i){
        assert(host.submitVoice(tone,now,1));pump(1);
        if(auto audio=guest.pull(now))for(float p:*audio)if(std::abs(p)>.002)radioHeard=true;
    }
    assert(radioHeard);
    guest.toggleMute();pump(3);assert(guest.muted()&&!guest.voiceReady()&&!guest.submit(tone,now,true));
    guest.toggleMute();pump(3);assert(!guest.muted()&&guest.voiceReady());
    guest.tick(now+20,false);assert(!guest.voiceReady()&&!guest.wantsCapture(true)&&!guest.pull(now+20));
    assert(!guest.submit(tone,now+20,true));
    guest.close();assert(!guest.active()&&!guest.ready()&&!guest.snapshot()&&!guest.terrain());
    voice::wipeKey(key);voice::wipePcm(tone);
    std::cout<<"PASS Quest co-op bridge: exact desktop UDP admission, seed/roof/leaf/device replica, continuous scale and host roster, shared avatar/radio geometry, encrypted synthetic proximity and radio playback, PTT/focus and socket closure\n";
}
