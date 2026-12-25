#include "game.hpp"
#include "homestead.hpp"
#include "shore-story.hpp"
#include "atmosphere.hpp"
#include <chrono>
#include <thread>
#include <iostream>
#include <algorithm>
#include <cmath>
#include <random>
#include <fstream>
#include <sstream>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif
using namespace scale::net;
namespace {
bool coopProofHideRadio=false;
bool coopProofHideActors=false; // isolated native capture only
bool equalEdit(const Edit& a,const Edit& b){return a.level==b.level&&a.position==b.position&&a.id==b.id&&a.surface==b.surface&&a.architectural==b.architectural;}
SharedWorld sharedWorld(const World& w,const std::unordered_map<Cell,Device,CellHash>& devices){
    SharedWorld result{w.seed.value_or(0),w.edits(),{}};
    result.devices.reserve(devices.size());
    for(const auto& [cell,d]:devices)result.devices.push_back({cell,d.normal,d.id,d.material,d.closed,d.doorPart,d.quarterTurn});
    return result;
}
uint64_t worldStamp(const World& world,const std::unordered_map<Cell,Device,CellHash>& devices){
    // Commutative keyed fingerprint avoids depending on unordered-map
    // iteration order. Revision changes include roof and voxel mutations.
    uint64_t hash=world.revision()*0x9e3779b97f4a7c15ULL+devices.size();
    for(const auto& [cell,d]:devices){
        uint64_t n=CellHash{}(cell);
        for(int field:{d.id,d.material,int(d.closed),d.doorPart,d.quarterTurn,d.normal.x,d.normal.y,d.normal.z})
            n=(n^uint32_t(field))*1099511628211ULL;
        hash^=n^(n>>23);
    }
    return hash;
}
}
Avatar Game::coopAvatar() const{
    Avatar a{};
    a.slot=coopSession&&coopSession->localSlot()<4?coopSession->localSlot():0;
    a.feet=feet;a.yaw=std::remainder(yaw,2*Pi);a.pitch=std::clamp(pitch,-Pi/2,Pi/2);
    a.height=std::clamp(PlayerHeight*body(),MinHeight,PlayerHeight);
    a.posture=scoutSub.piloting?Posture::Pilot:swimming.active?Posture::Swim:crouched?Posture::Crouch:Posture::Stand;
    a.tool=uint8_t(std::clamp(armed?weapon:coopSelectedMaterial(),0,int(ItemLimit)-1));a.torch=flashlight;return a;
}
SharedScene Game::coopScene() const{
    SharedScene s{};s.solarClock=solarClock;s.scoutPresent=bool(scoutSub.position);s.scoutPiloted=scoutSub.piloting;
    if(scoutSub.position)s.scout=*scoutSub.position;
    s.scoutYaw=std::remainder(scoutSub.yaw,2*Pi);
    s.witnessPresent=witness.active&&witness.level<0;s.witness=witness.feet;
    s.witnessYaw=std::remainder(witness.heading,2*Pi);s.witnessScale=std::clamp(witness.scale,.001,64.);
    s.northPresent=bool(northHome);s.north=northFeet;s.northYaw=std::remainder(northHeading,2*Pi);
    if(northHome)s.northHome=northHome->v();
    s.northAnomaly=s.northPresent&&s.witnessPresent&&length(s.witness-s.north)<12.;
    s.witnessCrouched=witness.crouched;s.witnessClimbing=witness.climbing;s.witnessObserved=witness.observed;s.witnessStep=witness.step;
    s.chestPresent=bool(coopChest);if(coopChest)s.chest=*coopChest;s.chestStock=coopChestStock;
    return s;
}
bool Game::startCoopHost(Address bind,uint64_t token,bool direct){
    if(coopSession||!modernWorld||!world.seed||level>=0||zoom>5.)return false;
    auto next=std::make_unique<Session>();
    if(!next->host(bind,token,true,direct))return false;
    next->gates([this](const Avatar& before,const Avatar& after){
        const double scale=after.height/PlayerHeight;
        if(world.overlaps(after.feet,scale,after.posture==Posture::Crouch?CrouchHeight:PlayerHeight))return false;
        // Sweep each component against the authoritative terrain, rather than
        // accepting a pose that tunnels through a wall between valid endpoints.
        Vec p=before.feet;const Vec delta=after.feet-p;
        for(int axis:{1,0,2}){
            auto allowed=world.sweep(p,scale,axis,delta[axis],after.posture==Posture::Crouch?CrouchHeight:PlayerHeight);
            if(std::abs(allowed-delta[axis])>std::max(1e-5,scale*.002))return false;
            p[axis]+=allowed;
        }
        return true;
    },[this](const Avatar& actor,const Edit& requested){
        // Host accepts bounded, line-of-sight terrain edits only. Guest
        // inventory is host-owned and never sourced from a client packet.
        if(actor.slot==0||actor.slot>=4||requested.surface||requested.level>FineDepth)return false;
        if(coopClock-coopEditAt[actor.slot]<300)return false;
        const double scale=actor.height/PlayerHeight;
        const Vec eye=actor.feet+Vec{0,EyeHeight*scale,0};
        const auto hit=world.ray(eye,viewDirection(actor.yaw,actor.pitch),requested.level,5.*std::pow(scale,.65));
        if(!hit||hit->level!=requested.level)return false;
        auto& stock=coopStocks[actor.slot];
        const double width=1./subdivisions(requested.level);
        if(requested.id==Air){
            if(hit->cell!=requested.position||!sculptable(hit->id)||protectedMaterial(hit->id)||requiresPick(hit->id))return false;
            const auto item=harvestMaterial(hit->id);
            if(item<=Air||item>=ItemLimit||!homestead::canReceive(stock[item]))return false;
            if(world.apply({requested.level,requested.position,Air})>=0)return false;
            stock[item]+=FullBlock;
        }else{
            if(hit->previous!=requested.position||!sculptable(requested.id)||stock[requested.id]<FullBlock)return false;
            const Vec low=requested.position.v()*width;
            Box block{low,low+Vec{width,width,width}};
            for(const auto& peer:coopSession->roster())if(peer&&World::playerBox(peer->feet,peer->height/PlayerHeight).intersects(block))return false;
            if(world.apply({requested.level,requested.position,requested.id,{},requested.architectural})<=0)return false;
            stock[requested.id]-=FullBlock;
        }
        coopEditAt[actor.slot]=coopClock;
        notePlayerTerrainEdit(requested.position.v()*width);
        return true;
    },[this](const Avatar& a,Vec around)->std::optional<Vec>{
        const double s=a.height/PlayerHeight;
        for(double distance:{.8,.4,.15,0.}){
            for(Vec dir:{Vec{1,0,0},Vec{-1,0,0},Vec{0,0,1},Vec{0,0,-1}}){
                Vec p=around+dir*(distance*std::max(s,.05));
                if(world.overlaps(p,s))continue;
                const double reach=3.;
                const double drop=world.sweep(p,s,1,-reach);
                p.y+=drop;
                if(!world.overlaps(p,s)&&(drop> -reach+1e-5||world.waterAt(p)))return p;
            }
        }
        return {};
    });
    // Shared session chest is host-owned and ephemeral; the existing world
    // save format is not changed. Anchor it near the host on actual terrain.
    for(Vec offset:{Vec{1.4,0,0},Vec{-1.4,0,0},Vec{0,0,1.4},Vec{0,0,-1.4}}){
        Vec p=feet+offset;
        const auto down=world.sweep(p,.45,1,-2.,.6);p.y+=down;
        if(!world.overlaps(p,.45,.6)&&!world.waterAt(p)){coopChest=p;break;}
    }
    next->slotReset([this](uint8_t slot){coopStocks[slot]={};coopEditAt[slot]=0;});
    next->chestGate([this](uint8_t slot,uint8_t material,bool deposit){
        if(slot>=4||material==Air||material>=ItemLimit||!coopChest)return false;
        auto& stock=slot==0?bag[material]:coopStocks[slot][material];
        auto& shared=coopChestStock[material];
        if(deposit){if(stock<FullBlock||shared>=100000)return false;stock-=FullBlock;++shared;}
        else{if(!shared||!homestead::canReceive(stock))return false;--shared;stock+=FullBlock;}
        return true;
    });
    next->radioGate([this](const Avatar& actor,scale::radio::Action action)->std::optional<Vec>{
        using scale::radio::Action;
        if(actor.slot>=4||actor.posture==Posture::Pilot||actor.posture==Posture::Navigator||actor.posture==Posture::Perched)return {};
        const auto at=actor.feet;const double scale=actor.height/PlayerHeight;
        auto& stock=actor.slot==0?bag:coopStocks[actor.slot];
        auto pay=[&](std::initializer_list<std::pair<int,int>> costs){
            for(auto [id,n]:costs)if(stock[id]<n*FullBlock)return false;
            for(auto [id,n]:costs)stock[id]-=n*FullBlock;
            return true;
        };
        if(action==Action::Drop||action==Action::Relay){
            if(action==Action::Relay&&actor.height<1.4)return {};
            const double width=action==Action::Relay?1.:scale*.28;
            const auto forward=Vec{std::sin(actor.yaw),0,-std::cos(actor.yaw)};
            Vec p=at+forward*(action==Action::Relay?2.:std::max(.006,scale*.65))+Vec{0,.02,0};
            // A supported placement, no clipping or unbounded remote coordinates.
            const auto drop=world.sweep(p,width,1,-std::max(.025,width*2.),action==Action::Relay?2.7:1.5);
            p.y+=drop;
            if(drop<=-std::max(.025,width*2.)+1e-6||world.overlaps(p,width,action==Action::Relay?2.7:1.5)||!scale::radio::pointValid(p))return {};
            if(action==Action::Relay){
                if(world.waterAt(p)||std::hypot(at.x-.5,at.z-2)>24||at.y<25||at.y>=39)return {};
                if(!pay({{Copper,4},{Iron,3},{Quartz,2}}))return {};
            }
            return p;
        }
        if(action==Action::Pearl){
            const Vec eye=lifeEye(at,actor.height);
            if(!world.waterAt(eye)||!world.waterAt(eye+Vec{0,1.5,0})||!world.ray(eye,{0,-1,0},0,4.)||!pay({{Quartz,1}}))return {};
            return at;
        }
        if(actor.height<1.4||world.waterAt(lifeEye(at,actor.height)))return {};
        const bool workbench=length(at-(CraftTable.v()+Vec{.5,0,.5}))<6.;
        const bool field=length(at-(CampStation.v()+Vec{.5,0,.5}))<6.||
            std::any_of(devices.begin(),devices.end(),[&](const auto& e){return e.second.id==Fabricator&&length(at-e.first.v())<6.;});
        if(action==Action::Resin&&workbench&&pay({{Timber,1}}))return at;
        if(action==Action::Walkie&&workbench&&pay({{Copper,2},{Quartz,1}}))return at;
        if(action==Action::Amber&&field&&pay({{Quartz,2}}))return at;
        if(action==Action::Deep&&field)return at;
        return {};
    });
    next->teamGates([this](const Avatar& a){return world.waterAt(lifeEye(a.feet,a.height));},
        [this](Vec from,Vec to){
            const Vec diff=to-from;const double reach=length(diff);
            if(reach<1e-6)return true;
            const auto hit=world.ray(from,diff/reach,5,reach);
            return !hit||hit->distance>=reach-.002;
        },[this](TeamAction action,const TeamSite& site){
            if(action==TeamAction::Latch){
                for(int y=0;y<2;++y)world.apply({0,site.origin+Cell{0,y,0},Air});
                return !world.sample(0,site.origin).solid()&&!world.sample(0,site.origin+Cell{0,1,0}).solid();
            }
            if(action==TeamAction::Leverage){
                const auto rubble=site.origin+Cell{0,0,2};
                world.apply({0,rubble,Air});return !world.sample(0,rubble).solid();
            }
            return action==TeamAction::Beacon;
        },feet);
    if(!next->publishWorld(sharedWorld(world,devices)))return false;
    readOnly();coopWorldRevision=worldStamp(world,devices);coopSession=std::move(next);
    if(auto local=coopSession->local();local&&bind.ip){coopAdvertised=Address{bind.ip,local->port};coopEndpoint=formatAddress(*coopAdvertised);}
    message("Co-op host ready | E for crew");return true;
}
bool Game::startCoopGuest(Invite invite,uint64_t nonce){
    if(coopSession||!modernWorld||!saveFile.empty())return false;
    auto next=std::make_unique<Session>();
    if(!next->join({0,0},invite,nonce,0))return false;
    readOnly();coopSession=std::move(next);message("Connecting to host world");return true;
}
bool Game::enableCoopVoice(const scale::voice::Key& key,const scale::voice::Settings& settings){
    if(!coopSession||!coopSession->enableVoice(key))return false;
    coopVoice=std::make_unique<scale::voice::Devices>();coopVoice->settings=settings;coopDraftVoice=settings;
    message("Encrypted co-op voice enabled | explicit mic mode");
    return true; // No SDL microphone or playback device opened until active play.
}
namespace {
uint64_t coopNonce(){
    uint64_t nonce=0;
    std::span<uint8_t> bytes(reinterpret_cast<uint8_t*>(&nonce),sizeof(nonce));
    if(!scale::voice::secureRandom(bytes))return 0;
    return nonce;
}
unsigned coopPid(){
#ifdef _WIN32
    return unsigned(_getpid());
#else
    return unsigned(getpid());
#endif
}
const char* modeName(scale::voice::Mode mode){
    using scale::voice::Mode;
    switch(mode){case Mode::Muted:return "MUTED";case Mode::Listen:return "LISTEN ONLY";case Mode::PushToTalk:return "PUSH TO TALK";case Mode::OpenMic:return "OPEN MIC";}
    return "MUTED";
}
}
void Game::openCoopDrawer(bool shell){
    if(!modernWorld)return;
    coopShell=coopShell||shell;coopDrawer=true;paused=true;settingsPage=0;coopFocus=0;
    if(coopVoice)coopDraftVoice=coopVoice->settings;
    coopNotice="Offline until you explicitly host or join. Voice requires a private key.";
    if(coopSession)coopNotice="Session world is read-only. Original saves are not overwritten.";
}
void Game::stopCoopLoopback(){
    if(coopLoopback)coopLoopback->stop();
    coopLoopback.reset();coopLoopbackMixer={};coopLoopbackFilter={};coopLoopbackAt=0;
}
void Game::coopEditField(int next){
    if(coopTextField==next)return;
    if(coopTextField>=0)SDL_StopTextInput();
    coopTextField=next;coopSelectAll=next>=0;
    if(next>=0)SDL_StartTextInput();
}
void Game::closeCoopDrawer(){
    stopCoopLoopback();coopEditField(-1);coopDiscovery.reset();coopScanAt=0;coopDrawer=false;
    if(coopShell&&!coopSession){pickWorld=true;}
}
void Game::coopText(std::string_view text){
    if(!coopTextActive())return;
    auto& field=coopTextField==0?coopEndpoint:coopKeyPath;
    const unsigned cap=coopTextField==0?80:240;
    if(!scale::coopui::textInput(text,cap)||(!coopSelectAll&&field.size()+text.size()>cap)){coopNotice="Input rejected: basic characters and bounded length only.";return;}
    if(coopSelectAll){field.clear();coopSelectAll=false;}
    field.append(text);
}
void Game::coopPaste(){
    if(!coopTextActive())return;
    char* copied=SDL_GetClipboardText();if(!copied)return;
    const unsigned cap=coopTextField==0?80:240;
    std::size_t count=0;while(count<=cap&&copied[count])++count;
    std::string_view value(copied,count);
    if(scale::coopui::textInput(value,cap)){
        auto& field=coopTextField==0?coopEndpoint:coopKeyPath;field.assign(value);coopSelectAll=false;
    }else coopNotice="Clipboard value rejected: invalid or too long.";
    SDL_free(copied);
}
bool Game::beginLanScan(Address target){
    if(coopSession||!target.port)return false;
    auto nonce=coopNonce();if(!nonce)return false;
    auto scan=std::make_unique<Session>();
    if(!scan->discover(target,nonce))return false;
    coopDiscovery=std::move(scan);coopScanAt=coopMenuClock;coopLanChoice=0;return true;
}
void Game::coopControl(scale::coopui::Control c,int delta){
    using scale::coopui::Control;using scale::voice::Mode;
    const auto refuse=[&](const char* reason){coopNotice=reason;};
    const auto updateVoice=[&](){if(coopVoice){coopVoice->stop();coopVoice->settings=coopDraftVoice;coopVoiceOutputAt=0;}};
    if(c!=Control::Endpoint&&c!=Control::KeyFile)coopEditField(-1);
    switch(c){
    case Control::Endpoint:coopEditField(coopTextField==0?-1:0);break;
    case Control::KeyFile:coopEditField(coopTextField==1?-1:1);break;
    case Control::Host:{
        if(coopSession){refuse("A session is already running.");break;}
        const auto address=parseAddress(coopEndpoint);const auto token=coopNonce();
        if(!address||!address->ip||address->ip==0xffffffffu||!token){refuse("Enter your reachable numeric IPv4:port before hosting.");break;}
        coopDiscovery.reset();
        if(!startCoopHost({0,address->port},token,coopDirect)){refuse("Host could not bind, or this world/scale is not supported.");break;}
        coopAdvertised=*address;
        coopNotice="Hosting read-only world. LAN discovery is enabled; copy invite for trusted peers.";
        break;}
    case Control::Direct:
        if(coopSession){refuse("Direct-IP policy is fixed until you leave this session.");break;}
        coopDirect=!coopDirect;
        coopNotice=coopDirect?"Direct IP open: anyone reaching this port can request to join. Trusted networks only.":"Direct IP closed: invitation or nearby LAN discovery required.";
        break;
    case Control::Scan:{
        if(coopSession){refuse("Leave current session before scanning.");break;}
        if(!saveFile.empty()){refuse("Join from Main Menu > Co-op to preserve your save.");break;}
        const auto endpoint=scale::coopui::joinAddress(coopEndpoint);
        const auto port=endpoint?endpoint->address.port:scale::coopui::DefaultPort;
        if(beginLanScan({0xffffffffu,port}))coopNotice="Scanning local subnet. Choose a discovered host, then Join LAN.";
        else refuse("LAN discovery socket could not open.");
        break;}
    case Control::Discovered:
        if(coopDiscovery&&!coopDiscovery->discovered().empty()){
            const int count=int(coopDiscovery->discovered().size());coopLanChoice=(coopLanChoice+(delta<0?count-1:1))%count;
        }else refuse("No LAN hosts found. Scan again on the same Wi-Fi.");
        break;
    case Control::JoinLan:{
        if(coopSession||!coopDiscovery||coopDiscovery->discovered().empty()){refuse("Scan LAN and choose a host first.");break;}
        if(!saveFile.empty()){refuse("Join from Main Menu > Co-op to preserve this saved world.");break;}
        const auto address=coopDiscovery->discovered()[std::size_t(coopLanChoice)%coopDiscovery->discovered().size()].address;
        if(!coopDiscovery->joinDiscovered(address,coopClock)){refuse("LAN join request failed; rescan.");break;}
        readOnly();coopSession=std::move(coopDiscovery);coopNotice="Joining LAN host. Receiving safe in-memory world copy.";
        break;}
    case Control::JoinIp:{
        if(coopSession){refuse("Leave current session before joining another.");break;}
        if(!saveFile.empty()){refuse("Join from Main Menu > Co-op to preserve this saved world.");break;}
        const auto invite=scale::coopui::joinAddress(coopEndpoint);const auto nonce=coopNonce();
        if(!invite||!nonce){refuse("Enter IPv4:port or paste a valid sc1/ invite.");break;}
        coopDiscovery.reset();
        if(!startCoopGuest(*invite,nonce)){refuse("Could not open guest session.");break;}
        coopNotice=invite->token?"Joining invitation. World is in memory only.":"Joining direct IP; host must explicitly allow direct admission.";
        break;}
    case Control::Copy:{
        if(!coopSession||!coopSession->hosting()){refuse("Host a world first.");break;}
        // User may explicitly replace the advertised address, never the bound port.
        auto advertised=parseAddress(coopEndpoint);auto local=coopSession->local();
        if(advertised&&local&&advertised->ip&&advertised->ip!=0xffffffffu&&advertised->port==local->port)coopAdvertised=*advertised;
        if(!coopAdvertised){refuse("Enter the host's reachable IPv4 with the bound port.");break;}
        const auto invite=makeJoinSecret({*coopAdvertised,coopSession->invitation()});
        if(invite.empty()||SDL_SetClipboardText(invite.c_str())!=0){refuse("Clipboard unavailable; check host address.");break;}
        coopNotice="Invite copied privately. Share only with intended peers; voice key is separate.";
        break;}
    case Control::Discord:{
        if(!coopSession&&!coopShell){refuse("Open Main Menu > Co-op or host first to enable Discord.");break;}
        if(coopDiscord){coopDiscord.reset();coopNotice="Discord integration disconnected.";break;}
        auto rpc=std::make_unique<DiscordRpc>();
        if(!rpc->connectLocal()||!rpc->subscribe(coopNonce())){refuse("Local Discord IPC unavailable. Use copied invite instead.");break;}
        if(coopSession&&coopSession->hosting()){
            if(!coopAdvertised||!rpc->publish({*coopAdvertised,coopSession->invitation()},1,coopPid(),coopNonce())){
                refuse("Discord activity requires a reachable host address.");break;
            }
        }
        coopDiscord=std::move(rpc);coopDiscordAt=0;coopDiscordCount=0;
        coopNotice="Explicit Discord IPC enabled. Incoming join prompts require Join IP confirmation.";
        break;}
    case Control::Leave:
        if(coopSession){
            stopCoopLoopback();voiceFrame(false,false);closeCoopRadios();coopRadioFile.clear();
            coopVoice.reset();coopSession->close();coopSession.reset();coopDiscord.reset();
            coopNotice="Session closed. Original save remains unchanged.";
            // Never continue a guest or read-only host replica as the original save.
            if(!worldTitle.empty())pickWorld=true;else done=true;
            closeCoopDrawer();
        }else if(coopShell){closeCoopDrawer();}
        else {coopDiscovery.reset();coopDiscord.reset();coopNotice="No network session is open.";}
        break;
    case Control::LoadKey:{
        if(!coopSession||!coopSession->ready()){refuse("Host or join first. No voice devices opened.");break;}
        const auto path=std::filesystem::path(coopKeyPath);auto key=scale::voice::loadKey(path);
        if(!key){refuse("Private key file rejected: exactly 64 hexadecimal characters required.");break;}
        stopCoopLoopback();voiceFrame(false,false);
        const bool ok=enableCoopVoice(*key,coopDraftVoice);scale::voice::wipeKey(*key);
        if(ok){coopKeyPath.clear();coopNotice="Private key enabled; mic remains closed until explicit play or self-test.";}
        else refuse("Voice key enable failed.");
        break;}
    case Control::Mode:{
        int value=(int(coopDraftVoice.mode)+(delta<0?3:1))%4;
        coopDraftVoice.mode=Mode(value);stopCoopLoopback();updateVoice();
        if(coopDraftVoice.mode==Mode::Muted){if(coopSession)coopSession->discardVoice();for(auto& e:coopEcho)e.clear();}
        coopNotice=coopDraftVoice.mode==Mode::OpenMic?"Open mic selected explicitly. It starts only in focused active play.":"Voice mode updated. Load a private key for network voice.";
        break;}
    case Control::Device:{
        stopCoopLoopback();
        if(coopMicNames.empty()){scale::voice::Devices probe;coopMicNames=probe.devices();coopMicChoice=0;}
        else {int n=int(coopMicNames.size());coopMicChoice=(coopMicChoice+(delta<0?n-1:1))%n;}
        coopDraftVoice.device=coopMicNames.empty()?"":coopMicNames[coopMicChoice];updateVoice();
        coopNotice="Input device selected. No microphone is recording.";break;}
    case Control::Loopback:
        if(coopLoopback){stopCoopLoopback();coopNotice="Local mic test stopped.";}
        else{
            if(!coopSession||!coopSession->ready()){refuse("Host or join first. No microphone opened.");break;}
            if(coopVoice)coopVoice->stop();
            auto device=std::make_unique<scale::voice::Devices>();device->settings=coopDraftVoice;
            if(!device->capture(true)||!device->output()){refuse("Microphone or playback unavailable; local test remained closed.");break;}
            coopLoopback=std::move(device);coopLoopbackAt=coopMenuClock;coopLoopbackMixed=0;
            coopNotice="Local-only mic test, 8 seconds. Headphones recommended. No transmission.";
        }
        break;
    case Control::Proximity:coopDraftVoice.volume=std::clamp(coopDraftVoice.volume+(delta<0?-.10f:.10f),0.f,1.f);if(coopVoice)coopVoice->settings.volume=coopDraftVoice.volume;break;
    case Control::Radio:coopDraftVoice.radioVolume=std::clamp(coopDraftVoice.radioVolume+(delta<0?-.10f:.10f),0.f,1.f);if(coopVoice)coopVoice->settings.radioVolume=coopDraftVoice.radioVolume;break;
    case Control::Pitch:coopDraftVoice.pitch=!coopDraftVoice.pitch;if(coopVoice)coopVoice->settings.pitch=coopDraftVoice.pitch;break;
    case Control::Close:closeCoopDrawer();break;
    default:break;
    }
}
void Game::coopDrawerKey(int key){
    using namespace platform;using scale::coopui::Control;
    if(coopTextActive()){
        if(key==Escape||key==Enter){coopEditField(-1);return;}
        if(key==Backspace){auto& f=coopTextField==0?coopEndpoint:coopKeyPath;if(coopSelectAll){f.clear();coopSelectAll=false;}else if(!f.empty())f.pop_back();}
        return;
    }
    if(key==Escape){closeCoopDrawer();return;}
    if(key==Up)coopFocus=scale::coopui::step(coopFocus,-1);
    if(key==Down||key==Tab)coopFocus=scale::coopui::step(coopFocus,1);
    if(key==Enter||key==Space)coopControl(Control(coopFocus));
    if(key==Left||key==Right){
        const auto c=Control(coopFocus);
        if(c==Control::Device||c==Control::Mode||c==Control::Discovered||c==Control::Proximity||c==Control::Radio)
            coopControl(c,key==Left?-1:1);
    }
}
void Game::coopDrawerClick(float x,float y,int width,int height){
    using scale::coopui::Control;
    const auto chosen=scale::coopui::hit(x,y,width,height);if(chosen<0){coopEditField(-1);return;}
    coopFocus=chosen;const auto c=Control(chosen);
    if(c==Control::Proximity||c==Control::Radio){
        const float v=scale::coopui::slider(scale::coopui::layout(width,height).box(c),x);
        if(c==Control::Proximity)coopDraftVoice.volume=v;else coopDraftVoice.radioVolume=v;
        if(coopVoice){coopVoice->settings.volume=coopDraftVoice.volume;coopVoice->settings.radioVolume=coopDraftVoice.radioVolume;}
        coopEditField(-1);return;
    }
    coopControl(c);
}
void Game::coopCommsFrame(bool focused,double dt){
    coopMenuClock+=uint64_t(std::clamp(dt*1000.,1.,100.));
    if(!focused){stopCoopLoopback();coopEditField(-1);coopDiscovery.reset();return;}
    if(coopDiscovery){
        coopDiscovery->pumpDiscovery(coopMenuClock);
        if(coopMenuClock-coopScanAt>14000){
            bool found=!coopDiscovery->discovered().empty();coopDiscovery.reset();
            coopNotice=found?"LAN scan expired. Scan again to join.":"No LAN hosts found. Check Wi-Fi/subnet and scan again.";
        }
    }
    if(coopDiscord){
        coopDiscord->pump();
        if(!coopDiscord->active()){coopDiscord.reset();coopNotice="Discord IPC closed.";}
        else{
            if(auto join=coopDiscord->takeJoin()){
                coopEndpoint=makeJoinSecret(*join);openCoopDrawer();coopNotice="Discord join received. Confirm Join IP / invite.";
            }
            if(coopSession&&coopSession->hosting()&&coopAdvertised){
                unsigned count=0;for(const auto& a:coopSession->roster())count+=bool(a);
                if(count&&count!=coopDiscordCount&&coopMenuClock-coopDiscordAt>=1000){
                    coopDiscordAt=coopMenuClock;coopDiscordCount=count;
                    coopDiscord->publish({*coopAdvertised,coopSession->invitation()},count,coopPid(),coopNonce());
                }
            }
        }
    }
    if(!coopLoopback)return;
    if(!coopDrawer||!coopSession||!coopSession->ready()||coopMenuClock-coopLoopbackAt>=8000){
        stopCoopLoopback();coopNotice="Local-only mic test finished.";return;
    }
    const bool radio=coopMenuClock-coopLoopbackAt>=4000;
    for(int i=0;i<3&&coopLoopback->queuedBlocks()<2;++i){
        auto pcm=coopLoopback->read(false);if(!pcm)break;
        auto encoded=scale::voice::encode(*pcm);auto decoded=scale::voice::decode(encoded);
        scale::voice::wipePcm(*pcm);if(!decoded)continue;
        if(radio){auto f=coopLoopbackFilter.process(*decoded,1.,false,false,false,false);scale::voice::wipePcm(*decoded);*decoded=f;scale::voice::wipePcm(f);}
        scale::voice::Stereo out{};coopLoopbackMixer.mix(*decoded,out,{.45*(radio?coopDraftVoice.radioVolume:coopDraftVoice.volume),0.,
            radio?1.:coopDraftVoice.pitch?scale::voice::pitchRatio(MinHeight):1.,false,false});
        scale::voice::wipePcm(*decoded);if(!coopLoopback->write(out))break;++coopLoopbackMixed;
    }
}
unsigned Game::coopSignal()const{
    if(!coopSession||!coopSession->ready())return 0;
    const auto own=coopSession->localSlot();if(own>=4||!coopSession->roster()[own])return 0;
    const auto& radios=coopSession->scene().radios;const auto& unit=radios.units[own];double strength=0.;
    for(const auto& a:coopSession->roster())if(a&&a->slot!=own){
        const auto& tx=radios.units[a->slot];
        if(tx.tier&&!tx.dropped)strength=std::max(strength,scale::radio::path(radios,a->slot,own,tx.channel,lifeEye(a->feet,a->height),camera()).strength);
        if(unit.tier&&!unit.dropped)strength=std::max(strength,scale::radio::path(radios,own,a->slot,unit.channel,camera(),lifeEye(a->feet,a->height)).strength);
    }
    return scale::coopui::bars(strength);
}
void Game::drawCoopDrawer(){
    using namespace scale::coopui;using C=Control;
    const auto l=layout(fieldWidth,fieldHeight);const float s=l.s;
    const Color bg{.034f,.048f,.061f,.98f},panel{.067f,.091f,.116f,.98f},selected{.13f,.24f,.29f,1},accent{.38f,.91f,.78f},ink{.87f,.92f,.92f},muted{.57f,.67f,.72f},gold{.96f,.72f,.36f};
    renderer.rect(l.x,l.y,l.w,l.h,bg);renderer.rect(l.x,l.y,l.w,3*s,accent);
    auto label=[&](float x,float y,std::string_view t,Color color,float size=.78f){renderer.text(l.x+x*s,l.y+y*s,t,color,size*s);};
    auto fit=[&](menuui::Rect r,std::string text,Color color,float size=.78f){
        float scale=size*s;while(renderer.textWidth(text,scale)>r.w-20*s&&!text.empty())text.pop_back();
        renderer.text(r.x+10*s,r.y+12*s,text,color,scale);
    };
    auto row=[&](C c,std::string text,bool enabled=true){
        const auto r=l.box(c);const bool focus=int(c)==coopFocus||r.contains(menuMouseX,menuMouseY);
        renderer.rect(r.x,r.y,r.w,r.h,focus?selected:panel);
        if(focus)renderer.rect(r.x,r.y,3*s,r.h,enabled?accent:muted);
        fit(r,std::move(text),enabled?ink:muted);
    };
    label(24,19,"CO-OP & COMMS",accent,1.45f);
    label(750,24,coopSession?coopSession->hosting()?"HOSTING  /  READ ONLY":coopSession->ready()?"CONNECTED  /  REPLICA":"CONNECTING":"OFFLINE  /  NO SOCKET",accent,.76f);
    label(24,62,"01  SESSION / LOBBY",gold,.86f);label(536,62,"02  VOICE / RADIO",gold,.86f);
    row(C::Endpoint,"IPv4:port / invite   "+(coopEndpoint.starts_with("sc1/")&&coopTextField!=0?std::string("Private invite ready"):coopEndpoint)+(coopTextField==0?(coopSelectAll?"  [replace]":"_"):""));
    row(C::Host,"Host world",!coopSession);row(C::Direct,std::string("Direct: ")+(coopDirect?"OPEN":"INVITE / LAN"),!coopSession);
    row(C::Scan,"Scan LAN",!coopSession);
    std::string found="No discovered host";
    if(coopDiscovery&&!coopDiscovery->discovered().empty()){
        const auto& hosts=coopDiscovery->discovered();const auto& h=hosts[std::size_t(coopLanChoice)%hosts.size()];
        found=std::to_string(coopLanChoice+1)+"/"+std::to_string(hosts.size())+" "+formatAddress(h.address)+" "+std::to_string(h.players)+"/4";
    }
    row(C::Discovered,found,bool(coopDiscovery));row(C::JoinLan,"Join LAN host",!coopSession);row(C::JoinIp,"Join IP / invite",!coopSession);
    row(C::Copy,"Copy Discord invite",coopSession&&coopSession->hosting());row(C::Discord,coopDiscord?"Discord IPC: DISCONNECT":"Discord IPC: ENABLE");
    label(24,329,"CREW / HOST RTT / SCALE / ACTIVE ZONE / CH",muted,.70f);
    for(unsigned i=0;i<4;++i){
        auto r=l.at(24,352+42*i,480,38);renderer.rect(r.x,r.y,r.w,r.h,panel);
        std::string line="0"+std::to_string(i+1)+"  EMPTY SLOT";
        if(coopSession&&coopSession->roster()[i]){
            const auto& a=*coopSession->roster()[i];
            const auto& u=coopSession->scene().radios.units[i];
            std::string height=a.height<.005?std::to_string(a.height*1000).substr(0,4)+"mm":a.height<.1?std::to_string(a.height*100).substr(0,4)+"cm":std::to_string(a.height).substr(0,4)+"m";
            const char* zone=a.posture==Posture::Swim?"WATER":a.posture==Posture::Pilot||a.posture==Posture::Navigator?"SCOUT":a.posture==Posture::Perched?"PERCH":a.height<.1?"FRACTAL":"SURFACE";
            line="0"+std::to_string(i+1)+(i==coopSession->localSlot()?" YOU ":" PEER ")+height+"  "+zone+"  "+
                (i==0?std::string("HOST"):coopSession->scene().rttMs[i]?std::to_string(coopSession->scene().rttMs[i])+"ms":"--ms")+"  "+(u.tier?"CH"+std::to_string(u.channel):"--");
            if(coopRadioLast[i]&&coopClock-coopRadioLast[i]<250)line+="  RX";
        }
        fit(r,line,coopSession&&coopSession->roster()[i]?ink:muted,.73f);
    }
    row(C::Leave,coopSession?"Leave session / return to main menu":"Cancel session setup");
    row(C::KeyFile,coopTextField==1?"Key file: "+coopKeyPath+(coopSelectAll?"  [replace]":"_"):coopKeyPath.empty()?"Private voice key file (click to enter path)":"Private key file path ready");
    row(C::LoadKey,(coopSession&&coopSession->voiceEnabled())?"Reload private key / ENCRYPTED":"Load separate private voice key",coopSession&&coopSession->ready());
    row(C::Mode,std::string("Mic mode  /  ")+modeName(coopDraftVoice.mode));
    row(C::Device,std::string("Input device  /  ")+(coopDraftVoice.device.empty()?"System default":coopDraftVoice.device));
    row(C::Loopback,coopLoopback?"STOP LOCAL MICROPHONE TEST":"Mic loopback self-test (8 seconds)",coopSession&&coopSession->ready());
    const float amplitude=float(coopLoopback?coopLoopback->inputLevel:coopVoice?coopVoice->inputLevel:0);
    label(538,331,coopLoopback?(coopMenuClock-coopLoopbackAt<4000?"LOCAL / MICRO PITCH":"LOCAL / RADIO FILTER"):"MIC LEVEL / CLOSED IN MENU",coopLoopback?gold:muted,.70f);
    const auto meter=l.at(820,332,180,12);renderer.rect(meter.x,meter.y,meter.w,meter.h,panel);
    renderer.rect(meter.x,meter.y,meter.w*std::clamp(amplitude*3.f,0.f,1.f),meter.h,accent);
    auto sliderRow=[&](C c,const char* name,float value){row(c,std::string(name)+"  "+std::to_string(int(value*100))+"%");auto r=l.box(c);const auto bar=l.at(778,(r.y-l.y)/s+13,207,12);renderer.rect(bar.x,bar.y,bar.w,bar.h,{.025f,.04f,.05f});renderer.rect(bar.x,bar.y,bar.w*value,bar.h,accent);};
    sliderRow(C::Proximity,"Proximity volume",coopDraftVoice.volume);sliderRow(C::Radio,"Radio volume",coopDraftVoice.radioVolume);
    row(C::Pitch,std::string("Scale pitch shift  /  ")+(coopDraftVoice.pitch?"ON":"OFF"));
    label(536,501,"Voice encrypted. Game UDP plaintext.",muted,.68f);
    label(536,518,"F12 Witness echo consent during play.",muted,.68f);
    row(C::Close,"Back / Esc");
    auto status=l.at(24,584,982,32);renderer.rect(status.x,status.y,status.w,status.h,panel);fit(status,coopNotice,accent,.72f);
}
bool Game::coopRadioKey(int key){
    using namespace platform;using scale::radio::Action;
    if(!coopSession->ready()||coopDowned())return false;
    const auto slot=coopSession->localSlot();if(slot>=4)return false;
    const auto& state=coopSession->scene().radios;const auto& own=state.units[slot];
    auto request=[&](Action a,uint8_t v=0){const bool ok=coopSession->requestRadio(a,v,coopClock);
        message(ok?"Radio request accepted / awaiting host":"Radio action blocked: station, resources or range");return true;};
    if(key==F4){coopRadioRecipe=(coopRadioRecipe+1)%6;coopCraftHintUntil=coopClock+6500;return true;}
    if(key==F5){coopCraftHintUntil=coopClock+6500;static constexpr Action actions[]={Action::Resin,Action::Amber,Action::Pearl,Action::Walkie,Action::Deep,Action::Relay};return request(actions[coopRadioRecipe]);}
    if(key==F6){coopRadioTx=!coopRadioTx;message(coopRadioTx?"Radio transmit selected | tune channel":"Proximity transmit selected");return true;}
    if(key==F9)return request(Action::Channel,own.channel%4+1);
    if(key==F10)return request(Action::Ping);
    if(key==F12){
        coopEchoOptIn=!coopEchoOptIn;
        if(!coopEchoOptIn)for(auto& e:coopEcho)e.clear();
        return request(coopEchoOptIn?Action::ConsentOn:Action::ConsentOff);
    }
    if(key==G){
        if(!own.tier||own.dropped)for(uint8_t i=0;i<4;++i)if(state.units[i].dropped&&length(feet-state.units[i].point)<=std::max(.08,PlayerHeight*body()*.75))return request(Action::PickUp,i);
        if(own.tier&&!own.dropped){if(!coopRadioTx&&coopSession->scene().chestPresent&&length(feet-coopSession->scene().chest)<2.)return false;return request(Action::Drop);}
    }
    return false;
}
bool Game::configureCoopRadios(const std::filesystem::path& path){
    if(!coopSession||!coopSession->hosting()||!world.seed||path.extension()!=".scale-radio"||path==saveFile)return false;
    std::error_code ec;
    if(std::filesystem::is_symlink(path,ec))return false;
    if(std::filesystem::exists(path,ec)){
        if(ec||!std::filesystem::is_regular_file(path,ec)||std::filesystem::file_size(path,ec)>2200)return false;
        std::ifstream input(path,std::ios::binary);std::string tag;uint64_t seed=0;
        if(!(input>>tag>>seed)||tag!="SCALE-RADIO-WORLD-1"||seed!=*world.seed)return false;
        input.ignore(std::numeric_limits<std::streamsize>::max(),'\n');
        std::string bytes((std::istreambuf_iterator<char>(input)),{});
        if(!coopSession->loadRadios(bytes))return false;
        coopRadioPrior="SCALE-RADIO-WORLD-1 "+std::to_string(seed)+"\n"+bytes;
    }
    coopRadioFile=path;return true;
}
void Game::closeCoopRadios(){
    if(coopRadioFile.empty()||!coopSession||!coopSession->hosting()||!world.seed)return;
    const std::string bytes="SCALE-RADIO-WORLD-1 "+std::to_string(*world.seed)+"\n"+coopSession->saveRadios();
    if(bytes==coopRadioPrior)return;
    std::error_code ec;
    if(std::filesystem::is_symlink(coopRadioFile,ec))return;
    if(std::filesystem::exists(coopRadioFile,ec)){
        if(ec||coopRadioPrior.empty()||!std::filesystem::is_regular_file(coopRadioFile,ec)||std::filesystem::file_size(coopRadioFile,ec)>2200)return;
        std::ifstream in(coopRadioFile,std::ios::binary);std::string actual((std::istreambuf_iterator<char>(in)),{});
        if(actual!=coopRadioPrior)return; // never replace unrelated/concurrently changed data
    }
    auto temp=coopRadioFile;temp+=".pending";
    if(std::filesystem::exists(temp,ec)||std::filesystem::is_symlink(temp,ec))return;
    {std::ofstream out(temp,std::ios::binary);if(!(out<<bytes))return;}
    std::filesystem::rename(temp,coopRadioFile,ec);
    if(ec){std::cerr<<"Radio save preserved; new state pending: "<<temp<<"\n";return;}
    coopRadioPrior=bytes;
}
void Game::voiceFrame(bool active,bool held){
    if(!coopVoice||!coopSession)return;
    using namespace scale::voice;
    auto& audio=*coopVoice;
    if(!active||!coopSession->ready()||!coopSession->voiceEnabled()||audio.settings.mode==Mode::Muted){
        if(coopVoiceFocused)audio.stop();
        for(auto& e:coopEcho)e.clear();
        coopRadioFilters={};coopVoiceRoutes={};coopRadioLast={};
        if(coopEchoOptIn){coopEchoOptIn=false;coopSession->requestRadio(scale::radio::Action::ConsentOff,0,coopClock);}
        coopVoiceFocused=false;coopVoiceArmed=false;coopVoiceOutputAt=0;coopSession->discardVoice();return;
    }
    const auto own=coopSession->localSlot();if(own>=4)return;
    const auto& scene=coopSession->scene();const auto& radios=scene.radios;
    const auto& local=radios.units[own];
    if(!coopVoiceFocused){coopVoiceFocused=true;coopVoiceArmed=!held;}
    if(!held)coopVoiceArmed=true;
    const bool capture=audio.settings.mode==Mode::OpenMic||(audio.settings.mode==Mode::PushToTalk&&held&&coopVoiceArmed);
    if(audio.capture(capture)){
        for(unsigned i=0;i<3;++i){
            auto pcm=audio.read();if(!pcm)break;
            // Do not silently broadcast proximity if a radio is missing.
            if(!coopRadioTx||scale::radio::transmit(radios,own,local.channel))
                coopSession->submitVoice(*pcm,coopClock,coopRadioTx?local.channel:0,coopEchoOptIn&&local.echo);
            wipePcm(*pcm);
        }
    }
    for(uint8_t slot=0;slot<4;++slot){
        if(coopRadioEpoch[slot]!=radios.units[slot].epoch||!coopSession->roster()[slot]){
            coopRadioEpoch[slot]=radios.units[slot].epoch;audio.jitter[slot].reset();audio.mixers[slot]={};
            coopRadioFilters[slot]={};coopEcho[slot].clear();coopRadioLast[slot]=0;
        }
        if(!coopEchoOptIn||!local.echo||!radios.units[slot].echo)coopEcho[slot].clear();
        else coopEcho[slot].expire(coopClock);
    }
    while(auto frame=coopSession->takeVoice()){
        if(frame->slot<4){
            const auto slot=frame->slot;
            if(coopVoiceRoutes[slot]!=frame->route){
                audio.jitter[slot].reset();audio.mixers[slot]={};coopRadioFilters[slot]={};coopEcho[slot].clear();
                coopVoiceRoutes[slot]=frame->route;
            }
            if(!frame->echoAllowed)coopEcho[slot].clear();
            audio.jitter[slot].push(*frame,coopClock);
            if(frame->route)coopEcho[slot].record(frame->pcm,coopClock,coopEchoOptIn&&local.echo&&radios.units[slot].echo&&frame->echoAllowed);
            coopRadioLast[slot]=coopClock;
        }
        wipePcm(frame->pcm);
    }
    if(!audio.output())return;
    if(!coopVoiceOutputAt)coopVoiceOutputAt=coopClock;
    const Vec listener=camera();
    const bool nearbyWitness=scene.witnessPresent&&length(scene.witness-listener)<12.;
    bool lone=true;
    for(const auto& peer:coopSession->roster())if(peer&&peer->slot!=own&&length(peer->feet-feet)<2.5)lone=false;
    if(nearbyWitness&&lone&&coopEchoOptIn&&local.echo&&(!coopEchoAt||coopClock-coopEchoAt>30000)){
        for(uint8_t slot=0;slot<4;++slot)if(slot!=own&&coopRadioLast[slot]&&coopClock-coopRadioLast[slot]>240&&
            coopEcho[slot].start(coopClock,radios.units[slot].echo)){coopEchoAt=coopClock;break;}
    }
    for(unsigned block=0;block<3&&audio.queuedBlocks()<2;++block){
        Stereo mixed{};const auto at=std::max(coopClock,coopVoiceOutputAt);
        for(uint8_t slot=0;slot<4;++slot){
            if(slot==own)continue;
            auto actor=coopSession->visual(slot,coopClock);
            if(!actor){audio.jitter[slot].reset();audio.mixers[slot]={};continue;}
            auto frame=audio.jitter[slot].pull(at);
            const auto route=coopVoiceRoutes[slot];
            bool mimic=false;
            if(!frame&&nearbyWitness&&lone&&route){frame=coopEcho[slot].pull(coopClock,coopEchoOptIn&&local.echo&&radios.units[slot].echo);mimic=bool(frame);}
            bool squelch=false;
            if(!frame&&route&&coopRadioLast[slot]&&coopClock-coopRadioLast[slot]>180){
                frame=coopRadioFilters[slot].release();squelch=bool(frame);
            }
            if(!frame)continue;
            Vec source=lifeEye(actor->feet,actor->height);auto offset=source-listener;
            double range=length(offset);
            bool blocked=false,cavity=false;
            const int tier=std::clamp(precision,0,4);
            if(range>1e-5&&(route||range<radius(actor->height))){
                const auto reach=std::min(range,64.);
                const auto hit=world.ray(listener,offset/range,range>20.?0:tier,reach);
                blocked=hit&&hit->distance<reach-std::max(.0005,actor->height*.008);
            }
            cavity=bool(world.ray(listener,{0,1,0},tier,std::max(.006,body()*.9)));
            const bool wet=world.waterAt(source)||world.waterAt(listener);
            auto ac=spatial(source,listener,yaw,actor->height,wet,blocked,cavity,audio.settings.pitch);
            if(route){
                const auto path=scale::radio::path(radios,slot,own,route,source,listener);
                if(path.strength<=0){wipePcm(*frame);coopEcho[slot].clear();continue;}
                if(!squelch){
                    const bool interference=nearbyWitness||(scene.witnessPresent&&length(scene.witness-source)<12.);
                    auto filtered=coopRadioFilters[slot].process(*frame,path.strength,blocked,wet,path.tier==2,interference,mimic);
                    wipePcm(*frame);frame=filtered;wipePcm(filtered);
                }
                if(path.speaker){
                    auto d=path.point-listener;const auto distance=length(d);
                    bool wall=false;if(distance>1e-6){auto hit=world.ray(listener,d/distance,tier,distance);wall=hit&&hit->distance<distance-.001;}
                    ac=spatial(path.point,listener,yaw,PlayerHeight*path.scale,world.waterAt(path.point)||world.waterAt(listener),wall,cavity,false);
                    ac.gain=path.strength*(wall?.17:1.);
                }else ac={path.strength,0,1.,false,false};
            }
            ac.gain*=std::clamp(route?audio.settings.radioVolume:audio.settings.volume,0.f,1.f);
            audio.mixers[slot].mix(*frame,mixed,ac);++audio.mixedBlocks;wipePcm(*frame);
        }
        if(!audio.write(mixed))break;
        coopVoiceOutputAt=at+20;
    }
}
void Game::coopTick(double dt){
    goalZoom=std::min(goalZoom,5.); // 1.46 mm is the supported co-op minimum.
    coopClock+=uint64_t(std::max(1.,std::min(100.,dt*1000.)));
    if(coopSession->hosting()&&world.seed){
        const auto stamp=worldStamp(world,devices);
        if(coopWorldRevision!=stamp&&coopSession->publishWorld(sharedWorld(world,devices)))coopWorldRevision=stamp;
    }
    coopSession->tick(coopClock,coopAvatar(),coopScene());
    if(coopGuest()){
        if(auto w=coopSession->takeWorld()){
            const bool append=coopReplicaSeed==w->seed&&coopReplicaEdits.size()<=w->edits.size()&&
                std::equal(coopReplicaEdits.begin(),coopReplicaEdits.end(),w->edits.begin(),equalEdit);
            const std::size_t begin=append?coopReplicaEdits.size():0;
            if(!append){
                clearFractal();world.resetReplica(w->seed);
                chunks.clear();detail={};trailCache.clear();coopReplicaSeed=w->seed;
            }
            for(std::size_t i=begin;i<w->edits.size();++i)world.restoreEdit(w->edits[i]);
            coopReplicaEdits=std::move(w->edits);
            // The guest never shares the host's save file. Apply validated
            // furniture, roofs, doors and devices to the in-memory replica.
            devices.clear();
            for(const auto& d:w->devices){
                Device local{d.id,d.closed,d.normal,d.material};
                local.doorPart=d.doorPart;local.quarterTurn=d.quarterTurn;
                devices.emplace(d.cell,local);
            }
            refreshGrid();
            if(!coopReadyOnce){coopReadyOnce=true;message("Connected | host world synchronized");}
        }
        if(coopSession->ready()){
            const auto& s=coopSession->scene();
            solarClock=s.solarClock;night=solarcycle::at(solarClock).night;
            scoutSub.position=s.scoutPresent?std::optional<Vec>(s.scout):std::nullopt;
            scoutSub.yaw=s.scoutYaw;scoutSub.piloting=false;
            witness.active=s.witnessPresent;witness.feet=s.witness;witness.heading=s.witnessYaw;witness.scale=s.witnessScale;
            witness.level=witness.family=-1;witness.crouched=s.witnessCrouched;witness.climbing=s.witnessClimbing;
            witness.observed=s.witnessObserved;witness.step=s.witnessStep;
            if(s.northPresent){
                northFeet=s.north;northHeading=s.northYaw;
                Cell home=floorCell(s.northHome);
                if(devices.contains(home)&&devices.at(home).id==North)northHome=home;
            }else northHome.reset();
            if(witness.active)updateWitnessRig(0);
        }
    }
    if(coopSession->ready()){
        const auto& radio=coopSession->scene().radios;
        if(radio.pingSerial!=coopPingSeen){coopPingSeen=radio.pingSerial;coopPingAt=coopClock;
            if(radio.pingSlot<4&&coopSession->roster()[radio.pingSlot]){pulseFeedbackSound(7);message("RADIO emergency ping: teammate "+std::to_string(radio.pingSlot+1));}
        }
        bool distress=false;
        for(unsigned i=0;i<4;++i)if(coopSession->roster()[i]&&coopSession->scene().life[i].downed)distress=true;
        if(distress&&coopClock-coopSOSAt>=2500){pulseFeedbackSound(7);coopSOSAt=coopClock;}
        if(coopDowned()){miningStroke.cancel();smoothInput={};scoutSub.leave();armed=false;health=0;}
        else if(health==0)health=100;
    }
    if(auto a=coopSession->takeCorrection()){
        if(coopGuest()||coopSession->hosting()){
            const double discrepancy=length(feet-a->feet);
            if(coopDowned()||!coopReadyOnce||discrepancy>.15*std::max(.01,a->height/PlayerHeight)||a->posture==Posture::Perched||a->posture==Posture::Navigator){
                feet=a->feet;vertical.reset();smoothInput={};
            }
            // Scale may still be predicted by our own wheel; host is source of
            // truth when carried or when the host rejects an impossible pose.
            if(a->posture==Posture::Perched||a->posture==Posture::Navigator){
                zoom=goalZoom=std::clamp(-std::log(a->height/PlayerHeight)/std::log(4.),0.,double(FineDepth));
                precision=int(std::round(zoom));
            }
        }
    }
}
bool Game::coopDowned() const{
    if(!coopSession||!coopSession->ready())return false;
    const auto slot=coopSession->localSlot();
    return slot<4&&coopSession->scene().life[slot].downed;
}
bool Game::coopBuildTeamSite(Cell origin){
    if(!coopSession||!coopSession->hosting()||coopSession->scene().team.present||origin.y<2||origin.y>=94)return false;
    const std::array<Cell,3> cells={origin,origin+Cell{0,1,0},origin+Cell{0,0,2}};
    for(const auto& cell:cells){
        const Vec low=cell.v();const Box cube{low,low+Vec{1,1,1}};
        if(world.overlaps(cube)||devices.contains(cell)||!validEdit({0,cell,Stone}))return false;
        for(const auto& avatar:coopSession->roster())if(avatar&&World::playerBox(avatar->feet,avatar->height/PlayerHeight).intersects(cube))return false;
    }
    if(!world.sample(0,origin+Cell{0,-1,0}).solid()||!world.sample(0,origin+Cell{0,-1,2}).solid())return false;
    if(!coopSession->installTeamSite(origin))return false;
    for(const auto& cell:cells)world.apply({0,cell,Stone,{},true});
    // 6.25 cm physical keyhole, open all the way through the stone bulkhead.
    // The 2.34 cm and 1.46 mm bodies fit; the full-size player cannot.
    const int n=subdivisions(2);
    for(int x=0;x<n;++x)world.apply({2,{origin.x*n+x,origin.y*n,origin.z*n+n/2},Air});
    notePlayerTerrainEdit(origin.v());return true;
}
bool Game::coopPlaceTeamSite(){
    if(!coopSession||!coopSession->hosting()||coopDowned()||body()<.94||level>=0)return false;
    if(coopSession->scene().team.present){message("Team gate already installed | E to cooperate");return true;}
    const Vec forward=unit(Vec{std::sin(yaw),0,-std::cos(yaw)});
    for(double distance:{3.,4.,5.}){
        Cell c=floorCell(feet+forward*distance);
        for(int rise:{0,1,-1,2})if(coopBuildTeamSite(c+Cell{0,rise,0})){
            message("Team gate: micro latch / macro rubble and beacon | E");return true;
        }
    }
    message("Find open ground with solid support to install team gate");return true;
}
bool Game::coopTeamAction(){
    if(!coopSession||!coopSession->ready())return false;
    if(coopDowned()){message("SOS active | teammate must revive you");return true;}
    const auto slot=coopSession->localSlot();if(slot>=4||!coopSession->roster()[slot])return false;
    const auto& own=*coopSession->roster()[slot];const auto eye=lifeEye(own.feet,own.height);const auto& scene=coopSession->scene();
    for(const auto& peer:coopSession->roster())if(peer&&peer->slot!=slot&&scene.life[peer->slot].downed&&
        length(eye-lifeEye(peer->feet,peer->height))<=rescueRange(own.height,peer->height)){
        const bool sent=coopSession->requestTeam(TeamAction::Revive,peer->slot,coopClock);
        message(sent?"Revive request / hold near teammate":"Revive blocked by distance or terrain");return true;
    }
    const auto& site=scene.team;if(!site.present)return false;
    if(own.height<=PlayerHeight/64.&&!site.open&&length(eye-site.latch())<=.10){
        coopSession->requestTeam(TeamAction::Latch,0,coopClock);message("Micro latch interaction requested");return true;
    }
    if(own.height>=1.4){
        if(!site.cleared&&length(eye-(site.rubble()+Vec{-.51,0,0}))<=1.65){
            coopSession->requestTeam(TeamAction::Leverage,0,coopClock);message("Macro leverage requested");return true;
        }
        if(!site.beacon&&length(eye-site.beaconPoint())<=1.65){
            coopSession->requestTeam(TeamAction::Beacon,0,coopClock);message("Resonance beacon requested");return true;
        }
    }
    return false;
}
bool Game::coopGuestEdit(bool build){
    if(!coopGuest()||!coopSession->ready()||coopDowned()||level>=0||armed)return false;
    focus();if(!target||deviceTarget||gateTarget)return false;
    Edit e{target->level,build?target->previous:target->cell,build?coopSelectedMaterial():Air,{},build&&constructionActive()};
    if(!coopSession->requestEdit(e,coopClock)){message("Co-op edit unavailable");return false;}
    message("Requested host terrain edit");return true;
}
bool Game::coopAction(){
    if(!coopSession||!coopSession->ready())return false;
    if(coopTeamAction())return true;
    const auto slot=coopSession->localSlot();
    const auto& roster=coopSession->roster();
    if(slot>=4||!roster[slot])return false;
    const auto& own=*roster[slot];
    if(own.posture==Posture::Perched||own.posture==Posture::Navigator){
        coopSession->request(own.posture==Posture::Perched?CrewAction::Dismount:CrewAction::LeaveCrew,coopClock);
        message("Requested safe dismount");return true;
    }
    for(const auto& remote:roster){
        if(!remote||remote->slot==slot||length(remote->feet-own.feet)>2.)continue;
        if((own.height>=1.4&&remote->height<=PlayerHeight/64.)||(own.height<=PlayerHeight/64.&&remote->height>=1.4)){
            coopSession->request(CrewAction::Perch,coopClock);
            message(own.height<=PlayerHeight/64.?"Shoulder perch consent toggled":"Shoulder perch request | micro teammate must consent");return true;
        }
    }
    if(coopChestAction(false))return true;
    if(coopGuest()&&coopSession->scene().scoutPresent&&length(feet-coopSession->scene().scout)<3.2){
        coopSession->request(CrewAction::Navigate,coopClock);message("Requested Scout navigator seat");return true;
    }
    return false;
}
bool Game::coopChestAction(bool deposit){
    if(!coopSession||!coopSession->ready()||coopDowned()||!coopSession->scene().chestPresent||
       length(feet-coopSession->scene().chest)>=2.)return false;
    if(coopSession->requestChest(uint8_t(coopSelectedMaterial()),deposit,coopClock))
        message(deposit?"Shared chest deposit requested":"Shared chest withdrawal requested");
    else message("Shared chest transfer unavailable");
    return true;
}
void Game::drawCoop(){
    if(!coopSession||!coopSession->ready())return;
    if(!coopAvatarMeshes[0].vertices){
        for(unsigned pose=0;pose<3;++pose){
            Geometry g;
            const double h=pose==1?.91:1.5;
            const Color suit{.31f,.39f,.43f},joint{.19f,.24f,.27f},visor{.12f,.65f,.68f};
            const double hip=h*.43,shoulder=h*.73,head=h*.90;
            for(double x:{-.105,.105}){
                g.tube({x,.12,.012},{x+(x>0?.017:-.017),hip*.51,0},.062,SuitWeaveTexture,suit,16);
                g.stone({x,hip*.51,-.018},.068,SuitArmorTexture,joint,8,16);
                g.tube({x,hip*.51,0},{x,hip,0},.083,SuitWeaveTexture,suit,16);
                g.stone({x,.11,-.045},.071,SuitRubberTexture,joint,8,16);
                g.box({x-.068,0,-.13},{x+.068,.095,.075},SuitRubberTexture,joint);
                g.box({x-.055,.13,-.084},{x+.055,hip*.48,-.044},SuitArmorTexture,suit);
            }
            g.tube({0,hip-.035,.015},{0,shoulder+.015,.015},.174,SuitWeaveTexture,suit,18);
            g.stone({0,hip+.06,.012},.15,SuitWeaveTexture,suit,8,18);
            g.box({-.155,hip+.13,-.11},{.155,shoulder+.015,-.065},SuitArmorTexture,suit);
            g.box({-.09,shoulder-.10,-.122},{.09,shoulder-.055,-.11},SuitLightTexture,visor);
            for(double side:{-1.,1.}){
                g.stone({side*.175,shoulder,0},.086,SuitArmorTexture,suit,8,18);
                g.tube({side*.185,shoulder,0},{side*.238,hip+.17,-.018},.05,SuitWeaveTexture,suit,16);
                g.stone({side*.238,hip+.17,-.018},.051,SuitRubberTexture,joint,7,12);
                g.tube({side*.238,hip+.17,-.02},{side*.257,hip+.055,-.045},.048,SuitArmorTexture,suit,16);
                g.stone({side*.257,hip+.045,-.045},.049,SuitRubberTexture,joint,8,14);
            }
            g.tube({0,shoulder+.025,0},{0,head-.08,0},.072,SuitRubberTexture,joint,16);
            g.stone({0,head,0},.135,SuitArmorTexture,suit,13,24);
            g.stone({0,head+.012,-.063},.105,RifleLensTexture,visor,12,24);
            g.box({-.16,hip+.14,.12},{.16,shoulder+.015,.205},SuitArmorTexture,joint);
            for(double side:{-1.,1.}){
                g.tube({side*.112,hip+.13,.199},{side*.112,shoulder+.005,.199},.035,SuitWeaveTexture,suit,12);
                g.box({side*.09-.018,shoulder-.012,.214},{side*.09+.018,shoulder+.025,.23},SuitLightTexture,visor);
            }
            g.tube({-.16,shoulder+.015,.19},{.16,shoulder+.015,.19},.021,SuitArmorTexture,suit,12);
            coopAvatarMeshes[pose].upload(g);
        }
        Geometry beam;
        beam.tube({0,0,0},{0,0,-.24},.025,Stone,{.87f,.95f,.67f},12);
        coopTorchMesh.upload(beam);
        Geometry anomaly;anomaly.box({-.29,.07,-.113},{.29,.48,-.105},NorthGlowTexture,{1.f,.08f,.67f});
        coopNorthAnomaly.upload(anomaly);
        Geometry chest;chest.box({-.32,0,-.23},{.32,.36,.23},Timber,{.4f,.29f,.18f});
        chest.box({-.34,.34,-.25},{.34,.48,.25},Stone,{.27f,.36f,.37f});
        for(double x:{-.2,.2})chest.box({x-.025,.05,-.25},{x+.025,.48,.25},Stone,{.3f,.4f,.43f});
        chest.box({-.045,.23,-.265},{.045,.32,-.23},Stone,{.28f,.95f,.69f});coopChestMesh.upload(chest);
        Geometry tool;tool.tube({0,0,0},{0,.31,0},.022,Timber,{.55f,.34f,.2f},8);
        tool.box({-.12,.27,-.025},{.12,.32,.025},Stone,{.5f,.57f,.58f});coopToolMesh.upload(tool);
        Geometry rifleProxy;rifleProxy.box({-.04,-.025,-.38},{.04,.08,.13},Stone,{.21f,.27f,.29f});
        rifleProxy.tube({0,.045,-.38},{0,.045,-.61},.027,Stone,{.34f,.39f,.41f},10);
        rifleProxy.box({-.03,-.11,-.12},{.03,0,-.065},Stone,{.18f,.25f,.28f});coopRifleMesh.upload(rifleProxy);
        Geometry latch;latch.box({-.012,-.016,-.018},{.012,.016,.018},BrassTexture,{.74f,.48f,.19f});
        latch.tube({0,0,0},{.017,.014,0},.004,GateRuneTexture,{.25f,.85f,.55f},8);coopLatchMesh.upload(latch);
        Geometry beacon;beacon.stone({0,0,0},.026,GateEnergyTexture,{.6f,.96f,.82f},12,20);coopBeaconMesh.upload(beacon);
        Geometry sos;sos.tube({0,0,0},{0,.18,0},.025,NorthGlowTexture,{1,.25f,.18f},12);coopSOSMesh.upload(sos);
    }
    if(!coopRadioMeshes[0].vertices){
        const Color bronze{.61f,.32f,.13f},black{.13f,.17f,.19f},metal{.36f,.43f,.44f},glass{.23f,.85f,.64f};
        for(unsigned tier=0;tier<2;++tier){
            Geometry g;const double w=tier?.12:.084,h=tier?.29:.23,d=tier?.055:.044;
            g.box({-w,0,-d},{w,h,d},SuitRubberTexture,black);
            g.box({-w*.91,.018,-d-.003},{w*.91,h-.014,d+.003},BrassTexture,bronze);
            g.box({-w*.82,.035,d+.005},{w*.82,h-.024,d+.015},SuitArmorTexture,metal);
            for(double x:{-w*.88,w*.88})for(double y:{.025,h-.025})
                g.stone({x,y,d+.015},.009,BrassTexture,black,5,10);
            g.box({-w*.66,h*.55,d+.016},{w*.66,h*.81,d+.025},RifleLensTexture,{.06f,.21f,.19f});
            for(unsigned i=0;i<4;++i)g.box({-w*.52+i*w*.29,h*.59,d+.026},{-w*.35+i*w*.29,h*.67+i*.008,d+.029},SuitLightTexture,glass);
            for(unsigned i=0;i<6;++i)g.box({-w*.66,.045+i*.013,d+.016},{w*.66,.049+i*.013,d+.022},SuitRubberTexture,black);
            g.tube({w*.54,h,0},{w*.54,h+.16,0},.012,BrassTexture,bronze,12);
            g.tube({w*.54,h+.10,0},{w*.54,h+.22,0},.008,SuitRubberTexture,black,12);
            g.tube({-w*.52,h,0},{-w*.52,h+.026,0},.027,Stone,black,16);
            g.box({-w-.012,h*.35,-.025},{-w,h*.65,.022},SuitRubberTexture,black);
            if(tier){
                for(double x:{-w*.49,w*.49}){
                    g.tube({x,.103,d+.018},{x,.17,d+.018},.019,RifleLensTexture,{.8f,.42f,.12f},16);
                    g.tube({x,.106,d+.021},{x,.165,d+.021},.009,GateEnergyTexture,{.54f,.94f,.82f},12);
                }
                g.stone({0,.035,d+.02},.018,NorthGlowTexture,{.8f,.28f,.10f},8,12);
            }
            coopRadioMeshes[tier].upload(g);
        }
        Geometry tower;
        tower.box({-.52,0,-.52},{.52,.18,.52},Stone,{.37f,.36f,.32f});
        tower.box({-.36,.18,-.30},{.36,.88,.30},SuitArmorTexture,metal);
        tower.box({-.29,.29,.31},{.29,.74,.345},BrassTexture,bronze);
        for(double x:{-.17,0.,.17}){
            tower.tube({x,.36,.355},{x,.65,.355},.069,RifleLensTexture,{.6f,.36f,.14f},16);
            tower.tube({x,.4,.37},{x,.63,.37},.034,GateEnergyTexture,{.36f,.87f,.63f},12);
            tower.tube({x,.32,.355},{x,.39,.355},.078,BrassTexture,bronze,12);
        }
        tower.tube({0,.88,0},{0,2.61,0},.038,BrassTexture,bronze,16);
        for(double side:{-1.,1.}){
            tower.tube({side*.34,.20,0},{0,2.15,0},.025,SuitArmorTexture,metal,10);
            tower.tube({0,1.31,0},{side*.79,1.31,0},.025,BrassTexture,bronze,10);
            tower.tube({0,2.05,0},{side*.52,2.05,0},.018,BrassTexture,bronze,10);
            tower.stone({side*.79,1.31,0},.047,GateEnergyTexture,glass,8,12);
            tower.tube({side*.52,2.05,0},{side*.52,2.40,0},.018,SuitRubberTexture,black,10);
        }
        tower.stone({0,2.61,0},.069,GateEnergyTexture,glass,12,16);
        coopRadioMeshes[2].upload(tower);
    }
    const auto& radios=coopSession->scene().radios;
    for(const auto& u:radios.units)if(!coopProofHideRadio&&u.tier&&u.dropped)renderer.draw(coopRadioMeshes[u.tier-1],u.point,u.scale);
    if(!coopProofHideRadio&&radios.relay)renderer.draw(coopRadioMeshes[2],radios.tower);
    const auto ownSlot=coopSession->localSlot();
    if(ownSlot<4){
        const auto& u=radios.units[ownSlot];
        if(u.tier&&!u.dropped&&!coopProofHideRadio&&!coopProofHideActors&&(!armed||coopRadioTx)){
            const double s=body();const auto forward=viewDirection(yaw,pitch);
            const auto right=Vec{std::cos(yaw),0,std::sin(yaw)};
            auto place=camera()+forward*(.54*s)+right*(.19*s)+Vec{0,-.27*s,0};
            renderer.draw(coopRadioMeshes[u.tier-1],place,s,-yaw);
        }
    }
    const auto& scene=coopSession->scene();
    if(scene.chestPresent)renderer.draw(coopChestMesh,scene.chest);
    if(scene.northPresent&&scene.northAnomaly)
        renderer.draw(coopNorthAnomaly,scene.northHome+Vec{.5,1.02,.5},1,0,nullptr,.9f);
    if(scene.team.present){
        if(!scene.team.open)renderer.draw(coopLatchMesh,scene.team.latch());
        if(scene.team.beacon)renderer.draw(coopBeaconMesh,scene.team.beaconLight(),1,0,nullptr,1.f);
    }
    if(coopProofHideActors)return;
    for(uint8_t slot=0;slot<4;++slot){
        if(slot==coopSession->localSlot())continue;
        auto a=coopSession->visual(slot,coopClock);if(!a)continue;
        const double s=a->height/PlayerHeight;
        const unsigned pose=scene.life[slot].downed?1:a->posture==Posture::Crouch?1:a->posture==Posture::Swim?2:0;
        renderer.draw(coopAvatarMeshes[pose],a->feet,s,-a->yaw,nullptr,0,0,0,false,a->posture==Posture::Swim?-.9:0.);
        if(scene.life[slot].downed){renderer.draw(coopSOSMesh,a->feet+Vec{0,a->height*.8,0},s,0,nullptr,1.f);continue;}
        if(!coopProofHideRadio&&radios.units[slot].tier&&!radios.units[slot].dropped)
            renderer.draw(coopRadioMeshes[radios.units[slot].tier-1],a->feet+Vec{std::cos(a->yaw)*.24*s,.63*s,std::sin(a->yaw)*.24*s},s,-a->yaw);
        if(a->tool)renderer.draw(a->tool==PulseRifle?coopRifleMesh:coopToolMesh,
            a->feet+Vec{std::cos(a->yaw)*.26*s,.67*s,std::sin(a->yaw)*.26*s},s,-a->yaw);
        if(a->torch)renderer.draw(coopTorchMesh,a->feet+Vec{0,1.33*s,0},s,-a->yaw,nullptr,.6f,0,0,false,a->pitch);
    }
}

void Game::verifyCoopRender(const std::filesystem::path& data,const std::filesystem::path& prefix){
    readOnly();level=family=-1;zoom=goalZoom=0;precision=0;
    witness.active=armed=flashlight=crouched=flying=false;swimming.reset();
    if(!world.seed)throw std::runtime_error("Co-op capture requires seeded surface");
    std::optional<fractal::Anchor> anchor;
    for(int ring=0;ring<=5&&!anchor;++ring)for(int z=-ring;z<=ring&&!anchor;++z)for(int x=-ring;x<=ring&&!anchor;++x){
        if(std::max(std::abs(x),std::abs(z))!=ring)continue;
        world.require(x,z);
        for(const auto& p:shorestory::places(world,x,z,*world.seed)){
            if(p.kind!=shorestory::Kind::Boulder)continue;
            auto a=fractal::Anchor{fractal::Kind::Coast,p.base,p.key};
            if(!admitFractal(a))continue;
            Vec base=a.base+Vec{0,.006,.335};
            double top=shorestory::roofAt(world,base);
            for(double dx:{-.24,0.,.24})for(double dz:{-.24,0.,.24})top=std::max(top,shorestory::roofAt(world,base+Vec{dx,0,dz}));
            base.y=top+.005;
            if(!std::isfinite(top)||world.overlaps(base,1.)||world.waterAt(base))continue;
            anchor=a;feet=base;break;
        }
    }
    if(!anchor)throw std::runtime_error("No natural boulder co-op host found");
    const Vec hostFeet=feet;
    yaw=0;pitch=-.2;solarClock=solarcycle::CycleSeconds*.44;night=false;
    world.stream(floorCell(feet),2);renderer.graphics().preset(3);
    if(!startCoopHost({0x7f000001,0},87654321,false))throw std::runtime_error("Co-op host proof failed to bind");
    // Exercise the production guest Game integration and a real in-memory
    // World, rather than merely proving the intermediate wire message.
    auto guestGame=std::make_unique<Game>(renderer,data,std::filesystem::path{},false,true);
    if(!guestGame->startCoopGuest({*coopSession->local(),87654321},4321))
        throw std::runtime_error("Co-op guest proof failed to join");
    auto tickGames=[&](unsigned count){
        for(unsigned i=0;i<count;++i){
            coopTick(.01);guestGame->coopTick(.01);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    tickGames(85);
    if(!guestGame->coopSession->ready()||guestGame->world.seed!=world.seed)
        throw std::runtime_error("Actual guest Game replica failed to receive host seed");
    const Cell fixture=floorCell((hostFeet+Vec{8,2,8})*subdivisions(3));
    const Edit roof{3,fixture,Stone,SoilHeights{0,128,192,256},true};
    if(world.apply(roof)==0)throw std::runtime_error("Co-op proof fixture roof edit unavailable");
    const Cell fixtureDevice=floorCell(hostFeet+Vec{8,1,8});
    devices.insert_or_assign(fixtureDevice,Device{RoofTile,true,{0,1,0}});
    tickGames(85);
    if(guestGame->world.edits().size()!=world.edits().size()||
       !std::equal(guestGame->world.edits().begin(),guestGame->world.edits().end(),world.edits().begin(),equalEdit)||
       !guestGame->devices.contains(fixtureDevice)||guestGame->devices.at(fixtureDevice).id!=RoofTile)
        throw std::runtime_error("Actual guest world roof/device replica differs from host");
    std::cout<<"PASS native co-op guest Game: host seed, shaped roof edit and mounted roof device replicated without save writes\n";
    // Explicit dummy-only audio path through the production Game objects.
    // No microphone, audio file, or external peer is used.
    SDL_SetHint("SDL_AUDIODRIVER","dummy");
    if(SDL_InitSubSystem(0x10)!=0||!SDL_GetCurrentAudioDriver()||std::string_view(SDL_GetCurrentAudioDriver())!="dummy")
        throw std::runtime_error("Co-op native voice proof requires SDL dummy audio; no capture attempted");
    scale::voice::Key fixtureKey{};fixtureKey[0]=89;fixtureKey[31]=41;
    scale::voice::Settings listen{};listen.mode=scale::voice::Mode::Listen;
    if(!enableCoopVoice(fixtureKey,listen)||!guestGame->enableCoopVoice(fixtureKey,listen))
        throw std::runtime_error("Co-op native voice opt-in failed");
    scale::voice::wipeKey(fixtureKey);
    scale::voice::Pcm fixturePcm{};fixturePcm.fill(900); // numeric dummy input only
    for(unsigned i=0;i<12;++i){
        if(!coopSession->submitVoice(fixturePcm,coopClock))throw std::runtime_error("Co-op native encrypted voice send failed");
        tickGames(2);guestGame->voiceFrame(true,false);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    scale::voice::wipePcm(fixturePcm);
    if(!guestGame->coopVoice->playing()||guestGame->coopVoice->recording()||guestGame->coopVoice->mixedBlocks==0)
        throw std::runtime_error("Native guest did not consume encrypted voice through spatial mixer");
    guestGame->voiceFrame(false,false);
    if(guestGame->coopVoice->playing()||guestGame->coopVoice->recording())
        throw std::runtime_error("Native guest focus-loss audio did not close");
    guestGame->coopVoice.reset();coopVoice.reset();guestGame->coopSession->disableVoice();coopSession->disableVoice();
    SDL_QuitSubSystem(0x10);
    message("Co-op host ready | E for crew");
    std::cout<<"PASS native encrypted co-op voice: production guest, dummy-only listening, spatial frames and focus-loss close\n";
    auto guest=std::move(guestGame->coopSession);
    Avatar small=*coopSession->roster()[1];guestGame.reset();
    const auto pump=[&](unsigned count,bool acceptFeet=true){
        for(unsigned i=0;i<count;++i){
            coopTick(.01);guest->tick(coopClock,small);
            if(auto w=guest->takeWorld()){if(w->seed!=*world.seed)throw std::runtime_error("Co-op proof seed mismatch");}
            if(auto correction=guest->takeCorrection();correction&&acceptFeet)small=*correction;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    pump(80);
    if(!guest->ready()||!coopSession->roster()[1])throw std::runtime_error("Co-op proof snapshot not admitted");
    small.height=PlayerHeight/64.;small.torch=true;
    pump(60,false);
    if(coopSession->roster()[1]->height!=PlayerHeight/64.)throw std::runtime_error("Co-op proof exact micro scale rejected");
    const auto aimAt=[&](Vec point){const Vec d=point-camera();yaw=std::atan2(d.x,-d.z);pitch=std::atan2(d.y,std::hypot(d.x,d.z));};
    auto shot=[&](const char* label){
        for(unsigned i=0;i<12;++i)draw(480,270);
        draw(1280,720);renderer.settle();capture(prefix.string()+"-"+label+".ppm");
    };
    const auto micro=*coopSession->roster()[1];
    crouched=true;aimAt(micro.feet+Vec{.055,micro.height*.5,0});
    // Matched camera, chest, roster and lighting; only avatar mesh submission
    // is disabled in the control. Do not count a chest/HUD change as a peer.
    coopProofHideActors=true;shot("coop-macro-control");coopProofHideActors=false;
    shot("coop-macro-micro");
    // Real micro guest looking up at the actual macro host from the ground.
    auto authority=std::move(coopSession);coopSession=std::move(guest);
    feet=small.feet;zoom=goalZoom=3.;precision=3;crouched=false;refreshFractal();
    aimAt(hostFeet+Vec{0,.78,0});shot("coop-micro-giant");
    guest=std::move(coopSession);coopSession=std::move(authority);
    feet=hostFeet;zoom=goalZoom=0;precision=0;clearFractal();crouched=false;yaw=0;pitch=0;
    if(!guest->request(CrewAction::Perch,coopClock))throw std::runtime_error("Co-op perch consent failed");
    pump(30,false);
    if(!coopSession->roster()[1]->consent||!coopSession->request(CrewAction::Perch,coopClock))
        throw std::runtime_error("Co-op perch host admission failed");
    pump(30);
    if(small.posture!=Posture::Perched||small.carrier!=0)throw std::runtime_error("Co-op perch pose not replicated");
    authority=std::move(coopSession);coopSession=std::move(guest);
    feet=small.feet;zoom=goalZoom=3.;precision=3;refreshFractal();
    aimAt(hostFeet+Vec{0,1.28,0});shot("coop-shoulder-giant");
    guest=std::move(coopSession);coopSession=std::move(authority);
    feet=hostFeet;zoom=goalZoom=0;precision=0;clearFractal();
    // Third real loopback participant frames both carrier and rider together.
    auto observer=std::make_unique<Session>();
    if(!observer->join({0x7f000001,0},{*coopSession->local(),87654321},4322,coopClock))
        throw std::runtime_error("Co-op overview peer join failed");
    Avatar observerPose=coopAvatar();
    for(unsigned i=0;i<80;++i){
        pump(1);observer->tick(coopClock,observerPose);
        if(auto c=observer->takeCorrection())observerPose=*c;
    }
    if(!observer->ready()||!observer->roster()[0]||!observer->roster()[1]||
       observer->roster()[1]->posture!=Posture::Perched)throw std::runtime_error("Co-op overview roster failed");
    authority=std::move(coopSession);coopSession=std::move(observer);
    // Put the overview camera outside the carrier's body even if every
    // natural standing point around the boulder is underwater or obstructed.
    // It is a framed observer view, not a fabricated or resized avatar.
    bool framed=false;
    const Vec target=hostFeet+Vec{.13,.85,0};
    for(double distance:{2.3,2.8,3.5}){
        if(framed)break;
        for(Vec dir:{Vec{0,0,-1},Vec{1,0,-1},Vec{-1,0,-1},Vec{1,0,0},Vec{-1,0,0},Vec{0,0,1}}){
            Vec p=hostFeet+unit(dir)*distance+Vec{0,.18,0};
            for(double rise:{0.,.5,1.0}){
                Vec at=p+Vec{0,rise,0};Vec eye=at+Vec{0,EyeHeight,0};
                if(world.overlaps(at,1.)||world.waterAt(eye))continue;
                const Vec ray=target-eye;const double range=length(ray);
                auto hit=world.ray(eye,unit(ray),0,range);
                if(hit&&hit->distance<range-.12)continue;
                feet=at;framed=true;break;
            }
            if(framed)break;
        }
    }
    if(!framed)throw std::runtime_error("No clear third-peer overview camera");
    aimAt(target);shot("coop-shoulder-pair");
    observer=std::move(coopSession);coopSession=std::move(authority);observer->close();
    feet=hostFeet;
    if(!guest->request(CrewAction::Dismount,coopClock))throw std::runtime_error("Co-op dismount request failed");
    pump(40);
    if(small.posture!=Posture::Stand)throw std::runtime_error("Co-op safe dismount failed");
    auto actual=*coopSession->roster()[1];crouched=true;aimAt(actual.feet+Vec{.055,actual.height*.5,0});shot("coop-dismounted");
    // After the six existing matched captures, verify an actual authored
    // cooperative bulkhead and narrow passage in the disposable proof world.
    const Cell site{20,61,20};
    for(int x=18;x<=22;++x)for(int z=19;z<=24;++z)
        world.apply({0,{x,60,z},Stone,{},true});
    feet={18.5,61.001,20.5};crouched=false;yaw=0;pitch=0;zoom=goalZoom=0;precision=0;
    pump(10,false);
    if(!coopBuildTeamSite(site))throw std::runtime_error("Native team gate could not be installed");
    const Vec passage{20.5,61.001,20.53125};
    if(!world.overlaps(passage,1.)||world.overlaps(passage,1./64.))
        throw std::runtime_error("Physical keyhole failed macro obstruction or micro clearance");
    feet={19.3,61.001,20.5};pump(5,false);
    if(coopSession->requestTeam(TeamAction::Latch,0,coopClock))
        throw std::runtime_error("Macro player illegally latched gate");
    if(!coopSession->requestTeam(TeamAction::Beacon,0,coopClock))
        throw std::runtime_error("Native macro beacon activation failed");
    feet={19.2,61.001,22.5};pump(5,false);
    if(!coopSession->requestTeam(TeamAction::Leverage,0,coopClock)||world.sample(0,site+Cell{0,0,2}).solid())
        throw std::runtime_error("Native macro leverage did not remove rubble");
    zoom=goalZoom=3;precision=3;
    feet={21.040,61.015,20.53125};pump(5,false);
    if(!coopSession->requestTeam(TeamAction::Latch,0,coopClock)||world.overlaps(passage,1.))
        throw std::runtime_error("Native micro latch failed to open macro route");
    pump(35,false);
    if(!guest->scene().team.open||!guest->scene().team.cleared||!guest->scene().team.beacon)
        throw std::runtime_error("Native team site did not replicate");
    std::cout<<"PASS native asymmetric gate: physical vent clearance, macro beacon, rubble removal, micro latch and shared state\n";
    // The inherited avatar captures stay Ultra. Close-range radio product
    // framing uses the High materials with short scenery draw distance to
    // keep the real submitted packet inside the existing portable budget.
    renderer.graphics().preset(2);renderer.graphics().distance=1;renderer.graphics().foliage=1;
    // Real recipe/stock and saved-state path in the disposable game world.
    using scale::radio::Action;
    zoom=goalZoom=0;precision=0;crouched=false;clearFractal();
    const auto radioRecipe=[&](Action action){pump(5,false);if(!coopSession->requestRadio(action,0,coopClock))
        throw std::runtime_error("Native radio recipe rejected: "+std::to_string(unsigned(action)));};
    bag[Timber]=FullBlock;bag[Copper]=6*FullBlock;bag[Quartz]=6*FullBlock;bag[Iron]=3*FullBlock;
    feet=CraftTable.v()+Vec{1.5,.05,.5};yaw=0;pitch=0;
    radioRecipe(Action::Resin);radioRecipe(Action::Walkie);
    if(bag[Timber]||bag[Copper]!=4*FullBlock||bag[Quartz]!=5*FullBlock)
        throw std::runtime_error("Native walkie stock not conserved");
    feet=hostFeet;pitch=-.10;yaw=0;pump(5,false);
    coopProofHideRadio=true;shot("coop-radio-control");coopProofHideRadio=false;shot("coop-radio-walkie");
    // Stable dry physical floor; camera sees the same speaker model that
    // other players receive through the authoritative radio snapshot.
    feet={19.2,61.001,23.5};yaw=Pi/2;pitch=-.6;
    radioRecipe(Action::Drop);pump(10,false);
    const auto speaker=coopSession->scene().radios.units[0].point;
    if(!guest->scene().radios.units[0].dropped)throw std::runtime_error("Native dropped speaker snapshot absent");
    const auto pickupFeet=feet;
    feet=speaker+Vec{0,.012,.46};zoom=goalZoom=1.;precision=1;aimAt(speaker+Vec{0,.18,0});shot("coop-radio-speaker");
    feet=pickupFeet;zoom=goalZoom=0;precision=0;
    if(!coopSession->requestRadio(Action::PickUp,0,coopClock))throw std::runtime_error("Native speaker pickup rejected");
    // Search the actual seeded coastal terrain for a submerged reef-bottom
    // site with 1.5m water overhead; no fabricated pearl or water asset.
    bool foundReef=false;
    for(int x=-104;x<=-84&&!foundReef;x+=2)for(int z=-12;z<=12&&!foundReef;z+=2){
        world.require(int(std::floor(x/32.)),int(std::floor(z/32.)));
        for(int y=8;y<29;++y){
            Vec p{double(x)+.5,double(y),double(z)+.5};const auto eye=lifeEye(p,PlayerHeight);
            if(!world.overlaps(p,1.)&&world.waterAt(eye)&&world.waterAt(eye+Vec{0,1.5,0})&&world.ray(eye,{0,-1,0},0,4.)){
                feet=p;foundReef=true;break;
            }
        }
    }
    if(!foundReef)throw std::runtime_error("Native radio pearl site not found");
    radioRecipe(Action::Pearl);
    feet=CampStation.v()+Vec{1.5,.05,.5};yaw=0;pitch=0;
    radioRecipe(Action::Amber);radioRecipe(Action::Deep);
    feet=hostFeet;pitch=-.10;yaw=0;pump(5,false);shot("coop-radio-deep");
    // Use the camp's real coordinates, with an independent solid test slab
    // for the placement support so the proof is deterministic across seeds.
    for(int x=-5;x<=1;++x)for(int z=-6;z<=-1;++z)world.apply({0,{x,30,z},Stone,{},true});
    feet={-2.5,31.001,-2.5};yaw=0;pitch=0;radioRecipe(Action::Relay);pump(10,false);
    const auto tower=coopSession->scene().radios.tower;
    if(!guest->scene().radios.relay||bag[Copper]||bag[Quartz]||bag[Iron])
        throw std::runtime_error("Native relay not replicated or stock not conserved");
    // Hide handset for the tower picture, not the tower itself.
    coopProofHideActors=true;feet=tower+Vec{1.2,.01,3.2};aimAt(tower+Vec{0,1.25,0});shot("coop-radio-relay");coopProofHideActors=false;
    const auto sidecar=std::filesystem::path(prefix.string()+"-proof.scale-radio");
    if(!configureCoopRadios(sidecar))throw std::runtime_error("Native radio sidecar setup failed");
    closeCoopRadios();
    if(!std::filesystem::exists(sidecar)||!configureCoopRadios(sidecar))throw std::runtime_error("Native radio sidecar save/reload failed");
    coopRadioFile.clear();
    const auto state=coopSession->saveRadios();
    auto saved=scale::radio::restore(state);if(!saved||!saved->relay||saved->units[0].tier!=2||!coopSession->loadRadios(state))
        throw std::runtime_error("Native radio persistence rejected");
    // Actual Game-to-Game radio audio via the shipped dummy SDL path.
    // Rejoin at the disposable camp fixture and use guest-owned host stock.
    guest->close();for(unsigned i=0;i<25;++i){coopTick(.01);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    feet={-2.5,31.001,-2.5};yaw=0;pitch=0;
    auto radioGuest=std::make_unique<Game>(renderer,data,std::filesystem::path{},false,true);
    if(!radioGuest->startCoopGuest({*coopSession->local(),87654321},5432))throw std::runtime_error("Native radio guest join rejected");
    auto radioPump=[&](unsigned count){for(unsigned i=0;i<count;++i){coopTick(.01);radioGuest->coopTick(.01);std::this_thread::sleep_for(std::chrono::milliseconds(1));}};
    radioPump(90);
    const auto peer=radioGuest->coopSession->localSlot();
    if(peer>=4||!radioGuest->coopSession->ready())throw std::runtime_error("Native radio guest not ready");
    coopStocks[peer][Timber]=FullBlock;coopStocks[peer][Copper]=2*FullBlock;coopStocks[peer][Quartz]=FullBlock;
    if(!radioGuest->coopSession->requestRadio(Action::Resin,0,coopClock)||!radioGuest->coopSession->requestRadio(Action::Walkie,0,coopClock))
        throw std::runtime_error("Native radio guest craft request failed");
    radioPump(30);
    if(radioGuest->coopSession->scene().radios.units[peer].tier!=1||coopStocks[peer][Copper]||coopStocks[peer][Quartz]||coopStocks[peer][Timber])
        throw std::runtime_error("Native guest stock or radio replication failed");
    SDL_SetHint("SDL_AUDIODRIVER","dummy");
    if(SDL_InitSubSystem(0x10)!=0||!SDL_GetCurrentAudioDriver()||std::string_view(SDL_GetCurrentAudioDriver())!="dummy")
        throw std::runtime_error("Native radio requires dummy audio");
    scale::voice::Key radioKey{};radioKey[0]=77;radioKey[31]=24;
    if(!enableCoopVoice(radioKey,listen)||!radioGuest->enableCoopVoice(radioKey,listen))
        throw std::runtime_error("Native radio voice opt-in failed");
    scale::voice::wipeKey(radioKey);
    radioGuest->coopEchoOptIn=true;
    if(!coopSession->requestRadio(Action::ConsentOn,0,coopClock)||!radioGuest->coopSession->requestRadio(Action::ConsentOn,0,coopClock))
        throw std::runtime_error("Native radio consent request failed");
    radioPump(15);
    scale::voice::Pcm radioPcm{};radioPcm.fill(850);
    for(unsigned i=0;i<12;++i){
        if(!coopSession->submitVoice(radioPcm,coopClock,1,true))throw std::runtime_error("Native radio send rejected");
        radioPump(2);radioGuest->voiceFrame(true,false);std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    if(!radioGuest->coopVoice->mixedBlocks||radioGuest->coopVoiceRoutes[0]!=1||!radioGuest->coopEcho[0].size()||radioGuest->coopVoice->recording())
        throw std::runtime_error("Native radio audio/consented buffer proof failed");
    radioGuest->coopEchoOptIn=false;radioGuest->coopSession->requestRadio(Action::ConsentOff,0,coopClock);
    radioGuest->voiceFrame(true,false);
    if(radioGuest->coopEcho[0].size())throw std::runtime_error("Native radio consent revocation failed to purge");
    scale::voice::wipePcm(radioPcm);
    radioGuest->voiceFrame(false,false);radioGuest->coopVoice.reset();coopVoice.reset();
    radioGuest->coopSession->disableVoice();coopSession->disableVoice();
    // Exercise the actual pause button and drawer hitboxes, with a live
    // admitted crew and a synthetic private key. All audio remains SDL dummy.
    using scale::coopui::Control;
    // Keep this guest live while stale synthetic participants from former
    // capture views time out. The roster then reflects two actual peers.
    radioPump(1600);
    key(platform::Escape);
    const auto pauseButton=menuui::coopPauseButton(1280,720,!worldTitle.empty());
    settingsClick(pauseButton.x+pauseButton.w*.5f,pauseButton.y+pauseButton.h*.5f,1280,720);
    if(!coopDrawer||!paused||coopLoopback)throw std::runtime_error("Native co-op pause drawer failed");
    key(platform::Escape);
    for(int i=0;i<5;++i)key(platform::Up);
    for(int i=0;i<5;++i)key(platform::Down);
    if(pauseSelection!=5)throw std::runtime_error("Native controller-style navigation could not focus co-op side button");
    key(platform::Enter);
    if(!coopDrawer)throw std::runtime_error("Native controller-style confirmation did not open drawer");
    auto ui=scale::coopui::layout(1280,720);
    const auto click=[&](Control c){auto r=ui.box(c);settingsClick(r.x+r.w*.5f,r.y+r.h*.5f,1280,720);};
    click(Control::Copy);
    if(!coopAdvertised)throw std::runtime_error("Native copy invite address absent");
    // Clipboard is the controlled offscreen/Xvfb test environment, not the user's.
    auto inviteSecret=makeJoinSecret({*coopAdvertised,coopSession->invitation()});
    char* copiedInvite=SDL_GetClipboardText();
    const bool clipboardOk=copiedInvite&&std::string_view(copiedInvite)==inviteSecret;
    if(copiedInvite)SDL_free(copiedInvite);
    SDL_SetClipboardText("");
    if(!clipboardOk||!parseJoinSecret(inviteSecret))throw std::runtime_error("Native clipboard invite roundtrip rejected");
    shot("coop-ui-lobby");
    auto voiceKeyFile=std::filesystem::path(prefix.string()+"-fixture.key");
    {std::ofstream out(voiceKeyFile);out<<"71"<<std::string(62,'1');}
    click(Control::KeyFile);coopText(voiceKeyFile.string());key(platform::Enter);click(Control::LoadKey);
    if(!coopVoice||!coopSession->voiceEnabled()||coopVoice->recording())throw std::runtime_error("Native UI voice-key load failed");
    auto testKey=scale::voice::loadKey(voiceKeyFile);
    if(!testKey||!radioGuest->enableCoopVoice(*testKey,listen))throw std::runtime_error("Native UI peer voice key failed");
    scale::voice::wipeKey(*testKey);std::filesystem::remove(voiceKeyFile);
    click(Control::Mode);
    if(coopDraftVoice.mode!=scale::voice::Mode::PushToTalk||coopVoice->recording())throw std::runtime_error("Native mic mode selector failed");
    auto slider=ui.box(Control::Proximity);settingsClick(slider.x+slider.w*.76f,slider.y+slider.h*.5f,1280,720);
    if(coopDraftVoice.volume<=0.f||coopDraftVoice.volume>=1.f)throw std::runtime_error("Native volume slider failed");
    click(Control::Device); // explicitly enumerate dummy device; never open actual mic
    click(Control::Loopback);
    if(!coopLoopback||!coopLoopback->recording()||coopVoice->recording())throw std::runtime_error("Native local test did not open isolated dummy capture");
    for(unsigned i=0;i<12;++i){
        radioPump(2);coopCommsFrame(true,.02);std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    if(!coopLoopbackMixed||!coopLoopback->playing())throw std::runtime_error("Native local loopback did not process dummy input");
    shot("coop-ui-loopback");
    coopCommsFrame(false,.01);
    if(coopLoopback||coopVoice->recording())throw std::runtime_error("Native loopback focus loss did not close capture");
    click(Control::Pitch);
    click(Control::Close);
    if(coopDrawer||!paused)throw std::runtime_error("Native close drawer did not restore pause");
    key(platform::Escape);
    if(paused||!wantsCapture())throw std::runtime_error("Native close pause did not restore play");
    scale::voice::Pcm uiPcm{};uiPcm.fill(800);
    if(!radioGuest->coopSession->submitVoice(uiPcm,radioGuest->coopClock,1))throw std::runtime_error("Native radio HUD sender failed");
    radioPump(8);voiceFrame(true,false);
    if(!coopSignal()||!coopRadioLast[peer])throw std::runtime_error("Native radio HUD signal or voice pip missing");
    scale::voice::wipePcm(uiPcm);
    for(Vec offset:{Vec{-2.5,.002,0},Vec{2.5,.002,0},Vec{0,.002,2.5},Vec{0,.002,-2.5}}){
        const auto candidate=radioGuest->feet+offset;
        if(!world.overlaps(candidate,1.)&&!world.waterAt(candidate)){feet=candidate;break;}
    }
    radioPump(5);aimAt(radioGuest->feet+Vec{0,.9,0});shot("coop-ui-hud");
    radioGuest->voiceFrame(false,false);voiceFrame(false,false);radioGuest->coopVoice.reset();coopVoice.reset();
    radioGuest->coopSession->disableVoice();coopSession->disableVoice();radioGuest->coopSession->close();
    SDL_QuitSubSystem(0x10);
    std::cout<<"PASS native co-op UI: real pause drawer, private invite, key/mode/device/volume/pitch, dummy local loopback, focus-loss closure and live radio signal/pips\n";
    // A separately opened disposable world verifies the actual host and join
    // UI actions without using any saved world or connecting to a public peer.
    auto uiHost=std::make_unique<Game>(renderer,data,std::filesystem::path{},false,true);
    auto uiPeer=std::make_unique<Game>(renderer,data,std::filesystem::path{},false,true);
    uiHost->openCoopDrawer(true);uiPeer->openCoopDrawer(true);
    if(uiHost->coopSession||uiPeer->coopSession||uiHost->coopLoopback||uiPeer->coopLoopback)throw std::runtime_error("Native offline UI opened a socket/device");
    UdpSocket probe;if(!probe.open({0x7f000001,0}))throw std::runtime_error("Native UI fixture port unavailable");
    auto endpoint=probe.local();probe.close();if(!endpoint)throw std::runtime_error("Native UI fixture address unavailable");
    uiHost->coopEndpoint=formatAddress(*endpoint);
    auto hostButton=ui.box(Control::Host);uiHost->settingsClick(hostButton.x+hostButton.w*.5f,hostButton.y+hostButton.h*.5f,1280,720);
    if(!uiHost->coopSession||!uiHost->coopSession->hosting())throw std::runtime_error("Native UI host button failed");
    if(!uiPeer->beginLanScan(*endpoint))throw std::runtime_error("Native UI LAN scan fixture failed");
    for(unsigned i=0;i<30;++i){uiHost->coopTick(.01);uiPeer->coopCommsFrame(true,.01);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    auto joinButton=ui.box(Control::JoinLan);uiPeer->settingsClick(joinButton.x+joinButton.w*.5f,joinButton.y+joinButton.h*.5f,1280,720);
    for(unsigned i=0;i<90;++i){uiHost->coopTick(.01);if(uiPeer->coopSession)uiPeer->coopTick(.01);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    if(!uiPeer->coopSession||!uiPeer->coopSession->ready()||uiHost->world.seed!=uiPeer->world.seed)
        throw std::runtime_error("Native real drawer LAN join did not replicate world");
    uiHost->coopSession->close();uiPeer->coopSession->close();
    std::cout<<"PASS native co-op lobby actions: offline drawer, actual host button and loopback LAN-discovered join, no saved world writes\n";
    std::cout<<"PASS native physical radios: actual workbench stock, reef pearl, Field Workshop upgrade, drop/pickup, shared relay and save reload; actual dummy-only guest radio playback and consent purge\n";
    coopSession->close();guest->close();coopSession.reset();
    std::cout<<"PASS native co-op boulder: actual loopback guest, exact 2.34375 cm, consented shoulder, safe dismount; matched control and five live frames\n";
}
