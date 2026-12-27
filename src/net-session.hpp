#pragma once
#include "net-lobby.hpp"
#include "net-world-sync.hpp"
#include "world.hpp"
#include "coop-asymmetric.hpp"
#include "voice-engine.hpp"
#include "voice-radio.hpp"
#include <functional>
namespace scale::net {
constexpr double MinHeight=PlayerHeight/1024.;
constexpr uint8_t Unassigned=255;
enum class Posture:uint8_t { Stand,Crouch,Swim,Pilot,Perched,Navigator };
struct Avatar {
    uint8_t slot=Unassigned;
    Vec feet{};
    double yaw{},pitch{},height=PlayerHeight;
    Posture posture=Posture::Stand;
    uint8_t tool=0;
    bool torch=false;
    uint8_t carrier=Unassigned;
    bool consent=false;
};
struct SharedScene {
    double solarClock{};
    bool scoutPresent=false,scoutPiloted=false,witnessPresent=false,northAnomaly=false;
    Vec scout{},witness{};
    double scoutYaw{},witnessYaw{},witnessScale=1.;
    bool northPresent=false,chestPresent=false;
    Vec north{},chest{},northHome{};
    bool witnessCrouched=false,witnessClimbing=false,witnessObserved=false;
    double witnessStep{};
    double northYaw{};
    std::array<uint32_t,ItemLimit> chestStock{};
    TeamSite team{};
    std::array<CrewLife,4> life{};
    radio::Network radios{};
    std::array<uint16_t,4> rttMs{};
};
struct SharedDevice {
    Cell cell{},normal{0,1,0};
    int id{},material=Stone;
    bool closed=true;
    int doorPart{},quarterTurn{};
    friend bool operator==(const SharedDevice&,const SharedDevice&)=default;
};
struct SharedWorld {
    uint64_t seed=0;
    std::vector<Edit> edits;
    std::vector<SharedDevice> devices{};
};
bool validAvatar(const Avatar&);
bool validEdit(const Edit&);
Bytes encodeAvatar(const Avatar&);
std::optional<Avatar> decodeAvatar(std::span<const uint8_t>);
Bytes encodeWorld(const SharedWorld&);
std::optional<SharedWorld> decodeWorld(std::span<const uint8_t>);
enum class CrewAction:uint8_t { Perch, Dismount, Navigate, LeaveCrew };
class Session {
    Lobby lobby_;
    voice::SecureVoice secureVoice_;
    uint64_t voiceContext_=0;
    // Automatic ephemeral X25519 exchange over reliable Channel 0. The host
    // owns the random 32-byte in-memory session key and wraps it to each
    // admitted guest after deriving an ephemeral shared secret. No key ever
    // touches disk. Manual enableVoice() remains an explicit advanced override.
    struct HostKex {
        bool haveClient=false;
        voice::Key secret{}, publicKey{}, clientPublic{};
    };
    voice::Key sessionVoiceKey_{},guestKexSecret_{},guestKexPublic_{};
    std::array<HostKex,4> hostKex_{};
    bool automaticVoice_=false,manualVoiceOverride_=false;
    bool guestKexSent_=false,guestKexDone_=false;
    bool startHostVoiceKey();
    void resetVoiceExchange() noexcept;
    void resetHostKex(unsigned slot) noexcept;
    bool sendGuestKex(uint64_t now);
    bool handleKex(uint8_t slot,const Packet&,uint64_t now);
    std::deque<voice::Frame> voiceFrames_;
    void acceptVoice(const Packet&,std::optional<uint8_t>,uint64_t);
    void discardVoiceFrom(uint8_t slot);
    std::array<std::optional<Avatar>,4> roster_{};
    std::array<SnapshotTrack,4> tracks_{};
    std::array<uint64_t,4> receivedAt_{},peerIdentity_{};
    std::array<bool,4> admitted_{};
    std::array<WorldSend,4> worldSend_{};
    std::array<uint32_t,4> worldSent_{};
    WorldReceive worldRecv_;
    SharedScene scene_{};
    Bytes worldWire_;
    uint32_t worldGeneration_=0;
    uint64_t lastBroadcast_=0,remoteClock_=0,remoteAt_=0;
    bool broadcasted_=false,worldReady_=false;
    std::optional<SharedWorld> worldPending_;
    std::optional<Avatar> correction_;
    std::optional<SharedWorld> latestWorld_;
    bool host_=false;
    TeamSite team_{};
    radio::Network radios_{};
    std::function<std::optional<Vec>(const Avatar&,radio::Action)> radioGate_;
    bool radioAction(uint8_t,radio::Action,uint8_t);
    bool radioAudible(uint8_t,uint8_t,uint8_t) const;
    std::array<CrewLife,4> life_{};
    uint64_t lifeTick_=0;
    std::optional<Vec> rescueSpawn_;
    std::function<bool(const Avatar&)> submerged_;
    std::function<bool(Vec,Vec)> visible_;
    std::function<bool(TeamAction,const TeamSite&)> teamMutation_;
    bool teamAction(uint8_t,TeamAction,uint8_t);
    void tickLife(uint64_t);
    // Host-owned admission: no movement, edit or dismount is accepted without
    // the canonical world simulation's geometry/resource checks.
    std::function<bool(const Avatar&,const Avatar&)> motionGate_;
    std::function<bool(const Avatar&,const Edit&)> editGate_;
    std::function<std::optional<Vec>(const Avatar&,Vec)> safeFeet_;
    std::function<bool(uint8_t,uint8_t,bool)> chestGate_;
    std::function<void(uint8_t)> slotReset_;
    void action(uint8_t,CrewAction);
    void ingestHost(uint8_t,const Packet&,uint64_t);
    void ingestGuest(const Packet&,uint64_t);
    void tickCrew();
public:
    ~Session(){close();}
    bool host(Address bind,uint64_t token,bool lan=true,bool openDirect=false);
    bool join(Address bind,Invite,uint64_t nonce,uint64_t now);
    bool prepare(Address bind){return lobby_.prepare(bind);}
    bool stun(Address server,uint64_t now){return lobby_.stun(server,now);}
    bool stunPending()const{return lobby_.stunPending();}
    std::optional<Address> mappedAddress()const{return lobby_.mappedAddress();}
    bool punch(Address remote,uint64_t nonce){return lobby_.punch(remote,nonce);}
    bool armPunch(Address remote,uint64_t nonce,uint64_t now,uint64_t durationMs=8000){return lobby_.armPunch(remote,nonce,now,durationMs);}
    void cancelPunch(){lobby_.cancelPunch();}
    void pump(uint64_t now){lobby_.pump(now);}
    void setLobbyInfo(LobbyInfo info){lobby_.setInfo(std::move(info));}
    LobbyInfo lobbyInfo()const{return lobby_.info();}
    std::string lobbyId()const{return lobby_.info().lobby_id;}
    bool discover(Address target,uint64_t nonce,uint64_t now=0){return lobby_.discover({0,0},target,nonce,now);}
    bool probe(Address target,uint64_t nonce,uint64_t now=0){return lobby_.probe(target,nonce,now);}
    void allowBrowserJoin(bool allow){lobby_.allowBrowserJoin(allow);}
    void pumpDiscovery(uint64_t now){lobby_.pump(now);}
    const auto& discovered() const{return lobby_.discovered();}
    bool joinDiscovered(Address target,uint64_t now){host_=false;voiceContext_=0;automaticVoice_=false;guestKexSent_=guestKexDone_=false;return lobby_.joinDiscovered(target,now);}
    uint64_t invitation()const{return lobby_.invitation();}
    bool socketOpen()const{return lobby_.local().has_value();}
    void close();
    bool hosting() const{return host_&&lobby_.state()==LobbyState::Hosting;}
    bool guest() const{return !host_&&(lobby_.state()==LobbyState::Joining||lobby_.state()==LobbyState::Connected||lobby_.state()==LobbyState::Disconnected);}
    bool ready() const{return hosting()||worldReady_;}
    LobbyState state() const{return lobby_.state();}
    uint8_t localSlot() const{return hosting()?0:worldReady_?uint8_t(lobby_.ownSlot()):Unassigned;}
    std::optional<Address> local() const{return lobby_.local();}
    void gates(std::function<bool(const Avatar&,const Avatar&)> motion,
               std::function<bool(const Avatar&,const Edit&)> edit,
               std::function<std::optional<Vec>(const Avatar&,Vec)> safeFeet){
        motionGate_=std::move(motion);editGate_=std::move(edit);safeFeet_=std::move(safeFeet);
    }
    bool publishWorld(const SharedWorld&);
    void tick(uint64_t now,const Avatar& local,const SharedScene& scene={});
    bool request(CrewAction,uint64_t now);
    bool requestTeam(TeamAction,uint8_t target,uint64_t now);
    bool enableVoice(const voice::Key& key);
    void disableVoice(){secureVoice_.clear();discardVoice();resetVoiceExchange();}
    bool voiceEnabled() const{return secureVoice_.enabled();}
    bool automaticVoice() const{return automaticVoice_;}
    bool manualVoice() const{return manualVoiceOverride_;}
    bool voiceKeyReady() const;
    bool submitVoice(const voice::Pcm&,uint64_t now,uint8_t route=0,bool echoAllowed=false);
    bool requestRadio(radio::Action,uint8_t,uint64_t);
    void radioGate(std::function<std::optional<Vec>(const Avatar&,radio::Action)> gate){radioGate_=std::move(gate);}
    std::string saveRadios() const{return radio::save(radios_);}
    bool loadRadios(std::string_view bytes){if(!hosting())return false;auto n=radio::restore(bytes);if(!n)return false;radios_=*n;scene_.radios=radios_;return true;}
    std::optional<voice::Frame> takeVoice(){if(voiceFrames_.empty())return {};auto f=voiceFrames_.front();voice::wipePcm(voiceFrames_.front().pcm);voiceFrames_.pop_front();return f;}
    void discardVoice(){for(auto& f:voiceFrames_)voice::wipePcm(f.pcm);voiceFrames_.clear();}

    bool installTeamSite(Cell origin);
    void teamGates(std::function<bool(const Avatar&)> wet,std::function<bool(Vec,Vec)> visible,
                   std::function<bool(TeamAction,const TeamSite&)> mutate,Vec spawn){
        submerged_=std::move(wet);visible_=std::move(visible);teamMutation_=std::move(mutate);rescueSpawn_=spawn;
    }
    bool requestEdit(const Edit&,uint64_t now);
    bool requestChest(uint8_t material,bool deposit,uint64_t now);
    void chestGate(std::function<bool(uint8_t,uint8_t,bool)> gate){chestGate_=std::move(gate);}
    void slotReset(std::function<void(uint8_t)> reset){slotReset_=std::move(reset);}
    std::optional<SharedWorld> takeWorld(){auto x=std::move(worldPending_);worldPending_.reset();return x;}
    std::optional<Avatar> takeCorrection(){auto x=correction_;correction_.reset();return x;}
    const auto& roster() const{return roster_;}
    const SharedScene& scene() const{return scene_;}
    std::optional<Avatar> visual(uint8_t slot,uint64_t now) const;
};
}
