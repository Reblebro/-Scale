#pragma once
#include "net-session.hpp"
#include "vr-rig.hpp"
#include "vr-terrain.hpp"
#include <fstream>
#include <memory>

namespace scalevr::coop {
using namespace scale::net;
namespace voice=scale::voice;
namespace radio=scale::radio;
struct Config {
    Invite invite{};
    voice::Mode voiceMode=voice::Mode::Muted;
    bool radio=false;
};
inline std::optional<Config> parseConfig(std::string_view bytes){
    if(bytes.empty()||bytes.size()>180)return {};
    std::istringstream in{std::string(bytes)}; std::string address,mode,route,extra;
    if(!(in>>address>>mode>>route)||in>>extra)return {};
    Config c{};
    if(auto secret=parseJoinSecret(address))c.invite=*secret;
    else if(auto ip=parseAddress(address);ip&&ip->ip&&ip->port)c.invite={*ip,0};
    else return {};
    if(mode=="listen")c.voiceMode=voice::Mode::Listen;
    else if(mode=="ptt")c.voiceMode=voice::Mode::PushToTalk;
    else if(mode=="open")c.voiceMode=voice::Mode::OpenMic;
    else if(mode!="muted")return {};
    if(route=="radio")c.radio=true;
    else if(route!="proximity")return {};
    return c;
}
// Same validated desktop wire protocol. No socket in the default constructor.
// The lab owns only an ephemeral replica, never a desktop or Quest save.
class Client {
    Session session_;
    std::optional<voice::Key> key_;
    Config config_{};
    std::optional<SharedWorld> snapshot_;
    std::unique_ptr<World> terrain_;
    Cell region_{};
    Avatar local_{};
    bool initialized_=false,haveAuthority_=false;
    uint64_t nextAudio_=0;
    std::array<voice::Jitter,4> jitter_{};
    std::array<voice::SpatialMixer,4> spatial_{};
    std::array<radio::Filter,4> filters_{};
    std::array<uint8_t,4> routes_{};
    std::array<uint32_t,4> epochs_{};
    std::array<uint64_t,4> lastVoice_{};
    bool audioActive_=false,muted_=false;
    static Cell region(Vec p){Cell c=parent(floorCell(p),32);c.y=0;return c;}
    static bool sameEdit(const Edit& a,const Edit& b){
        return a.level==b.level&&a.position==b.position&&a.id==b.id&&a.surface==b.surface&&a.architectural==b.architectural;
    }
    bool nearby(const Edit& e)const{
        const auto c=parent(parent(e.position,subdivisions(e.level)),32);
        return std::abs(c.x-region_.x)<=1&&std::abs(c.z-region_.z)<=1;
    }
    void rebuild(){
        if(!snapshot_||!haveAuthority_)return;
        region_=region(local_.feet);
        auto world=std::make_unique<World>(std::filesystem::path{});
        world->sculptedTerrain=true;world->setSeed(snapshot_->seed);
        world->stream(floorCell(local_.feet),1);
        for(const auto& e:snapshot_->edits)if(nearby(e))world->restoreEdit(e);
        terrain_=std::move(world);++revision;
    }
    void clearPeer(unsigned i){
        jitter_[i].reset();spatial_[i]={};filters_[i]={};routes_[i]=0;lastVoice_[i]=0;
    }
public:
    uint64_t revision=0;
    ~Client(){close();}
    bool connect(Config config,std::optional<voice::Key> key,uint64_t nonce,uint64_t now){
        close();config_=config;key_=key;if(key)voice::wipeKey(*key);
        if(config_.voiceMode!=voice::Mode::Muted&&!key_){close();return false;}
        if(!nonce||!session_.join({0,0},config.invite,nonce,now)){close();return false;}
        return true;
    }
    bool active()const{return session_.socketOpen();}
    bool ready()const{return active()&&session_.ready()&&haveAuthority_&&terrain_!=nullptr;}
    bool voiceReady()const{return ready()&&audioActive_&&session_.voiceEnabled();}
    bool wantsCapture(bool ptt)const{
        if(!voiceReady()||!(config_.voiceMode==voice::Mode::OpenMic||(config_.voiceMode==voice::Mode::PushToTalk&&ptt)))return false;
        const auto& u=scene().radios.units[local_.slot];
        return !config_.radio||(u.tier&&!u.dropped);
    }
    const Avatar& local()const{return local_;}
    const SharedScene& scene()const{return session_.scene();}
    const auto& roster()const{return session_.roster();}
    auto visual(uint8_t i,uint64_t now)const{return session_.visual(i,now);}
    const SharedWorld* snapshot()const{return snapshot_?&*snapshot_:nullptr;}
    World* terrain()const{return terrain_.get();}
    bool downed()const{return ready()&&scene().life[session_.localSlot()].downed;}
    bool carried()const{return local_.posture==Posture::Perched||local_.posture==Posture::Navigator;}
    bool radioRoute()const{return config_.radio;}
    bool muted()const{return muted_||config_.voiceMode==voice::Mode::Muted;}
    void toggleMute(){muted_=!muted_;if(muted_)suspend();}
    void toggleRoute(){config_.radio=!config_.radio;purge();}
    void purge(){
        session_.discardVoice();
        for(unsigned i=0;i<4;++i)clearPeer(i);
        nextAudio_=0;
    }
    void suspend(){audioActive_=false;purge();}
    void close(){
        suspend();session_.close();
        if(key_)voice::wipeKey(*key_);
        key_.reset();snapshot_.reset();terrain_.reset();local_={};
        haveAuthority_=initialized_=muted_=false;config_={};epochs_={};++revision;
    }
    void tick(uint64_t now,bool tracked){
        if(!active())return;
        session_.tick(now,local_);
        if(session_.state()==LobbyState::Disconnected){close();return;}
        bool changed=false;
        if(auto w=session_.takeWorld()){
            // Preserve the resident canonical tiles across ordinary appended
            // world edits; replace them only for a new seed/rewritten prefix.
            const bool append=terrain_&&snapshot_&&snapshot_->seed==w->seed&&
                snapshot_->edits.size()<=w->edits.size()&&
                std::equal(snapshot_->edits.begin(),snapshot_->edits.end(),w->edits.begin(),sameEdit);
            if(append){
                for(std::size_t i=snapshot_->edits.size();i<w->edits.size();++i)
                    if(nearby(w->edits[i]))terrain_->restoreEdit(w->edits[i]);
                ++revision;
            }else changed=true;
            snapshot_=std::move(*w);
        }
        if(auto a=session_.takeCorrection()){
            if(!initialized_||carried()||a->posture==Posture::Perched||a->posture==Posture::Navigator||
               scene().life[a->slot].downed||length(a->feet-local_.feet)>.12*std::max(.01,a->height/PlayerHeight)||
               std::abs(a->height-local_.height)>.15*local_.height)local_=*a;
            else{local_.slot=a->slot;local_.posture=a->posture;local_.carrier=a->carrier;local_.consent=a->consent;}
            initialized_=haveAuthority_=true;
        }
        if(snapshot_&&haveAuthority_&&(changed||!terrain_||region(local_.feet)!=region_))rebuild();
        if(!tracked||!ready()||!key_||muted()){suspend();return;}
        audioActive_=true;
        if(!session_.voiceEnabled()&&!session_.enableVoice(*key_)){purge();return;}
        for(unsigned i=0;i<4;++i){
            if(!roster()[i]||epochs_[i]!=scene().radios.units[i].epoch){clearPeer(i);epochs_[i]=scene().radios.units[i].epoch;}
        }
        while(auto f=session_.takeVoice()){
            const unsigned i=f->slot;
            if(i<4&&roster()[i]){
                if(routes_[i]!=f->route)clearPeer(i);
                routes_[i]=f->route;jitter_[i].push(*f,now);lastVoice_[i]=now;
            }
            voice::wipePcm(f->pcm);
        }
    }
    // All physical movement and scale changes use the same canonical terrain
    // as the desktop; the host can reject any predicted pose. No teleport.
    void move(Vec delta,double nextHeight,double yaw,double pitch,bool torch){
        if(!ready()||!finite(delta)||!std::isfinite(nextHeight)||!std::isfinite(yaw)||!std::isfinite(pitch))return;
        local_.yaw=std::remainder(yaw,2*Pi);local_.pitch=std::clamp(pitch,-Pi/2,Pi/2);local_.torch=torch;
        if(carried()||downed())return;
        const double h=std::clamp(nextHeight,MinHeight,PlayerHeight);
        const double s=h/PlayerHeight;
        if(!terrain_->overlaps(local_.feet,s))local_.height=h;
        const double actual=local_.height/PlayerHeight;
        const auto span=length(delta);if(span>actual*.25)delta=delta*(actual*.25/span);
        for(int axis:{1,0,2})local_.feet[axis]+=terrain_->sweep(local_.feet,actual,axis,delta[axis]);
        const Vec eye=lifeEye(local_.feet,local_.height);
        local_.posture=terrain_->waterAt(eye)?Posture::Swim:Posture::Stand;
        if(local_.posture!=Posture::Swim)local_.feet.y+=terrain_->sweep(local_.feet,actual,1,-actual*.04);
        if(region(local_.feet)!=region_)rebuild();
    }
    bool interact(uint64_t now){
        if(!ready())return false;
        if(carried())return session_.request(local_.posture==Posture::Perched?CrewAction::Dismount:CrewAction::LeaveCrew,now);
        for(const auto& a:roster())if(a&&a->slot!=local_.slot&&scene().life[a->slot].downed&&length(lifeEye(a->feet,a->height)-lifeEye(local_.feet,local_.height))<=rescueRange(a->height,local_.height))return session_.requestTeam(TeamAction::Revive,a->slot,now);
        for(const auto& a:roster())if(a&&a->slot!=local_.slot&&length(a->feet-local_.feet)<2.&&
            ((a->height<=PlayerHeight/64.&&local_.height>=1.4)||(local_.height<=PlayerHeight/64.&&a->height>=1.4)))return session_.request(CrewAction::Perch,now);
        if(scene().scoutPresent&&length(local_.feet-scene().scout)<3.2)return session_.request(CrewAction::Navigate,now);
        return false;
    }
    bool radioAction(radio::Action a,uint8_t v,uint64_t now){return ready()&&session_.requestRadio(a,v,now);}
    bool interactRadio(uint64_t now){
        if(!ready()||carried()||downed())return false;
        const auto& radios=scene().radios;const auto& own=radios.units[local_.slot];
        if(!own.tier||own.dropped){
            for(uint8_t i=0;i<4;++i)if(radios.units[i].dropped&&length(local_.feet-radios.units[i].point)<=std::max(.08,local_.height*.75))
                return radioAction(radio::Action::PickUp,i,now);
        }else return radioAction(radio::Action::Drop,0,now);
        return false;
    }
    bool requestEdit(bool build,uint64_t now){
        if(!ready()||carried()||downed())return false;
        const auto tier=std::clamp(int(std::round(-std::log(local_.height/PlayerHeight)/std::log(4.))),0,5);
        auto hit=terrain_->ray(lifeEye(local_.feet,local_.height),viewDirection(local_.yaw,local_.pitch),tier,5.*std::pow(local_.height/PlayerHeight,.65));
        return hit&&session_.requestEdit({hit->level,build?hit->previous:hit->cell,build?Dirt:Air},now);
    }
    bool submit(const voice::Pcm& p,uint64_t now,bool ptt){
        if(!wantsCapture(ptt))return false;
        const auto& u=scene().radios.units[session_.localSlot()];
        if(config_.radio&&(!u.tier||u.dropped))return false;
        return session_.submitVoice(p,now,config_.radio?u.channel:0,false);
    }
    std::optional<voice::Stereo> pull(uint64_t now){
        if(!voiceReady()||now<nextAudio_)return {};
        nextAudio_=now+20;voice::Stereo out{};
        const Vec eye=lifeEye(local_.feet,local_.height);
        const bool wet=terrain_->waterAt(eye);
        for(unsigned i=0;i<4;++i){
            if(i==local_.slot||!roster()[i])continue;
            if(lastVoice_[i]&&now-lastVoice_[i]>260){clearPeer(i);continue;}
            auto pcm=jitter_[i].pull(now);if(!pcm)continue;
            const auto& a=*roster()[i];Vec source=lifeEye(a.feet,a.height);
            auto blocked=[&](Vec p){Vec d=p-eye;double n=length(d);
                if(n<1e-6)return false;
                auto hit=terrain_->ray(eye,d/n,2,n);return hit&&hit->distance<n-.001;};
            if(routes_[i]){
                const auto path=radio::path(scene().radios,uint8_t(i),local_.slot,routes_[i],source,eye);
                if(path.strength>0){
                    const bool witness=scene().witnessPresent&&length(scene().witness-source)<8.;
                    auto filtered=filters_[i].process(*pcm,path.strength,blocked(path.point),wet,path.tier==2,witness);
                    const auto sound=path.speaker?voice::spatial(path.point,eye,local_.yaw,1.5*path.scale,wet,blocked(path.point),false,false):voice::Acoustics{1.,0.,1.,false,false};
                    spatial_[i].mix(filtered,out,sound);voice::wipePcm(filtered);
                }
            }else{
                const bool water=wet||terrain_->waterAt(source);
                const bool cavity=bool(terrain_->ray(eye,{0,1,0},2,std::max(.006,local_.height*.9)));
                spatial_[i].mix(*pcm,out,voice::spatial(source,eye,local_.yaw,a.height,water,blocked(source),cavity,true));
            }
            voice::wipePcm(*pcm);
        }
        for(auto& s:out)s=std::clamp(s,-1.f,1.f);
        return out;
    }
};
}
