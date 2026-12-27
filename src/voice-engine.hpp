#pragma once
#include "resonance-mixer.hpp"
#include "net-transport.hpp"
#include <deque>
#include <map>
#include <string>
#include <optional>
#include <filesystem>
namespace scale::voice {
using Key=std::array<uint8_t,32>;
using Prefix=std::array<uint8_t,16>;
using Encoded=std::array<uint8_t,164>; // independent 20 ms IMA ADPCM frames
Encoded encode(const Pcm&);
std::optional<Pcm> decode(std::span<const uint8_t>);
double level(const Pcm&);
std::optional<Key> parseKey(std::string_view);
std::optional<Key> loadKey(const std::filesystem::path&);
bool secureRandom(std::span<uint8_t>);
void wipeKey(Key&) noexcept;
void wipePcm(Pcm&) noexcept;
// Ephemeral X25519 handshake used by the reliable Channel 0 voice key
// exchange. The host owns the random 32-byte session key and wraps it to each
// guest with a key authenticated/derived from the ephemeral ECDH secret and
// the complete handshake transcript. Nothing is written to disk.
bool x25519Generate(Key& secretKey,Key& publicKey);
bool x25519SharedSecret(const Key& secretKey,const Key& peerPublicKey,Key& sharedSecret);
bool wrapSessionKey(const Key& sessionKey,const Key& sharedSecret,std::span<const uint8_t> transcript,
                    std::vector<uint8_t>& wrapped);
bool unwrapSessionKey(std::span<const uint8_t> wrapped,const Key& sharedSecret,std::span<const uint8_t> transcript,
                      Key& sessionKey);
enum class Mode:uint8_t { Muted, Listen, PushToTalk, OpenMic };
struct Settings {Mode mode=Mode::Muted;std::string device;bool pitch=true;float volume=1.f,radioVolume=1.f;};
struct Frame {uint8_t slot{};uint64_t counter{};Prefix prefix{};Pcm pcm{};uint8_t route=0;bool echoAllowed=false;};
// Group-authenticated frames with separate out-of-band 256-bit secret.
// Session identifiers/tokens are NOT keys; no plaintext fallback.
class SecureVoice {
    Key key_{};Prefix prefix_{};uint64_t send_=0,context_=0;bool enabled_=false;
    struct Replay {Prefix active{};bool started=false;uint64_t counter{};std::vector<Prefix> retired;};
    std::array<Replay,4> replay_{};
public:
    ~SecureVoice(){clear();}
    SecureVoice()=default;SecureVoice(const SecureVoice&)=delete;SecureVoice& operator=(const SecureVoice&)=delete;
    bool enable(const Key&,uint64_t context=0);
    void clear() noexcept;
    bool enabled() const{return enabled_;}
    net::Bytes seal(uint8_t slot,const Pcm&,uint8_t route=0,bool echoAllowed=false);
    std::optional<Frame> open(std::span<const uint8_t>,std::optional<uint8_t> expected={});
};
class Jitter {
    std::map<uint64_t,Pcm> frames_;Prefix prefix_{};bool live_=false,started_=false;
    uint64_t lastArrival_{},firstArrival_{},due_{},next_{},lastCounter_{};
    double variation_{};
    Pcm last_{};
    unsigned concealed_=0,late_=0,appliedDelay_=60;
public:
    void reset();
    void push(const Frame&,uint64_t arrival);
    std::optional<Pcm> pull(uint64_t now);
    unsigned targetMs() const{return unsigned(std::clamp(40.+variation_*3.,40.,120.));}
    unsigned concealed() const{return concealed_;}
    unsigned late() const{return late_;}
    std::size_t queued() const{return frames_.size();}
};
}
