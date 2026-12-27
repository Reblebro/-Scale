#include "net-lobby.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
namespace scale::net {
namespace {
enum class Msg:uint8_t{Discover=1,Offer=2,Hello=3,Welcome=4,Punch=5};
constexpr unsigned Size=32;
constexpr unsigned OfferHeader=40;
struct Hello{
    Msg type=Msg::Discover;uint64_t nonce=0,token=0,session=0;uint8_t slot=0;
    bool listed=true;uint8_t players=0,maxPlayers=4;
    std::string lobby_id,lobby_name,host_name,scale_mode,version;
    bool punchReply=false;
    Hello(Msg t=Msg::Discover,uint64_t n=0,uint64_t k=0,uint64_t s=0,uint8_t sl=0)
        :type(t),nonce(n),token(k),session(s),slot(sl){}
};
void append(Bytes& b,uint64_t n){for(int i=7;i>=0;--i)b.push_back(uint8_t(n>>(i*8)));}
uint64_t read(const Bytes& b,unsigned off){uint64_t n=0;for(unsigned i=0;i<8;++i)n=(n<<8)|b[off+i];return n;}
std::string cleanText(std::string_view text,std::size_t limit){
    std::string out;out.reserve(std::min(text.size(),limit));
    for(unsigned char c:text){
        if(c<32||c>126)continue;
        if(out.size()>=limit)break;
        out.push_back(char(c));
    }
    while(!out.empty()&&out.front()==' ')out.erase(out.begin());
    while(!out.empty()&&out.back()==' ')out.pop_back();
    return out;
}
Bytes pack(const Hello& h){
    Bytes b{'S','C','J',1,uint8_t(h.type),h.slot,0,0};append(b,h.nonce);append(b,h.token);append(b,h.session);return b;
}
Bytes packPunch(uint64_t nonce,bool reply){
    Hello h{Msg::Punch,nonce,0,0,0};
    auto b=pack(h);
    b[6]=reply?1:0;
    return b;
}
Bytes packOffer(const Hello& h,const LobbyInfo& info){
    auto b=pack(h);
    const auto id=cleanText(info.lobby_id,32),name=cleanText(info.lobby_name,40),host=cleanText(info.host_name,24);
    const auto mode=cleanText(info.scale_mode,16),ver=cleanText(info.version,16);
    b.push_back(info.listed?1:0);b.push_back(h.players);b.push_back(std::clamp<uint8_t>(info.max_players,1,4));
    b.push_back(uint8_t(id.size()));b.push_back(uint8_t(name.size()));b.push_back(uint8_t(host.size()));
    b.push_back(uint8_t(mode.size()));b.push_back(uint8_t(ver.size()));
    b.insert(b.end(),id.begin(),id.end());b.insert(b.end(),name.begin(),name.end());b.insert(b.end(),host.begin(),host.end());
    b.insert(b.end(),mode.begin(),mode.end());b.insert(b.end(),ver.begin(),ver.end());
    return b;
}
std::optional<Hello> unpack(const Bytes& b){
    if(b.size()<Size||b[0]!='S'||b[1]!='C'||b[2]!='J'||b[3]!=1||b[4]<1||b[4]>5||b[6]>1||b[7]||b[5]>4)return {};
    Hello h{Msg(b[4]),read(b,8),read(b,16),read(b,24),b[5]};
    h.punchReply=b[6]!=0;
    if(h.type!=Msg::Punch&&h.punchReply)return {};
    if(!h.nonce)return {};
    if(h.type!=Msg::Offer&&b.size()!=Size)return {};
    if((h.type==Msg::Discover||h.type==Msg::Punch)&&(h.slot||h.token||h.session))return {};
    if(h.type==Msg::Offer&&(!h.slot||h.token||h.session))return {};
    if(h.type==Msg::Hello&&(h.slot||h.session))return {};
    if(h.type==Msg::Welcome&&(!h.slot||h.slot>3||!h.token||!h.session))return {};
    if(h.type==Msg::Offer&&b.size()>Size){
        if(b.size()<OfferHeader)return {};
        if(b[32]>1)return {};
        h.listed=b[32]!=0;h.players=b[33];h.maxPlayers=std::clamp<uint8_t>(b[34],1,4);
        std::array<unsigned,5> lens{b[35],b[36],b[37],b[38],b[39]};
        std::size_t total=OfferHeader;
        for(auto n:lens){
            if(n>64)return {};
            total+=n;
        }
        if(total!=b.size())return {};
        std::size_t at=OfferHeader;
        auto take=[&](unsigned n){
            std::string s(reinterpret_cast<const char*>(b.data()+at),n);
            for(unsigned char c:s)if(c<32||c>126)return std::string{};
            at+=n;return s;
        };
        h.lobby_id=take(lens[0]);h.lobby_name=take(lens[1]);h.host_name=take(lens[2]);
        h.scale_mode=take(lens[3]);h.version=take(lens[4]);
    }
    return h;
}
uint64_t randomSession(){
    // Session identifiers resist accidental collisions; no claim of encrypted
    // or authenticated transport. Fail closed if entropy acquisition fails.
    try{
        std::random_device r;
        uint64_t n=(uint64_t(r())<<32)^uint64_t(r());
        return n;
    }catch(...){return 0;}
}
std::string randomId(){
    auto a=randomSession(),b=randomSession();
    if(!a&&!b){a=uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());b=0x9e3779b97f4a7c15ULL;}
    char text[33];std::snprintf(text,sizeof(text),"%016llx%016llx",
        static_cast<unsigned long long>(a),static_cast<unsigned long long>(b));
    return text;
}
uint16_t read16(std::span<const uint8_t> b,unsigned off){return uint16_t((uint16_t(b[off])<<8)|b[off+1]);}
bool parseStunResponse(std::span<const uint8_t> b,const std::array<uint8_t,12>& tx,Address& mapped){
    if(b.size()<20||b.size()>600||read16(b,0)!=0x0101)return false;
    const auto length=read16(b,2);
    if((length%4)!=0||std::size_t(20+length)!=b.size())return false;
    if(b[4]!=0x21||b[5]!=0x12||b[6]!=0xA4||b[7]!=0x42)return false;
    if(!std::equal(tx.begin(),tx.end(),b.begin()+8))return false;
    std::size_t pos=20;
    while(pos+4<=b.size()){
        const auto type=read16(b,unsigned(pos)),len=read16(b,unsigned(pos+2));
        pos+=4;const auto padded=(std::size_t(len)+3)&~std::size_t(3);
        if(pos+padded>b.size())return false;
        if((type==0x0020||type==0x0001)&&len>=8&&b[pos]==0&&b[pos+1]==1){
            const bool xorAddress=type==0x0020;
            uint16_t port=read16(b,unsigned(pos+2));
            if(xorAddress)port=uint16_t(port^0x2112);
            std::array<uint8_t,4> ip{b[pos+4],b[pos+5],b[pos+6],b[pos+7]};
            if(xorAddress){ip[0]^=0x21;ip[1]^=0x12;ip[2]^=0xA4;ip[3]^=0x42;}
            const uint32_t hostIp=(uint32_t(ip[0])<<24)|(uint32_t(ip[1])<<16)|(uint32_t(ip[2])<<8)|ip[3];
            if(port&&hostIp){mapped=Address{hostIp,port};return true;}
        }
        pos+=padded;
    }
    return false;
}
}
void Lobby::setInfo(LobbyInfo info){
    info.lobby_id=cleanText(info.lobby_id,32);
    info.lobby_name=cleanText(info.lobby_name,40);
    info.host_name=cleanText(info.host_name,24);
    info.scale_mode=cleanText(info.scale_mode,16);
    info.version=cleanText(info.version,16);
    if(info.lobby_name.empty())info.lobby_name="Lobby";
    if(info.host_name.empty())info.host_name="Host";
    if(info.scale_mode.empty())info.scale_mode="coop";
    if(info.version.empty())info.version="0.8.28";
    info.max_players=std::clamp<uint8_t>(info.max_players,1,4);
    info.player_count=std::clamp<uint8_t>(info.player_count,1,info.max_players);
    info_=std::move(info);
}
LobbyInfo Lobby::info() const{
    auto result=info_;
    if(state_==LobbyState::Hosting)result.player_count=std::clamp<uint8_t>(uint8_t(std::min<std::size_t>(4,1+links_.size())),1,result.max_players);
    return result;
}
bool Lobby::host(Address bind,uint64_t invite,bool lan,bool directOpen){
    if(state_!=LobbyState::Offline||!invite||socket_.active()||!socket_.open(bind,lan))return false;
    if(info_.lobby_id.empty())info_.lobby_id=randomId();
    if(info_.lobby_name.empty())info_.lobby_name="Lobby";
    if(info_.host_name.empty())info_.host_name="Host";
    if(info_.scale_mode.empty())info_.scale_mode="coop";
    if(info_.version.empty())info_.version="0.8.28";
    info_.max_players=std::clamp<uint8_t>(info_.max_players,1,4);
    info_.player_count=1;
    invitation_=invite;lan_=lan;openJoin_=directOpen;state_=LobbyState::Hosting;return true;
}
bool Lobby::prepare(Address bind){
    if(state_!=LobbyState::Offline||socket_.active())return false;
    return socket_.open(bind,false);
}
bool Lobby::join(Address bind,Invite invite,uint64_t nonce,uint64_t now){
    if(state_!=LobbyState::Offline||!invite.address.ip||!invite.address.port||!nonce)return false;
    if(!socket_.active()){
        if(!socket_.open(bind))return false;
    }else if(bind.ip||bind.port){
        const auto local=socket_.local();
        if(!local||local->ip!=bind.ip||(bind.port&&local->port!=bind.port))return false;
    }
    host_=invite.address;invitation_=invite.token;nonce_=nonce;started_=now;
    state_=LobbyState::Joining;return true;
}
void Lobby::sendProbe(Probe& p){
    if(!socket_.active())return;
    socket_.send(p.target,pack({Msg::Discover,p.nonce,0,0,0}));
}
bool Lobby::discover(Address bind,Address target,uint64_t nonce,uint64_t now){
    if(state_!=LobbyState::Offline||!nonce||!target.port)return false;
    if(!socket_.active()&&!socket_.open(bind,true))return false;
    discoveryNonce_=nonce;discoverySentAt_=now;discovered_.clear();probes_.clear();
    Probe probe{target,nonce,now,now+500,now+8000,1};
    probes_.push_back(probe);sendProbe(probes_.back());
    return true;
}
bool Lobby::probe(Address target,uint64_t nonce,uint64_t now){
    if(state_!=LobbyState::Offline||!target.ip||!target.port||!nonce)return false;
    if(!socket_.active()&&!socket_.open({0,0},true))return false;
    if(probes_.size()>=64)return false;
    for(auto& p:probes_){
        if(p.target==target&&p.nonce==nonce){
            p.sentAt=now;p.nextAt=now+500;p.expires=now+8000;p.tries=1;
            sendProbe(p);return true;
        }
    }
    probes_.push_back({target,nonce,now,now+500,now+8000,1});
    sendProbe(probes_.back());
    return true;
}
bool Lobby::joinDiscovered(Address remote,uint64_t now){
    if(state_!=LobbyState::Offline||!socket_.active()||!discoveryNonce_||
        std::none_of(discovered_.begin(),discovered_.end(),[&](const auto& d){return d.address==remote;}))return false;
    host_=remote;nonce_=discoveryNonce_;invitation_=0;started_=now;helloSent_=false;
    state_=LobbyState::Joining;return true;
}
bool Lobby::punch(Address remote,uint64_t nonce){
    if(!socket_.active()||!remote.ip||!remote.port||!nonce)return false;
    return socket_.send(remote,packPunch(nonce,false));
}
bool Lobby::armPunch(Address remote,uint64_t nonce,uint64_t now,uint64_t durationMs){
    if(!socket_.active()||!remote.ip||!remote.port||!nonce||!durationMs)return false;
    punchRemote_=remote;punchNonce_=nonce;punchAt_=now;punchExpires_=now+durationMs;punchTries_=1;
    return socket_.send(remote,packPunch(nonce,false));
}
void Lobby::sendPunch(bool reply){
    if(!socket_.active()||!punchRemote_.ip||!punchRemote_.port||!punchNonce_)return;
    socket_.send(punchRemote_,packPunch(punchNonce_,reply));
}
bool Lobby::stun(Address server,uint64_t now){
    if(!socket_.active()||!server.ip||!server.port)return false;
    try{
        std::random_device r;
        for(auto& b:stunTx_)b=uint8_t(r());
    }catch(...){return false;}
    stunServer_=server;stunAt_=now;stunTries_=1;stunActive_=true;sendStun();return true;
}
void Lobby::sendStun(){
    Bytes b(20,0);
    b[0]=0x00;b[1]=0x01;b[2]=0x00;b[3]=0x00;
    b[4]=0x21;b[5]=0x12;b[6]=0xA4;b[7]=0x42;
    std::copy(stunTx_.begin(),stunTx_.end(),b.begin()+8);
    socket_.send(stunServer_,b);
}
bool Lobby::acceptStun(const Datagram& d,uint64_t){
    if(!stunActive_||d.bytes.size()<20||read16(d.bytes,0)!=0x0101)return false;
    Address mapped{};
    if(!parseStunResponse(d.bytes,stunTx_,mapped))return false;
    mapped_=mapped;stunActive_=false;stunTries_=0;
    return true;
}
void Lobby::close(){
    socket_.close();links_.clear();discovered_.clear();offered_.clear();probes_.clear();state_=LobbyState::Offline;
    lan_=openJoin_=browserOpen_=helloSent_=false;invitation_=nonce_=started_=helloAt_=discoveryNonce_=discoverySentAt_=0;host_={};ownSlot_=0;
    info_=LobbyInfo{};mapped_.reset();stunActive_=false;stunTries_=0;stunAt_=0;stunServer_={};stunTx_={};
    cancelPunch();punchRemote_={};punchRepliesThisPump_=0;
}
void Lobby::handshake(const Datagram& d,uint64_t now){
    auto h=unpack(d.bytes);if(!h)return;
    if(h->type==Msg::Punch){
        if(state_==LobbyState::Offline||h->punchReply)return;
        if(punchRepliesThisPump_>=64)return;
        ++punchRepliesThisPump_;
        socket_.send(d.source,packPunch(h->nonce,true));
        return;
    }
    if(state_==LobbyState::Hosting){
        if(h->type==Msg::Discover&&lan_){
            // Remember the discovery nonce briefly so only a client that
            // received this LAN/WAN offer can use tokenless admission. The
            // browser may scan on one socket and join from a fresh session
            // socket, so the unguessable nonce (not only the source port) is
            // the admission capability.
            std::erase_if(offered_,[&](const auto& o){return o.expires<=now;});
            std::erase_if(offered_,[&](const auto& o){return o.endpoint==d.source;});
            if(offered_.size()>=64)return;
            offered_.push_back({d.source,h->nonce,now+15000});
            Hello offer{Msg::Offer,h->nonce,0,0,uint8_t(links_.size()+1)};
            offer.players=uint8_t(std::min<std::size_t>(4,1+links_.size()));
            socket_.send(d.source,packOffer(offer,info_));
            return;
        }
        if(h->type!=Msg::Hello)return;
        const bool fromOffer=lan_&&!h->token&&std::any_of(offered_.begin(),offered_.end(),[&](const auto& o){
            return o.nonce==h->nonce&&o.expires>now;
        });
        // Previously admitted peers can retry their exact hello if welcome was lost.
        const bool admitted=std::any_of(links_.begin(),links_.end(),[&](const auto& l){return l->endpoint==d.source&&l->nonce==h->nonce;});
        if(!openJoin_&&h->token!=invitation_&&!fromOffer&&!admitted&&
           !(browserOpen_&&info_.listed))return;
        // Duplicate hellos are idempotent. Never allow another remote endpoint
        // to steal the same peer's slot or replace its sequence state.
        for(auto& link:links_){
            if(link->endpoint==d.source){
                if(link->nonce==h->nonce)socket_.send(d.source,pack({Msg::Welcome,h->nonce,invitation_,link->session,uint8_t(link->slot)}));
                return;
            }
        }
        if(links_.size()>=3)return;
        unsigned slot=1;while(std::any_of(links_.begin(),links_.end(),[&](const auto& l){return l->slot==slot;}))++slot;
        uint64_t session=randomSession();if(!session)return;
        auto link=std::make_unique<Link>(d.source,h->nonce,session,slot);
        link->peer.ingest(encode({Channel::Control,Kind::Keepalive,session,0,{}}),now);
        links_.push_back(std::move(link));
        socket_.send(d.source,pack({Msg::Welcome,h->nonce,invitation_,session,uint8_t(slot)}));
    }else if(state_==LobbyState::Joining&&h->type==Msg::Welcome&&d.source==host_&&h->nonce==nonce_&&(!invitation_||invitation_==h->token)){
        auto link=std::make_unique<Link>(host_,nonce_,h->session,0);
        link->peer.ingest(encode({Channel::Control,Kind::Keepalive,h->session,0,{}}),now);
        links_.push_back(std::move(link));ownSlot_=h->slot;invitation_=h->token;state_=LobbyState::Connected;
        cancelPunch();
    }else if(state_==LobbyState::Offline&&h->type==Msg::Offer){
        auto probe=std::find_if(probes_.begin(),probes_.end(),[&](const auto& p){return p.nonce==h->nonce;});
        if(probe==probes_.end())return;
        const double ping=(probe->sentAt<=now)?double(now-probe->sentAt):0.;
        auto existing=std::find_if(discovered_.begin(),discovered_.end(),[&](const auto& x){return x.address==d.source;});
        if(existing!=discovered_.end()){
            existing->players=h->players;existing->maxPlayers=h->maxPlayers;
            existing->lobby_id=h->lobby_id;existing->lobby_name=h->lobby_name;existing->host_name=h->host_name;
            existing->scale_mode=h->scale_mode;existing->version=h->version;existing->listed=h->listed;
            existing->pingMs=ping;existing->nonce=h->nonce;
        }else if(discovered_.size()<64){
            discovered_.push_back({d.source,h->players,h->maxPlayers,h->lobby_id,h->lobby_name,h->host_name,
                h->scale_mode,h->version,h->listed,ping,h->nonce});
        }
    }
}
void Lobby::pump(uint64_t now){
    if(!socket_.active())return;
    punchRepliesThisPump_=0;
    if(stunActive_){
        if(now>=stunAt_&&now-stunAt_>=300){
            if(stunTries_<5){sendStun();stunAt_=now;++stunTries_;}
            else {stunActive_=false;stunTries_=0;}
        }
    }
    if(state_==LobbyState::Offline){
        std::erase_if(probes_,[&](const auto& p){return p.expires<=now;});
        for(auto& p:probes_){
            if(p.tries<4&&now>=p.nextAt&&now<p.expires){
                sendProbe(p);++p.tries;p.nextAt=now+500;
            }
        }
    }
    if(state_==LobbyState::Hosting||state_==LobbyState::Joining){
        if(punchNonce_&&punchExpires_){
            if(now>=punchExpires_||punchTries_>=64)cancelPunch();
            else if(now>=punchAt_&&now-punchAt_>=120){
                sendPunch();punchAt_=now;++punchTries_;
            }
        }
    }
    if(state_==LobbyState::Joining){
        if(now>=started_&&now-started_>=PeerTimeoutMs){close();state_=LobbyState::Disconnected;return;}
        if(!helloSent_||(now>=helloAt_&&now-helloAt_>=250)){
            socket_.send(host_,pack({Msg::Hello,nonce_,invitation_,0,0}));helloAt_=now;helloSent_=true;
        }
    }
    // Per-frame receive work is bounded even on a hostile or flooded LAN.
    for(unsigned count=0;count<256;++count){
        auto d=socket_.receive();if(!d)break;
        if(acceptStun(*d,now))continue;
        if(d->bytes.size()>=3&&d->bytes[0]=='S'&&d->bytes[1]=='C'&&d->bytes[2]=='J'){handshake(*d,now);continue;}
        for(auto& link:links_)if(link->endpoint==d->source){link->peer.ingest(d->bytes,now);break;}
    }
    for(auto& link:links_){
        link->peer.tick(now);
        while(auto bytes=link->peer.takeWire())socket_.send(link->endpoint,*bytes);
    }
    std::erase_if(links_,[&](const auto& link){return link->peer.expired(now);});
    if(state_==LobbyState::Connected&&links_.empty()){close();state_=LobbyState::Disconnected;}
}
bool Lobby::queue(unsigned slot,Channel channel,std::span<const uint8_t> bytes,uint64_t now){
    for(auto& l:links_)if(l->slot==slot)return l->peer.queue(channel,bytes,now);
    return false;
}
std::optional<Packet> Lobby::take(unsigned slot){for(auto& l:links_)if(l->slot==slot)return l->peer.takeMessage();return {};}
std::vector<unsigned> Lobby::slots() const {std::vector<unsigned> r;for(const auto& l:links_)r.push_back(l->slot);return r;}
uint64_t Lobby::identity(unsigned slot) const{for(const auto& link:links_)if(link->slot==slot)return link->session;return 0;}
const Metrics* Lobby::metrics(unsigned slot) const{for(const auto& l:links_)if(l->slot==slot)return &l->peer.metrics();return nullptr;}
}
