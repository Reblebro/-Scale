#include "net-session.hpp"
#include <bit>
#include <limits>
namespace scale::net {
namespace {
void u64(Bytes& b,uint64_t v){write32(b,uint32_t(v>>32));write32(b,uint32_t(v));}
uint64_t r64(std::span<const uint8_t> b,std::size_t p){return (uint64_t(read32(b,p))<<32)|read32(b,p+4);}
void scalar(Bytes& b,double x){u64(b,std::bit_cast<uint64_t>(x));}
double real(std::span<const uint8_t> b,std::size_t p){return std::bit_cast<double>(r64(b,p));}
void vec(Bytes& b,Vec p){scalar(b,p.x);scalar(b,p.y);scalar(b,p.z);}
Vec readVec(std::span<const uint8_t> b,std::size_t p){return {real(b,p),real(b,p+8),real(b,p+16)};}
bool position(Vec p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&
    std::abs(p.x)<=2048&&std::abs(p.z)<=2048&&p.y>=0&&p.y<=96;}
constexpr std::size_t AvatarSize=56,EditSize=25,DeviceSize=24,BaseSceneSize=177+4*ItemLimit,LifeSceneSize=BaseSceneSize+16+4*13,SceneSize=LifeSceneSize+4*43+30+8;
static_assert(12+SceneSize+4*AvatarSize<=MaxPayload);
void putEdit(Bytes& b,const Edit& e){
    b.push_back(uint8_t(e.level));b.push_back(uint8_t(e.id));b.push_back(uint8_t(e.architectural));b.push_back(uint8_t(bool(e.surface)));
    for(int p:{e.position.x,e.position.y,e.position.z})write32(b,std::bit_cast<uint32_t>(int32_t(p)));
    for(auto v:e.surface.value_or(SoilHeights{})){
        auto n=std::bit_cast<uint16_t>(v);b.push_back(uint8_t(n>>8));b.push_back(uint8_t(n));
    }
    b.push_back(0);
}
std::optional<Edit> getEdit(std::span<const uint8_t> b){
    if(b.size()!=EditSize||b[2]>1||b[3]>1||b[24])return {};
    Edit e{b[0],{std::bit_cast<int32_t>(read32(b,4)),std::bit_cast<int32_t>(read32(b,8)),std::bit_cast<int32_t>(read32(b,12))},b[1],{},bool(b[2])};
    SoilHeights h{};for(unsigned i=0;i<4;++i)h[i]=std::bit_cast<int16_t>(uint16_t(uint16_t(b[16+2*i])<<8|b[17+2*i]));
    if(b[3])e.surface=h;
    else if(h!=SoilHeights{})return {};
    if(!validEdit(e))return {};
    return e;
}
bool validDevice(const SharedDevice& d){
    const bool supported=(d.id>=Cable&&d.id<=Socket)||d.id==Quarry||d.id==North||d.id==Fabricator||
        furniture(d.id)||d.id==PrismPress||d.id==ResourceWell||d.id==HouseBuilder||d.id==CrankGenerator||d.id==SolarPanel;
    return supported&&d.cell.x>=-2048&&d.cell.x<2048&&d.cell.z>=-2048&&d.cell.z<2048&&d.cell.y>=1&&d.cell.y<96&&
        std::abs(int64_t(d.normal.x))+std::abs(int64_t(d.normal.y))+std::abs(int64_t(d.normal.z))==1&&
        d.material>=Air&&d.material<ItemLimit&&d.doorPart>=0&&d.doorPart<=2&&d.quarterTurn>=0&&d.quarterTurn<=3;
}
void putDevice(Bytes& b,const SharedDevice& d){
    for(int p:{d.cell.x,d.cell.y,d.cell.z})write32(b,std::bit_cast<uint32_t>(int32_t(p)));
    b.push_back(uint8_t(d.id));b.push_back(uint8_t(d.material));b.push_back(uint8_t(d.closed));b.push_back(uint8_t(d.doorPart));b.push_back(uint8_t(d.quarterTurn));
    for(int n:{d.normal.x,d.normal.y,d.normal.z})b.push_back(uint8_t(n+1));
    write32(b,0);
}
std::optional<SharedDevice> getDevice(std::span<const uint8_t> b){
    if(b.size()!=DeviceSize||b[14]>1||b[17]>2||b[18]>2||b[19]>2||read32(b,20))return {};
    SharedDevice d{{std::bit_cast<int32_t>(read32(b,0)),std::bit_cast<int32_t>(read32(b,4)),std::bit_cast<int32_t>(read32(b,8))},
        {int(b[17])-1,int(b[18])-1,int(b[19])-1},b[12],b[13],bool(b[14]),b[15],b[16]};
    if(!validDevice(d))return {};
    return d;
}
bool validScene(const SharedScene& s){
    return std::isfinite(s.solarClock)&&s.solarClock>=0&&s.solarClock<1e8&&
        (!s.scoutPresent||position(s.scout))&&(!s.witnessPresent||position(s.witness))&&
        std::isfinite(s.scoutYaw)&&std::isfinite(s.witnessYaw)&&std::isfinite(s.witnessScale)&&s.witnessScale>0&&s.witnessScale<=64&&
        std::abs(s.scoutYaw)<=10&&std::abs(s.witnessYaw)<=10&&
        (!s.northPresent||(position(s.north)&&position(s.northHome)))&&(!s.chestPresent||position(s.chest))&&
        std::isfinite(s.witnessStep)&&std::abs(s.witnessStep)<1e8&&
        std::isfinite(s.northYaw)&&std::abs(s.northYaw)<=10&&
        std::all_of(s.chestStock.begin(),s.chestStock.end(),[](uint32_t n){return n<=100000;})&&
        (!s.team.present?(!s.team.open&&!s.team.cleared&&!s.team.beacon):
            position(s.team.origin.v())&&s.team.origin.y>=1&&s.team.origin.y<94)&&
        std::all_of(s.life.begin(),s.life.end(),validLife)&&radio::valid(s.radios);
}
void putScene(Bytes& b,const SharedScene& s){
    b.push_back(s.scoutPresent);b.push_back(s.scoutPiloted);b.push_back(s.witnessPresent);b.push_back(s.northAnomaly);
    scalar(b,s.solarClock);vec(b,s.scout);vec(b,s.witness);scalar(b,s.scoutYaw);scalar(b,s.witnessYaw);scalar(b,s.witnessScale);
    b.push_back(s.northPresent);b.push_back(s.chestPresent);vec(b,s.north);vec(b,s.chest);scalar(b,s.northYaw);
    vec(b,s.northHome);b.push_back(s.witnessCrouched);b.push_back(s.witnessClimbing);b.push_back(s.witnessObserved);scalar(b,s.witnessStep);
    for(auto n:s.chestStock)write32(b,n);
    for(bool flag:{s.team.present,s.team.open,s.team.cleared,s.team.beacon})b.push_back(flag);
    for(int v:{s.team.origin.x,s.team.origin.y,s.team.origin.z})write32(b,std::bit_cast<uint32_t>(int32_t(v)));
    for(auto l:s.life){b.push_back(l.downed);write32(b,l.submergedMs);write32(b,l.bleedMs);write32(b,l.graceMs);}
    for(const auto& u:s.radios.units){
        for(auto v:{u.tier,u.channel,u.resin,u.amber,u.pearl,uint8_t(u.dropped),uint8_t(u.echo)})b.push_back(v);
        write32(b,u.epoch);vec(b,u.point);scalar(b,u.scale);
    }
    b.push_back(s.radios.relay);vec(b,s.radios.tower);b.push_back(s.radios.pingSlot);write32(b,s.radios.pingSerial);
    for(auto ms:s.rttMs){b.push_back(uint8_t(ms>>8));b.push_back(uint8_t(ms));}
}
std::optional<SharedScene> getScene(std::span<const uint8_t> b){
    if(b.size()!=SceneSize||b[0]>1||b[1]>1||b[2]>1||b[3]>1)return {};
    SharedScene s{real(b,4),bool(b[0]),bool(b[1]),bool(b[2]),bool(b[3]),readVec(b,12),readVec(b,36),real(b,60),real(b,68),real(b,76)};
    if(b[84]>1||b[85]>1)return {};
    s.northPresent=b[84];s.chestPresent=b[85];s.north=readVec(b,86);s.chest=readVec(b,110);s.northYaw=real(b,134);
    s.northHome=readVec(b,142);
    if(b[166]>1||b[167]>1||b[168]>1)return {};
    s.witnessCrouched=b[166];s.witnessClimbing=b[167];s.witnessObserved=b[168];s.witnessStep=real(b,169);
    for(unsigned i=0;i<ItemLimit;++i)s.chestStock[i]=read32(b,177+4*i);
    const auto off=BaseSceneSize;
    for(unsigned i=0;i<4;++i)if(b[off+i]>1)return {};
    s.team={bool(b[off]),bool(b[off+1]),bool(b[off+2]),bool(b[off+3]),
        {std::bit_cast<int32_t>(read32(b,off+4)),std::bit_cast<int32_t>(read32(b,off+8)),std::bit_cast<int32_t>(read32(b,off+12))}};
    for(unsigned i=0;i<4;++i){
        const auto o=off+16+i*13;if(b[o]>1)return {};
        s.life[i]={read32(b,o+1),read32(b,o+5),read32(b,o+9),bool(b[o])};
    }
    for(unsigned i=0;i<4;++i){
        const auto o=LifeSceneSize+i*43;if(b[o+5]>1||b[o+6]>1)return {};
        auto& u=s.radios.units[i];u.tier=b[o];u.channel=b[o+1];u.resin=b[o+2];u.amber=b[o+3];u.pearl=b[o+4];
        u.dropped=bool(b[o+5]);u.echo=bool(b[o+6]);u.epoch=read32(b,o+7);u.point=readVec(b,o+11);u.scale=real(b,o+35);
    }
    constexpr auto r=LifeSceneSize+4*43;if(b[r]>1)return {};
    s.radios.relay=bool(b[r]);s.radios.tower=readVec(b,r+1);s.radios.pingSlot=b[r+25];s.radios.pingSerial=read32(b,r+26);
    for(unsigned i=0;i<4;++i)s.rttMs[i]=uint16_t(uint16_t(b[r+30+2*i])<<8|b[r+31+2*i]);
    if(!validScene(s))return {};
    return s;
}
bool knownCarrier(uint8_t carrier){return carrier==Unassigned||carrier<4;}
bool allZero(const voice::Key& key){
    uint8_t n=0;for(auto b:key)n|=b;return n==0;
}
Bytes kexTranscript(uint64_t session,const voice::Key& hostPublic,const voice::Key& clientPublic){
    Bytes t;t.reserve(72);
    for(int i=7;i>=0;--i)t.push_back(uint8_t(session>>(i*8)));
    t.insert(t.end(),hostPublic.begin(),hostPublic.end());
    t.insert(t.end(),clientPublic.begin(),clientPublic.end());
    return t;
}
}
bool Session::startHostVoiceKey(){
    bool nonzero=false;
    for(unsigned attempt=0;attempt<4&&!nonzero;++attempt){
        if(!voice::secureRandom(sessionVoiceKey_)){voice::wipeKey(sessionVoiceKey_);return false;}
        nonzero=!allZero(sessionVoiceKey_);
    }
    if(!nonzero){voice::wipeKey(sessionVoiceKey_);return false;}
    if(!voiceContext_||!secureVoice_.enable(sessionVoiceKey_,voiceContext_)){
        voice::wipeKey(sessionVoiceKey_);return false;
    }
    automaticVoice_=true;return true;
}
void Session::resetHostKex(unsigned slot) noexcept{
    if(slot>=4)return;
    auto& k=hostKex_[slot];
    voice::wipeKey(k.secret);voice::wipeKey(k.publicKey);voice::wipeKey(k.clientPublic);
    k.haveClient=false;
}
void Session::resetVoiceExchange() noexcept{
    voice::wipeKey(sessionVoiceKey_);voice::wipeKey(guestKexSecret_);voice::wipeKey(guestKexPublic_);
    for(unsigned i=0;i<4;++i)resetHostKex(i);
    guestKexSent_=guestKexDone_=false;
    automaticVoice_=false;manualVoiceOverride_=false;
}
bool Session::sendGuestKex(uint64_t now){
    if(host_||guestKexSent_||state()!=LobbyState::Connected||!lobby_.identity(0))return false;
    if(!voice::x25519Generate(guestKexSecret_,guestKexPublic_))return false;
    Bytes out{'X',1,1};out.insert(out.end(),guestKexPublic_.begin(),guestKexPublic_.end());
    if(!lobby_.queue(0,Channel::Control,out,now)){
        voice::wipeKey(guestKexSecret_);voice::wipeKey(guestKexPublic_);return false;
    }
    guestKexSent_=true;return true;
}
bool Session::handleKex(uint8_t slot,const Packet& p,uint64_t now){
    if(p.channel!=Channel::Control||p.payload.size()<3||p.payload[0]!='X'||p.payload[1]!=1)return false;
    const uint8_t kind=p.payload[2];
    // Explicit manual key override wins: never answer with the automatic
    // session key while the host or guest is pinned to an Advanced voice.key.
    if(manualVoiceOverride_)return true;
    if(hosting()&&slot>=1&&slot<4){
        if(kind!=1||p.payload.size()!=35)return true;
        voice::Key clientPublic{};std::copy_n(p.payload.begin()+3,clientPublic.size(),clientPublic.begin());
        if(allZero(clientPublic))return true;
        auto& k=hostKex_[slot];
        const bool same=k.haveClient&&k.clientPublic==clientPublic;
        if(!same){
            resetHostKex(slot);
            if(!voice::x25519Generate(k.secret,k.publicKey)){resetHostKex(slot);return true;}
            k.clientPublic=clientPublic;k.haveClient=true;
        }
        if(allZero(sessionVoiceKey_))return true;
        voice::Key shared{};
        if(!voice::x25519SharedSecret(k.secret,clientPublic,shared))return true;
        const auto session=lobby_.identity(slot);
        const auto transcript=kexTranscript(session,k.publicKey,clientPublic);
        std::vector<uint8_t> wrapped;
        const bool ok=session&&voice::wrapSessionKey(sessionVoiceKey_,shared,transcript,wrapped);
        voice::wipeKey(shared);
        if(!ok)return true;
        Bytes out{'X',1,2};out.insert(out.end(),k.publicKey.begin(),k.publicKey.end());
        out.insert(out.end(),wrapped.begin(),wrapped.end());
        lobby_.queue(slot,Channel::Control,out,now);
        return true;
    }
    if(!host_&&slot==0&&state()==LobbyState::Connected&&kind==2){
        if(p.payload.size()!=83||!guestKexSent_||guestKexDone_)return true;
        voice::Key hostPublic{};std::copy_n(p.payload.begin()+3,hostPublic.size(),hostPublic.begin());
        if(allZero(hostPublic))return true;
        voice::Key shared{};
        if(!voice::x25519SharedSecret(guestKexSecret_,hostPublic,shared))return true;
        const auto session=lobby_.identity(0);
        const auto transcript=kexTranscript(session,hostPublic,guestKexPublic_);
        voice::Key sessionKey{};
        const bool ok=session&&voice::unwrapSessionKey(std::span(p.payload).subspan(35,48),shared,transcript,sessionKey);
        voice::wipeKey(shared);
        if(!ok)return true;
        if(!voiceContext_)voiceContext_=lobby_.invitation();
        if(!voiceContext_||!session){voice::wipeKey(sessionKey);return true;}
        voice::wipeKey(sessionVoiceKey_);sessionVoiceKey_=sessionKey;voice::wipeKey(sessionKey);
        guestKexDone_=true;
        if(!manualVoiceOverride_){
            if(secureVoice_.enable(sessionVoiceKey_,voiceContext_))automaticVoice_=true;
            else automaticVoice_=false;
        }
        return true;
    }
    return true;
}
bool Session::enableVoice(const voice::Key& key){
    if(!socketOpen()||!(hosting()||state()==LobbyState::Joining||state()==LobbyState::Connected)||!voiceContext_)
        return false;
    if(!secureVoice_.enable(key,voiceContext_))return false;
    manualVoiceOverride_=true;automaticVoice_=false;return true;
}
bool Session::voiceKeyReady() const{
    if(manualVoiceOverride_)return secureVoice_.enabled();
    if(hosting())return !allZero(sessionVoiceKey_);
    return guestKexDone_&&!allZero(sessionVoiceKey_);
}
bool validAvatar(const Avatar& a){
    return a.slot<4&&position(a.feet)&&std::isfinite(a.yaw)&&std::isfinite(a.pitch)&&
        std::isfinite(a.height)&&a.height>=MinHeight&&a.height<=PlayerHeight&&std::abs(a.yaw)<=2*Pi&&
        std::abs(a.pitch)<=Pi/2&&unsigned(a.posture)<=unsigned(Posture::Navigator)&&a.tool<ItemLimit&&
        knownCarrier(a.carrier)&&a.carrier!=a.slot&&
        (a.posture==Posture::Perched?a.carrier<4:a.carrier==Unassigned);
}
bool validEdit(const Edit& e){
    if(e.level<0||e.level>FineDepth||!(e.id==Air||sculptable(e.id)))return false;
    const auto n=int64_t(subdivisions(e.level));
    if(int64_t(e.position.x)<-2048*n||int64_t(e.position.x)>=2048*n||int64_t(e.position.z)<-2048*n||int64_t(e.position.z)>=2048*n||
       int64_t(e.position.y)<n||int64_t(e.position.y)>=96*n)return false;
    if(e.surface){
        if(!sculptable(e.id))return false;
        for(auto h:*e.surface)if(h< -25600||h>25600)return false;
    }
    return true;
}
Bytes encodeAvatar(const Avatar& a){
    if(!validAvatar(a))return {};
    Bytes b{'A',1,a.slot,uint8_t(a.posture),a.tool,uint8_t(a.torch),a.carrier,uint8_t(a.consent)};
    vec(b,a.feet);scalar(b,a.yaw);scalar(b,a.pitch);scalar(b,a.height);return b;
}
std::optional<Avatar> decodeAvatar(std::span<const uint8_t> b){
    if(b.size()!=AvatarSize||b[0]!='A'||b[1]!=1||b[5]>1||b[7]>1)return {};
    Avatar a{b[2],readVec(b,8),real(b,32),real(b,40),real(b,48),Posture(b[3]),b[4],bool(b[5]),b[6],bool(b[7])};
    if(!validAvatar(a))return {};
    return a;
}
Bytes encodeWorld(const SharedWorld& w){
    if(w.edits.size()>(MaxWorldBytes-20)/EditSize||w.devices.size()>32768||
       w.devices.size()>(MaxWorldBytes-20-w.edits.size()*EditSize)/DeviceSize)return {};
    Bytes b{'W','D',2,0};u64(b,w.seed);write32(b,uint32_t(w.edits.size()));write32(b,uint32_t(w.devices.size()));
    for(const auto& e:w.edits){if(!validEdit(e))return {};putEdit(b,e);}
    auto ordered=w.devices;std::sort(ordered.begin(),ordered.end(),[](const auto& a,const auto& c){return a.cell<c.cell;});
    std::optional<Cell> previous;
    for(const auto& d:ordered){if(!validDevice(d)||(previous&&d.cell==*previous))return {};putDevice(b,d);previous=d.cell;}
    return b;
}
std::optional<SharedWorld> decodeWorld(std::span<const uint8_t> b){
    if(b.size()<20||b.size()>MaxWorldBytes||b[0]!='W'||b[1]!='D'||b[2]!=2||b[3])return {};
    auto n=read32(b,12),m=read32(b,16);
    if(n>(MaxWorldBytes-20)/EditSize||m>32768||m>(MaxWorldBytes-20-std::size_t(n)*EditSize)/DeviceSize||
       b.size()!=20+std::size_t(n)*EditSize+std::size_t(m)*DeviceSize)return {};
    SharedWorld w{r64(b,4),{},{} };w.edits.reserve(n);w.devices.reserve(m);
    for(unsigned i=0;i<n;++i){auto e=getEdit(b.subspan(20+std::size_t(i)*EditSize,EditSize));if(!e)return {};w.edits.push_back(*e);}
    std::optional<Cell> previous;
    for(unsigned i=0;i<m;++i){
        auto d=getDevice(b.subspan(20+std::size_t(n)*EditSize+std::size_t(i)*DeviceSize,DeviceSize));
        if(!d||(previous&&d->cell<=*previous))return {};
        previous=d->cell;w.devices.push_back(*d);
    }
    return w;
}
bool Session::host(Address bind,uint64_t token,bool lan,bool direct){
    if(!lobby_.host(bind,token,lan,direct))return false;
    host_=true;voiceContext_=token;
    disableVoice();resetVoiceExchange();
    if(!startHostVoiceKey()){
        resetVoiceExchange();voiceContext_=0;host_=false;lobby_.close();return false;
    }
    return true;
}
bool Session::join(Address bind,Invite invite,uint64_t nonce,uint64_t now){
    if(!lobby_.join(bind,invite,nonce,now))return false;
    host_=false;voiceContext_=invite.token;
    disableVoice();resetVoiceExchange();
    return true;
}
void Session::close(){
    disableVoice();resetVoiceExchange();voiceContext_=0;lobby_.close();roster_={};tracks_={};receivedAt_={};peerIdentity_={};admitted_={};worldSend_={};worldSent_={};worldRecv_={};
    scene_={};worldWire_.clear();worldGeneration_=0;lastBroadcast_=remoteClock_=remoteAt_=0;broadcasted_=worldReady_=host_=false;
    correction_.reset();worldPending_.reset();latestWorld_.reset();team_={};life_={};radios_={};lifeTick_=0;rescueSpawn_.reset();
}
bool Session::publishWorld(const SharedWorld& world){
    if(!hosting())return false;
    auto wire=encodeWorld(world);if(wire.empty())return false;
    if(wire==worldWire_)return true;
    if(worldGeneration_==std::numeric_limits<uint32_t>::max())return false;
    worldWire_=std::move(wire);++worldGeneration_;return true;
}
void Session::action(uint8_t slot,CrewAction a){
    if(slot>=4||!roster_[slot]||life_[slot].downed)return;
    auto& actor=*roster_[slot];
    if(a==CrewAction::Dismount||a==CrewAction::LeaveCrew){
        if(actor.posture!=Posture::Perched&&actor.posture!=Posture::Navigator)return;
        if(!safeFeet_)return;
        auto p=safeFeet_(actor,actor.feet);if(!p)return;
        actor.feet=*p;actor.carrier=Unassigned;actor.posture=Posture::Stand;actor.consent=false;if(slot==0)correction_=actor;return;
    }
    if(a==CrewAction::Navigate){
        if(actor.posture==Posture::Perched||actor.posture==Posture::Pilot||actor.height<1.4||!scene_.scoutPresent||
           length(actor.feet-scene_.scout)>3.2)return;
        for(const auto& x:roster_)if(x&&x->posture==Posture::Navigator)return;
        actor.posture=Posture::Navigator;return;
    }
    if(a!=CrewAction::Perch)return;
    if(actor.height<=PlayerHeight/64.){
        actor.consent=!actor.consent;
        return;
    }
    if(actor.height<1.4||actor.posture==Posture::Pilot||actor.posture==Posture::Navigator)return;
    for(auto& x:roster_){
        if(!x||x->slot==slot||life_[x->slot].downed||x->height>PlayerHeight/64.||!x->consent||x->carrier!=Unassigned||
           x->posture==Posture::Pilot||length(actor.feet-x->feet)>2.)continue;
        x->carrier=slot;x->posture=Posture::Perched;x->consent=false;break;
    }
}
void Session::tickCrew(){
    for(auto& x:roster_)if(x){
        if(x->posture==Posture::Perched){
            if(x->carrier<4&&roster_[x->carrier]&&!life_[x->carrier].downed&&roster_[x->carrier]->height>=1.4){
                const auto& c=*roster_[x->carrier];
                x->feet=c.feet+Vec{std::cos(c.yaw)*.24,c.height*.84,std::sin(c.yaw)*.24};
            }else if(safeFeet_){
                if(auto p=safeFeet_(*x,x->feet)){x->feet=*p;x->carrier=Unassigned;x->posture=Posture::Stand;}
            }
        }else if(x->posture==Posture::Navigator&&scene_.scoutPresent){
            x->feet=scene_.scout+Vec{std::cos(scene_.scoutYaw)*.38,.05,std::sin(scene_.scoutYaw)*.38};
        }
    }
}
bool Session::installTeamSite(Cell origin){
    if(!hosting()||team_.present||!position(origin.v())||origin.y<1||origin.y>=94)return false;
    team_={true,false,false,false,origin};scene_.team=team_;return true;
}
bool Session::teamAction(uint8_t slot,TeamAction action,uint8_t target){
    if(!hosting()||slot>=4||!roster_[slot]||life_[slot].downed||!visible_)return false;
    const auto& actor=*roster_[slot];
    if(actor.posture==Posture::Perched||actor.posture==Posture::Navigator||actor.posture==Posture::Pilot)return false;
    const auto eye=lifeEye(actor.feet,actor.height);
    if(action==TeamAction::Revive){
        if(target>=4||target==slot||!roster_[target]||!life_[target].downed||life_[target].bleedMs>=BleedoutMs)return false;
        const auto& casualty=*roster_[target];const Vec at=lifeEye(casualty.feet,casualty.height);
        if(length(eye-at)>rescueRange(actor.height,casualty.height)||!visible_(eye,at))return false;
        life_[target]={0,0,ReviveGraceMs,false};scene_.life=life_;return true;
    }
    if(!team_.present||!teamMutation_)return false;
    Vec at{};double reach=1.65;
    switch(action){
        case TeamAction::Latch:
            if(team_.open||actor.height>PlayerHeight/64.)return false;
            at=team_.latch();reach=.10;break;
        case TeamAction::Leverage:
            if(team_.cleared||actor.height<1.4)return false;
            at=team_.rubble()+Vec{-.51,0,0};break;
        case TeamAction::Beacon:
            if(team_.beacon||actor.height<1.4)return false;
            at=team_.beaconPoint();break;
        default:return false;
    }
    if(length(eye-at)>reach||!visible_(eye,at)||!teamMutation_(action,team_))return false;
    if(action==TeamAction::Latch)team_.open=true;
    if(action==TeamAction::Leverage)team_.cleared=true;
    if(action==TeamAction::Beacon)team_.beacon=true;
    scene_.team=team_;return true;
}
void Session::tickLife(uint64_t now){
    const uint32_t elapsed=lifeTick_&&now>=lifeTick_?uint32_t(std::min<uint64_t>(now-lifeTick_,500)):0;
    lifeTick_=now;
    if(!submerged_)return;
    for(uint8_t slot=0;slot<4;++slot)if(roster_[slot]){
        auto& a=*roster_[slot];auto& life=life_[slot];
        advanceLife(life,elapsed,a.posture!=Posture::Pilot&&a.posture!=Posture::Navigator&&submerged_(a));
        if(!life.downed)continue;
        a.consent=false;a.carrier=Unassigned;a.posture=Posture::Crouch;
        if(life.bleedMs>=BleedoutMs&&safeFeet_&&rescueSpawn_){
            if(auto safe=safeFeet_(a,*rescueSpawn_)){a.feet=*safe;a.posture=Posture::Stand;life={0,0,ReviveGraceMs,false};if(slot==0)correction_=a;}
        }
        if(slot==0&&life.downed)correction_=a;
    }
    scene_.life=life_;
}
bool Session::radioAction(uint8_t slot,radio::Action action,uint8_t value){
    using radio::Action;
    if(!hosting()||slot>=4||!roster_[slot])return false;
    auto& u=radios_.units[slot];const auto& actor=*roster_[slot];
    if(action==Action::ConsentOff){u.echo=false;scene_.radios=radios_;return true;}
    if(life_[slot].downed)return false;
    if(action==Action::ConsentOn){u.echo=true;scene_.radios=radios_;return true;}
    if(action==Action::Channel){if(!u.tier||u.dropped||value<1||value>4)return false;u.channel=value;}
    else if(action==Action::Ping){if(u.tier!=2||u.dropped)return false;radios_.pingSlot=slot;++radios_.pingSerial;}
    else if(action==Action::PickUp){
        if(u.tier&&!u.dropped)return false;
        if(value>=4||!radios_.units[value].dropped)return false;
        auto& found=radios_.units[value];
        if(length(actor.feet-found.point)>std::max(.08,actor.height*.75))return false;
        if(!visible_||!visible_(lifeEye(actor.feet,actor.height),found.point+Vec{0,.06*found.scale,0}))return false;
        if(value==slot)u.dropped=false;
        else {
            if(u.tier)return false;
            u.tier=found.tier;u.channel=found.channel;found.tier=0;found.dropped=false;
        }
    }else {
        if(!radioGate_)return false;
        if(action==Action::Resin&&u.resin>=99)return false;
        if(action==Action::Amber&&u.amber>97)return false;
        if(action==Action::Pearl&&u.pearl>=99)return false;
        if(action==Action::Walkie&&(u.tier||!u.resin))return false;
        if(action==Action::Deep&&(u.tier!=1||u.dropped||u.amber<2||!u.pearl))return false;
        if(action==Action::Relay&&radios_.relay)return false;
        if(action==Action::Drop&&(!u.tier||u.dropped))return false;
        auto point=radioGate_(actor,action);if(!point||!radio::pointValid(*point))return false;
        switch(action){
            case Action::Resin:++u.resin;break;
            case Action::Amber:u.amber+=2;break;
            case Action::Pearl:++u.pearl;break;
            case Action::Walkie:--u.resin;u.tier=1;break;
            case Action::Deep:u.amber-=2;--u.pearl;u.tier=2;break;
            case Action::Relay:radios_.relay=true;radios_.tower=*point;break;
            case Action::Drop:u.dropped=true;u.point=*point;u.scale=actor.height/PlayerHeight;break;
            default:return false;
        }
    }
    scene_.radios=radios_;return true;
}
bool Session::requestRadio(radio::Action action,uint8_t value,uint64_t now){
    if(hosting())return radioAction(0,action,value);
    if(!worldReady_||localSlot()>=4)return false;
    return lobby_.queue(0,Channel::Control,Bytes{'Q',1,uint8_t(action),value},now);
}
bool Session::radioAudible(uint8_t from,uint8_t to,uint8_t route) const{
    if(!route)return true;
    if(from>=4||to>=4||!roster_[from]||!roster_[to])return false;
    return radio::path(scene_.radios,from,to,route,lifeEye(roster_[from]->feet,roster_[from]->height),
                       lifeEye(roster_[to]->feet,roster_[to]->height)).strength>0;
}
void Session::discardVoiceFrom(uint8_t slot){
    for(auto at=voiceFrames_.begin();at!=voiceFrames_.end();)
        if(at->slot==slot){voice::wipePcm(at->pcm);at=voiceFrames_.erase(at);}else ++at;
}
void Session::acceptVoice(const Packet& p,std::optional<uint8_t> expected,uint64_t now){
    auto f=secureVoice_.open(p.payload,expected);
    if(!f)return;
    if(f->slot==localSlot()||!roster_[f->slot]||(f->route&&!radio::transmit(scene_.radios,f->slot,f->route))){
        voice::wipePcm(f->pcm);return;
    }
    if(radioAudible(f->slot,localSlot(),f->route)){
        if(voiceFrames_.size()>=24){voice::wipePcm(voiceFrames_.front().pcm);voiceFrames_.pop_front();}
        voiceFrames_.push_back(*f);
    }
    voice::wipePcm(f->pcm);
    // Forward authenticated ciphertext only to admitted, eligible receivers.
    if(hosting())for(auto i:lobby_.slots())if(i!=f->slot&&i<4&&admitted_[i]&&radioAudible(f->slot,i,f->route))
        lobby_.queue(i,Channel::Voice,p.payload,now);
}
bool Session::submitVoice(const voice::Pcm& pcm,uint64_t now,uint8_t route,bool echoAllowed){
    const auto slot=localSlot();
    if(!secureVoice_.enabled()||!ready()||slot>=4||!roster_[slot]||
        (route&&!radio::transmit(scene_.radios,slot,route)))return false;
    auto wire=secureVoice_.seal(slot,pcm,route,echoAllowed&&scene_.radios.units[slot].echo);
    if(wire.empty())return false;
    if(hosting()){
        bool sent=false;for(auto i:lobby_.slots())if(i<4&&admitted_[i]&&radioAudible(slot,i,route))sent=lobby_.queue(i,Channel::Voice,wire,now)||sent;
        return sent;
    }
    return lobby_.queue(0,Channel::Voice,wire,now);
}
void Session::ingestHost(uint8_t slot,const Packet& p,uint64_t now){
    if(p.channel==Channel::Voice){if(roster_[slot])acceptVoice(p,slot,now);return;}
    if(!roster_[slot])return;
    if(p.channel==Channel::Control&&p.payload.size()==4&&p.payload[0]=='Q'&&p.payload[1]==1&&p.payload[2]<=unsigned(radio::Action::ConsentOff)){
        radioAction(slot,radio::Action(p.payload[2]),p.payload[3]);return;
    }
    if(life_[slot].downed)return;
    auto& actor=*roster_[slot];
    if(p.channel==Channel::Snapshot){
        auto requested=decodeAvatar(p.payload);
        if(!requested||requested->slot!=slot||requested->posture==Posture::Pilot||
           requested->posture==Posture::Perched||requested->posture==Posture::Navigator)return;
        if(actor.posture==Posture::Perched||actor.posture==Posture::Navigator){
            actor.yaw=requested->yaw;actor.pitch=requested->pitch;actor.torch=requested->torch;return;
        }
        const double dt=receivedAt_[slot]&&now>=receivedAt_[slot]?std::clamp(double(now-receivedAt_[slot])/1000.,.015,.4):.04;
        const double speed=std::max(actor.height,requested->height)/PlayerHeight;
        if(length(requested->feet-actor.feet)>std::max(.003,12*speed*dt)+.08||
           !motionGate_||!motionGate_(actor,*requested))return;
        requested->consent=actor.consent;actor=*requested;receivedAt_[slot]=now;
    }else if(p.channel==Channel::Control){
        if(p.payload.size()==3&&p.payload[0]=='C'&&p.payload[1]==1&&p.payload[2]<=unsigned(CrewAction::LeaveCrew))
            action(slot,CrewAction(p.payload[2]));
        else if(p.payload.size()==4&&p.payload[0]=='A'&&p.payload[1]==1&&p.payload[2]<=unsigned(TeamAction::Revive))
            teamAction(slot,TeamAction(p.payload[2]),p.payload[3]);
        else if(p.payload.size()==4&&p.payload[0]=='T' &&p.payload[1]==1&&p.payload[2]<ItemLimit&&p.payload[2]>Air&&p.payload[3]<=1&&
                chestGate_&&scene_.chestPresent&&length(actor.feet-scene_.chest)<2.)
            chestGate_(slot,p.payload[2],bool(p.payload[3]));
        else if(p.payload.size()==EditSize+2&&p.payload[0]=='E'&&p.payload[1]==1&&editGate_&&
                actor.posture!=Posture::Perched&&actor.posture!=Posture::Navigator){
            if(auto e=getEdit(std::span(p.payload).subspan(2)))editGate_(actor,*e);
        }
    }
}
void Session::ingestGuest(const Packet& p,uint64_t now){
    if(p.channel==Channel::Voice){if(worldReady_)acceptVoice(p,{},now);return;}
    if(p.channel==Channel::Control){
        if(!worldRecv_.accept(p.payload))return;
        if(auto b=worldRecv_.take())if(auto w=decodeWorld(*b)){
            worldReady_=true;worldPending_=std::move(w);
        }
        return;
    }
    if(p.channel!=Channel::Snapshot)return;
    const auto b=std::span(p.payload);
    if(b.size()<12+SceneSize||b[0]!='R'||b[1]!=4||b[2]>4||b[3]||b.size()!=12+SceneSize+AvatarSize*b[2])return;
    const auto clock=r64(b,4);if(clock<remoteClock_)return;
    auto s=getScene(b.subspan(12,SceneSize));if(!s)return;
    std::array<std::optional<Avatar>,4> next{};
    for(unsigned i=0;i<b[2];++i){
        auto a=decodeAvatar(b.subspan(12+SceneSize+i*AvatarSize,AvatarSize));if(!a||next[a->slot])return;next[a->slot]=*a;
    }
    if(!next[0]||lobby_.ownSlot()>=4||!next[lobby_.ownSlot()])return;
    remoteClock_=clock;remoteAt_=now;
    for(unsigned i=0;i<4;++i){
        // A reused roster slot must not inherit a queued voice frame or
        // the old player's interpolation history on a listening guest.
        if((roster_[i]&&!next[i])||scene_.radios.units[i].epoch!=s->radios.units[i].epoch){
            discardVoiceFrom(uint8_t(i));tracks_[i]={};
        }
    }
    scene_=*s;
    for(unsigned i=0;i<4;++i){
        if(next[i])tracks_[i].accept({clock,next[i]->feet.x,next[i]->feet.y,next[i]->feet.z,next[i]->height});
        else tracks_[i]={};
    }
    correction_=next[lobby_.ownSlot()];roster_=std::move(next);
}
void Session::tick(uint64_t now,const Avatar& local,const SharedScene& shared){
    lobby_.pump(now);
    if(lobby_.state()==LobbyState::Connected&&!voiceContext_)voiceContext_=lobby_.invitation();
    if(!host_&&lobby_.state()==LobbyState::Connected&&!guestKexSent_&&!manualVoiceOverride_)sendGuestKex(now);
    if(hosting()){
        Avatar a=local;a.slot=0;a.carrier=Unassigned;
        if(roster_[0]){a.consent=roster_[0]->consent;if(roster_[0]->posture==Posture::Perched||roster_[0]->posture==Posture::Navigator){
            a.feet=roster_[0]->feet;a.posture=roster_[0]->posture;a.carrier=roster_[0]->carrier;}}
        if(validAvatar(a)&&(!roster_[0]||!life_[0].downed))roster_[0]=a;
        if(validScene(shared))scene_=shared;
        scene_.radios=radios_;
        auto slots=lobby_.slots();
        for(uint8_t i=1;i<4;++i){
            const auto identity=lobby_.identity(i);
            if(peerIdentity_[i]!=identity){
                // A newly admitted endpoint must never inherit old slot state,
                // receipts, chest balances, or a previous partner's consent.
                roster_[i].reset();admitted_[i]=false;worldSent_[i]=0;worldSend_[i]={};receivedAt_[i]=0;
                resetHostKex(i);peerIdentity_[i]=identity;life_[i]={};
                auto& radio=radios_.units[i];const auto epoch=radio.epoch+1;
                if(!radio.dropped)radio=scale::radio::Unit{};
                radio.echo=false;radio.resin=radio.amber=radio.pearl=0;radio.epoch=epoch;scene_.radios=radios_;

                discardVoiceFrom(i);
                if(slotReset_)slotReset_(i);
            }
            if(!identity)continue;
            if(!admitted_[i]&&roster_[0]&&safeFeet_){
                Avatar spawn=*roster_[0];spawn.slot=i;spawn.posture=Posture::Stand;spawn.carrier=Unassigned;spawn.consent=false;
                if(auto p=safeFeet_(spawn,spawn.feet)){spawn.feet=*p;roster_[i]=spawn;admitted_[i]=true;receivedAt_[i]=now;}
            }
            while(auto p=lobby_.take(i)){
                if(handleKex(uint8_t(i),*p,now))continue;
                if(admitted_[i])ingestHost(i,*p,now);
            }
            if(admitted_[i]&&worldGeneration_){
                if(worldSend_[i].done()&&worldSent_[i]!=worldGeneration_){
                    if(worldSend_[i].begin(worldGeneration_,worldWire_))worldSent_[i]=worldGeneration_;
                }
                for(unsigned budget=0;budget<16;++budget){
                    auto b=worldSend_[i].next();if(!b||!lobby_.queue(i,Channel::Control,*b,now))break;worldSend_[i].accepted();
                }
            }
        }
        tickLife(now);tickCrew();scene_.team=team_;scene_.life=life_;scene_.radios=radios_;
        scene_.rttMs={};for(auto slot:slots)if(slot<4)if(const auto* m=lobby_.metrics(slot))scene_.rttMs[slot]=uint16_t(std::clamp(m->rttMs,0.,65535.));
        if(roster_[0]&&(roster_[0]->posture==Posture::Perched||roster_[0]->posture==Posture::Navigator))correction_=roster_[0];
        if(!broadcasted_||now-lastBroadcast_>=33){
            Bytes b{'R',4,0,0};u64(b,now);putScene(b,scene_);
            for(auto& remote:roster_)if(remote){auto data=encodeAvatar(*remote);if(!data.empty()){++b[2];b.insert(b.end(),data.begin(),data.end());}}
            for(unsigned i:slots)if(admitted_[i])lobby_.queue(i,Channel::Snapshot,b,now);
            lastBroadcast_=now;broadcasted_=true;
        }
    }else if(lobby_.state()==LobbyState::Connected){
        while(auto p=lobby_.take(0)){
            if(handleKex(0,*p,now))continue;
            ingestGuest(*p,now);
        }
        if(worldReady_&&(!broadcasted_||now-lastBroadcast_>=33)){
            Avatar a=local;a.slot=uint8_t(lobby_.ownSlot());a.carrier=Unassigned;a.consent=false;
            if(a.posture==Posture::Perched||a.posture==Posture::Navigator||a.posture==Posture::Pilot)a.posture=Posture::Stand;
            auto b=encodeAvatar(a);if(!b.empty())lobby_.queue(0,Channel::Snapshot,b,now);
            lastBroadcast_=now;broadcasted_=true;
        }
    }
    lobby_.pump(now);
    if(!host_&&lobby_.state()==LobbyState::Disconnected){
        // Timeout is fail-closed: no stale session key, pending world or
        // buffered PCM. Rejoining requires the normal explicit join path.
        worldReady_=false;roster_={};tracks_={};correction_.reset();worldPending_.reset();
        disableVoice();resetVoiceExchange();voiceContext_=0;
    }
}
bool Session::request(CrewAction actionValue,uint64_t now){
    if(hosting()){action(0,actionValue);return true;}
    if(!worldReady_)return false;
    return lobby_.queue(0,Channel::Control,Bytes{'C',1,uint8_t(actionValue)},now);
}
bool Session::requestTeam(TeamAction action,uint8_t target,uint64_t now){
    if(hosting())return teamAction(0,action,target);
    if(!worldReady_||localSlot()>=4||scene_.life[localSlot()].downed)return false;
    return lobby_.queue(0,Channel::Control,Bytes{'A',1,uint8_t(action),target},now);
}
bool Session::requestEdit(const Edit& edit,uint64_t now){
    if(!worldReady_||host_||!validEdit(edit))return false;
    Bytes b{'E',1};putEdit(b,edit);return lobby_.queue(0,Channel::Control,b,now);
}
bool Session::requestChest(uint8_t material,bool deposit,uint64_t now){
    if(material==Air||material>=ItemLimit||!scene_.chestPresent)return false;
    if(hosting())return roster_[0]&&!life_[0].downed&&length(roster_[0]->feet-scene_.chest)<2.&&chestGate_&&chestGate_(0,material,deposit);
    if(!worldReady_)return false;
    return lobby_.queue(0,Channel::Control,Bytes{'T',1,material,uint8_t(deposit)},now);
}
std::optional<Avatar> Session::visual(uint8_t slot,uint64_t now) const{
    if(slot>=4||!roster_[slot])return {};
    Avatar a=*roster_[slot];
    if(!hosting()){
        uint64_t estimated=remoteClock_+(now>=remoteAt_?std::min<uint64_t>(now-remoteAt_,200):0);
        if(auto t=tracks_[slot].sample(estimated>75?estimated-75:0)){
            a.feet={t->x,t->y,t->z};a.height=t->height;
        }
    }
    return a;
}
}
