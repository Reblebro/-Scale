// End-to-end NAT traversal proof: two game Sessions sit behind user-space NAT
// proxies, discover each other through an RFC 5389 STUN mock and the local
// lobby broker, exchange punch candidates, then establish a direct UDP Co-op
// session (with automatic X25519 voice key exchange) without any relay server.
#include "../src/lobby-browser.hpp"
#include "../src/lobby-signaling.hpp"
#include "../src/net-session.hpp"
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cctype>
#include <chrono>
#include <cstring>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using NativeSocket=SOCKET;
using SockLen=int;
#else
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using NativeSocket=int;
using SockLen=socklen_t;
#endif
using namespace scale::net;
using namespace std::chrono_literals;

namespace {
#ifdef _WIN32
void closeNative(NativeSocket s){closesocket(s);}
constexpr NativeSocket BadNative=INVALID_SOCKET;
#else
void closeNative(NativeSocket s){::close(s);}
constexpr NativeSocket BadNative=-1;
#endif
std::string lower(std::string s){
    for(char& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string fieldString(std::string_view body,std::string_view key){
    const std::string needle="\""+std::string(key)+"\":\"";
    const auto pos=body.find(needle);
    if(pos==std::string_view::npos)return {};
    const auto start=pos+needle.size();
    const auto end=body.find('"',start);
    return end==std::string_view::npos?std::string{}:std::string(body.substr(start,end-start));
}
std::string fieldArray(std::string_view body,std::string_view key){
    const std::string needle="\""+std::string(key)+"\":[";
    const auto pos=body.find(needle);
    if(pos==std::string_view::npos)return "[]";
    const auto start=pos+needle.size()-1;
    int depth=0;bool inString=false,escape=false;
    for(std::size_t i=start;i<body.size();++i){
        const char c=body[i];
        if(inString){
            if(escape)escape=false;
            else if(c=='\\')escape=true;
            else if(c=='"')inString=false;
            continue;
        }
        if(c=='"')inString=true;
        else if(c=='[')++depth;
        else if(c==']'&&--depth==0)return std::string(body.substr(start,i-start+1));
    }
    return "[]";
}
std::string guestObjects(const std::vector<std::pair<std::string,std::string>>& guests){
    std::string out="[";
    for(std::size_t i=0;i<guests.size();++i){
        if(i)out+=",";
        out+="{\"peer_id\":\""+guests[i].first+"\",\"candidates\":"+guests[i].second+"}";
    }
    out+="]";
    return out;
}
struct MockBroker {
    NativeSocket server=BadNative;
    Address address{};
    std::thread thread;
    std::atomic<bool> stop{false};
    std::mutex lock;
    std::vector<std::pair<std::string,std::string>> lobbies; // id, raw registration
    std::vector<std::pair<std::string,std::vector<std::pair<std::string,std::string>>>> guests;
    explicit MockBroker(){
#ifdef _WIN32
        WSADATA w{};WSAStartup(MAKEWORD(2,2),&w);
#endif
        server=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        assert(server!=BadNative);
        int yes=1;setsockopt(server,SOL_SOCKET,SO_REUSEADDR,reinterpret_cast<const char*>(&yes),sizeof(yes));
        sockaddr_in bindAddress{};bindAddress.sin_family=AF_INET;
        bindAddress.sin_addr.s_addr=htonl(INADDR_LOOPBACK);bindAddress.sin_port=0;
        assert(bind(server,reinterpret_cast<const sockaddr*>(&bindAddress),sizeof(bindAddress))==0);
        SockLen len=sizeof(bindAddress);assert(getsockname(server,reinterpret_cast<sockaddr*>(&bindAddress),&len)==0);
        address={0x7f000001,ntohs(bindAddress.sin_port)};
        assert(listen(server,16)==0);
        thread=std::thread([this]{serve();});
    }
    ~MockBroker(){
        stop=true;
        if(thread.joinable())thread.join();
        if(server!=BadNative)closeNative(server);
#ifdef _WIN32
        WSACleanup();
#endif
    }
    std::string handle(const std::string& method,const std::string& path,const std::string& body){
        std::lock_guard guard(lock);
        if(method=="GET"&&path.starts_with("/v1/lobbies")){
            std::string query;
            if(const auto q=path.find("?q=");q!=std::string::npos)query=path.substr(q+3);
            const auto needle=lower(query);
            std::string out="{\"ok\":true,\"lobbies\":[";
            bool first=true;
            for(const auto& [id,raw]:lobbies){
                if(raw.find("\"listed\":true")==std::string::npos)continue;
                if(!needle.empty()){
                    const auto name=lower(fieldString(raw,"lobby_name"));
                    const auto host=lower(fieldString(raw,"host_name"));
                    if(name.find(needle)==std::string::npos&&host.find(needle)==std::string::npos)continue;
                }
                if(!first)out+=",";
                first=false;out+=raw;
            }
            out+="]}";
            return out;
        }
        if(method=="POST"&&path=="/v1/register"){
            const auto id=fieldString(body,"lobby_id");
            assert(!id.empty());
            bool updated=false;
            for(auto& [existing,raw]:lobbies)if(existing==id){raw=body;updated=true;break;}
            if(!updated)lobbies.push_back({id,body});
            std::vector<std::pair<std::string,std::string>> list;
            for(const auto& [lobbyId,entries]:guests)if(lobbyId==id)list=entries;
            return "{\"ok\":true,\"lobby_id\":\""+id+"\",\"guests\":"+guestObjects(list)+"}";
        }
        if(method=="POST"&&path=="/v1/candidates"){
            const auto id=fieldString(body,"lobby_id");
            const auto role=fieldString(body,"role");
            const auto peer=fieldString(body,"peer_id");
            const auto candidates=fieldArray(body,"candidates");
            std::string hostArray="[]";
            for(const auto& [lobbyId,raw]:lobbies)if(lobbyId==id)hostArray=fieldArray(raw,"candidates");
            if(role=="guest"&&!peer.empty()){
                auto it=std::find_if(guests.begin(),guests.end(),[&](const auto& g){return g.first==id;});
                if(it==guests.end()){guests.push_back({id,{}});it=std::prev(guests.end());}
                bool found=false;
                for(auto& [existing,cands]:it->second)if(existing==peer){cands=candidates;found=true;break;}
                if(!found)it->second.push_back({peer,candidates});
            }
            std::vector<std::pair<std::string,std::string>> list;
            for(const auto& [lobbyId,entries]:guests)if(lobbyId==id)list=entries;
            if(role=="guest")list.erase(std::remove_if(list.begin(),list.end(),[&](const auto& g){return g.first==peer;}),list.end());
            return "{\"ok\":true,\"host\":"+hostArray+",\"guests\":"+guestObjects(list)+"}";
        }
        if(method=="POST"&&path=="/v1/unregister"){
            const auto id=fieldString(body,"lobby_id");
            lobbies.erase(std::remove_if(lobbies.begin(),lobbies.end(),[&](const auto& l){return l.first==id;}),lobbies.end());
            guests.erase(std::remove_if(guests.begin(),guests.end(),[&](const auto& g){return g.first==id;}),guests.end());
            return "{\"ok\":true}";
        }
        return "{\"ok\":false}";
    }
    void serve(){
        while(!stop){
            fd_set set;FD_ZERO(&set);FD_SET(server,&set);
            timeval tv{0,20000};
            if(select(int(server)+1,&set,nullptr,nullptr,&tv)<=0)continue;
            sockaddr_in peer{};SockLen len=sizeof(peer);
            NativeSocket client=accept(server,reinterpret_cast<sockaddr*>(&peer),&len);
            if(client==BadNative)continue;
            std::string request;
            char buffer[1024];
            while(request.find("\r\n\r\n")==std::string::npos&&request.size()<16384){
                const auto n=recv(client,buffer,sizeof(buffer),0);
                if(n<=0)break;
                request.append(buffer,std::size_t(n));
            }
            const auto split=request.find("\r\n\r\n");
            if(split==std::string::npos){closeNative(client);continue;}
            const auto header=request.substr(0,split);
            const auto firstLineEnd=header.find("\r\n");
            const auto firstLine=header.substr(0,firstLineEnd);
            const auto sp1=firstLine.find(' '),sp2=firstLine.find(' ',sp1+1);
            const auto method=firstLine.substr(0,sp1);
            const auto path=firstLine.substr(sp1+1,sp2-sp1-1);
            std::size_t contentLength=0;
            const auto clPos=header.find("Content-Length: ");
            if(clPos!=std::string::npos)contentLength=std::size_t(std::stoul(header.substr(clPos+16)));
            std::string body=request.substr(split+4);
            while(body.size()<contentLength&&body.size()<16384){
                const auto n=recv(client,buffer,sizeof(buffer),0);
                if(n<=0)break;
                body.append(buffer,std::size_t(n));
            }
            if(body.size()>contentLength)body.resize(contentLength);
            const auto responseBody=handle(method,path,body);
            const auto response="HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "+
                std::to_string(responseBody.size())+"\r\nConnection: close\r\n\r\n"+responseBody;
            std::size_t sent=0;
            while(sent<response.size()){
                const auto n=send(client,response.data()+sent,int(response.size()-sent),0);
                if(n<=0)break;
                sent+=std::size_t(n);
            }
            closeNative(client);
        }
    }
};
struct MockStun {
    UdpSocket socket;
    Address address{};
    std::thread thread;
    std::atomic<bool> stop{false};
    std::mutex lock;
    std::vector<std::pair<Address,Address>> mappings;
    MockStun(){
        assert(socket.open({0x7f000001,0}));
        address=*socket.local();
        thread=std::thread([this]{serve();});
    }
    ~MockStun(){stop=true;if(thread.joinable())thread.join();socket.close();}
    void map(Address source,Address mapped){
        std::lock_guard guard(lock);
        mappings.push_back({source,mapped});
    }
    void serve(){
        while(!stop){
            auto packet=socket.receive();
            if(!packet){std::this_thread::sleep_for(1ms);continue;}
            if(packet->bytes.size()!=20||packet->bytes[0]!=0||packet->bytes[1]!=1)continue;
            Address mapped=packet->source;
            {
                std::lock_guard guard(lock);
                for(const auto& [from,to]:mappings)if(from==packet->source){mapped=to;break;}
            }
            Bytes out(32,0);
            out[0]=0x01;out[1]=0x01;out[2]=0x00;out[3]=0x0C;
            out[4]=0x21;out[5]=0x12;out[6]=0xA4;out[7]=0x42;
            std::copy(packet->bytes.begin()+8,packet->bytes.begin()+20,out.begin()+8);
            out[20]=0x00;out[21]=0x20;out[22]=0x00;out[23]=0x08;
            out[24]=0x00;out[25]=0x01;
            const uint16_t xport=uint16_t(mapped.port^0x2112);
            out[26]=uint8_t(xport>>8);out[27]=uint8_t(xport&255);
            const uint32_t xip=mapped.ip^0x2112A442u;
            out[28]=uint8_t(xip>>24);out[29]=uint8_t((xip>>16)&255);
            out[30]=uint8_t((xip>>8)&255);out[31]=uint8_t(xip&255);
            socket.send(packet->source,out);
        }
    }
};
// A small user-space NAT: internal Lobby traffic only ever reaches the peer
// through the external mapped port. The first outbound-reachable remote is
// remembered so replies return to that remote.
struct NatProxy {
    UdpSocket external;
    Address mapped{};
    Address internal{};
    std::thread thread;
    std::atomic<bool> stop{false};
    std::optional<Address> remote;
    NatProxy(Address inner):internal(inner){
        assert(external.open({0x7f000001,0}));
        mapped=*external.local();
        thread=std::thread([this]{serve();});
    }
    ~NatProxy(){stop=true;if(thread.joinable())thread.join();external.close();}
    void serve(){
        while(!stop){
            auto packet=external.receive();
            if(!packet){std::this_thread::sleep_for(1ms);continue;}
            if(packet->source==internal){
                if(remote)external.send(*remote,packet->bytes);
            }else{
                remote=packet->source;
                external.send(internal,packet->bytes);
            }
        }
    }
};
}
int main(){
    MockBroker broker;
    SignalingClient signaling("http://127.0.0.1:"+std::to_string(broker.address.port),2000);
    assert(signaling.configured());
    MockStun stun;

    Session host;
    LobbyInfo info{};
    info.lobby_name="Axl's World";info.host_name="Axl";info.listed=true;info.player_count=1;
    host.setLobbyInfo(info);
    host.allowBrowserJoin(true);
    host.gates([](const Avatar&,const Avatar&){return true;},[](const Avatar&,const Edit&){return false;},
        [](const Avatar&,Vec p)->std::optional<Vec>{return p;});
    assert(host.host({0x7f000001,0},424242,true,false));
    assert(host.publishWorld({9191,{},{}}));
    const auto hostInner=*host.local();
    NatProxy hostNat(hostInner);
    stun.map(hostInner,hostNat.mapped);
    uint64_t now=1;
    assert(host.stun(stun.address,now));
    // MockStun is a separate thread; pump the host session until the binding
    // response is consumed.
    for(unsigned i=0;i<400&&!host.mappedAddress();++i){
        now+=10;host.pump(now);
        std::this_thread::sleep_for(2ms);
    }
    assert(host.mappedAddress()&&*host.mappedAddress()==hostNat.mapped);
    std::string error;
    std::vector<SignalCandidate> hostGuests;
    assert(signaling.registerLobby(host.lobbyInfo(),*host.mappedAddress(),{hostInner},&hostGuests,&error));
    assert(error.empty());
    assert(host.lobbyId().size()==32);
    auto listed=signaling.listLobbies("",0,&error);
    assert(error.empty()&&listed.size()==1);
    assert(listed[0].lobby_name=="Axl's World"&&listed[0].host_name=="Axl"&&listed[0].listed);
    assert(listed[0].address==hostNat.mapped);
    auto filtered=signaling.listLobbies("Axl",0,&error);
    assert(filtered.size()==1&&filtered[0].lobby_id==host.lobbyId());
    assert(signaling.listLobbies("Fin",0,&error).empty());
    // The browser merge layer sees the broker lobby and filters by name.
    LobbyBrowser mergeBrowser;
    mergeBrowser.configure("http://127.0.0.1:"+std::to_string(broker.address.port));
    mergeBrowser.setQuery("Axl");
    assert(mergeBrowser.refreshWan(now,&error));
    assert(mergeBrowser.results().size()==1&&mergeBrowser.results()[0].lobby_name=="Axl's World");

    Session guest;
    assert(guest.prepare({0x7f000001,0}));
    const auto guestInner=*guest.local();
    NatProxy guestNat(guestInner);
    stun.map(guestInner,guestNat.mapped);
    assert(guest.stun(stun.address,now));
    for(unsigned i=0;i<400&&!guest.mappedAddress();++i){
        now+=10;guest.pump(now);
        std::this_thread::sleep_for(2ms);
    }
    assert(guest.mappedAddress()&&*guest.mappedAddress()==guestNat.mapped);
    // Guest searches the public broker by name "Axl", exchanges punch
    // candidates, and joins using the host's mapped endpoint.
    auto found=signaling.listLobbies("Axl",0,&error);
    assert(error.empty()&&found.size()==1);
    const auto target=found[0];
    std::vector<Address> hostCandidates;
    std::vector<SignalCandidate> otherGuests;
    assert(signaling.exchangeCandidates(target.lobby_id,false,"guest-1",
        {guestNat.mapped,guestInner},&otherGuests,&hostCandidates,&error));
    assert(error.empty()&&!hostCandidates.empty()&&hostCandidates[0]==hostNat.mapped);
    const uint64_t guestNonce=0xabcdef123456789ULL;
    assert(guest.join({0,0},{hostNat.mapped,0},guestNonce,now));
    assert(guest.armPunch(hostNat.mapped,guestNonce,now,10000));
    // Host polls the broker heartbeat and learns the guest's STUN candidate.
    assert(signaling.registerLobby(host.lobbyInfo(),hostNat.mapped,{hostInner},&hostGuests,&error));
    assert(error.empty()&&hostGuests.size()==1&&hostGuests[0].peer_id=="guest-1");
    assert(!hostGuests[0].addresses.empty()&&hostGuests[0].addresses[0]==guestNat.mapped);
    assert(host.armPunch(guestNat.mapped,0x5555,now,10000));

    Avatar av{0,{0,30,0},0,0,1.5},gv=av;
    auto pump=[&](unsigned count){
        for(unsigned i=0;i<count;++i){
            now+=20;
            host.pump(now);guest.pump(now);
            Avatar h=av,g=gv;
            host.tick(now,h);guest.tick(now,g);
            if(auto correction=guest.takeCorrection())gv=*correction;
            std::this_thread::sleep_for(2ms);
        }
    };
    // Advance the mock network until the direct UDP handshake and world
    // replica complete; no broker call is needed after candidate exchange.
    for(unsigned batch=0;batch<12&&!guest.ready();++batch)pump(35);
    if(!guest.ready()){
        std::cerr<<"guest state="<<int(guest.state())<<" hostSlots="<<host.lobbyInfo().player_count
                 <<" hostMapped="<<formatAddress(*host.mappedAddress())
                 <<" guestMapped="<<formatAddress(*guest.mappedAddress())<<"\n";
    }
    assert(guest.ready());
    assert(guest.state()==LobbyState::Connected);
    assert(host.ready()&&host.lobbyInfo().player_count==2);
    assert(host.roster()[guest.localSlot()]!=std::nullopt);
    assert(guest.voiceEnabled()&&guest.automaticVoice()&&host.voiceEnabled()&&host.automaticVoice());
    assert(guest.voiceKeyReady()&&host.voiceKeyReady());
    // Direct UDP voice works through the punched path (synthetic PCM only).
    scale::voice::Pcm pcm{};pcm.fill(600);
    assert(guest.submitVoice(pcm,now));
    bool heard=false;
    for(unsigned i=0;i<100&&!heard;++i){
        pump(1);
        while(auto frame=host.takeVoice()){
            if(frame->pcm==pcm)heard=true;
            scale::voice::wipePcm(frame->pcm);
        }
    }
    assert(heard);
    scale::voice::wipePcm(pcm);
    // Browser merge dedupes the same lobby observed twice and keeps the
    // lowest ping; name filtering accepts host names and lobby names.
    std::vector<DiscoveredHost> slow{target},fast{target},other{};
    slow[0].pingMs=42;fast[0].pingMs=12;
    DiscoveredHost fin=target;fin.lobby_id=std::string(32,'f');fin.lobby_name="Fin's World";
    fin.host_name="Fin";fin.address={0x7f000001,44444};fin.pingMs=20;other.push_back(fin);
    auto merged=mergeDiscovered({slow,fast,other},true);
    assert(merged.size()==2&&merged[0].pingMs==12&&merged[0].lobby_id==target.lobby_id);
    assert(filterLobbies(merged,"fin").size()==1&&filterLobbies(merged,"AXL").size()==1);
    assert(filterLobbies(merged,"zzz").empty());
    assert(signaling.unregisterLobby(host.lobbyId(),&error));
    assert(signaling.listLobbies("",0,&error).empty());
    host.close();guest.close();
    assert(!host.socketOpen()&&!guest.socketOpen());
    std::cout<<"PASS NAT hole-punch and broker: STUN mapped endpoints, name search Axl, candidate exchange, direct UDP co-op session and X25519 voice\n";
}
