// Lobby browser merge: LAN/Tailscale/WAN dedupe, lowest-ping selection,
// name filtering and live loopback probing without any public network access.
#include "../src/lobby-browser.hpp"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
using namespace scale::net;
using namespace std::chrono_literals;
namespace {
DiscoveredHost makeHost(std::string id,std::string lobby,std::string host,Address address,double ping,bool listed=true){
    DiscoveredHost h{};h.lobby_id=std::move(id);h.lobby_name=std::move(lobby);h.host_name=std::move(host);
    h.address=address;h.pingMs=ping;h.listed=listed;h.players=1;h.maxPlayers=4;h.version="0.8.28";
    return h;
}
}
int main(){
    const Address a{0x7f000001,34567},b{0x7f000001,34568};
    auto axl=makeHost("axl","Axl's World","Axl",a,30);
    auto axlFast=makeHost("axl","Axl's World","Axl",a,7);
    auto axlSameAddr={makeHost("axl-2","Axl's World alt","Axl",a,99)};
    auto fin=makeHost("fin","Fin's World","Fin",b,15);
    auto hidden=makeHost("hid","Hidden Lab","Axl",{0x7f000001,34569},1,false);
    std::vector<std::vector<DiscoveredHost>> sources{{axl,fin,hidden},{axlFast},{axlSameAddr}};
    auto merged=mergeDiscovered(sources,true);
    assert(merged.size()==2);
    // Lowest ping sorted first.
    assert(merged[0].pingMs==7&&merged[0].lobby_id=="axl");
    assert(merged[1].pingMs==15&&merged[1].lobby_id=="fin");
    // Unlisted entries are hidden from public browser.
    for(const auto& h:merged)assert(h.listed);
    auto allMerged=mergeDiscovered(sources,false);
    assert(allMerged.size()==3&&allMerged[0].lobby_id=="hid"&&allMerged[0].pingMs==1);
    // Filter matches lobby and host names, case-insensitively.
    assert(filterLobbies(merged,"").size()==2);
    assert(filterLobbies(merged,"Axl").size()==1&&filterLobbies(merged,"Axl")[0].lobby_id=="axl");
    assert(filterLobbies(merged,"fin").size()==1&&filterLobbies(merged,"FIN").size()==1);
    assert(filterLobbies(merged,"World").size()==2);
    assert(filterLobbies(merged,"nope").empty());
    // Duplicate same lobby_id keeps richer metadata and lowest ping even when
    // the second observation arrives with stale player count.
    auto rich=makeHost("same","","",a,0);rich.pingMs=50;rich.lobby_name="Lobby";rich.host_name="Host";rich.players=3;rich.maxPlayers=4;
    auto fresh=makeHost("same","Real Name","RealHost",a,20);fresh.players=1;
    auto both=mergeDiscovered({{rich},{fresh}},true);
    assert(both.size()==1&&both[0].lobby_name=="Real Name"&&both[0].host_name=="RealHost"&&
        both[0].players==3&&both[0].pingMs==20);
    // Tailscale status parsing extracts only IPv4 TailscaleIPs.
    const std::string ts=R"({"Self":{"TailscaleIPs":["100.101.102.103","fd7a:115c:a1e0::1"]},
        "Peer":{"k1":{"TailscaleIPs":["100.64.0.9","fd7a::2"],"Online":true},
        "k2":{"TailscaleIPs":["100.64.0.9"],"Online":true},
        "k3":{"TailscaleIPs":["not-an-ip"]}}})";
    auto tsPeers=parseTailscaleStatus(ts,34567);
    const Address expectedPeer=*parseAddress("100.101.102.103:34567");
    assert(tsPeers.size()==2&&tsPeers[0]==expectedPeer&&tsPeers[1]==*parseAddress("100.64.0.9:34567"));
    assert(parseTailscaleStatus("{}",34567).empty()&&parseTailscaleStatus(ts,0).empty());
    // Plain wrong JSON never crashes or invents peers.
    assert(parseTailscaleStatus("TailscaleIPs [ \"999.1.1.1\" ]",34567).empty());
    // Browser configure off means no WAN socket/query; local probing still works.
    Lobby host;LobbyInfo info{};info.lobby_name="Axl's World";info.host_name="Axl";info.listed=true;
    host.setInfo(info);assert(host.host({0x7f000001,0},55,true,false));
    LobbyBrowser browser;
    browser.configure("off");
    assert(!browser.brokerConfigured());
    browser.setQuery("Axl");
    assert(browser.refresh(1,{*host.local()},false));
    for(unsigned i=0;i<120&&browser.results().empty();++i){
        const uint64_t now=2+uint64_t(i)*10;
        host.pump(now);browser.pump(now);
        std::this_thread::sleep_for(1ms);
    }
    auto live=browser.results();
    assert(live.size()==1&&live[0].lobby_name=="Axl's World"&&live[0].host_name=="Axl");
    assert(live[0].listed&&live[0].maxPlayers==4&&live[0].lobby_id.size()>0);
    browser.setQuery("Fin");
    assert(browser.results().empty());
    browser.setQuery("Axl");
    assert(browser.results().size()==1);
    // Refresh keeps the same scanner alive and does not duplicate rows.
    assert(browser.refresh(1000,{*host.local()},false));
    assert(browser.allResults().size()==1);
    host.close();
    std::cout<<"PASS lobby browser: LAN/Tailscale/WAN merge, lowest ping, dedupe, listed filter, name search and live probing\n";
}
