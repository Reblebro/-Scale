#pragma once
#include "discord-presence.hpp"
#include <memory>
namespace scale::net {
enum class LobbyState { Offline, Hosting, Joining, Connected, Disconnected };
struct DiscoveredHost { Address address; uint8_t players; };
class Lobby {
    struct Link {
        Address endpoint;
        uint64_t nonce, session;
        unsigned slot;
        Peer peer;
        Link(Address e,uint64_t n,uint64_t s,unsigned i):endpoint(e),nonce(n),session(s),slot(i),peer(s){}
    };
    UdpSocket socket_;
    LobbyState state_=LobbyState::Offline;
    bool lan_=false, openJoin_=false;
    uint64_t invitation_=0, nonce_=0, started_=0, helloAt_=0;
    Address host_{};
    unsigned ownSlot_=0;
    bool helloSent_=false;
    std::vector<std::unique_ptr<Link>> links_;
    std::vector<DiscoveredHost> discovered_;
    struct Offer {Address endpoint; uint64_t nonce, expires;};
    std::vector<Offer> offered_;
    uint64_t discoveryNonce_=0;
    void handshake(const Datagram&,uint64_t);
public:
    Lobby()=default;
    ~Lobby(){close();}
    Lobby(const Lobby&)=delete; Lobby& operator=(const Lobby&)=delete;
    // Direct IP admission is deliberately opted in separately from token invites.
    bool host(Address bind,uint64_t invitation,bool lan,bool directOpen);
    bool join(Address bind,Invite invite,uint64_t nonce,uint64_t now);
    bool discover(Address bind,Address broadcast,uint64_t nonce);
    bool joinDiscovered(Address host,uint64_t now);
    // Optional manual simultaneous punch to an already exchanged peer endpoint.
    // No public rendezvous service or automatic NAT traversal is implied.
    bool punch(Address remote,uint64_t nonce);
    void close();
    void pump(uint64_t now);
    bool queue(unsigned slot,Channel,std::span<const uint8_t>,uint64_t now);
    std::optional<Packet> take(unsigned slot);
    std::optional<Address> local() const{return socket_.local();}
    LobbyState state() const{return state_;}
    unsigned ownSlot() const{return ownSlot_;}
    uint64_t invitation() const{return invitation_;}
    std::vector<unsigned> slots() const;
    const std::vector<DiscoveredHost>& discovered() const{return discovered_;}
    const Metrics* metrics(unsigned slot) const;
    uint64_t identity(unsigned slot) const;
};
}
