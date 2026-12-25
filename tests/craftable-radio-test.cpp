#include "../src/net-session.hpp"
#include <cassert>
#include <iostream>
#include <thread>
using namespace scale;
using namespace scale::net;
using namespace scale::radio;
int main(){
    // Scope: RF routing independent of avatar scale; receiver and speaker
    // path follow different physical gain models.
    Network n{};n.units[0].tier=1;n.units[1].tier=1;n.units[2].tier=2;
    n.units[2].channel=2;n.units[3].tier=1;n.units[3].channel=4;
    assert(path(n,0,1,1,{0,30,0},{249,30,0}).strength>0);
    assert(path(n,0,1,1,{0,30,0},{250,30,0}).strength==0);
    assert(path(n,0,3,1,{0,30,0},{1,30,0}).strength==0);
    assert(path(n,0,2,1,{0,30,0},{1,30,0}).strength>0);
    n.units[1].dropped=true;n.units[1].point={80,30,0};n.units[1].scale=1./1024;
    auto speaker=path(n,0,3,1,{0,30,0},{80.01,30,0});
    assert(speaker.speaker&&speaker.strength>0&&speaker.scale==1./1024);
    assert(path(n,0,3,1,{0,30,0},{80.05,30,0}).strength==0);
    n.relay=true;n.tower={10,30,0};
    assert(path(n,0,2,1,{0,30,0},{1800,30,0}).strength>.9);
    n.units[0].echo=n.units[2].echo=true;
    auto saved=save(n);auto restored=restore(saved);
    assert(restored&&restored->relay&&restored->units[0].tier==1&&restored->units[1].dropped&&
        restored->units[2].tier==0&&!restored->units[0].echo&&!restored->units[2].echo);
    assert(!restore(saved+"BAD")&&!restore("SCALE-RADIO-1\n1 nan 30 0\n"));
    voice::Pcm pcm{};for(unsigned i=0;i<voice::Samples;++i)pcm[i]=int16_t(12000*std::sin(2*Pi*800*i/voice::Rate));
    Echo echo;echo.record(pcm,1,false);assert(!echo.size());for(unsigned i=0;i<100;++i)echo.record(pcm,20*i+1,true);
    assert(echo.size()==75&&!echo.start(2001,false)&&!echo.size());
    for(unsigned i=0;i<80;++i)echo.record(pcm,3000+20*i,true);
    assert(echo.start(4700,true));unsigned count=0;
    while(auto f=echo.pull(4700+20*count,true)){++count;voice::wipePcm(*f);assert(count<=75);}
    assert(count==75&&!echo.size());
    echo.record(pcm,7000,true);assert(!echo.start(10001,true));
    echo.record(pcm,11000,true);assert(echo.start(11010,true)&&!echo.pull(11011,false)&&!echo.size());
    echo.record(pcm,12000,true);echo.expire(15001);assert(!echo.size());
    Filter clear,interference;auto good=clear.process(pcm,1,false,false,true,false);
    auto bad=interference.process(pcm,.2,true,true,false,true);
    assert(good!=bad&&good!=voice::Pcm{}&&bad!=voice::Pcm{});
    auto click=clear.release();assert(click&&*click!=voice::Pcm{}&&!clear.release());
    // Actual host/guest UDP, authority-side atomic resources and route rules.
    Session h,a,b;Avatar hv{0,{0,30,0},0,0,1.5},av=hv,bv=hv;
    h.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},
        [](const Avatar&,Vec p)->std::optional<Vec>{return p;});
    h.teamGates([](const Avatar&){return false;},[](Vec,Vec){return true;},[](TeamAction,const TeamSite&){return false;},hv.feet);
    std::array<std::array<int,4>,4> stock{}; // timber, copper, quartz, iron
    for(auto& s:stock)s={1,6,6,3};
    h.radioGate([&](const Avatar& actor,Action act)->std::optional<Vec>{
        auto& s=stock[actor.slot];std::array<int,4> cost{};
        switch(act){case Action::Resin:cost[0]=1;break;case Action::Amber:cost[2]=2;break;case Action::Pearl:cost[2]=1;break;
        case Action::Walkie:cost[1]=2;cost[2]=1;break;case Action::Relay:cost[1]=4;cost[2]=2;cost[3]=3;break;default:break;}
        for(unsigned i=0;i<4;++i)if(s[i]<cost[i])return {};
        for(unsigned i=0;i<4;++i)s[i]-=cost[i];
        return actor.feet;
    });
    assert(h.host({0x7f000001,0},919,false,false)&&h.publishWorld({31,{},{}}));
    Invite invite{*h.local(),919};assert(a.join({0x7f000001,0},invite,71,1)&&b.join({0x7f000001,0},invite,72,1));
    uint64_t now=1;auto pump=[&](unsigned n){for(unsigned i=0;i<n;++i){now+=10;h.tick(now,hv);a.tick(now,av);b.tick(now,bv);
        if(auto x=a.takeCorrection())av=*x;
        if(auto x=b.takeCorrection())bv=*x;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));}};
    pump(80);assert(a.ready()&&b.ready());
    voice::Key key{};key[0]=31;assert(h.enableVoice(key)&&a.enableVoice(key)&&b.enableVoice(key));
    assert(!h.requestRadio(Action::Walkie,0,now)&&!h.submitVoice(pcm,now,1));
    assert(h.requestRadio(Action::Resin,0,now)&&h.requestRadio(Action::Walkie,0,now));
    assert(!h.requestRadio(Action::Walkie,0,now)&&stock[0][1]==4&&stock[0][2]==5);
    auto craft=[&](Session& s){assert(s.requestRadio(Action::Resin,0,now)&&s.requestRadio(Action::Walkie,0,now));pump(15);assert(s.scene().radios.units[s.localSlot()].tier==1);};
    craft(a);craft(b);assert(b.requestRadio(Action::Channel,4,now));pump(15);
    assert(h.submitVoice(pcm,now,1));pump(15);
    auto accepted=a.takeVoice();assert(accepted&&accepted->route==1&&!accepted->echoAllowed&&!b.takeVoice());voice::wipePcm(accepted->pcm);
    assert(a.requestRadio(Action::ConsentOn,0,now)&&a.requestRadio(Action::Amber,0,now)&&a.requestRadio(Action::Pearl,0,now)&&a.requestRadio(Action::Deep,0,now));pump(20);
    assert(a.scene().radios.units[a.localSlot()].tier==2);
    assert(a.requestRadio(Action::Channel,2,now)&&h.requestRadio(Action::ConsentOn,0,now));pump(10);
    assert(h.submitVoice(pcm,now,1,true));pump(10);
    accepted=a.takeVoice();assert(accepted&&accepted->echoAllowed&&accepted->route==1&&!b.takeVoice());voice::wipePcm(accepted->pcm);
    assert(h.requestRadio(Action::ConsentOff,0,now)&&h.submitVoice(pcm,now,1,true));pump(10);
    accepted=a.takeVoice();assert(accepted&&!accepted->echoAllowed);voice::wipePcm(accepted->pcm);
    assert(a.requestRadio(Action::Ping,0,now));pump(10);assert(h.scene().radios.pingSlot==a.localSlot());
    assert(a.requestRadio(Action::Drop,0,now));pump(10);
    assert(h.scene().radios.units[a.localSlot()].dropped&&!a.submitVoice(pcm,now,2));
    assert(h.submitVoice(pcm,now,1));pump(10);
    assert(b.takeVoice()); // nearby player on CH4 hears physical CH1/2 speaker
    assert(a.requestRadio(Action::PickUp,a.localSlot(),now));pump(10);assert(!h.scene().radios.units[a.localSlot()].dropped);
    assert(h.requestRadio(Action::Relay,0,now));pump(10);assert(b.scene().radios.relay);
    assert(stock[0][0]==0&&stock[0][1]==0&&stock[0][3]==0&&stock[0][2]==3);
    auto persist=h.saveRadios();assert(h.loadRadios(persist)&&h.scene().radios.relay&&!h.scene().radios.units[0].echo);
    voice::SecureVoice sender,receiver;assert(sender.enable(key)&&receiver.enable(key));
    auto wire=sender.seal(0,pcm,1,true);auto forged=wire;forged[3]^=0x80;
    assert(!receiver.open(forged));auto valid=receiver.open(wire);assert(valid&&valid->echoAllowed&&valid->route==1);
    voice::wipePcm(valid->pcm);
    h.close();a.close();b.close();
    std::cout<<"PASS craftable radio: stock gates, CH isolation, dual watch, dropped scaled speaker, relay range, authenticated per-frame echo consent, bounded purge, persistence and actual UDP\n";
}
