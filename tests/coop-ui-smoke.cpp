#include "../src/coop-ui.hpp"
#include "../src/lobby-browser.hpp"
#include "../src/lobby-signaling.hpp"
#include "../src/net-session.hpp"
#include "../src/player-identity.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <thread>
using namespace scale;
using namespace scale::net;
using namespace scale::coopui;
namespace {
bool overlaps(const menuui::Rect& a,const menuui::Rect& b){
    return a.x<b.x+b.w-0.01f&&b.x<a.x+a.w-0.01f&&a.y<b.y+b.h-0.01f&&b.y<a.y+a.h-0.01f;
}
DiscoveredHost row(std::string id,std::string lobby,std::string host,Address address,double ping,bool listed=true){
    DiscoveredHost h{};h.lobby_id=std::move(id);h.lobby_name=std::move(lobby);h.host_name=std::move(host);
    h.address=address;h.pingMs=ping;h.listed=listed;h.players=1;h.maxPlayers=4;h.version="0.8.28";
    return h;
}
}
int main(){
    assert(Count==27&&MaxVisibleLobbies==4);
    for(auto dim:std::array<std::pair<int,int>,5>{{{1280,720},{480,270},{1920,1080},{2560,1440},{900,800}}}){
        auto [w,h]=dim;auto l=layout(w,h);assert(l.s>0);
        for(int i=0;i<Count;++i){
            auto r=l.box(Control(i));assert(r.w>0&&r.h>0&&r.x>=0&&r.y>=0&&r.x+r.w<=w+.01f&&r.y+r.h<=h+.01f);
            assert(hit(r.x+r.w*.5f,r.y+r.h*.5f,w,h)==i);
            for(int j=i+1;j<Count;++j)assert(!overlaps(r,l.box(Control(j))));
        }
        auto s=l.box(Control::Proximity);assert(slider(s,s.x)==0&&slider(s,s.x+s.w)==1);
        assert(slider(s,s.x+s.w*.45f)==0&&slider(s,s.x+s.w*.9f)==1);
        assert(slider(s,s.x+s.w*.5f)>0&&slider(s,s.x+s.w*.7f)>slider(s,s.x+s.w*.5f));
        assert(slider(s,std::nanf(""))==0);
        // The default browser column never mixes in IP:port advanced fields.
        const float browserRight=l.box(Control::Lobby0).x+l.box(Control::Lobby0).w;
        assert(browserRight<l.box(Control::Endpoint).x-.01f);
        for(int i=0;i<Count;++i){
            const auto c=Control(i);
            if(isAdvanced(c))assert(l.box(c).x>=l.box(Control::Endpoint).x-.01f);
            else assert(l.box(c).x+l.box(c).w<=browserRight+.01f);
        }
        auto pause=menuui::coopPauseButton(w,h,true),home=menuui::homeCoop(w,h);
        for(auto r:{pause,home})assert(r.x>=0&&r.y>=0&&r.x+r.w<=w+.01f&&r.y+r.h<=h+.01f);
        assert(menuui::hitPause(pause.x+pause.w*.5f,pause.y+pause.h*.5f,w,h,true)==-1);
    }
    assert(hit(0,0,0,0)==-1&&step(0,-1)==0&&step(Count-1,1)==Count-1);
    // Layout control taxonomy and keyboard focus skipping.
    for(int i=int(Control::Endpoint);i<=int(Control::Pitch);++i)assert(isAdvanced(Control(i)));
    for(int i=0;i<=int(Control::Close);++i)assert(!isAdvanced(Control(i)));
    assert(!isLobbyRow(Control::Search)&&!isLobbyRow(Control::Host));
    for(int i=0;i<4;++i){
        assert(isLobbyRow(Control(int(Control::Lobby0)+i)));
        assert(lobbyIndex(Control(int(Control::Lobby0)+i))==i);
    }
    assert(lobbyIndex(Control::Search)==-1&&lobbyIndex(Control::Close)==-1);
    assert(stepVisible(int(Control::Search),1,false)==int(Control::Lobby0));
    assert(stepVisible(int(Control::Lobby3),1,false)==int(Control::Host));
    assert(stepVisible(int(Control::Close),-1,false)==int(Control::Advanced));
    assert(stepVisible(int(Control::Advanced),1,false)==int(Control::Close));
    assert(stepVisible(int(Control::Advanced),1,true)==int(Control::Close));
    assert(stepVisible(int(Control::Close),1,true)==int(Control::Endpoint));
    assert(stepVisible(int(Control::Endpoint),-1,true)==int(Control::Close));
    assert(stepVisible(int(Control::Proximity),1,true)==int(Control::Radio));
    assert(stepVisible(int(Control::Radio),1,true)==int(Control::Pitch));
    assert(stepVisible(int(Control::Pitch),1,true)==int(Control::Pitch));
    // Search row mapping covers all four visible rows.
    for(int i=0;i<MaxVisibleLobbies;++i){
        auto r=layout(1280,720).box(Control(int(Control::Lobby0)+i));
        auto hitControl=hit(r.x+r.w*.5f,r.y+r.h*.5f,1280,720);
        assert(hitControl==int(Control::Lobby0)+i&&lobbyIndex(Control(hitControl))==i);
    }
    assert(bars(0)==0&&bars(.1)==1&&bars(.5)==2&&bars(.99)==4);
    assert(textInput("sc1/127.0.0.1:34567/abcdef",80)&&!textInput("test\n",80)&&!textInput(std::string(81,'x'),80));
    auto direct=joinAddress("127.0.0.1:34567");assert(direct&&direct->token==0);
    auto invite=joinAddress("sc1/127.0.0.1:34567/abcdef");assert(invite&&invite->token==0xabcdef);
    assert(!joinAddress("127.0.0.1:0")&&!joinAddress("sc1/127.0.0.1:34567/0")&&!joinAddress("999.1.1.1:44")&&!joinAddress("0.0.0.0:44"));
    // Profile-derived default lobby and host names match the one-click UI.
    assert(identity::cleanDisplayName("  axl   the   great ")=="Axl the great");
    assert(identity::cleanDisplayName("\001axl\177")=="Axl");
    assert(identity::cleanDisplayName("lowercase")=="Lowercase");
    assert(identity::defaultLobbyName("Axl")=="Axl's World");
    assert(identity::defaultLobbyName("  ")=="Player's World");
    assert(identity::defaultLobbyName("Axl").size()<=24);
    // The lobby browser list merges LAN/Tailscale/WAN sources, hides unlisted
    // lobbies, keeps the lowest ping and filters instantly by lobby or host.
    const Address axlAddress{0x7f000001,34567},finAddress{0x7f000001,34568};
    auto axlSlow=row("axl","Axl's World","Axl",axlAddress,30);
    auto axlFast=row("axl","Axl's World","Axl",axlAddress,7);
    auto fin=row("fin","Fin's Bay","Fin",finAddress,15);
    auto hidden=row("hid","Secret Lab","Axl",{0x7f000001,34569},1,false);
    auto merged=mergeDiscovered({{axlSlow,fin,hidden},{axlFast}});
    assert(merged.size()==2&&merged[0].lobby_id=="axl"&&merged[0].pingMs==7&&merged[1].lobby_id=="fin");
    auto axlRows=filterLobbies(merged,"Axl");assert(axlRows.size()==1&&axlRows[0].lobby_name=="Axl's World"&&axlRows[0].host_name=="Axl");
    auto finRows=filterLobbies(merged,"fin");assert(finRows.size()==1&&finRows[0].lobby_name=="Fin's Bay"&&finRows[0].host_name=="Fin");
    assert(filterLobbies(merged,"AXL").size()==1&&filterLobbies(merged,"zzz").empty());
    // Offline safety: constructing a browser/signaling client opens nothing.
    LobbyBrowser browser;browser.configure("off");
    assert(!browser.brokerConfigured()&&!browser.scanner()&&browser.results().empty());
    std::string wanError;assert(!browser.refreshWan(100,&wanError)&&wanError.empty());
    SignalingClient signaling;assert(!signaling.configured());
    signaling.setTimeoutMs(1);assert(signaling.timeoutMs()==250);
    signaling.setTimeoutMs(999999);assert(signaling.timeoutMs()==30000);
    Session host,guest,denied;
    assert(!host.socketOpen()&&!guest.socketOpen());
    Avatar a{0,{0,30,0},0,0,1.5},g=a,d=a;host.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},[](const Avatar&,Vec p)->std::optional<Vec>{return p;});
    assert(host.host({0x7f000001,0},42,true,false)&&host.publishWorld({777,{},{}}));
    // Host derives an in-memory automatic voice key; no manual override yet.
    assert(host.automaticVoice()&&host.voiceKeyReady()&&!host.manualVoice());
    assert(guest.discover(*host.local(),823));
    uint64_t now=1;for(int i=0;i<30;++i){now+=10;host.tick(now,a);guest.pumpDiscovery(now);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    assert(guest.discovered().size()==1&&guest.joinDiscovered(guest.discovered()[0].address,now));
    assert(denied.join({0x7f000001,0},{*host.local(),0},37,now)); // direct tokenless is closed
    for(int i=0;i<90;++i){now+=10;host.tick(now,a);guest.tick(now,g);denied.tick(now,d);if(auto pose=guest.takeCorrection())g=*pose;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    assert(guest.ready()&&guest.invitation()==42&&!denied.ready());
    for(int i=0;i<60&&!guest.voiceKeyReady();++i){now+=10;host.tick(now,a);guest.tick(now,g);if(auto pose=guest.takeCorrection())g=*pose;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    assert(guest.automaticVoice()&&guest.voiceKeyReady()&&guest.voiceEnabled());
    voice::Key key{};key[0]=9;assert(host.enableVoice(key)&&guest.enableVoice(key));
    assert(host.manualVoice()&&!host.automaticVoice()&&guest.manualVoice()&&!guest.automaticVoice());
    voice::Pcm p{};p.fill(700);assert(host.submitVoice(p,now));
    for(int i=0;i<15;++i){now+=10;host.tick(now,a);guest.tick(now,g);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    assert(guest.takeVoice()); // learned common public context and encrypted voice, no key over discovery
    assert(guest.scene().rttMs[guest.localSlot()]<65535);
    host.close();guest.close();denied.close();
    assert(!host.socketOpen()&&!guest.socketOpen());
    assert(!host.voiceKeyReady()&&!host.voiceEnabled()&&!host.automaticVoice());
    Session open,r;open.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},[](const Avatar&,Vec p)->std::optional<Vec>{return p;});
    assert(open.host({0x7f000001,0},71,false,true)&&open.publishWorld({3,{},{}}));
    assert(r.join({0x7f000001,0},{*open.local(),0},56,now));
    for(int i=0;i<80;++i){now+=10;open.tick(now,a);r.tick(now,g);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    assert(r.ready()&&r.invitation()==71);open.close();r.close();
    // Public browser lobbies admit tokenless joins only while listed and
    // browser-open; unlisted lobbies still reject tokenless admission.
    Session brow,browOk,browDenied;
    brow.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},[](const Avatar&,Vec p)->std::optional<Vec>{return p;});
    LobbyInfo browInfo{};browInfo.lobby_name="Axl's World";browInfo.host_name="Axl";browInfo.listed=true;
    brow.setLobbyInfo(browInfo);brow.allowBrowserJoin(true);
    assert(brow.host({0x7f000001,0},0x5151,false,false)&&brow.publishWorld({9,{},{}}));
    assert(browOk.join({0x7f000001,0},{*brow.local(),0},0x999,now));
    assert(browDenied.join({0x7f000001,0},{*brow.local(),0},0x998,now));
    for(int i=0;i<100&&!browOk.ready();++i){now+=10;brow.tick(now,a);browOk.tick(now,g);if(auto pose=browOk.takeCorrection())g=*pose;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    assert(browOk.ready()&&brow.lobbyInfo().player_count==2);
    browInfo.listed=false;brow.setLobbyInfo(browInfo);brow.allowBrowserJoin(true);
    assert(brow.lobbyInfo().listed==false);
    Session unlisted;
    unlisted.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},[](const Avatar&,Vec p)->std::optional<Vec>{return p;});
    assert(unlisted.join({0x7f000001,0},{*brow.local(),0},0x997,now));
    for(int i=0;i<80;++i){now+=10;brow.tick(now,a);unlisted.tick(now,g);if(auto pose=unlisted.takeCorrection())g=*pose;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    assert(!unlisted.ready());
    brow.close();browOk.close();browDenied.close();unlisted.close();
    std::cout<<"PASS co-op UI: bounded hitboxes, browser column layout, advanced gating, live lobby merge/search, profile lobby naming, actual LAN discovery, explicit direct-open and public-listing policy, automatic common encrypted voice context and offline socket closure\n";
}
