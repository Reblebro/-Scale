// Lobby signaling wire contract: snake_case registration fields, bounded JSON
// parsing, candidate arrays, error responses and URL validation without
// touching the network.
#include "../src/lobby-signaling.hpp"
#include <cassert>
#include <iostream>
#include <string>
using namespace scale::net;
int main(){
    // JSON escaping keeps wire messages valid and cannot inject raw controls.
    const std::string escaped=jsonEscape("Axl \"Quoted\" \\ line\n\t\x01");
    assert(escaped.find("\\\"")!=std::string::npos&&escaped.find("\\\\")!=std::string::npos);
    assert(escaped.find("\\n")!=std::string::npos&&escaped.find("\\t")!=std::string::npos);
    assert(escaped.find("\\u0001")!=std::string::npos);
    for(unsigned char c:escaped)assert(c>=32&&c<127);

    LobbyInfo info{};
    info.lobby_id=std::string(32,'a');
    info.lobby_name="Axl's \"World\"";
    info.host_name="Axl";
    info.player_count=5; // clamped to 4
    info.max_players=0;  // clamped to at least player_count
    info.listed=true;info.last_heartbeat=12345;
    const Address mapped=*parseAddress("203.0.113.7:34567");
    const Address local=*parseAddress("192.168.1.9:34567");
    std::vector<Address> candidates{mapped,local,local};
    for(unsigned i=0;i<25;++i)candidates.push_back(Address{0x0a000001u+i,uint16_t(40000+i)});
    const auto registration=serializeLobbyRegistration(info,mapped,candidates);
    for(const char* field:{"lobby_id","lobby_name","host_name","player_count","max_players",
        "scale_mode","version","listed","last_heartbeat","address","candidates"})
        assert(registration.find(std::string("\"")+field+"\"")!=std::string::npos);
    assert(registration.find("\"lobby_name\":\"Axl's \\\"World\\\"\"")!=std::string::npos);
    assert(registration.find("\"player_count\":4")!=std::string::npos);
    assert(registration.find("\"max_players\":4")!=std::string::npos);
    assert(registration.find("\"listed\":true")!=std::string::npos);
    assert(registration.find("\"address\":\"203.0.113.7:34567\"")!=std::string::npos);
    // Mapped address is first and duplicates are collapsed.
    assert(registration.find("\"candidates\":[\"203.0.113.7:34567\",\"192.168.1.9:34567\"")!=std::string::npos);
    const auto arrayKey=registration.find("\"candidates\":[");
    const auto arrayStart=registration.find('[',arrayKey);
    const auto arrayEnd=registration.find(']',arrayStart);
    assert(arrayKey!=std::string::npos&&arrayStart!=std::string::npos&&arrayEnd!=std::string::npos);
    const auto arrayText=registration.substr(arrayStart,arrayEnd-arrayStart);
    assert(arrayText.find("203.0.113.7:34567")==arrayText.rfind("203.0.113.7:34567"));
    assert(arrayText.find("192.168.1.9:34567")==arrayText.rfind("192.168.1.9:34567"));
    // Candidate list is capped at 16 addresses.
    unsigned addressCount=0;
    for(std::size_t pos=0;(pos=arrayText.find(':',pos))!=std::string::npos;++pos,++addressCount){}
    assert(addressCount==16);
    info.listed=false;info.player_count=0;info.max_players=1;
    const auto clamped=serializeLobbyRegistration(info,{}, {});
    assert(clamped.find("\"listed\":false")!=std::string::npos);
    assert(clamped.find("\"player_count\":1")!=std::string::npos);
    assert(clamped.find("\"max_players\":1")!=std::string::npos);
    assert(clamped.find("\"address\":\"\"")!=std::string::npos);

    // Broker list response: snake_case parsing, fallback to candidates first
    // address, escaping, clamp and skipping malformed entries.
    const std::string listJson=R"({"ok":true,"lobbies":[
        {"lobby_id":"axl","lobby_name":"Axl's \"World\"","host_name":"Axl","player_count":2,
         "max_players":4,"scale_mode":"coop","version":"0.8.28","listed":true,
         "last_heartbeat":99,"address":"203.0.113.7:34567","candidates":["203.0.113.7:34567"]},
        {"lobby_id":"fin","lobby_name":"Fin's Bay","host_name":"Fin","player_count":9,
         "max_players":1,"scale_mode":"coop","version":"0.8.28","listed":true,
         "address":"bad","candidates":["198.51.100.4:34568","bad"]},
        {"lobby_id":"","lobby_name":"No Id","host_name":"X","address":"198.51.100.5:34567"},
        {"lobby_id":"bad","lobby_name":"No Address","host_name":"X","candidates":["bad"]}
    ]})";
    const auto lobbies=parseLobbyList(listJson,17.5);
    assert(lobbies.size()==2);
    assert(lobbies[0].lobby_id=="axl"&&lobbies[0].lobby_name=="Axl's \"World\""&&lobbies[0].host_name=="Axl");
    assert(lobbies[0].players==2&&lobbies[0].maxPlayers==4&&lobbies[0].listed);
    assert(lobbies[0].pingMs==17.5&&lobbies[0].address==mapped);
    assert(lobbies[1].lobby_id=="fin"&&lobbies[1].players==4&&lobbies[1].maxPlayers==4);
    assert(lobbies[1].address==*parseAddress("198.51.100.4:34568"));
    assert(parseLobbyList("{}",0).empty()&&parseLobbyList("not json",0).empty());
    assert(parseLobbyList("{\"lobbies\":[]}",0).empty());

    // Candidate exchange responses: guest list and host candidate array.
    const std::string exchange=R"({"ok":true,"host":["198.51.100.4:34568","bad","198.51.100.4:34568"],
        "guests":[{"peer_id":"guest-1","candidates":["203.0.113.7:45678","bad"]},
                  {"peer_id":"","candidates":["203.0.113.8:45678"]},
                  {"peer_id":"guest-2","candidates":[]}]})";
    const auto guests=parseGuests(exchange);
    assert(guests.size()==1&&guests[0].peer_id=="guest-1");
    assert(guests[0].addresses.size()==1&&guests[0].addresses[0]==*parseAddress("203.0.113.7:45678"));
    const auto hostCandidates=parseAddressArray(exchange,"host");
    assert(hostCandidates.size()==2&&hostCandidates[0]==*parseAddress("198.51.100.4:34568")&&hostCandidates[1]==hostCandidates[0]);
    assert(parseAddressArray(exchange,"missing").empty());
    assert(parseGuests("{}").empty()&&parseGuests("{\"guests\":[]}").empty());

    // Signaling client configuration is inert until an explicit request.
    SignalingClient unconfigured;
    assert(!unconfigured.configured());
    const auto denied=unconfigured.get("/health");
    assert(!denied.ok&&denied.status==0&&denied.error.find("not configured")!=std::string::npos);
    SignalingClient configured("http://127.0.0.1:8787///",10);
    assert(configured.configured()&&configured.baseUrl()=="http://127.0.0.1:8787");
    assert(configured.timeoutMs()==250);
    configured.setTimeoutMs(999999);assert(configured.timeoutMs()==30000);
    // Userinfo, IPv6 literals, unsupported schemes and zero ports are rejected
    // before any socket is created.
    for(const char* bad:{"file:///tmp/x","http://user@127.0.0.1:8787","http://[::1]:8787","http://127.0.0.1:0","not a url"}){
        SignalingClient client(bad);
        const auto response=client.get("/health");
        assert(!response.ok&&response.error.find("invalid signaling broker URL")!=std::string::npos);
    }
    std::cout<<"PASS lobby signaling protocol: snake_case registration, bounded JSON parsing, candidate arrays and safe URL validation\n";
}
