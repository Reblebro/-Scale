#pragma once
// Co-op transport: no socket operation or network initialization by default.
// Wire layout is explicit endian-independent bytes; maximum datagram stays under MTU.
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace scale::net {
constexpr std::size_t MaxPayload=1200, HeaderBytes=24, MaxOutstanding=64;
constexpr uint64_t RetryMs=100, PeerTimeoutMs=15000;
enum class Channel : uint8_t { Control, Snapshot, Voice };
enum class Kind : uint8_t { Data, Ack, Keepalive };
using Bytes=std::vector<uint8_t>;
struct Packet {
    Channel channel=Channel::Control;
    Kind kind=Kind::Data;
    uint64_t session=0;
    uint32_t sequence=0;
    Bytes payload;
};
Bytes encode(const Packet&);
std::optional<Packet> decode(std::span<const uint8_t>);
struct Address {
    // IPv4 is represented in host order; no implicit DNS lookups.
    uint32_t ip=0;
    uint16_t port=0;
    friend bool operator==(const Address&,const Address&)=default;
};
std::optional<Address> parseAddress(const std::string&);
// Explicit numeric/host resolution for user-selected signaling/STUN servers.
// Never called by default constructors or single-player startup.
std::optional<Address> resolveAddress(std::string_view host,uint16_t port);
std::string formatAddress(Address);
struct Datagram {Address source; Bytes bytes;};
class UdpSocket {
    std::uintptr_t handle_=~std::uintptr_t(0);
    bool runtime_=false;
public:
    UdpSocket()=default;
    ~UdpSocket(){close();}
    UdpSocket(const UdpSocket&)=delete;
    UdpSocket& operator=(const UdpSocket&)=delete;
    bool open(Address local,bool broadcast=false);
    void close() noexcept;
    bool active() const noexcept{return handle_!=~std::uintptr_t(0);}
    std::optional<Address> local() const;
    bool send(Address,std::span<const uint8_t>) const;
    std::optional<Datagram> receive() const;
};
struct Metrics {
    double rttMs=0, jitterMs=0;
    uint64_t resent=0, rejected=0;
};
// One direction-pair per admitted peer. Session identifier and remote endpoint
// are checked before processing any packet. Not a cryptographic secure channel.
class Peer {
    struct Pending {Packet packet; uint64_t first=0,last=0; bool retried=false;};
    uint64_t session_;
    uint64_t lastHeard_=0,lastSent_=0;
    bool heard_=false,sent_=false;
    std::array<uint32_t,3> nextSend_{{1,1,1}};
    std::array<uint32_t,3> nextRecv_{{1,1,1}};
    std::map<uint32_t,Pending> pending_;
    std::map<uint32_t,Packet> reordered_;
    std::deque<Packet> delivered_,out_;
    Metrics metrics_;
    bool push(Packet);
public:
    explicit Peer(uint64_t session):session_(session){}
    bool queue(Channel,std::span<const uint8_t>,uint64_t now);
    void ingest(std::span<const uint8_t>,uint64_t now);
    void tick(uint64_t now);
    std::optional<Bytes> takeWire();
    std::optional<Packet> takeMessage();
    bool expired(uint64_t now) const{return heard_ && now>=lastHeard_ && now-lastHeard_>=PeerTimeoutMs;}
    const Metrics& metrics() const{return metrics_;}
    std::size_t outstanding() const{return pending_.size();}
};
}
