#include "../src/coop-ui.hpp"
#include "../src/net-session.hpp"
#include <cassert>
#include <iostream>
#include <thread>
using namespace scale;
using namespace scale::net;
using namespace scale::coopui;
int main(){
    for(auto dim:std::array<std::pair<int,int>,5>{{{1280,720},{480,270},{1920,1080},{2560,1440},{900,800}}}){
        auto [w,h]=dim;auto l=layout(w,h);assert(l.s>0);
        for(int i=0;i<Count;++i){
            auto r=l.box(Control(i));assert(r.w>0&&r.h>0&&r.x>=0&&r.y>=0&&r.x+r.w<=w+.01f&&r.y+r.h<=h+.01f);
            assert(hit(r.x+r.w*.5f,r.y+r.h*.5f,w,h)==i);
        }
        auto s=l.box(Control::Proximity);assert(slider(s,s.x)==0&&slider(s,s.x+s.w)==1);
        auto pause=menuui::coopPauseButton(w,h,true),home=menuui::homeCoop(w,h);
        for(auto r:{pause,home})assert(r.x>=0&&r.y>=0&&r.x+r.w<=w+.01f&&r.y+r.h<=h+.01f);
        assert(menuui::hitPause(pause.x+pause.w*.5f,pause.y+pause.h*.5f,w,h,true)==-1);
    }
    assert(hit(0,0,0,0)==-1&&step(0,-1)==0&&step(Count-1,1)==Count-1);
    assert(bars(0)==0&&bars(.1)==1&&bars(.5)==2&&bars(.99)==4);
    assert(textInput("sc1/127.0.0.1:34567/abcdef",80)&&!textInput("test\n",80)&&!textInput(std::string(81,'x'),80));
    auto direct=joinAddress("127.0.0.1:34567");assert(direct&&direct->token==0);
    auto invite=joinAddress("sc1/127.0.0.1:34567/abcdef");assert(invite&&invite->token==0xabcdef);
    assert(!joinAddress("127.0.0.1:0")&&!joinAddress("sc1/127.0.0.1:34567/0")&&!joinAddress("999.1.1.1:44")&&!joinAddress("0.0.0.0:44"));
    Session host,guest,denied;
    assert(!host.socketOpen()&&!guest.socketOpen());
    Avatar a{0,{0,30,0},0,0,1.5},g=a,d=a;host.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},[](const Avatar&,Vec p)->std::optional<Vec>{return p;});
    assert(host.host({0x7f000001,0},42,true,false)&&host.publishWorld({777,{},{}}));
    assert(guest.discover(*host.local(),823));
    uint64_t now=1;for(int i=0;i<30;++i){now+=10;host.tick(now,a);guest.pumpDiscovery(now);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    assert(guest.discovered().size()==1&&guest.joinDiscovered(guest.discovered()[0].address,now));
    assert(denied.join({0x7f000001,0},{*host.local(),0},37,now)); // direct tokenless is closed
    for(int i=0;i<90;++i){now+=10;host.tick(now,a);guest.tick(now,g);denied.tick(now,d);if(auto pose=guest.takeCorrection())g=*pose;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    assert(guest.ready()&&guest.invitation()==42&&!denied.ready());
    voice::Key key{};key[0]=9;assert(host.enableVoice(key)&&guest.enableVoice(key));
    voice::Pcm p{};p.fill(700);assert(host.submitVoice(p,now));
    for(int i=0;i<15;++i){now+=10;host.tick(now,a);guest.tick(now,g);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    assert(guest.takeVoice()); // learned common public context and encrypted voice, no key over discovery
    assert(guest.scene().rttMs[guest.localSlot()]<65535);
    host.close();guest.close();denied.close();assert(!host.socketOpen()&&!guest.socketOpen());
    Session open,r;open.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},[](const Avatar&,Vec p)->std::optional<Vec>{return p;});
    assert(open.host({0x7f000001,0},71,false,true)&&open.publishWorld({3,{},{}}));
    assert(r.join({0x7f000001,0},{*open.local(),0},56,now));
    for(int i=0;i<80;++i){now+=10;open.tick(now,a);r.tick(now,g);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    assert(r.ready()&&r.invitation()==71);open.close();r.close();
    std::cout<<"PASS co-op UI: bounded hitboxes, overlay controls, safe address parsing, actual LAN discovery, explicit direct-open policy, common encrypted voice context and offline socket closure\n";
}
