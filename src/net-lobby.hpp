#pragma once
#include "discord-presence.hpp"
#include <array>
#include <memory>
#include <optional>
#include <string>
namespace scale::net {
enum class LobbyState { Offline, Hosting, Joining, Connected, Disconnected };
// Registration metadata shared by LAN offers and the WAN lobby broker.
// Exactly these snake_case fields are sent to the signaling service.
struct LobbyInfo {
    std::string lobby_id;
    std::string lobby_name;
    std::string host_name;
    std::string scale_mode="coop";
    std::string version="0.8.28";
    uint8_t player_count=1;
    uint8_t max_players=4;
    bool listed=true;
    uint64_t last_heartbeat=0;
};
struct DiscoveredHost {
    Address address;
    uint8_t players=0;
    uint8_t maxPlayers=4;
    std::string lobby_id;
    std::string lobby_name;
    std::string host_name;
    std::string scale_mode="coop";
    std::string version;
    bool listed=true;
    double pingMs=0;
    // SCJ discovery nonce from the Offer reply. It lets the browser scan on
    // one socket and hand the tokenless LAN/Tailscale admission to a fresh
    // session socket without exposing an IP:port to the player.
    uint64_t nonce=0;
};
class Lobby {
    struct Link {
        Address endpoint;
        uint64_t nonce, session;
        unsigned slot;
        Peer peer;
        Link(Address e,uint64_t n,uint64_t s,unsigned i):endpoint(e),nonce(n),session(s),slot(i),peer(s){}
    };
    struct Offer {Address endpoint; uint64_t nonce, expires;};
    struct Probe {Address target; uint64_t nonce=0,sentAt=0,nextAt=0,expires=0; unsigned tries=0;};
    UdpSocket socket_;
    LobbyState state_=LobbyState::Offline;
    bool lan_=false, openJoin_=false, browserOpen_=false;
    uint64_t invitation_=0, nonce_=0, started_=0, helloAt_=0;
    Address host_{};
    unsigned ownSlot_=0;
    bool helloSent_=false;
    std::vector<std::unique_ptr<Link>> links_;
    std::vector<DiscoveredHost> discovered_;
    std::vector<Offer> offered_;
    std::vector<Probe> probes_;
    uint64_t discoveryNonce_=0, discoverySentAt_=0;
    LobbyInfo info_{};
    std::optional<Address> mapped_;
    bool stunActive_=false;
    unsigned stunTries_=0;
    uint64_t stunAt_=0;
    Address stunServer_{};
    std::array<uint8_t,12> stunTx_{};
    Address punchRemote_{};
    uint64_t punchNonce_=0,punchAt_=0,punchExpires_=0;
    unsigned punchTries_=0,punchRepliesThisPump_=0;
    void handshake(const Datagram&,uint64_t);
    bool acceptStun(const Datagram&,uint64_t);
    void sendStun();
    void sendProbe(Probe&);
    void sendPunch(bool reply=false);
public:
    Lobby()=default;
    ~Lobby(){close();}
    Lobby(const Lobby&)=delete; Lobby& operator=(const Lobby&)=delete;
    // Explicit opt-in identity for LAN/WAN discovery and lobby registration.
    // Field limits are enforced so hostile or accidental input cannot grow
    // discovery datagrams without bound.
    void setInfo(LobbyInfo info);
    LobbyInfo info() const;
    // Direct IP admission is deliberately opted in separately from token invites.
    bool host(Address bind,uint64_t invitation,bool lan,bool directOpen);
    // Listed browser lobbies may be joined by lobby_id without an invite token.
    // Unlisted lobbies still require the private sc1 invite token.
    void allowBrowserJoin(bool allow){browserOpen_=allow;}
    // Open the game UDP socket without entering a session. Used only by the
    // explicit STUN/hole-punch flow before joining on the same mapped port.
    bool prepare(Address bind);
    bool join(Address bind,Invite invite,uint64_t nonce,uint64_t now);
    bool discover(Address bind,Address broadcast,uint64_t nonce,uint64_t now=0);
    // Probe one more LAN/Tailscale/broker candidate on the existing browser
    // discovery socket without discarding other results.
    bool probe(Address target,uint64_t nonce,uint64_t now=0);
    bool joinDiscovered(Address host,uint64_t now);
    // Optional manual simultaneous punch to an already exchanged peer endpoint.
    // No public rendezvous service or automatic NAT traversal is implied by
    // the Lobby class itself; the browser/signaling layer coordinates it.
    bool punch(Address remote,uint64_t nonce);
    // Coordinated hole punching: retransmit a bounded SCJ Punch request while
    // the peer/broker exchange completes. Replies are rate-limited.
    bool armPunch(Address remote,uint64_t nonce,uint64_t now,uint64_t durationMs=8000);
    void cancelPunch(){punchNonce_=0;punchAt_=0;punchExpires_=0;punchTries_=0;}
    bool punchActive()const{return punchNonce_!=0&&punchExpires_!=0;}
    // RFC 5389 Binding Request on the existing game UDP socket. Only sends
    // when a socket was already explicitly opened by host/prepare/join.
    bool stun(Address server,uint64_t now);
    bool stunPending()const{return stunActive_;}
    std::optional<Address> mappedAddress()const{return mapped_;}
    void cancelStun(){stunActive_=false;stunTries_=0;}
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
