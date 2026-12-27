#include "lobby-browser.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <fstream>
#include <random>
#include <sstream>
#ifdef _WIN32
#define SCALE_POPEN _popen
#define SCALE_PCLOSE _pclose
#else
#include <unistd.h>
#define SCALE_POPEN popen
#define SCALE_PCLOSE pclose
#endif
namespace scale::net {
namespace {
std::string lower(std::string_view text){
    std::string out;
    out.reserve(text.size());
    for(unsigned char c:text)out.push_back(char(c<128?std::tolower(c):c));
    return out;
}
std::string getEnv(const char* name){
    const char* value=std::getenv(name);
    return value?std::string(value):std::string{};
}
uint64_t randomNonce(){
    try{
        std::random_device r;
        const uint64_t n=(uint64_t(r())<<32)^uint64_t(r());
        if(n)return n;
    }catch(...){}
    return uint64_t(std::chrono::steady_clock::now().time_since_epoch().count())|uint64_t(1);
}
void absorb(DiscoveredHost& into,const DiscoveredHost& from){
    if(from.pingMs>=0&&(into.pingMs<=0||from.pingMs<into.pingMs)&&(into.address==from.address||from.pingMs<into.pingMs)){
        if(from.address.ip&&from.address.port)into.address=from.address;
        into.pingMs=from.pingMs;
    }
    if(into.lobby_name.empty()||into.lobby_name=="Lobby")into.lobby_name=from.lobby_name;
    if(into.host_name.empty()||into.host_name=="Host")into.host_name=from.host_name;
    if(into.lobby_id.empty())into.lobby_id=from.lobby_id;
    if(into.scale_mode.empty()||into.scale_mode=="coop")into.scale_mode=from.scale_mode;
    if(into.version.empty())into.version=from.version;
    if(from.players>into.players)into.players=from.players;
    if(from.maxPlayers>into.maxPlayers)into.maxPlayers=from.maxPlayers;
    if(from.maxPlayers<into.players)into.maxPlayers=into.players;
    into.listed=into.listed||from.listed;
    if(from.nonce)into.nonce=from.nonce;
}
}
std::vector<DiscoveredHost> mergeDiscovered(const std::vector<std::vector<DiscoveredHost>>& sources,bool listedOnly){
    std::vector<DiscoveredHost> out;
    for(const auto& source:sources){
        for(auto host:source){
            if(listedOnly&&!host.listed)continue;
            if(!host.address.ip||!host.address.port)continue;
            if(host.lobby_id.empty())host.lobby_id=formatAddress(host.address);
            auto existing=std::find_if(out.begin(),out.end(),[&](const DiscoveredHost& e){
                return e.lobby_id==host.lobby_id||(e.address.ip==host.address.ip&&e.address.port==host.address.port);
            });
            if(existing==out.end()){
                if(out.size()<128)out.push_back(std::move(host));
            }else absorb(*existing,host);
        }
    }
    std::sort(out.begin(),out.end(),[](const DiscoveredHost& a,const DiscoveredHost& b){
        if(a.pingMs!=b.pingMs)return a.pingMs<b.pingMs;
        const auto an=lower(a.lobby_name),bn=lower(b.lobby_name);
        if(an!=bn)return an<bn;
        return a.lobby_id<b.lobby_id;
    });
    return out;
}
std::vector<DiscoveredHost> filterLobbies(const std::vector<DiscoveredHost>& lobbies,std::string_view query){
    const auto needle=lower(query);
    if(needle.empty())return lobbies;
    std::vector<DiscoveredHost> out;
    for(const auto& lobby:lobbies){
        if(lower(lobby.lobby_name).find(needle)!=std::string::npos||
           lower(lobby.host_name).find(needle)!=std::string::npos)out.push_back(lobby);
    }
    return out;
}
std::vector<Address> parseTailscaleStatus(std::string_view statusJson,uint16_t port){
    std::vector<Address> out;
    if(!port)return out;
    std::size_t pos=0;
    while((pos=statusJson.find("TailscaleIPs",pos))!=std::string_view::npos){
        const auto open=statusJson.find('[',pos);
        if(open==std::string_view::npos)break;
        const auto close=statusJson.find(']',open);
        if(close==std::string_view::npos)break;
        const auto array=statusJson.substr(open+1,close-open-1);
        std::size_t at=0;
        while(at<array.size()){
            const auto q1=array.find('"',at);
            if(q1==std::string_view::npos)break;
            const auto q2=array.find('"',q1+1);
            if(q2==std::string_view::npos)break;
            std::string ip(array.substr(q1+1,q2-q1-1));
            at=q2+1;
            if(ip.find(':')!=std::string::npos)continue; // IPv6 not yet advertised
            if(auto parsed=parseAddress(ip+":"+std::to_string(port))){
                if(std::none_of(out.begin(),out.end(),[&](const Address& a){return a==*parsed;}))
                    out.push_back(*parsed);
                if(out.size()>=64)return out;
            }
        }
        pos=close+1;
    }
    return out;
}
std::string tailscaleStatusJson(){
    const auto inlineStatus=getEnv("SCALE_TAILSCALE_STATUS");
    if(!inlineStatus.empty())return inlineStatus;
    const auto file=getEnv("SCALE_TAILSCALE_STATUS_FILE");
    if(!file.empty()){
        std::ifstream in(file,std::ios::binary);
        if(in){
            std::string data;
            char buffer[4096];
            while(in&&data.size()<262144){in.read(buffer,sizeof(buffer));const auto got=in.gcount();if(got<=0)break;data.append(buffer,std::size_t(got));}
            if(data.size()<=262144)return data;
        }
        return {};
    }
    if(getEnv("SCALE_DISABLE_TAILSCALE")=="1")return {};
#ifdef _WIN32
    FILE* pipe=SCALE_POPEN("tailscale status --json 2>NUL","r");
#else
    FILE* pipe=SCALE_POPEN("tailscale status --json 2>/dev/null","r");
#endif
    if(!pipe)return {};
    std::string data;
    char buffer[4096];
    while(data.size()<262144){
        const auto got=std::fread(buffer,1,sizeof(buffer),pipe);
        if(!got)break;
        data.append(buffer,got);
    }
    SCALE_PCLOSE(pipe);
    return data.size()<=262144?data:std::string{};
}
void LobbyBrowser::configure(std::string brokerUrl){
    if(lower(brokerUrl)=="off")brokerUrl.clear();
    wan_.setBaseUrl(std::move(brokerUrl));
    wan_.setTimeoutMs(1000);
    wanDirty_=true;wanListedAt_=0;retryAt_=0;
}
void LobbyBrowser::setQuery(std::string query){
    for(auto& c:query)if(static_cast<unsigned char>(c)<32||static_cast<unsigned char>(c)>126)c=' ';
    if(query.size()>48)query.resize(48);
    if(query==query_)return;
    query_=std::move(query);
    wanDirty_=true;
}
std::vector<Address> LobbyBrowser::combineTargets(const std::vector<Address>& lanTargets,bool includeTailscale,uint64_t now) const{
    std::vector<Address> targets;
    auto add=[&](Address a){
        if(!a.ip||!a.port)return;
        if(std::none_of(targets.begin(),targets.end(),[&](const Address& x){return x==a;}))
            if(targets.size()<64)targets.push_back(a);
    };
    for(auto a:lanTargets)add(a);
    const auto extra=getEnv("SCALE_LOBBY_PEERS");
    std::size_t pos=0;
    while(pos<extra.size()&&targets.size()<64){
        const auto comma=extra.find(',',pos);
        const auto part=extra.substr(pos,comma==std::string::npos?std::string::npos:comma-pos);
        if(auto a=parseAddress(part))add(*a);
        if(comma==std::string::npos)break;
        pos=comma+1;
    }
    if(includeTailscale){
        if(!tailscaleLoaded_||now<tailscaleCacheAt_||now>=tailscaleCacheAt_+10000){
            tailscaleCache_=tailscaleStatusJson();
            tailscaleCacheAt_=now+10000;
            tailscaleLoaded_=true;
        }
        for(auto a:parseTailscaleStatus(tailscaleCache_,34567))add(a);
    }
    return targets;
}
bool LobbyBrowser::refresh(uint64_t now,const std::vector<Address>& lanTargets,bool includeTailscale){
    const auto targets=combineTargets(lanTargets,includeTailscale,now);
    if(!targets.empty()){
        if(!scanner_){
            scanner_=std::make_unique<Session>();
            nonce_=randomNonce();
            startedAt_=now;
            if(!scanner_->discover(targets.front(),nonce_,now)){
                error_="browser discovery socket could not open";
                scanner_.reset();
                return false;
            }
            probed_.clear();probed_.push_back(targets.front());
        }
        if(lastProbeAt_==0||now>=lastProbeAt_+500){
            lastProbeAt_=now;
            for(const auto& target:targets){
                if(std::find(probed_.begin(),probed_.end(),target)==probed_.end()){
                    if(scanner_->probe(target,nonce_,now))probed_.push_back(target);
                }else{
                    scanner_->probe(target,nonce_,now);
                }
            }
        }
        scanner_->pumpDiscovery(now);
    }
    return true;
}
void LobbyBrowser::pump(uint64_t now){
    if(scanner_)scanner_->pumpDiscovery(now);
}
bool LobbyBrowser::refreshWan(uint64_t now,std::string* error){
    if(!wan_.configured()){
        wanLobbies_.clear();
        wanListedAt_=0;
        if(error)error->clear();
        return false;
    }
    if(now<retryAt_){
        if(error)*error=error_;
        return false;
    }
    const auto before=std::chrono::steady_clock::now();
    std::string failure;
    auto list=wan_.listLobbies(query_,0,&failure);
    const auto after=std::chrono::steady_clock::now();
    wanPingMs_=std::chrono::duration<double,std::milli>(after-before).count();
    for(auto& host:list)host.pingMs=wanPingMs_;
    if(!failure.empty()&&list.empty()){
        error_=failure;
        if(error)*error=failure;
        retryAt_=now+5000;
        return false;
    }
    wanLobbies_=std::move(list);
    lastWanAt_=now;wanListedAt_=1;wanDirty_=false;error_.clear();
    if(error)error->clear();
    return true;
}
std::vector<DiscoveredHost> LobbyBrowser::allResults() const{
    std::vector<DiscoveredHost> lan;
    if(scanner_)lan=scanner_->discovered();
    const auto merged=mergeDiscovered({lan,wanLobbies_},true);
    return merged;
}
std::vector<DiscoveredHost> LobbyBrowser::results() const{
    return filterLobbies(allResults(),query_);
}
}
