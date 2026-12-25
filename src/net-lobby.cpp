#include "net-lobby.hpp"
#include <algorithm>
#include <random>
namespace scale::net {
namespace {
enum class Msg:uint8_t{Discover=1,Offer=2,Hello=3,Welcome=4,Punch=5};
constexpr unsigned Size=32;
struct Hello{Msg type;uint64_t nonce,token,session;uint8_t slot;};
void append(Bytes& b,uint64_t n){for(int i=7;i>=0;--i)b.push_back(uint8_t(n>>(i*8)));}
uint64_t read(const Bytes& b,unsigned off){uint64_t n=0;for(unsigned i=0;i<8;++i)n=(n<<8)|b[off+i];return n;}
Bytes pack(Hello h){
    Bytes b{'S','C','J',1,uint8_t(h.type),h.slot,0,0};append(b,h.nonce);append(b,h.token);append(b,h.session);return b;
}
std::optional<Hello> unpack(const Bytes& b){
    if(b.size()!=Size||b[0]!='S'||b[1]!='C'||b[2]!='J'||b[3]!=1||b[4]<1||b[4]>5||b[6]||b[7]||b[5]>4)return {};
    Hello h{Msg(b[4]),read(b,8),read(b,16),read(b,24),b[5]};
    if(!h.nonce)return {};
    if((h.type==Msg::Discover||h.type==Msg::Punch)&&(h.slot||h.token||h.session))return {};
    if(h.type==Msg::Offer&&(!h.slot||h.token||h.session))return {};
    if(h.type==Msg::Hello&&(h.slot||h.session))return {};
    if(h.type==Msg::Welcome&&(!h.slot||h.slot>3||!h.token||!h.session))return {};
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
}
bool Lobby::host(Address bind,uint64_t invite,bool lan,bool directOpen){
    if(state_!=LobbyState::Offline||!invite||!socket_.open(bind,lan))return false;
    invitation_=invite;lan_=lan;openJoin_=directOpen;state_=LobbyState::Hosting;return true;
}
bool Lobby::join(Address bind,Invite invite,uint64_t nonce,uint64_t now){
    if(state_!=LobbyState::Offline||!invite.address.ip||!invite.address.port||!nonce)return false;
    if(socket_.active())socket_.close();
    if(!socket_.open(bind))return false;
    host_=invite.address;invitation_=invite.token;nonce_=nonce;started_=now;
    state_=LobbyState::Joining;return true;
}
bool Lobby::discover(Address bind,Address target,uint64_t nonce){
    if(state_!=LobbyState::Offline||!nonce||!target.port)return false;
    if(!socket_.active()&&!socket_.open(bind,true))return false;
    discoveryNonce_=nonce;discovered_.clear();
    return socket_.send(target,pack({Msg::Discover,nonce,0,0,0}));
}
bool Lobby::joinDiscovered(Address remote,uint64_t now){
    if(state_!=LobbyState::Offline||!socket_.active()||!discoveryNonce_||
        std::none_of(discovered_.begin(),discovered_.end(),[&](const auto& d){return d.address==remote;}))return false;
    host_=remote;nonce_=discoveryNonce_;invitation_=0;started_=now;helloSent_=false;
    state_=LobbyState::Joining;return true;
}
bool Lobby::punch(Address remote,uint64_t nonce){
    if((state_!=LobbyState::Hosting&&state_!=LobbyState::Joining)||!remote.ip||!remote.port||!nonce)return false;
    return socket_.send(remote,pack({Msg::Punch,nonce,0,0,0}));
}
void Lobby::close(){
    socket_.close();links_.clear();discovered_.clear();offered_.clear();state_=LobbyState::Offline;
    lan_=openJoin_=helloSent_=false;invitation_=nonce_=started_=helloAt_=discoveryNonce_=0;host_={};ownSlot_=0;
}
void Lobby::handshake(const Datagram& d,uint64_t now){
    auto h=unpack(d.bytes);if(!h)return;
    if(state_==LobbyState::Hosting){
        if(h->type==Msg::Discover&&lan_){
            // Remember the discovery endpoint briefly so only the client that
            // received this LAN offer can use tokenless admission.
            std::erase_if(offered_,[&](const auto& o){return o.expires<=now||o.endpoint==d.source;});
            if(offered_.size()>=64)return;
            offered_.push_back({d.source,h->nonce,now+15000});
            socket_.send(d.source,pack({Msg::Offer,h->nonce,0,0,uint8_t(links_.size()+1)}));
            return;
        }
        if(h->type!=Msg::Hello)return;
        const bool fromOffer=lan_&&!h->token&&std::any_of(offered_.begin(),offered_.end(),[&](const auto& o){
            return o.endpoint==d.source&&o.nonce==h->nonce&&o.expires>now;
        });
        // Previously admitted peers can retry their exact hello if welcome was lost.
        const bool admitted=std::any_of(links_.begin(),links_.end(),[&](const auto& l){return l->endpoint==d.source&&l->nonce==h->nonce;});
        if(!openJoin_&&h->token!=invitation_&&!fromOffer&&!admitted)return;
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
    }else if(state_==LobbyState::Offline&&h->type==Msg::Offer&&h->nonce==discoveryNonce_&&discovered_.size()<64){
        if(std::none_of(discovered_.begin(),discovered_.end(),[&](const auto& x){return x.address==d.source;}))
            discovered_.push_back({d.source,h->slot});
    }
}
void Lobby::pump(uint64_t now){
    if(!socket_.active())return;
    if(state_==LobbyState::Joining){
        if(now>=started_&&now-started_>=PeerTimeoutMs){close();state_=LobbyState::Disconnected;return;}
        if(!helloSent_||(now>=helloAt_&&now-helloAt_>=250)){
            socket_.send(host_,pack({Msg::Hello,nonce_,invitation_,0,0}));helloAt_=now;helloSent_=true;
        }
    }
    // Per-frame receive work is bounded even on a hostile or flooded LAN.
    for(unsigned count=0;count<256;++count){
        auto d=socket_.receive();if(!d)break;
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
